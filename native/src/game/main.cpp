// Eldervale native - fatia vertical 0.
// Cena de demonstracao: terreno procedural (FastNoiseLite + meshoptimizer LOD), fisica Jolt (20 Hz),
// navegacao Recast/Detour, personagens animados ozz (glTF KayKit), dados reaproveitados de data/.
// Fase 1: gerenciador de assets, ECS minimo (core/), entrada por acoes (project.godot), audio (miniaudio),
// PBR-lite + sombras em cascata + pos-processo, perfilador JSON.
// Uso: eldervale_native [--demo] [--frames N] [--shot arq.png] [--shot-frame K] [--noop]
//                       [--w 1280] [--h 720] [--seed N] [--fixed-dt 0.0333]
//                       [--no-shadows] [--no-post] [--cascades N] [--shadow-size N] [--no-audio]
//                       [--profile perfil.json]
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <bx/math.h>
#include <bgfx/bgfx.h>

#include "anim/rig.h"
#include "charpipe/baked_character.h"
#include "charpipe/char_bake.h"
#include "core/assets.h"
#include "core/audio.h"
#include "core/ecs.h"
#include "core/input.h"
#include "core/proc_tex.h"
#include "core/profiler.h"
#include "data/game_data.h"
#include "game/iso_camera.h"
#include "nav/nav.h"
#include "physics/physics.h"
#include "platform/window.h"
#include "render/renderer.h"
#include "terrain/terrain.h"

using namespace en;
using Clock = std::chrono::steady_clock;
static double msSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

// ---- geometria procedural do cenario -------------------------------------------------------
static void addBox(MeshData& m, Vec3 c, Vec3 h, uint32_t col) {
    // 6 faces; cada uma: normal n e dois eixos tangentes u, v (CCW visto de fora)
    struct F { float n[3], u[3], v[3]; };
    static const F faces[6] = {
        {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}};
    const float hh[3] = {h.x, h.y, h.z};
    for (const F& f : faces) {
        uint32_t base = uint32_t(m.vertices.size());
        const float su[4] = {-1, 1, 1, -1}, sv[4] = {-1, -1, 1, 1};
        for (int k = 0; k < 4; ++k) {
            float p[3];
            for (int a = 0; a < 3; ++a) p[a] = hh[a] * (f.n[a] + su[k] * f.u[a] + sv[k] * f.v[a]);
            m.vertices.push_back({c.x + p[0], c.y + p[1], c.z + p[2], f.n[0], f.n[1], f.n[2], col, 0.5f, 0.5f});
        }
        for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) m.indices.push_back(base + i);
    }
}
static void addCone(MeshData& m, Vec3 b, float r, float h, uint32_t col, int seg = 9) {
    uint32_t base = uint32_t(m.vertices.size());
    float slope = r / h;
    for (int i = 0; i < seg; ++i) {
        float a0 = 6.2831853f * i / seg, a1 = 6.2831853f * (i + 1) / seg, am = 0.5f * (a0 + a1);
        float nx = std::cos(am), nz = std::sin(am), l = std::sqrt(1 + slope * slope);
        Vec3 n{nx / l, slope / l, nz / l};
        m.vertices.push_back({b.x + std::cos(a0) * r, b.y, b.z + std::sin(a0) * r, n.x, n.y, n.z, col, .5f, .5f});
        m.vertices.push_back({b.x + std::cos(a1) * r, b.y, b.z + std::sin(a1) * r, n.x, n.y, n.z, col, .5f, .5f});
        m.vertices.push_back({b.x, b.y + h, b.z, n.x, n.y, n.z, col, .5f, .5f});
        for (uint32_t k = 0; k < 3; ++k) m.indices.push_back(base + uint32_t(i) * 3 + k);
    }
}

struct Actor {
    Rig rig;
    uint16_t tex = 0;
    Vec3 pos{};
    float yaw = 0;
};

static uint32_t lcg(uint32_t& s) { s = s * 1664525u + 1013904223u; return s >> 8; }

int main(int argc, char** argv) {
    int frames = 0, shotFrame = -1, W = 1280, H = 720, seed = 1337;
    float fixedDt = 0.0f;
    bool demo = false, noop = false, noShadows = false, noPost = false, noAudio = false;
    int cascades = 3, shadowSize = 1024;
    std::string shot, profilePath, charName, charDir;
    float camZoom = 1.0f;
    for (int i = 1; i < argc; ++i) {
        auto is = [&](const char* k) { return std::strcmp(argv[i], k) == 0; };
        auto next = [&]() { return i + 1 < argc ? argv[++i] : (const char*)"0"; };
        if (is("--demo")) demo = true;
        else if (is("--noop")) noop = true;
        else if (is("--frames")) frames = std::atoi(next());
        else if (is("--shot")) shot = next();
        else if (is("--shot-frame")) shotFrame = std::atoi(next());
        else if (is("--w")) W = std::atoi(next());
        else if (is("--h")) H = std::atoi(next());
        else if (is("--seed")) seed = std::atoi(next());
        else if (is("--fixed-dt")) fixedDt = float(std::atof(next()));
        else if (is("--no-shadows")) noShadows = true;
        else if (is("--no-post")) noPost = true;
        else if (is("--no-audio")) noAudio = true;
        else if (is("--cascades")) cascades = std::atoi(next());
        else if (is("--shadow-size")) shadowSize = std::atoi(next());
        else if (is("--profile")) profilePath = next();
        else if (is("--char")) charName = next();          // warrior|mage|ranger (personagem realista baked)
        else if (is("--char-dir")) charDir = next();       // pasta do bake (padrao: ./char_cache/<nome>)
        else if (is("--zoom")) camZoom = float(std::atof(next()));
    }
    if (!shot.empty() && shotFrame < 0) shotFrame = frames > 4 ? frames - 4 : (frames > 0 ? 0 : 60);
    if (!shot.empty() && frames == 0) frames = shotFrame + 4;

    // ---- dados (reaproveitados do projeto Godot) ----
    GameData data;
    std::string err;
    if (!GameData::load(EN_GAME_ROOT, data, &err)) { std::fprintf(stderr, "dados: %s\n", err.c_str()); return 2; }
    std::printf("dados: %zu classes, %zu inimigos, %zu areas, %zu icones de skill\n", data.classes.size(), data.enemies.size(),
                data.areas.size(), data.skillIconCount);
    // ---- assets / entrada / audio (Fase 1) ----
    AssetManager assets;
    if (!assets.loadManifest(EN_GAME_ROOT, &err)) std::fprintf(stderr, "assets: %s\n", err.c_str());
    else std::printf("assets: %zu ids, %zu aliases\n", assets.assetCount(), assets.aliasCount());
    ActionMap actions;
    if (!actions.fromGodotProject(std::string(EN_GAME_ROOT) + "/project.godot", &err)) std::fprintf(stderr, "entrada: %s\n", err.c_str());
    else std::printf("entrada: %zu acoes importadas do project.godot\n", actions.size());
    InputState input(&actions);
    AudioMixer mixer;
    AudioDevice audioDev;
    if (!noAudio) {
        mixer.setBusVolume(Bus::Ambience, 0.45f);
        mixer.setBusVolume(Bus::Sfx, 0.8f);
        std::string aerr;
        bool aok = audioDev.start(mixer, AudioDevice::Backend::Auto, &aerr);
        if (!aok) aok = audioDev.start(mixer, AudioDevice::Backend::Null, &aerr);  // sem placa de som: mixer roda assim mesmo
        std::printf("audio: backend %s\n", aok ? audioDev.backendName().c_str() : ("indisponivel (" + aerr + ")").c_str());
        if (auto amb = assets.sound("audio.oculus_audio_pack.ambforst_forest_loop_01")) mixer.play(amb, {Bus::Ambience, 1.0f, 0.0f, 1.0f, true});
    }
    auto sfxAttack = noAudio ? nullptr : assets.sound("audio.oculus_audio_pack.whsh_whooshmedium_os_01");
    auto sfxSword = noAudio ? nullptr : assets.sound("audio.oculus_audio_pack.weapswrd_sword_os_01");
    // ECS: so o cenario "vivo" (jogador + inimigos) por enquanto
    Registry world;
    const ClassDef* warrior = data.findClass("warrior");
    float moveSpeed = warrior ? float(warrior->baseStats.at("move_speed")) : 5.0f;

    // ---- terreno ----
    auto t0 = Clock::now();
    TerrainParams tp;
    tp.seed = seed;
    Terrain terrain(tp);
    std::vector<float> cv;
    std::vector<int> ct;
    terrain.buildCollisionMesh(cv, ct);
    std::printf("terreno: seed=%d %dx%d celulas, %.1f ms\n", seed, tp.cells, tp.cells, msSince(t0));

    // ---- cenario: arvores (tronco colide e entra no navmesh; copa so visual) ----
    PhysicsWorld physics;
    physics.addStaticMesh(cv, ct);
    MeshData scenery;
    std::vector<float> navV = cv;
    std::vector<int> navT = ct;
    struct Box { Vec3 c, h; };
    std::vector<Box> trunks;
    uint32_t rs = uint32_t(seed) * 2654435761u + 7u;
    const Vec3 enemySpots[3] = {{17.0f, 0, 11.0f}, {22.0f, 0, 5.0f}, {13.0f, 0, 19.0f}};
    for (int i = 0; i < 160; ++i) {
        float x = (lcg(rs) % 1000) / 1000.0f * 110.0f - 55.0f, z = (lcg(rs) % 1000) / 1000.0f * 110.0f - 55.0f;
        if (std::sqrt(x * x + z * z) < 9.0f) continue;
        bool near = false;
        for (auto& e : enemySpots) if (std::hypot(x - e.x, z - e.z) < 3.5f) near = true;
        if (near) continue;
        float y = terrain.heightAt(x, z);
        float h = 3.2f + (lcg(rs) % 100) / 100.0f * 2.4f;
        Box b{{x, y + 1.5f, z}, {0.30f, 1.5f, 0.30f}};
        trunks.push_back(b);
        addBox(scenery, b.c, b.h, packColor(70, 48, 32));
        float g = 0.8f + (lcg(rs) % 40) / 100.0f;
        addCone(scenery, {x, y + 1.8f, z}, 1.9f, h, packColor(uint8_t(26 * g), uint8_t(62 * g), uint8_t(34 * g)));
        addCone(scenery, {x, y + 1.8f + h * 0.45f, z}, 1.4f, h * 0.8f, packColor(uint8_t(32 * g), uint8_t(74 * g), uint8_t(40 * g)));
    }
    for (auto& b : trunks) {
        physics.addStaticBox(b.c, b.h);
        // caixa -> triangulos de navmesh
        int base = int(navV.size() / 3);
        float x0 = b.c.x - b.h.x, x1 = b.c.x + b.h.x, y0 = b.c.y - b.h.y, y1 = b.c.y + b.h.y, z0 = b.c.z - b.h.z, z1 = b.c.z + b.h.z;
        float c[8][3] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, {x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}};
        for (auto& p : c) navV.insert(navV.end(), {p[0], p[1], p[2]});
        int f[12][3] = {{4, 7, 6}, {4, 6, 5}, {0, 1, 2}, {0, 2, 3}, {0, 4, 5}, {0, 5, 1}, {1, 5, 6}, {1, 6, 2}, {2, 6, 7}, {2, 7, 3}, {3, 7, 4}, {3, 4, 0}};
        for (auto& q : f) navT.insert(navT.end(), {base + q[0], base + q[1], base + q[2]});
    }
    t0 = Clock::now();
    NavMesh nav;
    NavParams np;
    np.cellSize = 0.4f;
    bool navOk = nav.build(navV, navT, np, &err);
    std::printf("navmesh: %s, %d poligonos, %.0f ms (%zu arvores)\n", navOk ? "ok" : err.c_str(), nav.polyCount(), msSince(t0), trunks.size());

    // ---- personagens ----
    const std::string adv = std::string(EN_GAME_ROOT) + "/assets/third_party/kaykit_adventurers/";
    Actor player;
    if (!player.rig.load(adv + "Barbarian.glb", &err)) { std::fprintf(stderr, "rig: %s\n", err.c_str()); return 3; }
    player.rig.enableProp("1H_Axe");
    player.rig.enableProp("Barbarian_Round_Shield");
    player.pos = {0, terrain.heightAt(0, 0), 0};
    std::vector<Actor> enemies(3);
    const char* enemyIds[3] = {"melee_grunt", "bark_brute", "forest_stalker"};
    for (int i = 0; i < 3; ++i) {
        Actor& e = enemies[i];
        if (!e.rig.load(adv + "Knight.glb", &err)) { std::fprintf(stderr, "rig: %s\n", err.c_str()); return 3; }
        const EnemyDef* d = data.findEnemy(enemyIds[i]);
        if (d && d->visualClips.count("move") && e.rig.hasClip(d->visualClips.at("move"))) e.rig.setLocomotionClips("Idle", d->visualClips.at("move"));
        if (d) std::printf("inimigo %s: hp=%.0f ataque=%.0f vel=%.1f\n", d->id.c_str(), d->maxHealth, d->attackPower, d->moveSpeed);
        e.pos = {enemySpots[i].x, terrain.heightAt(enemySpots[i].x, enemySpots[i].z), enemySpots[i].z};
        e.yaw = 3.9f + i;
    }
    physics.createCharacter(player.pos);
    Entity playerE = world.create();
    world.add<Name>(playerE, {"player"});
    world.add<Transform>(playerE, {player.pos.x, player.pos.y, player.pos.z, 0, 1});
    for (int i = 0; i < 3; ++i) {
        Entity e = world.create();
        world.add<Name>(e, {enemyIds[i]});
        world.add<Transform>(e, {enemies[i].pos.x, enemies[i].pos.y, enemies[i].pos.z, enemies[i].yaw, 1});
    }
    std::printf("ecs: %zu entidades (jogador + inimigos)\n", world.size());

    // ---- janela + render ----
    Window window;
    Renderer renderer;
    bool haveGfx = false;
    if (!noop) {
        if (!window.create(W, H, "Eldervale (native)")) std::fprintf(stderr, "janela: falhou (DISPLAY?), seguindo headless\n");
        else haveGfx = renderer.init(window.nativeWindow(), window.nativeDisplay(), W, H, false);
        if (!haveGfx) std::fprintf(stderr, "renderer OpenGL nao iniciou; usando Noop\n");
    }
    if (!haveGfx) haveGfx = renderer.init(nullptr, nullptr, W, H, true);
    if (!haveGfx) { std::fprintf(stderr, "bgfx falhou\n"); return 4; }
    std::printf("renderer: %s\n", renderer.stats().rendererName.c_str());
    {
        ShadowSettings ss;
        ss.enabled = !noShadows;
        ss.cascades = cascades;
        ss.mapSize = shadowSize;
        ss.rangeNear = 12.0f;   // camera iso: o chao visivel fica entre ~12 m e ~50 m de profundidade
        ss.rangeFar = 50.0f;
        renderer.setShadows(ss);
        PostSettings ps;
        ps.bloom = !noPost;
        if (noPost) { ps.vignette = 0; ps.grade = 0; }
        renderer.setPost(ps);
        // textura de detalhe procedural no terreno (normal map + variacao de albedo), UV planar em xz
        Material tm;
        tm.roughness = 0.92f;
        tm.uvScale = 0.30f;
        tm.hasNormal = true;
        tm.normalStrength = 1.3f;
        auto nm = makeDetailNormalMap(256, 11, 1.0f);
        auto al = makeDetailAlbedo(256, 11);
        tm.normal = renderer.createTextureRGBA(256, 256, nm.data(), true);
        tm.albedo = renderer.createTextureRGBA(256, 256, al.data(), true);
        renderer.setTerrainMaterial(tm);
    }
    renderer.uploadTerrain(terrain);
    int sceneryId = renderer.uploadStaticMesh(scenery);
    player.tex = renderer.createTexture(player.rig.textureBytes().data(), player.rig.textureBytes().size());
    for (auto& e : enemies) e.tex = renderer.createTexture(e.rig.textureBytes().data(), e.rig.textureBytes().size());

    // ---- caminho do jogador ate o primeiro inimigo ----
    std::vector<Vec3> path;
    Vec3 goal = enemies[0].pos;
    bool havePath = navOk && nav.findPath(player.pos, goal, path);
    std::printf("caminho: %s, %zu pontos\n", havePath ? "ok" : "sem caminho", path.size());
    size_t wp = 1;

    IsoCamera cam;
    cam.snapTo(player.pos);
    const bool homog = bgfx::getCaps()->homogeneousDepth;
    Vec3 prevP = player.pos, curP = player.pos;
    float acc = 0, attackTimer = 0, tAll = 0;
    double msPhys = 0, msAnim = 0, msRender = 0;
    auto tStart = Clock::now(), tLast = tStart;
    Profiler& pf = prof();
    pf.setMeta("renderer", renderer.stats().rendererName);
    pf.setMeta("resolucao", std::to_string(W) + "x" + std::to_string(H));
    pf.setMeta("sombras", noShadows ? "off" : std::to_string(cascades) + " cascatas " + std::to_string(shadowSize) + "px");
    pf.setMeta("pos_processo", noPost ? "off" : "bloom+aces");
    Material charMat;
    charMat.roughness = 0.7f;
    // ---- personagem realista (Fase 2): bake offline sob demanda -> carrega .ozz/.evmesh -> skinning CPU ----
    std::unique_ptr<BakedCharacter> baked;
    struct SubMat { Material mat; };
    std::vector<SubMat> bakedMats;
    if (!charName.empty()) {
        namespace fs = std::filesystem;
        const std::string src = std::string(EN_GAME_ROOT) + "/assets/characters_realistic/" + charName;
        const std::string out = charDir.empty() ? (fs::current_path() / "char_cache" / charName).string() : charDir;
        if (!fs::exists(out + "/skeleton.ozz")) {
            charpipe::BakeReport rep;
            auto tb = Clock::now();
            if (!charpipe::bakeCharacter(src + ".glb", src + "_lod1.glb", out, charpipe::BakeOptions{}, rep, &err)) {
                std::fprintf(stderr, "bake: %s\n", err.c_str()); return 5;
            }
            std::printf("bake de %s: %d juntas, %zu clipes, LOD tris %zu/%zu/%zu em %.0f ms\n", charName.c_str(), rep.jointCount, rep.clips.size(),
                        rep.lods[0].triangles, rep.lods.size() > 1 ? rep.lods[1].triangles : 0, rep.lods.size() > 2 ? rep.lods[2].triangles : 0, msSince(tb));
        }
        baked.reset(new BakedCharacter());
        if (!baked->load(out, &err)) { std::fprintf(stderr, "personagem baked: %s\n", err.c_str()); return 5; }
        auto readTex = [&](const std::string& f) -> uint16_t {
            if (f.empty()) return 0;
            std::ifstream in(out + "/" + f, std::ios::binary);
            std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            return b.empty() ? uint16_t(0) : renderer.createTexture(b.data(), b.size());
        };
        for (size_t i = 0; i < baked->submeshCount(); ++i) {
            SubMat sm;
            sm.mat = charMat;
            sm.mat.albedo = readTex(baked->albedoFile(i));
            if (!baked->normalFile(i).empty()) { sm.mat.normal = readTex(baked->normalFile(i)); sm.mat.hasNormal = sm.mat.normal != 0; }
            if (!baked->ormFile(i).empty()) { sm.mat.metalRough = readTex(baked->ormFile(i)); sm.mat.metallic = 1.0f; sm.mat.roughness = 1.0f; }
            bakedMats.push_back(sm);
        }
        std::printf("personagem realista %s: %d juntas, %zu submalhas, %d LODs\n", charName.c_str(), baked->jointCount(), baked->submeshCount(), baked->lodCount());
    }
    cam.zoom = camZoom;
    Material sceneryMat;
    sceneryMat.roughness = 0.9f;
    int frame = 0;
    bool shotTaken = false;

    while (!window.shouldClose() && (frames == 0 || frame < frames)) {
        pf.beginFrame();
        window.poll();
        if (window.keyDown(WindowKey::Escape)) break;
        {
            const struct { WindowKey w; Key k; } km[] = {{WindowKey::W, Key::W}, {WindowKey::A, Key::A}, {WindowKey::S, Key::S}, {WindowKey::D, Key::D},
                                                         {WindowKey::Space, Key::Space}, {WindowKey::Tab, Key::Tab}};
            for (auto& e : km) input.setKey(e.k, window.keyDown(e.w));
        }
        auto now = Clock::now();
        float dt = fixedDt > 0 ? fixedDt : std::min(0.1f, std::chrono::duration<float>(now - tLast).count());
        tLast = now;
        tAll += dt;

        // ---- entrada / IA do demo ----
        float wx = 0, wz = 0;
        bool attack = false;
        if (demo || !window.nativeWindow()) {
            Vec3 p = curP;
            if (havePath && wp < path.size()) {
                float dx = path[wp].x - p.x, dz = path[wp].z - p.z, d = std::hypot(dx, dz);
                if (d < 0.6f) ++wp;
                else { wx = dx / d; wz = dz / d; }
            }
            float de = std::hypot(goal.x - p.x, goal.z - p.z);
            if (de < 2.4f) { wx = wz = 0; attack = true; Vec3 d{goal.x - p.x, 0, goal.z - p.z}; player.yaw = std::atan2(d.x, d.z); }
        } else {
            float yaw = cam.yawDeg * 3.14159265f / 180.0f;
            float fx = -std::sin(yaw), fz = -std::cos(yaw), rx = std::cos(yaw), rz = -std::sin(yaw);
            // entrada por ACOES (as mesmas do Godot): move_forward/back/left/right
            const float ax = input.axis("move_left", "move_right"), ay = input.axis("move_forward", "move_back");
            wx = rx * ax - fx * ay;
            wz = rz * ax - fz * ay;
            float l = std::hypot(wx, wz);
            if (l > 0) { wx /= l; wz /= l; }
            attack = input.pressed("dodge") || input.pressed("attack");  // Espaco ataca na demo (mouse ainda nao ligado)
        }
        input.endFrame();
        bool moving = wx != 0 || wz != 0;
        if (moving) player.yaw = std::atan2(wx, wz);
        physics.setCharacterWish(wx * moveSpeed, wz * moveSpeed);

        // ---- simulacao fixa 20 Hz ----
        auto tp0 = Clock::now();
        pf.begin("fisica");
        acc += dt;
        while (acc >= kFixedDt) {
            prevP = curP;
            physics.step();
            curP = physics.characterPosition();
            acc -= kFixedDt;
        }
        pf.end();
        msPhys += msSince(tp0);
        float a = acc / kFixedDt;
        player.pos = {prevP.x + (curP.x - prevP.x) * a, prevP.y + (curP.y - prevP.y) * a, prevP.z + (curP.z - prevP.z) * a};

        // ---- animacao ----
        auto ta0 = Clock::now();
        pf.begin("animacao");
        attackTimer -= dt;
        if (attack && attackTimer <= 0 && !player.rig.oneShotActive()) {
            player.rig.triggerOneShot(frame % 2 ? "1H_Melee_Attack_Slice_Diagonal" : "1H_Melee_Attack_Chop");
            if (baked) baked->triggerOneShot(frame % 2 ? "attack1" : "attack2");
            attackTimer = 1.3f;
            if (sfxAttack) mixer.play(sfxAttack, {Bus::Sfx, 0.9f, 0.0f, 1.0f, false});
            if (sfxSword) mixer.play(sfxSword, {Bus::Sfx, 0.7f, 0.2f, 1.0f, false});
        }
        player.rig.setMove(moving ? 1.0f : 0.0f);
        player.rig.update(dt);
        if (baked) { baked->setMove(moving ? 1.0f : 0.0f); baked->update(dt); }
        for (auto& e : enemies) {
            float d = std::hypot(player.pos.x - e.pos.x, player.pos.z - e.pos.z);
            if (d < 9.0f) e.yaw = std::atan2(player.pos.x - e.pos.x, player.pos.z - e.pos.z);
            e.rig.update(dt);
        }
        pf.end();
        msAnim += msSince(ta0);
        if (auto* tr = world.get<Transform>(playerE)) { tr->x = player.pos.x; tr->y = player.pos.y; tr->z = player.pos.z; tr->yaw = player.yaw; }

        // ---- render ----
        auto tr0 = Clock::now();
        pf.begin("render_cpu");
        cam.update(player.pos, dt);
        float view[16], proj[16];
        cam.viewMatrix(view);
        cam.projMatrix(proj, float(renderer.width()) / float(renderer.height()), homog);
        renderer.beginFrame(view, proj, cam.focus().x, cam.focus().z);
        const bool skipDraw = std::getenv("EN_SKIP_DRAW") != nullptr;
        if (!skipDraw) {
        renderer.drawTerrain();
        renderer.drawStatic(sceneryId, sceneryMat);
        }
        MeshData m;
        auto drawActor = [&](Actor& act) {
            renderer.drawBlobShadow(act.pos.x, terrain.heightAt(act.pos.x, act.pos.z) + 0.04f, act.pos.z, 0.75f, 0.55f);
            if (baked && &act == &player) {
                for (size_t si = 0; si < baked->submeshCount(); ++si) {
                    baked->buildSubmesh(0, si, m, 1.0f, act.yaw, act.pos);
                    renderer.drawMesh(m, bakedMats[si].mat);
                }
                return;
            }
            act.rig.buildMesh(m, 1.0f, act.yaw, act.pos);
            Material mm = charMat;
            mm.albedo = act.tex;
            renderer.drawMesh(m, mm);
        };
        for (auto& e : enemies) drawActor(e);
        drawActor(player);
        if (!shot.empty() && frame == shotFrame && !shotTaken) { renderer.requestScreenshot(shot); shotTaken = true; }
        renderer.endFrame();
        pf.end();
        msRender += msSince(tr0);
        {
            const RenderStats& rs = renderer.stats();
            pf.count("draw_calls", rs.drawCalls);
            pf.count("draw_calls_sombra", rs.shadowDrawCalls);
            pf.count("passes_pos", rs.postPasses);
            pf.count("triangulos_cena", double(rs.terrainTriangles));
            pf.count("triangulos_total", double(rs.trianglesTotal));
            pf.count("vozes_audio", mixer.stats().activeVoices);
        }
        pf.endFrame();
        ++frame;
    }
    double total = msSince(tStart);
    auto st = renderer.stats();
    std::printf("frames=%d total=%.0f ms | media por frame: fisica=%.3f ms animacao+skin=%.3f ms render(CPU)=%.3f ms\n", frame, total,
                msPhys / std::max(frame, 1), msAnim / std::max(frame, 1), msRender / std::max(frame, 1));
    std::printf("draw calls=%u terreno chunks LOD0=%u LOD1=%u triangulos(terreno+cenario)=%llu\n", st.drawCalls, st.terrainChunksLod0,
                st.terrainChunksLod1, (unsigned long long)st.terrainTriangles);
    std::printf("jogador final: (%.2f, %.2f, %.2f) waypoint %zu/%zu\n", player.pos.x, player.pos.y, player.pos.z, wp, path.size());
    std::printf("perfil: quadro medio=%.2f ms (p95 %.2f) | fisica=%.3f animacao=%.3f render_cpu=%.3f ms | draw=%.0f+%.0f(sombra) tris=%.0f\n",
                pf.frameAvgMs(), pf.framePercentileMs(0.95), pf.avgMs("fisica"), pf.avgMs("animacao"), pf.avgMs("render_cpu"),
                pf.counterAvg("draw_calls"), pf.counterAvg("draw_calls_sombra"), pf.counterAvg("triangulos_total"));
    if (!profilePath.empty()) std::printf("perfil JSON: %s (%s)\n", profilePath.c_str(), pf.writeJson(profilePath) ? "ok" : "FALHOU");
    audioDev.stop();
    renderer.shutdown();
    return 0;
}
