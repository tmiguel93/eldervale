#include <cmath>
#include <cstdio>
#include <set>

#include "terrain/terrain.h"
#include "test_common.h"

using namespace en;

int main() {
    Terrain t;
    // chunk de borda rugosa (longe do spawn plano)
    LodStats st;
    MeshData lod0 = t.buildChunk(3, 3, 0, &st);
    MeshData lod1 = t.buildChunk(3, 3, 1, &st);
    std::printf("  chunk(3,3): indices LOD0=%zu LOD1=%zu (%.1f%%) erro=%.5f vertices %zu -> %zu\n", st.indicesLod0,
                st.indicesLod1, 100.0 * st.indicesLod1 / st.indicesLod0, st.simplifyError, lod0.vertices.size(),
                lod1.vertices.size());
    CHECK(st.indicesLod0 == size_t(32 * 32 * 6));
    CHECK_MSG(st.indicesLod1 < st.indicesLod0 / 2, "LOD1 deve ter < 50%% dos indices");
    CHECK(st.indicesLod1 % 3 == 0 && st.indicesLod1 > 0);
    CHECK_MSG(st.simplifyError < 0.05f, "erro %.5f", st.simplifyError);
    CHECK(lod1.vertices.size() < lod0.vertices.size());
    bool valid = true;
    for (auto i : lod1.indices) if (i >= lod1.vertices.size()) valid = false;
    CHECK(valid);

    // Bordas travadas: todo vertice de borda do LOD0 continua no LOD1 (sem rachaduras entre chunks)
    auto borderSet = [](const MeshData& m) {
        std::set<std::pair<float, float>> s;
        for (auto& v : m.vertices)
            if (v.px == m.vertices[0].px || v.pz == m.vertices[0].pz) s.insert({v.px, v.pz});
        return s;
    };
    CHECK(borderSet(lod0).size() > 0);
    size_t b0 = borderSet(lod0).size(), b1 = borderSet(lod1).size();
    std::printf("  vertices na borda min: LOD0=%zu LOD1=%zu\n", b0, b1);
    CHECK(b0 == b1);
    // erro geometrico real: max |y_lod1 - heightAt|
    float maxDev = 0;
    for (auto& v : lod1.vertices) {
        float d = std::fabs(v.py - t.heightAt(v.px, v.pz));
        if (d > maxDev) maxDev = d;
    }
    CHECK_MSG(maxDev < 0.001f, "vertices de LOD1 sao subconjunto do original (dev=%.5f)", maxDev);

    // malha sintetica: grade plana deve colapsar quase totalmente
    MeshData flat;
    const int n = 33;
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) flat.vertices.push_back({float(i), 0, float(j), 0, 1, 0, 0xffffffffu, 0, 0});
    for (int j = 0; j < n - 1; ++j) for (int i = 0; i < n - 1; ++i) {
        uint32_t a = j * n + i, b = a + 1, c = a + n, d = c + 1;
        for (uint32_t k : {a, c, b, b, c, d}) flat.indices.push_back(k);
    }
    float err = 0;
    MeshData s = simplifyMesh(flat, 0.05f, 0.01f, &err);
    std::printf("  grade plana 32x32: %zu -> %zu indices, erro=%.6f\n", flat.indices.size(), s.indices.size(), err);
    CHECK(s.indices.size() < flat.indices.size() / 10);
    CHECK(err < 0.01f);
    TEST_MAIN_END("meshopt");
}
