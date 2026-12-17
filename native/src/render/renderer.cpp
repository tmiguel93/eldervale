#include "render/renderer.h"

#include <bgfx/bgfx.h>
#include <bimg/bimg.h>
#include <bimg/decode.h>
#include <bx/allocator.h>
#include <bx/file.h>
#include <bx/math.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "render/shaders_glsl.h"

namespace en {
namespace {

// Contêiner "raw" do bgfx para GLSL (mesmo layout que o shaderc grava para shaders GLSL raw):
// magic(4) hashIn(4) hashOut(4) srvMask(4) uavMask(4) uniformCount(2) size(4) source nul
constexpr uint32_t kShaderBinVersion = 14;
const bgfx::Memory* makeShader(char type, const char* src) {
    const uint32_t len = uint32_t(std::strlen(src));
    const uint32_t total = 4 + 4 + 4 + 4 + 4 + 2 + 4 + len + 1;
    const bgfx::Memory* m = bgfx::alloc(total);
    uint8_t* p = m->data;
    auto w32 = [&](uint32_t v) { std::memcpy(p, &v, 4); p += 4; };
    w32(uint32_t(type) | (uint32_t('S') << 8) | (uint32_t('H') << 16) | (kShaderBinVersion << 24));
    w32(0); w32(0); w32(0); w32(0);
    uint16_t zero = 0;
    std::memcpy(p, &zero, 2); p += 2;
    w32(len);
    std::memcpy(p, src, len); p += len;
    *p = 0;
    return m;
}

struct Callback : bgfx::CallbackI {
    ~Callback() override = default;
    void fatal(const char* file, uint16_t line, bgfx::Fatal::Enum, const char* str) override {
        std::fprintf(stderr, "[bgfx fatal] %s:%u: %s\n", file, line, str);
    }
    void traceVargs(const char*, uint16_t, const char* fmt, va_list args) override {
        if (verbose) { std::vfprintf(stderr, fmt, args); }
    }
    void profilerBegin(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerBeginLiteral(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerEnd() override {}
    void screenShot(const char* filePath, uint32_t w, uint32_t h, uint32_t pitch, bgfx::TextureFormat::Enum fmt,
                    const void* data, uint32_t, bool yflip) override {
        bx::FileWriter writer;
        if (bx::open(&writer, filePath)) {
            // bgfx entrega BGRA8; imageWritePng aceita o formato original
            bimg::imageWritePng(&writer, w, h, pitch, data, bimg::TextureFormat::Enum(fmt), yflip);
            bx::close(&writer);
            std::printf("screenshot salvo: %s (%ux%u)\n", filePath, w, h);
        }
    }
    void captureBegin(uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, bool) override {}
    void captureEnd() override {}
    void captureFrame(const void*, uint32_t) override {}
    bool verbose = false;
};

struct ChunkGpu {
    bgfx::VertexBufferHandle vb[2] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE};
    bgfx::IndexBufferHandle ib[2] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE};
    uint32_t tris[2] = {0, 0};
    float cx = 0, cz = 0;  // centro do chunk
};

}  // namespace

struct Renderer::Impl {
    Callback cb;
    bx::DefaultAllocator alloc;
    bgfx::VertexLayout layout;
    bgfx::ProgramHandle prog = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle uTex, uLightDir, uSun, uSky, uGround, uFog;
    std::vector<bgfx::TextureHandle> textures;
    std::vector<ChunkGpu> chunks;
    struct StaticMesh { bgfx::VertexBufferHandle vb; bgfx::IndexBufferHandle ib; uint32_t tris; };
    std::vector<StaticMesh> statics;
    float camX = 0, camZ = 0;
    bool ready = false;
    uint16_t white = 0;
};

Renderer::Renderer() : impl_(new Impl) {}
Renderer::~Renderer() { shutdown(); }

bool Renderer::init(void* nwh, void* ndt, int w, int h, bool noop) {
    auto& I = *impl_;
    bgfx::Init init;
    init.type = noop ? bgfx::RendererType::Noop : bgfx::RendererType::OpenGL;
    init.vendorId = BGFX_PCI_ID_NONE;
    init.swapChain.nwh = nwh;
    init.swapChain.ndt = ndt;
    init.swapChain.width = uint32_t(w);
    init.swapChain.height = uint32_t(h);
    init.reset = BGFX_RESET_NONE;
    init.callback = &I.cb;
    I.cb.verbose = std::getenv("EN_BGFX_TRACE") != nullptr;
    if (!bgfx::init(init)) return false;
    w_ = w; h_ = h;
    stats_.rendererName = bgfx::getRendererName(bgfx::getRendererType());

    I.layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .end();
    static_assert(sizeof(Vertex) == 36);

    // uniformes ANTES do programa: o bgfx liga uniformes de usuario por nome no link
    I.uTex = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);
    I.uLightDir = bgfx::createUniform("u_lightDir", bgfx::UniformType::Vec4);
    I.uSun = bgfx::createUniform("u_sunColor", bgfx::UniformType::Vec4);
    I.uSky = bgfx::createUniform("u_skyColor", bgfx::UniformType::Vec4);
    I.uGround = bgfx::createUniform("u_groundColor", bgfx::UniformType::Vec4);
    I.uFog = bgfx::createUniform("u_fog", bgfx::UniformType::Vec4);

    bgfx::ShaderHandle vs = bgfx::createShader(makeShader('V', shaders::kLitVertex));
    bgfx::ShaderHandle fs = bgfx::createShader(makeShader('F', shaders::kLitFragment));
    I.prog = bgfx::createProgram(vs, fs, true);

    const uint8_t px[4] = {255, 255, 255, 255};
    I.textures.push_back(bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE, bgfx::copy(px, 4)));
    I.ready = true;
    return true;
}

void Renderer::shutdown() {
    auto& I = *impl_;
    if (!I.ready) return;
    for (auto& c : I.chunks)
        for (int l = 0; l < 2; ++l) {
            if (bgfx::isValid(c.vb[l])) bgfx::destroy(c.vb[l]);
            if (bgfx::isValid(c.ib[l])) bgfx::destroy(c.ib[l]);
        }
    for (auto& sm : I.statics) { bgfx::destroy(sm.vb); bgfx::destroy(sm.ib); }
    for (auto t : I.textures) bgfx::destroy(t);
    bgfx::destroy(I.uTex); bgfx::destroy(I.uLightDir); bgfx::destroy(I.uSun);
    bgfx::destroy(I.uSky); bgfx::destroy(I.uGround); bgfx::destroy(I.uFog);
    bgfx::destroy(I.prog);
    bgfx::shutdown();
    I.ready = false;
}

void Renderer::resize(int w, int h) {
    w_ = w; h_ = h;
    bgfx::SwapChain sc;
    sc.width = uint32_t(w);
    sc.height = uint32_t(h);
    bgfx::reset(BGFX_RESET_NONE, &sc);
}

void Renderer::uploadTerrain(const Terrain& t) {
    auto& I = *impl_;
    const int n = t.chunksPerSide();
    const float cs = t.params().chunkCells * t.params().cellSize;
    for (int cz = 0; cz < n; ++cz)
        for (int cx = 0; cx < n; ++cx) {
            ChunkGpu g;
            g.cx = -t.halfSize() + (cx + 0.5f) * cs;
            g.cz = -t.halfSize() + (cz + 0.5f) * cs;
            for (int lod = 0; lod < 2; ++lod) {
                MeshData m = t.buildChunk(cx, cz, lod);
                g.vb[lod] = bgfx::createVertexBuffer(bgfx::copy(m.vertices.data(), uint32_t(m.vertices.size() * sizeof(Vertex))), I.layout);
                g.ib[lod] = bgfx::createIndexBuffer(bgfx::copy(m.indices.data(), uint32_t(m.indices.size() * 4)), BGFX_BUFFER_INDEX32);
                g.tris[lod] = uint32_t(m.indices.size() / 3);
            }
            I.chunks.push_back(g);
        }
}

uint16_t Renderer::createTexture(const uint8_t* data, size_t size) {
    auto& I = *impl_;
    bx::Error err;
    bimg::ImageContainer* img = bimg::imageParse(&I.alloc, data, uint32_t(size), bimg::TextureFormat::RGBA8, &err);
    if (!img) return 0;
    bgfx::TextureHandle t = bgfx::createTexture2D(uint16_t(img->m_width), uint16_t(img->m_height), false, 1,
                                                  bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE,
                                                  bgfx::copy(img->m_data, img->m_size));
    bimg::imageFree(img);
    I.textures.push_back(t);
    return uint16_t(I.textures.size() - 1);
}

void Renderer::beginFrame(const float* view, const float* proj, float camX, float camZ) {
    auto& I = *impl_;
    I.camX = camX; I.camZ = camZ;
    stats_.drawCalls = 0; stats_.terrainChunksLod0 = stats_.terrainChunksLod1 = 0; stats_.terrainTriangles = 0;
    bgfx::setViewRect(0, 0, 0, uint16_t(w_), uint16_t(h_));
    bgfx::setViewClear(0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x1b2a2eff, 1.0f, 0);
    bgfx::setViewTransform(0, view, proj);
    bgfx::touch(0);
}

static void setLighting(const Renderer::Impl& I, uint16_t tex) {
    // sol baixo, quente, vindo do lado oposto da camera; ambiente frio de floresta sombria
    float ld[4] = {0.45f, 0.78f, 0.30f, 0};
    float l = std::sqrt(ld[0] * ld[0] + ld[1] * ld[1] + ld[2] * ld[2]);
    for (int i = 0; i < 3; ++i) ld[i] /= l;
    const float sun[4] = {1.00f, 0.86f, 0.62f, 1};
    const float sky[4] = {0.30f, 0.38f, 0.46f, 1};
    const float gnd[4] = {0.13f, 0.12f, 0.10f, 1};
    const float fog[4] = {0.106f, 0.165f, 0.180f, 0.85f};
    bgfx::setUniform(I.uLightDir, ld);
    bgfx::setUniform(I.uSun, sun);
    bgfx::setUniform(I.uSky, sky);
    bgfx::setUniform(I.uGround, gnd);
    bgfx::setUniform(I.uFog, fog);
    bgfx::setTexture(0, I.uTex, I.textures[tex]);
}

void Renderer::drawTerrain() {
    auto& I = *impl_;
    const uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS;
    float id[16];
    bx::mtxIdentity(id);
    for (auto& c : I.chunks) {
        float dx = c.cx - I.camX, dz = c.cz - I.camZ;
        int lod = (dx * dx + dz * dz) > 36.0f * 36.0f ? 1 : 0;
        bgfx::setTransform(id);
        bgfx::setVertexBuffer(0, c.vb[lod]);
        bgfx::setIndexBuffer(c.ib[lod]);
        setLighting(I, 0);
        bgfx::setState(state);
        bgfx::submit(0, I.prog);
        ++stats_.drawCalls;
        (lod ? stats_.terrainChunksLod1 : stats_.terrainChunksLod0)++;
        stats_.terrainTriangles += c.tris[lod];
    }
}

int Renderer::uploadStaticMesh(const MeshData& m) {
    auto& I = *impl_;
    Impl::StaticMesh s;
    s.vb = bgfx::createVertexBuffer(bgfx::copy(m.vertices.data(), uint32_t(m.vertices.size() * sizeof(Vertex))), I.layout);
    s.ib = bgfx::createIndexBuffer(bgfx::copy(m.indices.data(), uint32_t(m.indices.size() * 4)), BGFX_BUFFER_INDEX32);
    s.tris = uint32_t(m.indices.size() / 3);
    I.statics.push_back(s);
    return int(I.statics.size() - 1);
}

void Renderer::drawStatic(int id) {
    auto& I = *impl_;
    float idm[16];
    bx::mtxIdentity(idm);
    bgfx::setTransform(idm);
    bgfx::setVertexBuffer(0, I.statics[id].vb);
    bgfx::setIndexBuffer(I.statics[id].ib);
    setLighting(I, 0);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
    bgfx::submit(0, I.prog);
    ++stats_.drawCalls;
    stats_.terrainTriangles += I.statics[id].tris;
}

void Renderer::drawMesh(const MeshData& m, uint16_t tex) {
    auto& I = *impl_;
    if (m.vertices.empty() || m.indices.empty()) return;
    if (bgfx::getAvailTransientVertexBuffer(uint32_t(m.vertices.size()), I.layout) < m.vertices.size() ||
        bgfx::getAvailTransientIndexBuffer(uint32_t(m.indices.size()), true) < m.indices.size())
        return;
    bgfx::TransientVertexBuffer tvb;
    bgfx::TransientIndexBuffer tib;
    bgfx::allocTransientVertexBuffer(&tvb, uint32_t(m.vertices.size()), I.layout);
    bgfx::allocTransientIndexBuffer(&tib, uint32_t(m.indices.size()), true);
    std::memcpy(tvb.data, m.vertices.data(), m.vertices.size() * sizeof(Vertex));
    std::memcpy(tib.data, m.indices.data(), m.indices.size() * 4);
    float id[16];
    bx::mtxIdentity(id);
    bgfx::setTransform(id);
    bgfx::setVertexBuffer(0, &tvb);
    bgfx::setIndexBuffer(&tib);
    setLighting(I, tex);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
    bgfx::submit(0, I.prog);
    ++stats_.drawCalls;
}

void Renderer::drawBlobShadow(float x, float y, float z, float r, float alpha) {
    MeshData d;
    const int seg = 20;
    uint32_t a8 = uint32_t(alpha * 255.0f);
    d.vertices.push_back({x, y, z, 0, 1, 0, packColor(0, 0, 0, uint8_t(a8)), 0.5f, 0.5f});
    for (int i = 0; i <= seg; ++i) {
        float t = 6.2831853f * i / seg;
        d.vertices.push_back({x + std::cos(t) * r, y, z + std::sin(t) * r, 0, 1, 0, packColor(0, 0, 0, 0), 0.5f, 0.5f});
        if (i > 0) { d.indices.push_back(0); d.indices.push_back(i + 1); d.indices.push_back(i); }
    }
    auto& I = *impl_;
    bgfx::TransientVertexBuffer tvb;
    bgfx::TransientIndexBuffer tib;
    if (bgfx::getAvailTransientVertexBuffer(uint32_t(d.vertices.size()), I.layout) < d.vertices.size()) return;
    bgfx::allocTransientVertexBuffer(&tvb, uint32_t(d.vertices.size()), I.layout);
    bgfx::allocTransientIndexBuffer(&tib, uint32_t(d.indices.size()), true);
    std::memcpy(tvb.data, d.vertices.data(), d.vertices.size() * sizeof(Vertex));
    std::memcpy(tib.data, d.indices.data(), d.indices.size() * 4);
    float id[16];
    bx::mtxIdentity(id);
    bgfx::setTransform(id);
    bgfx::setVertexBuffer(0, &tvb);
    bgfx::setIndexBuffer(&tib);
    setLighting(I, 0);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_BLEND_ALPHA);
    bgfx::submit(0, I.prog);
    ++stats_.drawCalls;
}

void Renderer::endFrame() { bgfx::frame(); }

void Renderer::requestScreenshot(const std::string& p) { bgfx::requestScreenShot(BGFX_INVALID_HANDLE, p.c_str()); }

}  // namespace en
