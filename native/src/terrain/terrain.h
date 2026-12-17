#pragma once
// Terreno procedural deterministico (FastNoiseLite) em chunks, com LOD por meshoptimizer.
#include <cstddef>
#include <vector>

#include "common/types.h"

namespace en {

struct TerrainParams {
    int seed = 1337;
    int cells = 128;          // celulas por lado (multiplo de chunkCells)
    int chunkCells = 32;      // celulas por chunk
    float cellSize = 1.0f;    // metros
    float amplitude = 14.0f;  // altura maxima (m)
    float frequency = 0.010f;
    float spawnFlatRadius = 14.0f;  // area plana no centro (hub/spawn)
};

struct LodStats {
    size_t indicesLod0 = 0;
    size_t indicesLod1 = 0;
    float simplifyError = 0.0f;  // erro relativo reportado pelo meshoptimizer
};

class Terrain {
public:
    explicit Terrain(const TerrainParams& p = {});

    const TerrainParams& params() const { return p_; }
    int samples() const { return p_.cells + 1; }
    float halfSize() const { return 0.5f * p_.cells * p_.cellSize; }
    int chunksPerSide() const { return p_.cells / p_.chunkCells; }

    // Altura (m) em coordenadas de mundo; centro do terreno em (0,0). Bilinear; clamp nas bordas.
    float heightAt(float x, float z) const;
    float rawSample(int ix, int iz) const { return heights_[size_t(iz) * samples() + ix]; }
    // Normal suave (diferencas centrais).
    Vec3 normalAt(float x, float z) const;

    // Malha completa de colisao/navegacao (triangulos, sem LOD).
    void buildCollisionMesh(std::vector<float>& verts, std::vector<int>& tris) const;

    // Malha de um chunk. lod 0 = completa; lod 1 = simplificada (borda travada, sem rachaduras).
    MeshData buildChunk(int cx, int cz, int lod, LodStats* stats = nullptr) const;

    // Hash simples das alturas (teste de determinismo).
    uint64_t checksum() const;

private:
    TerrainParams p_;
    std::vector<float> heights_;
};

// Simplifica uma malha (posicoes em Vertex) mantendo bordas; devolve malha compactada.
MeshData simplifyMesh(const MeshData& in, float targetRatio, float targetError, float* outError);

}  // namespace en
