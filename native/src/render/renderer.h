#pragma once
// Renderizador bgfx (um caminho: OpenGL): PBR-lite (albedo/normal/metal-rugosidade), luz direcional com sombras em
// cascata (CSM, 1-3 cascatas), neblina e pos-processo (bloom leve + tonemap filmico ACES + gradacao + vinheta).
// As chamadas draw* apenas REGISTRAM comandos; endFrame() executa: cascatas de sombra -> cena HDR -> bloom -> composicao.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "common/types.h"
#include "terrain/terrain.h"

namespace en {

struct Material {
    uint16_t albedo = 0;      // id de createTexture* (0 = branca)
    uint16_t normal = 0;      // so vale se hasNormal
    uint16_t metalRough = 0;  // canal G = rugosidade, B = metal (glTF); 0 = branca (so os fatores abaixo)
    bool hasNormal = false;
    float metallic = 0.0f;
    float roughness = 0.85f;
    float normalStrength = 1.0f;
    float uvScale = 0.0f;     // > 0: UV planar = xz do mundo * uvScale (terreno); 0 = UV do vertice
    bool castShadow = true;
    bool receiveShadow = true;
};

struct LightingSettings {
    float sunDir[3] = {0.45f, 0.78f, 0.30f};      // direcao PARA a luz (sera normalizada)
    float sunColor[3] = {1.00f, 0.80f, 0.55f};    // cor linear
    float sunIntensity = 2.6f;
    float skyColor[3] = {0.20f, 0.28f, 0.40f};    // hemisferio superior (linear)
    float groundColor[3] = {0.06f, 0.055f, 0.045f};
    float fogColor[3] = {0.012f, 0.026f, 0.030f}; // = cor de limpeza (linear)
    float fogStrength = 0.85f;
    float fogStart = 38.0f, fogEnd = 60.0f;       // profundidade de visao (m)
};

struct ShadowSettings {
    bool enabled = true;
    int cascades = 3;        // 1..3
    int mapSize = 1024;      // por cascata
    float rangeNear = 0.0f, rangeFar = 0.0f;  // faixa de profundidade da camera coberta (0 = frustum inteiro)
    float bias = 0.0006f;    // em unidades de profundidade [0,1] da cascata
    float normalOffset = 1.5f;  // em texels
};

struct PostSettings {
    bool bloom = true;
    float exposure = 1.0f;
    float bloomThreshold = 1.0f;
    float bloomIntensity = 0.22f;
    float vignette = 0.30f;
    float grade = 0.6f;
};

struct RenderStats {
    uint32_t drawCalls = 0;         // cena principal
    uint32_t shadowDrawCalls = 0;   // todas as cascatas
    uint32_t postPasses = 0;
    uint32_t terrainChunksLod0 = 0, terrainChunksLod1 = 0;
    uint64_t terrainTriangles = 0;  // triangulos da cena principal (terreno + estaticos)
    uint64_t trianglesTotal = 0;    // cena + sombras
    int cascades = 0;
    std::string rendererName;
    bool hdrTarget = false;         // false = RGBA8 (fallback)
};

class Renderer {
public:
    struct Impl;
    Renderer();
    ~Renderer();
    bool init(void* nwh, void* ndt, int width, int height, bool noop = false);
    void shutdown();
    void resize(int width, int height);

    void setLighting(const LightingSettings& l);
    void setShadows(const ShadowSettings& s);  // recria os alvos se mapSize/cascatas mudarem
    void setPost(const PostSettings& p) { post_ = p; }
    const LightingSettings& lighting() const { return light_; }
    const ShadowSettings& shadows() const { return shadow_; }
    const PostSettings& post() const { return post_; }

    void uploadTerrain(const Terrain& t);
    void setTerrainMaterial(const Material& m) { terrainMat_ = m; }
    // Textura RGBA8 (mips opcionais por filtro de caixa). Devolve id (>=1).
    uint16_t createTextureRGBA(int w, int h, const uint8_t* rgba, bool mips = true);
    // PNG/JPG em memoria (decodifica com stb_image). 0 = textura branca padrao.
    uint16_t createTexture(const uint8_t* data, size_t size);

    void beginFrame(const float* view, const float* proj, float camX, float camZ);
    void drawTerrain();
    int uploadStaticMesh(const MeshData& m);
    void drawStatic(int id, const Material& m = Material{});
    void drawMesh(const MeshData& m, uint16_t texture = 0);
    void drawMesh(const MeshData& m, const Material& mat);
    void drawBlobShadow(float x, float y, float z, float radius, float alpha = 0.5f);
    void endFrame();

    void requestScreenshot(const std::string& pngPath);
    const RenderStats& stats() const { return stats_; }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    std::unique_ptr<Impl> impl_;
    RenderStats stats_;
    LightingSettings light_;
    ShadowSettings shadow_;
    PostSettings post_;
    Material terrainMat_;
    int w_ = 0, h_ = 0;
};

}  // namespace en
