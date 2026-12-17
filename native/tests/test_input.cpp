#include <cstdio>
#include <fstream>

#include "core/input.h"
#include "test_common.h"

using namespace en;

int main() {
    // 1) importa o [input] real do project.godot
    ActionMap am;
    std::string err;
    const std::string proj = std::string(EN_GAME_ROOT) + "/project.godot";
    CHECK_MSG(am.fromGodotProject(proj, &err), "%s", err.c_str());
    std::printf("  acoes importadas do Godot: %zu\n", am.size());
    CHECK(am.size() >= 16);
    auto* mf = am.bindings("move_forward");
    CHECK(mf && mf->size() == 1 && (*mf)[0] == Binding::key(Key::W));
    auto* atk = am.bindings("attack");
    CHECK(atk && atk->size() == 1 && (*atk)[0] == Binding::mouse(MouseButton::Left));
    auto* dodge = am.bindings("dodge");
    CHECK(dodge && (*dodge)[0] == Binding::key(Key::Space));
    CHECK(am.bindings("skill_1") && (*am.bindings("skill_1"))[0] == Binding::key(Key::Q));
    CHECK(am.bindings("inventory_toggle") && (*am.bindings("inventory_toggle"))[0] == Binding::key(Key::I));

    // 2) estado: pressed/released/down
    InputState in(&am);
    in.setKey(Key::W, true);
    CHECK(in.down("move_forward") && in.pressed("move_forward") && !in.released("move_forward"));
    in.endFrame();
    CHECK(in.down("move_forward") && !in.pressed("move_forward"));
    in.setKey(Key::W, false);
    CHECK(!in.down("move_forward") && in.released("move_forward"));
    in.endFrame();
    CHECK(!in.released("move_forward"));
    in.setMouse(MouseButton::Left, true);
    CHECK(in.pressed("attack"));
    in.setMouse(MouseButton::Left, false);
    in.setKey(Key::D, true);
    CHECK(in.axis("move_left", "move_right") == 1.0f);
    in.setKey(Key::A, true);
    CHECK(in.axis("move_left", "move_right") == 0.0f);
    in.setKey(Key::A, false); in.setKey(Key::W, true);
    float vx, vy;
    in.vector("move_left", "move_right", "move_forward", "move_back", vx, vy);
    CHECK(vx > 0 && vy < 0);                       // direita + frente (frente = -y)
    CHECK(vx * vx + vy * vy <= 1.0001f);
    CHECK(!in.down("acao_que_nao_existe"));

    // 3) remapear + conflito
    Binding f = Binding::key(Key::F);
    CHECK(am.conflicts("skill_1", f).size() == 1);          // 'interact' usa F
    CHECK(am.conflicts("interact", f).empty());
    CHECK(am.rebind("move_forward", 0, Binding::key(Key::Up)));
    CHECK(!am.rebind("move_forward", 5, Binding::key(Key::Up)));
    InputState in2(&am);
    in2.setKey(Key::W, true);
    CHECK(!in2.down("move_forward"));
    in2.setKey(Key::Up, true);
    CHECK(in2.down("move_forward"));
    am.bind("move_forward", Binding::key(Key::W));          // segundo binding
    CHECK(am.bindings("move_forward")->size() == 2 && in2.down("move_forward"));
    CHECK(am.unbind("move_forward", Binding::key(Key::Up)) && in2.down("move_forward"));

    // 4) JSON: ida e volta, arquivo, erros
    std::string js = am.toJson();
    ActionMap b;
    CHECK_MSG(b.fromJson(js, &err), "%s", err.c_str());
    CHECK(b.size() == am.size());
    CHECK(*b.bindings("attack") == *am.bindings("attack"));
    CHECK(*b.bindings("move_forward") == *am.bindings("move_forward"));
    CHECK(am.saveFile("test_input_cfg.json"));
    ActionMap c;
    CHECK(c.loadFile("test_input_cfg.json", &err));
    CHECK(c.toJson() == am.toJson());
    ActionMap bad;
    CHECK(!bad.fromJson("{nao e json", &err));
    CHECK(!bad.fromJson("{\"actions\":{\"x\":[\"key:Nenhuma\"]}}", &err));
    CHECK(bad.fromJson("{\"actions\":{\"x\":[\"key:Q\",\"mouse:2\",\"key:Q\"]}}", &err));
    CHECK(bad.bindings("x")->size() == 2);   // duplicata ignorada
    CHECK(!c.loadFile("nao_existe.json", &err));

    // 5) nomes e codigos Godot
    CHECK(keyFromGodotKeycode(4194332) == Key::F1 && keyFromGodotKeycode(32) == Key::Space && keyFromGodotKeycode(1) == Key::None);
    CHECK(keyFromName("Escape") == Key::Escape && keyFromName("xyz") == Key::None);
    TEST_MAIN_END("test_input");
}
