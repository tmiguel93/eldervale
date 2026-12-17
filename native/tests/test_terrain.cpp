#include <cmath>
#include <cstdio>

#include "terrain/terrain.h"
#include "test_common.h"

using namespace en;

int main() {
    TerrainParams p;
    p.seed = 1337;
    Terrain a(p), b(p);
    CHECK_MSG(a.checksum() == b.checksum(), "mesma seed deve dar mesmo checksum");
    bool same = true;
    for (int i = 0; i < 200; ++i) {
        float x = -60.0f + i * 0.6f, z = 55.0f - i * 0.55f;
        if (a.heightAt(x, z) != b.heightAt(x, z)) same = false;
    }
    CHECK(same);
    TerrainParams q = p;
    q.seed = 4242;
    Terrain c(q);
    CHECK_MSG(c.checksum() != a.checksum(), "seed diferente deve mudar o terreno");

    float mn = 1e9f, mx = -1e9f;
    for (int iz = 0; iz < a.samples(); ++iz)
        for (int ix = 0; ix < a.samples(); ++ix) {
            float h = a.rawSample(ix, iz);
            mn = std::fmin(mn, h);
            mx = std::fmax(mx, h);
        }
    std::printf("  seed=1337 checksum=%016llx altura min=%.3f max=%.3f\n", (unsigned long long)a.checksum(), mn, mx);
    CHECK(mn >= 0.0f);
    CHECK(mx <= p.amplitude + 1e-3f);
    CHECK(mx - mn > 2.0f);  // nao e plano
    // spawn plano
    CHECK(std::fabs(a.heightAt(0, 0) - a.heightAt(3, -4)) < 1e-3f);
    // interpolacao continua
    CHECK(std::fabs(a.heightAt(10.0f, 10.0f) - a.heightAt(10.001f, 10.0f)) < 0.01f);
    Vec3 n = a.normalAt(30.0f, 20.0f);
    CHECK(std::fabs(n.x * n.x + n.y * n.y + n.z * n.z - 1.0f) < 1e-3f && n.y > 0);
    TEST_MAIN_END("terrain");
}
