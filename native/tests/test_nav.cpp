#include <cmath>
#include <cstdio>

#include "nav/nav.h"
#include "test_common.h"

using namespace en;

static void addBox(std::vector<float>& v, std::vector<int>& t, float x0, float x1, float y0, float y1, float z0, float z1) {
    int b = int(v.size() / 3);
    float c[8][3] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, {x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}};
    for (auto& p : c) v.insert(v.end(), {p[0], p[1], p[2]});
    int f[12][3] = {{4, 7, 6}, {4, 6, 5}, {0, 1, 2}, {0, 2, 3}, {0, 4, 5}, {0, 5, 1}, {1, 5, 6}, {1, 6, 2}, {2, 6, 7}, {2, 7, 3}, {3, 7, 4}, {3, 4, 0}};
    for (auto& q : f) t.insert(t.end(), {b + q[0], b + q[1], b + q[2]});
}

int main() {
    std::vector<float> v = {-20, 0, -20, 20, 0, -20, 20, 0, 20, -20, 0, 20};
    std::vector<int> t = {0, 3, 2, 0, 2, 1};  // CCW visto de cima
    // parede em x=0, de z=-12 a z=12 (o vao esta em |z| > 12)
    addBox(v, t, -0.5f, 0.5f, 0.0f, 2.5f, -12.0f, 12.0f);
    NavMesh nav;
    std::string err;
    bool ok = nav.build(v, t, NavParams{}, &err);
    CHECK_MSG(ok, "%s", err.c_str());
    std::printf("  navmesh: %d poligonos\n", nav.polyCount());
    CHECK(nav.polyCount() > 0);

    std::vector<Vec3> path;
    bool found = nav.findPath({-8, 0, 0}, {8, 0, 0}, path);
    CHECK(found);
    float len = 0;
    for (size_t i = 1; i < path.size(); ++i) {
        float dx = path[i].x - path[i - 1].x, dz = path[i].z - path[i - 1].z;
        len += std::sqrt(dx * dx + dz * dz);
    }
    std::printf("  caminho: %zu pontos, comprimento=%.2f (reta=16.00)\n", path.size(), len);
    CHECK(path.size() >= 3);
    CHECK_MSG(len > 28.0f && len < 40.0f, "caminho deve contornar a parede (len=%.2f)", len);
    // nenhum segmento atravessa a parede (x=0 com |z|<12)
    bool crosses = false;
    for (size_t i = 1; i < path.size(); ++i) {
        float x0 = path[i - 1].x, x1 = path[i].x;
        if ((x0 < 0.0f && x1 > 0.0f) || (x0 > 0.0f && x1 < 0.0f)) {
            float s = (0.0f - x0) / (x1 - x0);
            float z = path[i - 1].z + s * (path[i].z - path[i - 1].z);
            if (std::fabs(z) < 12.0f) crosses = true;
        }
    }
    CHECK(!crosses);
    // sem obstaculo no mesmo lado: caminho ~reto
    std::vector<Vec3> p2;
    CHECK(nav.findPath({-8, 0, -15}, {-8, 0, 15}, p2));
    CHECK(p2.size() >= 2 && p2.size() <= 4);
    // destino fora do mapa: nao ha caminho
    std::vector<Vec3> p3;
    CHECK(!nav.findPath({-8, 0, 0}, {500, 0, 500}, p3));
    TEST_MAIN_END("nav");
}
