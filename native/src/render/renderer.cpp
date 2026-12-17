#include "render/renderer.h"

#include <bgfx/bgfx.h>
#include <bimg/bimg.h>
#include <bx/allocator.h>
#include <bx/file.h>
#include <bx/math.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/assets.h"
#include "core/csm.h"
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
    float cx = 0, cz = 0;
    int lod = 0;  // LOD escolhido neste frame
};

enum : bgfx::ViewId { kViewShadow0 = 0, kViewScene = 4, kViewBright = 5, kViewBlurH = 6, kViewBlurV = 7, kViewComposite = 8 };

struct Cmd {
    enum Kind { Terrain, Static, Dynamic, Blob } kind;
    int staticId = -1;
    bgfx::TransientVertexBuffer tvb;
    bgfx::TransientIndexBuffer tib;
    uint32_t tris = 0;
    Material mat;
};

}  // namespace

struct Renderer::Impl {
    Callback cb;
    bgfx::VertexLayout layout;
    bgfx::ProgramHandle progScene = BGFX_INVALID_HANDLE, progShadow = BGFX_INVALID_HANDLE, progBright = BGFX_INVALID_HANDLE,
                        progBlur = BGFX_INVALID_HANDLE, progComposite = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle uAlbedo, uNormal, uMR, uShadow[3], uSrc, uHdr, uBloomTex;
    bgfx::UniformHandle uLightDir, uSun, uSky, uGround, uFog, uFogRange, uCamPos, uCamFwd, uMatA, uMatB, uShadowP, uCascade,
        uTexelW, uLvp[3], uBlur, uBloom, uPost;
    std::vector<bgfx::TextureHandle> textures;
    std::vector<ChunkGpu> chunks;
    struct StaticMesh { bgfx::VertexBufferHandle vb; bgfx::IndexBufferHandle ib; uint32_t tris; };
    std::vector<StaticMesh> statics;
    std::vector<Cmd> cmds;

    // alvos
    bgfx::FrameBufferHandle shadowFb[3] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE};
    bgfx::TextureHandle shadowTex[3] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE};
    int shadowSize = 0;
    bgfx::FrameBufferHandle hdrFb = BGFX_INVALID_HANDLE, bloomFbA = BGFX_INVALID_HANDLE, bloomFbB = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle hdrTex = BGFX_INVALID_HANDLE, bloomTexA = BGFX_INVALID_HANDLE, bloomTexB = BGFX_INVALID_HANDLE;
    int targetW = 0, targetH = 0;
    bool hdrOk = true;

    // por frame
    float view[16], proj[16], camX = 0, camZ = 0;
    bool homog = true;
    float eye[3] = {0, 0, 0}, fwd[3] = {0, 0, -1};
    bool ortho = true;
    struct Frame {
        float lightDir[4], sun[4], sky[4], ground[4], fog[4], fogRange[4], camPos[4], camFwd[4], shadowP[4], cascade[4], texelW[4];
        float lvp[3][16];
        int cascadeTex[3] = {0, 0, 0};
        bool shadowsActive = false;
    } F;
    bool ready = false;
    uint16_t white = 0;
};

namespace {

bgfx::TextureFormat::Enum pickDepthFormat() {
    const uint64_t f = BGFX_TEXTURE_RT_WRITE_ONLY;
    if (bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D24S8, f)) return bgfx::TextureFormat::D24S8;
    if (bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D24, f)) return bgfx::TextureFormat::D24;
    if (bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D32F, f)) return bgfx::TextureFormat::D32F;
    return bgfx::TextureFormat::D16;
}

void destroyIf(bgfx::FrameBufferHandle& h) { if (bgfx::isValid(h)) { bgfx::destroy(h); h = BGFX_INVALID_HANDLE; } }

void destroyShadowTargets(Renderer::Impl& I) {
    for (int i = 0; i < 3; ++i) { destroyIf(I.shadowFb[i]); I.shadowTex[i] = BGFX_INVALID_HANDLE; }
    I.shadowSize = 0;
}

void createShadowTargets(Renderer::Impl& I, int size) {
    destroyShadowTargets(I);
    const bgfx::TextureFormat::Enum df = pickDepthFormat();
    for (int i = 0; i < 3; ++i) {
        const uint64_t cf = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT |
                            BGFX_SAMPLER_MIP_POINT;
        bgfx::TextureHandle t[2] = {bgfx::createTexture2D(uint16_t(size), uint16_t(size), false, 1, bgfx::TextureFormat::RGBA8, cf),
                                    bgfx::createTexture2D(uint16_t(size), uint16_t(size), false, 1, df, BGFX_TEXTURE_RT_WRITE_ONLY)};
        I.shadowTex[i] = t[0];
        I.shadowFb[i] = bgfx::createFrameBuffer(2, t, true);
    }
    I.shadowSize = size;
}

void destroyPostTargets(Renderer::Impl& I) {
    destroyIf(I.hdrFb); destroyIf(I.bloomFbA); destroyIf(I.bloomFbB);
    I.hdrTex = I.bloomTexA = I.bloomTexB = BGFX_INVALID_HANDLE;
    I.targetW = I.targetH = 0;
}

void createPostTargets(Renderer::Impl& I, int w, int h) {
    destroyPostTargets(I);
    bgfx::TextureFormat::Enum cf = bgfx::TextureFormat::RGBA16F;
    const uint64_t caps = bgfx::getCaps()->formats[cf];
    I.hdrOk = (caps & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) != 0;
    if (!I.hdrOk) cf = bgfx::TextureFormat::RGBA8;
    const uint64_t flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    bgfx::TextureHandle t[2] = {bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, cf, flags),
                                bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, pickDepthFormat(), BGFX_TEXTURE_RT_WRITE_ONLY)};
    I.hdrTex = t[0];
    I.hdrFb = bgfx::createFrameBuffer(2, t, true);
    const int bw = std::max(1, w / 2), bh = std::max(1, h / 2);
    I.bloomTexA = bgfx::createTexture2D(uint16_t(bw), uint16_t(bh), false, 1, cf, flags);
    I.bloomFbA = bgfx::createFrameBuffer(1, &I.bloomTexA, true);
    I.bloomTexB = bgfx::createTexture2D(uint16_t(bw), uint16_t(bh), false, 1, cf, flags);
    I.bloomFbB = bgfx::createFrameBuffer(1, &I.bloomTexB, true);
    I.targetW = w; I.targetH = h;
}

void set4(bgfx::UniformHandle u, float a, float b, float c, float d) {
    const float v[4] = {a, b, c, d};
    bgfx::setUniform(u, v);
}

void normalize3(float* v) {
    float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-8f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}

// Uniformes + texturas da cena para UMA chamada de desenho.
void applyScene(Renderer::Impl& I, const Material& m, bool blob) {
    const auto& F = I.F;
    bgfx::setUniform(I.uLightDir, F.lightDir);
    bgfx::setUniform(I.uSun, F.sun);
    bgfx::setUniform(I.uSky, F.sky);
    bgfx::setUniform(I.uGround, F.ground);
    bgfx::setUniform(I.uFog, F.fog);
    bgfx::setUniform(I.uFogRange, F.fogRange);
    bgfx::setUniform(I.uCamPos, F.camPos);
    bgfx::setUniform(I.uCamFwd, F.camFwd);
    bgfx::setUniform(I.uShadowP, F.shadowP);
    bgfx::setUniform(I.uCascade, F.cascade);
    bgfx::setUniform(I.uTexelW, F.texelW);
    for (int i = 0; i < 3; ++i) bgfx::setUniform(I.uLvp[i], F.lvp[i]);
    set4(I.uMatA, m.metallic, m.roughness, m.normalStrength, m.hasNormal ? 1.0f : 0.0f);
    set4(I.uMatB, m.uvScale, (F.shadowsActive && m.receiveShadow) ? 1.0f : 0.0f, blob ? 1.0f : 0.0f, 0.0f);
    bgfx::setTexture(0, I.uAlbedo, I.textures[m.albedo]);
    bgfx::setTexture(1, I.uNormal, I.textures[m.hasNormal ? m.normal : 0]);
    bgfx::setTexture(2, I.uMR, I.textures[m.metalRough]);
    for (int i = 0; i < 3; ++i)
        bgfx::setTexture(uint8_t(3 + i), I.uShadow[i], bgfx::isValid(I.shadowTex[F.cascadeTex[i]]) ? I.shadowTex[F.cascadeTex[i]] : I.textures[0]);
}

}  // namespace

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
    I.homog = bgfx::getCaps()->homogeneousDepth;

    I.layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .end();
    static_assert(sizeof(Vertex) == 36);

    // uniformes ANTES dos programas: o bgfx liga uniformes de usuario por nome no link
    using U = bgfx::UniformType;
    I.uAlbedo = bgfx::createUniform("s_albedo", U::Sampler);
    I.uNormal = bgfx::createUniform("s_normal", U::Sampler);
    I.uMR = bgfx::createUniform("s_mr", U::Sampler);
    I.uShadow[0] = bgfx::createUniform("s_shadow0", U::Sampler);
    I.uShadow[1] = bgfx::createUniform("s_shadow1", U::Sampler);
    I.uShadow[2] = bgfx::createUniform("s_shadow2", U::Sampler);
    I.uSrc = bgfx::createUniform("s_src", U::Sampler);
    I.uHdr = bgfx::createUniform("s_hdr", U::Sampler);
    I.uBloomTex = bgfx::createUniform("s_bloom", U::Sampler);
    I.uLightDir = bgfx::createUniform("u_lightDir", U::Vec4);
    I.uSun = bgfx::createUniform("u_sunColor", U::Vec4);
    I.uSky = bgfx::createUniform("u_skyColor", U::Vec4);
    I.uGround = bgfx::createUniform("u_groundColor", U::Vec4);
    I.uFog = bgfx::createUniform("u_fog", U::Vec4);
    I.uFogRange = bgfx::createUniform("u_fogRange", U::Vec4);
    I.uCamPos = bgfx::createUniform("u_camPos", U::Vec4);
    I.uCamFwd = bgfx::createUniform("u_camFwd", U::Vec4);
    I.uMatA = bgfx::createUniform("u_matA", U::Vec4);
    I.uMatB = bgfx::createUniform("u_matB", U::Vec4);
    I.uShadowP = bgfx::createUniform("u_shadowP", U::Vec4);
    I.uCascade = bgfx::createUniform("u_cascade", U::Vec4);
    I.uTexelW = bgfx::createUniform("u_texelW", U::Vec4);
    I.uLvp[0] = bgfx::createUniform("u_lvp0", U::Mat4);
    I.uLvp[1] = bgfx::createUniform("u_lvp1", U::Mat4);
    I.uLvp[2] = bgfx::createUniform("u_lvp2", U::Mat4);
    I.uBlur = bgfx::createUniform("u_blur", U::Vec4);
    I.uBloom = bgfx::createUniform("u_bloom", U::Vec4);
    I.uPost = bgfx::createUniform("u_post", U::Vec4);

    // Shaders: .bin compilados offline (shaderc, -DEV_BUILD_SHADERC=ON) em EN_SHADER_DIR/<perfil>/ tem prioridade;
    // sem eles, usa o GLSL 4.3 embutido (so OpenGL). O caminho offline NAO foi testado nesta VM.
    auto profileDir = []() {
        switch (bgfx::getRendererType()) {
            case bgfx::RendererType::Direct3D11: case bgfx::RendererType::Direct3D12: return "dx11";
            case bgfx::RendererType::Vulkan: return "spirv";
            case bgfx::RendererType::Metal: return "metal";
            default: return "glsl";
        }
    };
    const char* shaderDir = std::getenv("EN_SHADER_DIR");
    auto loadBin = [&](const char* name) -> bgfx::ShaderHandle {
        bgfx::ShaderHandle none = BGFX_INVALID_HANDLE;
        if (!shaderDir) return none;
        std::string path = std::string(shaderDir) + "/" + profileDir() + "/" + name + ".bin";
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return none;
        std::fseek(f, 0, SEEK_END);
        long n = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        const bgfx::Memory* m = bgfx::alloc(uint32_t(n) + 1);
        size_t rd = std::fread(m->data, 1, size_t(n), f);
        std::fclose(f);
        m->data[n] = 0;
        return rd == size_t(n) ? bgfx::createShader(m) : none;
    };
    auto prog = [&](const char* vsName, const char* fsName, const char* vs, const char* fs) {
        bgfx::ShaderHandle v = loadBin(vsName), f = loadBin(fsName);
        if (bgfx::isValid(v) && bgfx::isValid(f)) return bgfx::createProgram(v, f, true);
        if (bgfx::isValid(v)) bgfx::destroy(v);
        if (bgfx::isValid(f)) bgfx::destroy(f);
        return bgfx::createProgram(bgfx::createShader(makeShader('V', vs)), bgfx::createShader(makeShader('F', fs)), true);
    };
    I.progScene = prog("vs_scene", "fs_scene", shaders::kSceneVertex, shaders::kSceneFragment);
    I.progShadow = prog("vs_shadow", "fs_shadow", shaders::kShadowVertex, shaders::kShadowFragment);
    I.progBright = prog("vs_fullscreen", "fs_bright", shaders::kFullscreenVertex, shaders::kBrightFragment);
    I.progBlur = prog("vs_fullscreen", "fs_blur", shaders::kFullscreenVertex, shaders::kBlurFragment);
    I.progComposite = prog("vs_fullscreen", "fs_composite", shaders::kFullscreenVertex, shaders::kCompositeFragment);

    const uint8_t px[4] = {255, 255, 255, 255};
    I.textures.push_back(bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE, bgfx::copy(px, 4)));
    createPostTargets(I, w, h);
    createShadowTargets(I, shadow_.mapSize);
    stats_.hdrTarget = I.hdrOk;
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
    destroyShadowTargets(I);
    destroyPostTargets(I);
    bgfx::UniformHandle us[] = {I.uAlbedo, I.uNormal, I.uMR, I.uShadow[0], I.uShadow[1], I.uShadow[2], I.uSrc, I.uHdr, I.uBloomTex, I.uLightDir,
                                I.uSun, I.uSky, I.uGround, I.uFog, I.uFogRange, I.uCamPos, I.uCamFwd, I.uMatA, I.uMatB, I.uShadowP,
                                I.uCascade, I.uTexelW, I.uLvp[0], I.uLvp[1], I.uLvp[2], I.uBlur, I.uBloom, I.uPost};
    for (auto u : us) bgfx::destroy(u);
    bgfx::destroy(I.progScene); bgfx::destroy(I.progShadow); bgfx::destroy(I.progBright);
    bgfx::destroy(I.progBlur); bgfx::destroy(I.progComposite);
    bgfx::shutdown();
    I.ready = false;
}

void Renderer::resize(int w, int h) {
    w_ = w; h_ = h;
    bgfx::SwapChain sc;
    sc.width = uint32_t(w);
    sc.height = uint32_t(h);
    bgfx::reset(BGFX_RESET_NONE, &sc);
    createPostTargets(*impl_, w, h);
}

void Renderer::setLighting(const LightingSettings& l) { light_ = l; }

void Renderer::setShadows(const ShadowSettings& s) {
    auto& I = *impl_;
    shadow_ = s;
    shadow_.cascades = std::clamp(shadow_.cascades, 1, 3);
    shadow_.mapSize = std::clamp(shadow_.mapSize, 256, 4096);
    if (I.ready && I.shadowSize != shadow_.mapSize) createShadowTargets(I, shadow_.mapSize);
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

uint16_t Renderer::createTextureRGBA(int w, int h, const uint8_t* rgba, bool mips) {
    auto& I = *impl_;
    if (w <= 0 || h <= 0 || !rgba) return 0;
    ImageData base;
    base.width = w; base.height = h;
    base.rgba.assign(rgba, rgba + size_t(w) * size_t(h) * 4);
    bgfx::TextureHandle t;
    if (mips) {
        std::vector<ImageData> chain = generateMips(base);
        size_t total = 0;
        for (auto& c : chain) total += c.rgba.size();
        const bgfx::Memory* mem = bgfx::alloc(uint32_t(total));
        size_t off = 0;
        for (auto& c : chain) { std::memcpy(mem->data + off, c.rgba.data(), c.rgba.size()); off += c.rgba.size(); }
        t = bgfx::createTexture2D(uint16_t(w), uint16_t(h), true, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE, mem);
    } else {
        t = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE,
                                  bgfx::copy(base.rgba.data(), uint32_t(base.rgba.size())));
    }
    I.textures.push_back(t);
    return uint16_t(I.textures.size() - 1);
}

uint16_t Renderer::createTexture(const uint8_t* data, size_t size) {
    ImageData im;
    if (!decodeImageMemory(data, size, im)) return 0;
    return createTextureRGBA(im.width, im.height, im.rgba.data(), true);
}

void Renderer::beginFrame(const float* view, const float* proj, float camX, float camZ) {
    auto& I = *impl_;
    std::memcpy(I.view, view, sizeof(I.view));
    std::memcpy(I.proj, proj, sizeof(I.proj));
    I.camX = camX; I.camZ = camZ;
    I.cmds.clear();
    stats_.drawCalls = stats_.shadowDrawCalls = stats_.postPasses = 0;
    stats_.terrainChunksLod0 = stats_.terrainChunksLod1 = 0;
    stats_.terrainTriangles = 0; stats_.trianglesTotal = 0;
    // olho e direcao de visao a partir da view
    float inv[16];
    if (mat4Invert(I.view, inv)) {
        I.eye[0] = inv[12]; I.eye[1] = inv[13]; I.eye[2] = inv[14];
        I.fwd[0] = -inv[8]; I.fwd[1] = -inv[9]; I.fwd[2] = -inv[10];
        normalize3(I.fwd);
    }
    I.ortho = std::fabs(I.proj[15] - 1.0f) < 1e-4f;
}

void Renderer::drawTerrain() {
    Cmd c; c.kind = Cmd::Terrain; c.mat = terrainMat_;
    impl_->cmds.push_back(std::move(c));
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

void Renderer::drawStatic(int id, const Material& m) {
    Cmd c; c.kind = Cmd::Static; c.staticId = id; c.mat = m; c.tris = impl_->statics[size_t(id)].tris;
    impl_->cmds.push_back(std::move(c));
}

static bool allocDynamic(Renderer::Impl& I, const MeshData& m, Cmd& c) {
    if (m.vertices.empty() || m.indices.empty()) return false;
    if (bgfx::getAvailTransientVertexBuffer(uint32_t(m.vertices.size()), I.layout) < m.vertices.size() ||
        bgfx::getAvailTransientIndexBuffer(uint32_t(m.indices.size()), true) < m.indices.size())
        return false;
    bgfx::allocTransientVertexBuffer(&c.tvb, uint32_t(m.vertices.size()), I.layout);
    bgfx::allocTransientIndexBuffer(&c.tib, uint32_t(m.indices.size()), true);
    std::memcpy(c.tvb.data, m.vertices.data(), m.vertices.size() * sizeof(Vertex));
    std::memcpy(c.tib.data, m.indices.data(), m.indices.size() * 4);
    c.tris = uint32_t(m.indices.size() / 3);
    return true;
}

void Renderer::drawMesh(const MeshData& m, const Material& mat) {
    Cmd c; c.kind = Cmd::Dynamic; c.mat = mat;
    if (allocDynamic(*impl_, m, c)) impl_->cmds.push_back(std::move(c));
}
void Renderer::drawMesh(const MeshData& m, uint16_t tex) {
    Material mat;
    mat.albedo = tex;
    mat.roughness = 0.75f;
    drawMesh(m, mat);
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
    Cmd c; c.kind = Cmd::Blob;
    c.mat.castShadow = false; c.mat.receiveShadow = false;
    if (allocDynamic(*impl_, d, c)) impl_->cmds.push_back(std::move(c));
}

void Renderer::requestScreenshot(const std::string& p) { bgfx::requestScreenShot(BGFX_INVALID_HANDLE, p.c_str()); }

void Renderer::endFrame() {
    auto& I = *impl_;
    float idm[16];
    bx::mtxIdentity(idm);

    // ---- LOD do terreno (um so por frame: cena e sombras usam a mesma malha) ----
    for (auto& c : I.chunks) {
        float dx = c.cx - I.camX, dz = c.cz - I.camZ;
        c.lod = (dx * dx + dz * dz) > 36.0f * 36.0f ? 1 : 0;
    }

    // ---- luz ----
    float L[3] = {light_.sunDir[0], light_.sunDir[1], light_.sunDir[2]};
    normalize3(L);
    auto& F = I.F;
    F.lightDir[0] = L[0]; F.lightDir[1] = L[1]; F.lightDir[2] = L[2]; F.lightDir[3] = 0;
    for (int i = 0; i < 3; ++i) {
        F.sun[i] = light_.sunColor[i] * light_.sunIntensity;
        F.sky[i] = light_.skyColor[i];
        F.ground[i] = light_.groundColor[i];
        F.fog[i] = light_.fogColor[i];
        F.camPos[i] = I.eye[i];
        F.camFwd[i] = I.fwd[i];
    }
    F.sun[3] = F.sky[3] = F.ground[3] = 1;
    F.fog[3] = light_.fogStrength;
    F.fogRange[0] = light_.fogStart; F.fogRange[1] = light_.fogEnd; F.fogRange[2] = F.fogRange[3] = 0;
    F.camPos[3] = 1; F.camFwd[3] = I.ortho ? 1.0f : 0.0f;

    // ---- cascatas ----
    bool anyCaster = false;
    for (auto& c : I.cmds) if (c.kind != Cmd::Blob && c.mat.castShadow) anyCaster = true;
    CsmResult csm;
    F.shadowsActive = false;
    std::memset(F.lvp, 0, sizeof(F.lvp));
    for (int i = 0; i < 3; ++i) { F.lvp[i][0] = F.lvp[i][5] = F.lvp[i][10] = F.lvp[i][15] = 1; F.cascadeTex[i] = 0; }
    F.cascade[0] = F.cascade[1] = F.cascade[2] = 1e9f; F.cascade[3] = 0;
    F.texelW[0] = F.texelW[1] = F.texelW[2] = F.texelW[3] = 0;
    if (shadow_.enabled && anyCaster && bgfx::isValid(I.shadowFb[0])) {
        CsmParams cp;
        cp.cascades = shadow_.cascades;
        cp.rangeNear = shadow_.rangeNear;
        cp.rangeFar = shadow_.rangeFar;
        cp.mapSize = I.shadowSize;
        cp.homogeneousDepth = I.homog;
        if (computeCsm(I.view, I.proj, L, cp, csm)) {
            F.shadowsActive = true;
            for (int i = 0; i < 3; ++i) {
                int ci = std::min(i, csm.count - 1);
                F.cascadeTex[i] = ci;
                std::memcpy(F.lvp[i], csm.c[ci].viewProj, sizeof(float) * 16);
                F.texelW[i] = csm.c[ci].texelSize;
                F.cascade[i] = (i < csm.count) ? csm.c[i].farDepth : 1e9f;
            }
            F.cascade[3] = csm.c[csm.count - 1].farDepth;
        }
    }
    F.shadowP[0] = shadow_.bias; F.shadowP[1] = shadow_.normalOffset;
    F.shadowP[2] = I.shadowSize > 0 ? 1.0f / float(I.shadowSize) : 0.0f;
    F.shadowP[3] = I.homog ? 1.0f : 0.0f;
    stats_.cascades = F.shadowsActive ? csm.count : 0;

    const uint64_t stateDepth = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS;

    // ---- passes de sombra ----
    if (F.shadowsActive) {
        for (int ci = 0; ci < csm.count; ++ci) {
            const Cascade& C = csm.c[ci];
            const bgfx::ViewId v = bgfx::ViewId(kViewShadow0 + ci);
            bgfx::setViewFrameBuffer(v, I.shadowFb[ci]);
            bgfx::setViewRect(v, 0, 0, uint16_t(I.shadowSize), uint16_t(I.shadowSize));
            bgfx::setViewClear(v, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0xffffffff, 1.0f, 0);
            bgfx::setViewTransform(v, C.view, C.proj);
            bgfx::touch(v);
            for (auto& c : I.cmds) {
                if (c.kind == Cmd::Blob || !c.mat.castShadow) continue;
                if (c.kind == Cmd::Terrain) {
                    for (auto& ch : I.chunks) {
                        // descarta chunks fora da cascata (no plano XY da luz; esfera de ~25 m)
                        const float p[3] = {ch.cx, 6.0f, ch.cz};
                        float lv[4];
                        mat4MulPoint(C.view, p, lv);
                        if (std::fabs(lv[0]) > C.radius + 26.0f || std::fabs(lv[1]) > C.radius + 26.0f) continue;
                        bgfx::setTransform(idm);
                        bgfx::setVertexBuffer(0, ch.vb[ch.lod]);
                        bgfx::setIndexBuffer(ch.ib[ch.lod]);
                        bgfx::setState(stateDepth);
                        bgfx::submit(v, I.progShadow);
                        ++stats_.shadowDrawCalls;
                        stats_.trianglesTotal += ch.tris[ch.lod];
                    }
                    continue;
                }
                bgfx::setTransform(idm);
                if (c.kind == Cmd::Static) {
                    bgfx::setVertexBuffer(0, I.statics[size_t(c.staticId)].vb);
                    bgfx::setIndexBuffer(I.statics[size_t(c.staticId)].ib);
                } else {
                    bgfx::setVertexBuffer(0, &c.tvb);
                    bgfx::setIndexBuffer(&c.tib);
                }
                bgfx::setState(stateDepth);
                bgfx::submit(v, I.progShadow);
                ++stats_.shadowDrawCalls;
                stats_.trianglesTotal += c.tris;
            }
        }
    }

    // ---- cena (HDR) ----
    auto clearByte = [](float x) { return uint32_t(std::clamp(x, 0.0f, 1.0f) * 255.0f + 0.5f); };
    const uint32_t clearRgba = (clearByte(light_.fogColor[0]) << 24) | (clearByte(light_.fogColor[1]) << 16) | (clearByte(light_.fogColor[2]) << 8) | 0xff;
    bgfx::setViewFrameBuffer(kViewScene, I.hdrFb);
    bgfx::setViewRect(kViewScene, 0, 0, uint16_t(w_), uint16_t(h_));
    bgfx::setViewClear(kViewScene, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, clearRgba, 1.0f, 0);
    bgfx::setViewTransform(kViewScene, I.view, I.proj);
    bgfx::touch(kViewScene);

    for (auto& c : I.cmds) {
        switch (c.kind) {
            case Cmd::Terrain:
                for (auto& ch : I.chunks) {
                    bgfx::setTransform(idm);
                    bgfx::setVertexBuffer(0, ch.vb[ch.lod]);
                    bgfx::setIndexBuffer(ch.ib[ch.lod]);
                    applyScene(I, c.mat, false);
                    bgfx::setState(stateDepth);
                    bgfx::submit(kViewScene, I.progScene);
                    ++stats_.drawCalls;
                    (ch.lod ? stats_.terrainChunksLod1 : stats_.terrainChunksLod0)++;
                    stats_.terrainTriangles += ch.tris[ch.lod];
                    stats_.trianglesTotal += ch.tris[ch.lod];
                }
                break;
            case Cmd::Static:
                bgfx::setTransform(idm);
                bgfx::setVertexBuffer(0, I.statics[size_t(c.staticId)].vb);
                bgfx::setIndexBuffer(I.statics[size_t(c.staticId)].ib);
                applyScene(I, c.mat, false);
                bgfx::setState(stateDepth);
                bgfx::submit(kViewScene, I.progScene);
                ++stats_.drawCalls;
                stats_.terrainTriangles += c.tris;
                stats_.trianglesTotal += c.tris;
                break;
            case Cmd::Dynamic:
                bgfx::setTransform(idm);
                bgfx::setVertexBuffer(0, &c.tvb);
                bgfx::setIndexBuffer(&c.tib);
                applyScene(I, c.mat, false);
                bgfx::setState(stateDepth);
                bgfx::submit(kViewScene, I.progScene);
                ++stats_.drawCalls;
                stats_.trianglesTotal += c.tris;
                break;
            case Cmd::Blob:
                bgfx::setTransform(idm);
                bgfx::setVertexBuffer(0, &c.tvb);
                bgfx::setIndexBuffer(&c.tib);
                applyScene(I, c.mat, true);
                bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_BLEND_ALPHA);
                bgfx::submit(kViewScene, I.progScene);
                ++stats_.drawCalls;
                break;
        }
    }

    // ---- pos-processo ----
    auto fullscreen = [&](bgfx::ViewId v, bgfx::FrameBufferHandle fb, int tw, int th, bgfx::ProgramHandle pr) {
        bgfx::setViewFrameBuffer(v, fb);
        bgfx::setViewRect(v, 0, 0, uint16_t(tw), uint16_t(th));
        bgfx::setViewClear(v, BGFX_CLEAR_NONE);
        bgfx::TransientVertexBuffer tvb;
        if (bgfx::getAvailTransientVertexBuffer(3, I.layout) < 3) return;
        bgfx::allocTransientVertexBuffer(&tvb, 3, I.layout);
        Vertex* vt = reinterpret_cast<Vertex*>(tvb.data);
        const float xy[3][2] = {{-1, -1}, {3, -1}, {-1, 3}};
        for (int i = 0; i < 3; ++i) vt[i] = {xy[i][0], xy[i][1], 0, 0, 0, 1, 0xffffffffu, 0, 0};
        bgfx::setVertexBuffer(0, &tvb);
        bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
        bgfx::submit(v, pr);
        ++stats_.postPasses;
    };
    const int bw = std::max(1, w_ / 2), bh = std::max(1, h_ / 2);
    const float invW = 1.0f / float(w_), invH = 1.0f / float(h_), invBW = 1.0f / float(bw), invBH = 1.0f / float(bh);
    const bool doBloom = post_.bloom && post_.bloomIntensity > 0.0f;
    if (doBloom) {
        set4(I.uBlur, invW, invH, invBW, invBH);
        set4(I.uBloom, post_.bloomThreshold, 0, 0, 0);
        bgfx::setTexture(0, I.uSrc, I.hdrTex);
        fullscreen(kViewBright, I.bloomFbA, bw, bh, I.progBright);
        set4(I.uBlur, invBW * 1.0f, 0.0f, invBW, invBH);
        bgfx::setTexture(0, I.uSrc, I.bloomTexA);
        fullscreen(kViewBlurH, I.bloomFbB, bw, bh, I.progBlur);
        set4(I.uBlur, 0.0f, invBH * 1.0f, invBW, invBH);
        bgfx::setTexture(0, I.uSrc, I.bloomTexB);
        fullscreen(kViewBlurV, I.bloomFbA, bw, bh, I.progBlur);
    }
    set4(I.uBlur, 0, 0, invW, invH);
    set4(I.uPost, post_.exposure, doBloom ? post_.bloomIntensity : 0.0f, post_.vignette, post_.grade);
    bgfx::setTexture(0, I.uHdr, I.hdrTex);
    bgfx::setTexture(1, I.uBloomTex, doBloom ? I.bloomTexA : I.hdrTex);
    fullscreen(kViewComposite, BGFX_INVALID_HANDLE, w_, h_, I.progComposite);

    bgfx::frame();
    I.cmds.clear();
}

}  // namespace en
