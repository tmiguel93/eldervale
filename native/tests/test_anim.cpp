#include <cmath>
#include <cstdio>
#include <string>

#include "anim/rig.h"
#include "test_common.h"

using namespace en;

static void bounds(const MeshData& m, float& miny, float& maxy) {
    miny = 1e9f; maxy = -1e9f;
    for (auto& v : m.vertices) { miny = std::fmin(miny, v.py); maxy = std::fmax(maxy, v.py); }
}

int main() {
    const std::string dir = std::string(EN_GAME_ROOT) + "/assets/third_party/kaykit_adventurers/";
    Rig a;
    std::string err;
    bool ok = a.load(dir + "Barbarian.glb", &err);
    CHECK_MSG(ok, "%s", err.c_str());
    if (!ok) { TEST_MAIN_END("anim"); }
    std::printf("  Barbarian: %d juntas, %zu clipes, textura PNG %zu bytes\n", a.jointCount(), a.clipNames().size(), a.textureBytes().size());
    CHECK(a.jointCount() == 41);
    CHECK(a.clipNames().size() >= 70);
    CHECK(a.hasClip("Idle") && a.hasClip("Running_A") && a.hasClip("1H_Melee_Attack_Chop"));
    CHECK(a.clipDuration("Running_A") > 0.3f);
    CHECK(a.textureBytes().size() > 1000);

    MeshData m;
    a.update(0.0f);
    a.buildMesh(m, 1.0f, 0.0f, {0, 0, 0});
    float lo, hi;
    bounds(m, lo, hi);
    std::printf("  malha skinada: %zu vertices, %zu triangulos, y=[%.2f, %.2f]\n", m.vertices.size(), m.indices.size() / 3, lo, hi);
    CHECK(m.vertices.size() > 500 && m.indices.size() > 1000);
    CHECK_MSG(hi - lo > 1.2f && hi - lo < 3.0f && std::fabs(lo) < 0.3f, "altura %.2f", hi - lo);
    bool finite = true;
    for (auto& v : m.vertices) if (!std::isfinite(v.px) || !std::isfinite(v.py) || !std::isfinite(v.pz)) finite = false;
    CHECK(finite);

    // idle vs corrida: a mao deve se mover de forma diferente
    Rig b;
    CHECK(b.load(dir + "Barbarian.glb"));
    a.setMove(0.0f);
    b.setMove(1.0f);
    float maxDiff = 0;
    for (int i = 0; i < 20; ++i) {
        a.update(0.05f); b.update(0.05f);
        Vec3 pa, pb;
        if (a.jointPosition("handslot.r", pa) && b.jointPosition("handslot.r", pb)) {
            float d = std::sqrt((pa.x - pb.x) * (pa.x - pb.x) + (pa.y - pb.y) * (pa.y - pb.y) + (pa.z - pb.z) * (pa.z - pb.z));
            maxDiff = std::fmax(maxDiff, d);
        }
    }
    std::printf("  diferenca max idle x run (handslotr)=%.3f m\n", maxDiff);
    CHECK_MSG(maxDiff > 0.1f, "diff=%.3f", maxDiff);

    // one-shot (ataque): dispara, fica ativo, termina apos a duracao
    CHECK(a.triggerOneShot("1H_Melee_Attack_Chop"));
    CHECK(a.oneShotActive());
    float dur = a.clipDuration("1H_Melee_Attack_Chop");
    float t = 0;
    while (t < dur * 0.5f) { a.update(0.05f); t += 0.05f; }
    CHECK(a.oneShotActive());
    while (t < dur + 0.2f) { a.update(0.05f); t += 0.05f; }
    CHECK(!a.oneShotActive());
    CHECK(!a.triggerOneShot("ClipInexistente"));

    // props e outros personagens
    auto props = a.propNames();
    std::printf("  props: %zu\n", props.size());
    CHECK(props.size() >= 4);
    a.enableProp("1H_Axe");
    MeshData withProp;
    a.buildMesh(withProp, 1.0f, 0.0f, {0, 0, 0});
    CHECK(withProp.vertices.size() > m.vertices.size());
    for (const char* n : {"Knight.glb", "Mage.glb", "Rogue.glb"}) {
        Rig o;
        std::string e;
        bool lok = o.load(dir + n, &e);
        std::printf("  %s: %s (%d juntas, %zu clipes)\n", n, lok ? "ok" : e.c_str(), o.jointCount(), o.clipNames().size());
        CHECK(lok);
    }
    TEST_MAIN_END("anim");
}
