#pragma once
// Renderizador bgfx: terreno em chunks (LOD), malhas dinamicas (personagens skinados na CPU),
// luz direcional + hemisferica + neblina, sombras "blob" simples, captura de tela.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "common/types.h"
#include "terrain/terrain.h"

namespace en {

struct RenderStats {
    uint32_t drawCalls = 0;
    uint32_t terrainChunksLod0 = 0, terrainChunksLod1 = 0;
    uint64_t terrainTriangles = 0;
    std::string rendererName;
};

class Renderer {
public:
    struct Impl;
    Renderer();
    ~Renderer();
    // nwh/ndt: handles nativos da janela. noop=true usa o backend Noop (sem GPU).
    bool init(void* nwh, void* ndt, int width, int height, bool noop = false);
    void shutdown();
    void resize(int width, int height);

    void uploadTerrain(const Terrain& t);
    // Cria textura RGBA a partir de PNG/JPG em memoria. 0 = textura branca padrao.
    uint16_t createTexture(const uint8_t* data, size_t size);

    // Camera: matrizes 4x4 coluna-maior (formato bx/bgfx)
    void beginFrame(const float* view, const float* proj, float camX, float camZ);
    void drawTerrain();
    // Malha estatica na GPU (cenario). Retorna id para drawStatic.
    int uploadStaticMesh(const MeshData& m);
    void drawStatic(int id);
    void drawMesh(const MeshData& m, uint16_t texture = 0);
    void drawBlobShadow(float x, float y, float z, float radius, float alpha = 0.5f);
    void endFrame();

    // Pede screenshot do proximo frame para o PNG indicado.
    void requestScreenshot(const std::string& pngPath);
    const RenderStats& stats() const { return stats_; }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    std::unique_ptr<Impl> impl_;
    RenderStats stats_;
    int w_ = 0, h_ = 0;
};

}  // namespace en
