#pragma once
// Tipos basicos compartilhados entre os modulos do motor nativo Eldervale.
#include <cstdint>
#include <vector>

namespace en {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// Vertice unico usado por terreno e personagens (36 bytes).
struct Vertex {
    float px, py, pz;
    float nx, ny, nz;
    uint32_t abgr;  // cor de vertice (A8B8G8R8, ordem de bytes R,G,B,A)
    float u, v;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

// Passo fixo de simulacao: igual ao servidor Godot (physics_ticks_per_second = 20).
inline constexpr float kFixedDt = 1.0f / 20.0f;

inline constexpr uint32_t packColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (uint32_t(a) << 24) | (uint32_t(b) << 16) | (uint32_t(g) << 8) | uint32_t(r);
}

}  // namespace en
