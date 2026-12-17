#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "core/assets.h"
#include "core/proc_tex.h"
#include "test_common.h"

using namespace en;

int main() {
    AssetManager am;
    std::string err;
    CHECK_MSG(am.loadManifest(EN_GAME_ROOT, &err), "%s", err.c_str());
    std::printf("  manifesto: %zu assets, %zu aliases\n", am.assetCount(), am.aliasCount());
    CHECK(am.assetCount() > 1000);
    CHECK(am.aliasCount() >= 40);

    // aliases
    CHECK(am.has("class.warrior"));
    CHECK(am.resolveId("class.warrior") == "model.kaykit_adventurers.barbarian");
    CHECK(am.pathOf("class.warrior").find("Barbarian.glb") != std::string::npos);
    CHECK(am.categoryOf("class.warrior") == "model");
    CHECK(!am.has("class.nao_existe") && am.pathOf("xxx").empty());
    CHECK(am.list("vfx").size() == 5);
    CHECK(am.list("audio", "audio.oculus_audio_pack.").size() > 100);

    // modelo glTF (GLB com textura embutida)
    auto m = am.model("class.warrior");
    CHECK_MSG(m != nullptr, "%s", am.lastError().c_str());
    if (m) {
        std::printf("  Barbarian.glb: %zu submalhas, %zu vertices, %zu triangulos, %zu imagens\n", m->meshes.size(), m->vertexCount(),
                    m->triangleCount(), m->images.size());
        CHECK(!m->meshes.empty() && m->vertexCount() > 500 && m->triangleCount() > 300);
        CHECK(!m->images.empty() && m->images[0].width > 0 && m->images[0].rgba.size() == size_t(m->images[0].width) * m->images[0].height * 4);
        // normais unitarias e indices validos
        bool ok = true;
        for (auto& sm : m->meshes) {
            for (uint32_t i : sm.mesh.indices) if (i >= sm.mesh.vertices.size()) ok = false;
            for (auto& v : sm.mesh.vertices) {
                float l = v.nx * v.nx + v.ny * v.ny + v.nz * v.nz;
                if (l < 0.98f || l > 1.02f) ok = false;
            }
        }
        CHECK(ok);
    }

    // PNG
    auto img = am.imageFromPath(std::string(EN_GAME_ROOT) + "/assets/third_party/kaykit_adventurers/Barbarian_barbarian_texture.png");
    CHECK_MSG(img != nullptr, "%s", am.lastError().c_str());
    if (img) {
        CHECK(img->width > 0 && img->height > 0);
        auto mips = generateMips(*img);
        CHECK(mips.size() >= 2 && mips.back().width == 1 && mips.back().height == 1);
        CHECK(mips[1].width == std::max(1, img->width / 2));
    }
    CHECK(am.image("vfx.kenney_starter_kits.particle") != nullptr);
    CHECK(am.image("icon.game_icons.delapouite.3d_hammer") == nullptr);   // SVG: sem decodificador (falha limpa)

    // OGG
    auto snd = am.sound("audio.oculus_audio_pack.ambforst_forest_loop_01");
    CHECK_MSG(snd != nullptr, "%s", am.lastError().c_str());
    if (snd) {
        std::printf("  ambforst_forest_loop_01.ogg: %.2f s, %zu quadros @ %d Hz\n", snd->seconds(), snd->frames(), snd->sampleRate);
        CHECK(snd->frames() > 48000 && snd->sampleRate == 48000);
        float peak = 0;
        for (float s : snd->samples) peak = std::max(peak, std::fabs(s));
        CHECK(peak > 0.01f && peak <= 1.0001f);
    }

    // cache por id: segunda chamada devolve o MESMO objeto sem tocar o disco
    auto s0 = am.stats();
    auto t0 = std::chrono::steady_clock::now();
    auto m2 = am.model("model.kaykit_adventurers.barbarian");   // id real, mesmo arquivo do alias
    auto snd2 = am.sound("audio.oculus_audio_pack.ambforst_forest_loop_01");
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    CHECK(m2 == m && snd2 == snd);
    CHECK(am.stats().hits == s0.hits + 2 && am.stats().misses == s0.misses);
    std::printf("  2 acertos de cache em %.4f ms; cache = %.1f MB\n", ms, am.stats().cachedBytes / 1048576.0);
    CHECK(ms < 5.0);

    // falhas nao entram no cache e geram erro legivel
    CHECK(am.model("nao.existe") == nullptr && !am.lastError().empty());
    CHECK(am.stats().failures >= 2);

    // decodificadores com lixo
    ImageData bad;
    CHECK(!decodeImageMemory(reinterpret_cast<const uint8_t*>("lixo"), 4, bad));
    SoundData badS;
    CHECK(!decodeOggMemory(reinterpret_cast<const uint8_t*>("lixo"), 4, 48000, badS));
    // texturas procedurais: normais unitarias e ladrilho sem emenda
    {
        const int N = 128;
        auto nm = makeDetailNormalMap(N, 5, 1.0f);
        CHECK(nm.size() == size_t(N) * N * 4);
        bool unit = true;
        double seam = 0, inner = 0;
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const uint8_t* p = &nm[(size_t(y) * N + x) * 4];
                float nx = p[0] / 127.5f - 1, ny = p[1] / 127.5f - 1, nz = p[2] / 127.5f - 1;
                float l = std::sqrt(nx * nx + ny * ny + nz * nz);
                if (std::fabs(l - 1.0f) > 0.03f || nz <= 0.0f) unit = false;
            }
        for (int y = 0; y < N; ++y) {
            seam += std::abs(int(nm[(size_t(y) * N + 0) * 4]) - int(nm[(size_t(y) * N + N - 1) * 4]));
            inner += std::abs(int(nm[(size_t(y) * N + 64) * 4]) - int(nm[(size_t(y) * N + 63) * 4]));
        }
        CHECK(unit);
        CHECK_MSG(seam < inner * 3.0 + 50, "emenda=%f interior=%f", seam, inner);
        auto al = makeDetailAlbedo(64, 1);
        int mn = 255, mx = 0;
        for (size_t i = 0; i < al.size(); i += 4) { mn = std::min<int>(mn, al[i]); mx = std::max<int>(mx, al[i]); }
        CHECK(mn >= 170 && mx <= 255 && mx - mn > 10);
        CHECK(makeDetailNormalMap(N, 5, 1.0f) == nm);   // deterministico
    }
    TEST_MAIN_END("test_assets");
}
