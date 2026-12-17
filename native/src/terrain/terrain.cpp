#include "terrain/terrain.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <FastNoiseLite.h>
#include <meshoptimizer.h>

namespace en {

namespace {
float smoothstep(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
}  // namespace

Terrain::Terrain(const TerrainParams& p) : p_(p) {
    const int n = samples();
    heights_.resize(size_t(n) * n);
    FastNoiseLite noise(p_.seed);
    noise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    noise.SetFractalType(FastNoiseLite::FractalType_FBm);
    noise.SetFractalOctaves(4);
    noise.SetFrequency(p_.frequency);
    const float half = halfSize();
    for (int iz = 0; iz < n; ++iz) {
        for (int ix = 0; ix < n; ++ix) {
            float x = ix * p_.cellSize - half;
            float z = iz * p_.cellSize - half;
            float v = noise.GetNoise(x, z) * 0.5f + 0.5f;  // ~[0,1]
            float d = std::sqrt(x * x + z * z);
            float flat = smoothstep(p_.spawnFlatRadius, p_.spawnFlatRadius * 2.2f, d);
            heights_[size_t(iz) * n + ix] = v * p_.amplitude * flat;
        }
    }
}

float Terrain::heightAt(float x, float z) const {
    const float half = halfSize();
    float fx = (x + half) / p_.cellSize;
    float fz = (z + half) / p_.cellSize;
    const int n = samples();
    fx = std::clamp(fx, 0.0f, float(n - 1) - 1e-4f);
    fz = std::clamp(fz, 0.0f, float(n - 1) - 1e-4f);
    int ix = int(fx), iz = int(fz);
    float tx = fx - ix, tz = fz - iz;
    float h00 = rawSample(ix, iz), h10 = rawSample(ix + 1, iz);
    float h01 = rawSample(ix, iz + 1), h11 = rawSample(ix + 1, iz + 1);
    return (h00 * (1 - tx) + h10 * tx) * (1 - tz) + (h01 * (1 - tx) + h11 * tx) * tz;
}

Vec3 Terrain::normalAt(float x, float z) const {
    const float e = p_.cellSize;
    float dx = heightAt(x + e, z) - heightAt(x - e, z);
    float dz = heightAt(x, z + e) - heightAt(x, z - e);
    Vec3 n{-dx, 2.0f * e, -dz};
    float l = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    return {n.x / l, n.y / l, n.z / l};
}

void Terrain::buildCollisionMesh(std::vector<float>& verts, std::vector<int>& tris) const {
    const int n = samples();
    const float half = halfSize();
    verts.resize(size_t(n) * n * 3);
    for (int iz = 0; iz < n; ++iz)
        for (int ix = 0; ix < n; ++ix) {
            size_t i = (size_t(iz) * n + ix) * 3;
            verts[i] = ix * p_.cellSize - half;
            verts[i + 1] = rawSample(ix, iz);
            verts[i + 2] = iz * p_.cellSize - half;
        }
    tris.clear();
    tris.reserve(size_t(p_.cells) * p_.cells * 6);
    for (int iz = 0; iz < p_.cells; ++iz)
        for (int ix = 0; ix < p_.cells; ++ix) {
            int a = iz * n + ix, b = a + 1, c = a + n, d = c + 1;
            // CCW visto de cima (+Y): normal para cima.
            tris.insert(tris.end(), {a, c, b, b, c, d});
        }
}

static uint32_t terrainColor(float h, float slope, float amp) {
    // Paleta sombria: musgo escuro, terra, pedra.
    float t = std::clamp(h / std::max(amp, 1.0f), 0.0f, 1.0f);
    float rock = smoothstep(0.30f, 0.55f, slope);
    float r = 0.16f + 0.10f * t, g = 0.27f - 0.05f * t, b = 0.12f + 0.04f * t;  // musgo
    float dirt = smoothstep(0.55f, 0.95f, t) * 0.6f;
    r += (0.34f - r) * dirt; g += (0.28f - g) * dirt; b += (0.20f - b) * dirt;
    r += (0.38f - r) * rock; g += (0.36f - g) * rock; b += (0.34f - b) * rock;
    return packColor(uint8_t(r * 255), uint8_t(g * 255), uint8_t(b * 255));
}

MeshData Terrain::buildChunk(int cx, int cz, int lod, LodStats* stats) const {
    MeshData m;
    const int cc = p_.chunkCells;
    const int nv = cc + 1;
    const float half = halfSize();
    m.vertices.reserve(size_t(nv) * nv);
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nv; ++i) {
            int ix = cx * cc + i, iz = cz * cc + j;
            float x = ix * p_.cellSize - half, z = iz * p_.cellSize - half;
            float y = rawSample(ix, iz);
            Vec3 n = normalAt(x, z);
            Vertex v{};
            v.px = x; v.py = y; v.pz = z;
            v.nx = n.x; v.ny = n.y; v.nz = n.z;
            v.abgr = terrainColor(y, 1.0f - n.y, p_.amplitude);
            v.u = 0.5f; v.v = 0.5f;
            m.vertices.push_back(v);
        }
    m.indices.reserve(size_t(cc) * cc * 6);
    for (int j = 0; j < cc; ++j)
        for (int i = 0; i < cc; ++i) {
            uint32_t a = j * nv + i, b = a + 1, c = a + nv, d = c + 1;
            for (uint32_t k : {a, c, b, b, c, d}) m.indices.push_back(k);
        }
    if (stats) stats->indicesLod0 = m.indices.size();
    if (lod == 0) return m;
    float err = 0;
    MeshData s = simplifyMesh(m, 0.08f, 0.02f, &err);
    if (stats) { stats->indicesLod1 = s.indices.size(); stats->simplifyError = err; }
    return s;
}

MeshData simplifyMesh(const MeshData& in, float targetRatio, float targetError, float* outError) {
    MeshData out;
    std::vector<unsigned int> dst(in.indices.size());
    size_t target = std::max<size_t>(3, size_t(in.indices.size() * targetRatio) / 3 * 3);
    float resultError = 0;
    size_t n = meshopt_simplify(dst.data(), in.indices.data(), in.indices.size(), &in.vertices[0].px,
                                in.vertices.size(), sizeof(Vertex), target, targetError,
                                meshopt_SimplifyLockBorder, &resultError);
    dst.resize(n);
    if (outError) *outError = resultError;
    // Compacta vertices usados.
    std::vector<int> remap(in.vertices.size(), -1);
    for (unsigned int idx : dst) {
        if (remap[idx] < 0) {
            remap[idx] = int(out.vertices.size());
            out.vertices.push_back(in.vertices[idx]);
        }
        out.indices.push_back(uint32_t(remap[idx]));
    }
    return out;
}

uint64_t Terrain::checksum() const {
    uint64_t h = 1469598103934665603ull;
    for (float f : heights_) {
        uint32_t u;
        static_assert(sizeof(u) == sizeof(f));
        std::memcpy(&u, &f, sizeof(u));
        h = (h ^ u) * 1099511628211ull;
    }
    return h;
}

}  // namespace en
