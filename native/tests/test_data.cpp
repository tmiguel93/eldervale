#include <cstdio>

#include "data/game_data.h"
#include "test_common.h"

using namespace en;

int main() {
    GameData d;
    std::string err;
    bool ok = GameData::load(EN_GAME_ROOT, d, &err);
    CHECK_MSG(ok, "%s", err.c_str());
    std::printf("  root=%s classes=%zu inimigos=%zu areas=%zu icones(skills=%zu items=%zu)\n", EN_GAME_ROOT, d.classes.size(),
                d.enemies.size(), d.areas.size(), d.skillIconCount, d.itemIconCount);
    CHECK(d.classes.size() == 3);
    const ClassDef* w = d.findClass("warrior");
    CHECK(w != nullptr);
    if (w) {
        CHECK(w->displayName == "Guerreiro");
        CHECK(w->baseStats.at("max_health") == 100.0);
        CHECK(w->skills.at("skill_1") == "heavy_strike");
    }
    CHECK(d.findClass("mage") && d.findClass("ranger"));
    CHECK(d.enemies.size() >= 8);
    const EnemyDef* g = d.findEnemy("melee_grunt");
    CHECK(g != nullptr);
    if (g) {
        CHECK(g->maxHealth == 60.0);
        CHECK(g->xpReward == 40);
        CHECK(g->visualClips.count("attack") && g->visualClips.at("move") == "Walking_A");
    }
    CHECK(d.areas.size() >= 2);
    CHECK(d.skillIconCount > 5 && d.itemIconCount > 5);
    TEST_MAIN_END("data");
}
