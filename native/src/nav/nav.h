#pragma once
// Navegacao com Recast (bake) + Detour (consulta de caminho).
#include <memory>
#include <string>
#include <vector>

#include "common/types.h"

namespace en {

struct NavParams {
    float cellSize = 0.3f;
    float cellHeight = 0.2f;
    float agentHeight = 1.8f;
    float agentRadius = 0.4f;
    float agentMaxClimb = 0.6f;
    float agentMaxSlopeDeg = 45.0f;
};

class NavMesh {
public:
    NavMesh();
    ~NavMesh();
    // verts: xyz*n; tris: indices (CCW visto de cima). Retorna false em falha (err preenchido).
    bool build(const std::vector<float>& verts, const std::vector<int>& tris, const NavParams& p, std::string* err = nullptr);
    // Caminho "straight" start->end; false se nao ha caminho completo.
    bool findPath(Vec3 start, Vec3 end, std::vector<Vec3>& out) const;
    int polyCount() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace en
