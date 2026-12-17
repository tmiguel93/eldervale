// Pipeline offline de personagens: bake de warrior/mage/ranger (.glb -> .ozz + .evmesh LOD0/1/2), depois CARREGA os
// arquivos gerados com o runtime do ozz, amostra idle e walk, confere 53 juntas e faz skinning na CPU.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>

#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/local_to_model_job.h>
#include <ozz/animation/runtime/sampling_job.h>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/io/archive.h>
#include <ozz/base/io/stream.h>
#include <ozz/base/maths/simd_math.h>
#include <ozz/base/maths/soa_transform.h>
#include <ozz/base/memory/unique_ptr.h>

#include "charpipe/char_bake.h"
#include "test_common.h"

using namespace en::charpipe;
namespace fs = std::filesystem;

static bool loadSkeleton(const std::string& p, ozz::animation::Skeleton& sk) {
    ozz::io::File f(p.c_str(), "rb");
    if (!f.opened()) return false;
    ozz::io::IArchive ar(&f);
    if (!ar.TestTag<ozz::animation::Skeleton>()) return false;
    ar >> sk;
    return true;
}
static bool loadAnim(const std::string& p, ozz::animation::Animation& an) {
    ozz::io::File f(p.c_str(), "rb");
    if (!f.opened()) return false;
    ozz::io::IArchive ar(&f);
    if (!ar.TestTag<ozz::animation::Animation>()) return false;
    ar >> an;
    return true;
}

// Matrizes de modelo na pose amostrada em t (segundos).
static std::vector<ozz::math::Float4x4> pose(const ozz::animation::Skeleton& sk, const ozz::animation::Animation& an, float t) {
    ozz::animation::SamplingJob::Context ctx(sk.num_joints());
    std::vector<ozz::math::SoaTransform> locals(sk.num_soa_joints());
    ozz::animation::SamplingJob sj;
    sj.animation = &an; sj.context = &ctx; sj.ratio = std::fmod(t, an.duration()) / an.duration(); sj.output = ozz::make_span(locals);
    CHECK(sj.Run());
    std::vector<ozz::math::Float4x4> model(sk.num_joints());
    ozz::animation::LocalToModelJob lj;
    lj.skeleton = &sk; lj.input = ozz::make_span(locals); lj.output = ozz::make_span(model);
    CHECK(lj.Run());
    return model;
}
static void jointPos(const std::vector<ozz::math::Float4x4>& m, int j, float o[3]) {
    float c[4]; ozz::math::StorePtrU(m[j].cols[3], c); o[0] = c[0]; o[1] = c[1]; o[2] = c[2];
}
static int findJoint(const ozz::animation::Skeleton& sk, const char* name) {
    auto n = sk.joint_names();
    for (int i = 0; i < int(n.size()); ++i) if (std::string(n[i]) == name) return i;
    return -1;
}

// Skinning CPU (LBS) da malha; devolve [miny, maxy].
static void skinBounds(const SkinnedMesh& m, const std::vector<ozz::math::Float4x4>& model, float& lo, float& hi, bool& finite) {
    std::vector<float> skin(size_t(m.jointCount) * 16);
    for (int j = 0; j < m.jointCount; ++j) {
        ozz::math::Float4x4 inv;
        for (int c = 0; c < 4; ++c) inv.cols[c] = ozz::math::simd_float4::LoadPtrU(&m.invBind[size_t(j) * 16 + c * 4]);
        ozz::math::Float4x4 s = model[j] * inv;
        for (int c = 0; c < 4; ++c) ozz::math::StorePtrU(s.cols[c], &skin[size_t(j) * 16 + c * 4]);
    }
    lo = 1e9f; hi = -1e9f; finite = true;
    for (auto& s : m.subs)
        for (size_t v = 0; v < s.vertexCount(); ++v) {
            float p[3] = {0, 0, 0};
            for (int k = 0; k < 4; ++k) {
                float w = s.weights[v * 4 + k];
                if (w <= 0) continue;
                const float* M = &skin[size_t(s.joints[v * 4 + k]) * 16];
                for (int r = 0; r < 3; ++r)
                    p[r] += w * (M[r] * s.pos[v * 3] + M[4 + r] * s.pos[v * 3 + 1] + M[8 + r] * s.pos[v * 3 + 2] + M[12 + r]);
            }
            if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) finite = false;
            lo = std::fmin(lo, p[1]); hi = std::fmax(hi, p[1]);
        }
}

int main() {
    const std::string root = EN_GAME_ROOT;
    const std::string dir = root + "/assets/characters_realistic/";
    const char* chars[] = {"warrior", "mage", "ranger"};
    // arquivos de saida em pasta local de build (cwd do teste), nunca no repositorio
    const std::string outRoot = (fs::current_path() / "charpipe_out").string();
    for (const char* ch : chars) {
        std::printf("== %s ==\n", ch);
        const std::string out = outRoot + "/" + ch;
        BakeReport rep; std::string err;
        bool ok = bakeCharacter(dir + ch + ".glb", dir + ch + "_lod1.glb", out, BakeOptions{}, rep, &err);
        CHECK_MSG(ok, "%s", err.c_str());
        if (!ok) continue;
        std::printf("  bake: %d juntas, %zu clipes\n", rep.jointCount, rep.clips.size());
        for (auto& l : rep.lods) std::printf("    %s: %zu verts, %zu tris, erro %.4f\n", l.file.c_str(), l.vertices, l.triangles, l.relError);
        CHECK(rep.jointCount == 53);
        CHECK(rep.clips.size() == 22);
        CHECK(rep.warnings.empty());
        CHECK(rep.lods.size() == 3);

        // ---- carrega do disco com o runtime ----
        ozz::animation::Skeleton sk;
        CHECK(loadSkeleton(out + "/skeleton.ozz", sk));
        CHECK(sk.num_joints() == 53);
        ozz::animation::Animation idle, walk, run;
        CHECK(loadAnim(out + "/anim_idle.ozz", idle));
        CHECK(loadAnim(out + "/anim_walk.ozz", walk));
        CHECK(loadAnim(out + "/anim_run.ozz", run));
        std::printf("  idle %.3fs, walk %.3fs, run %.3fs (tracks %d)\n", idle.duration(), walk.duration(), run.duration(), idle.num_tracks());
        CHECK(idle.num_tracks() == 53 && walk.num_tracks() == 53);
        CHECK(idle.duration() > 0.5f && idle.duration() < 5.0f);
        CHECK(walk.duration() > 0.5f && walk.duration() < 3.0f);
        // duracao = (frames-1)/24 do .anim.json (idle 26 frames -> 25/24 = 1.0417 s)
        CHECK(std::fabs(idle.duration() - 25.0f / 24.0f) < 0.01f);

        const int hips = findJoint(sk, "pelvis") >= 0 ? findJoint(sk, "pelvis") : 0;
        const int hand = findJoint(sk, "hand_r") >= 0 ? findJoint(sk, "hand_r") : sk.num_joints() - 1;
        const int foot = findJoint(sk, "foot_l") >= 0 ? findJoint(sk, "foot_l") : sk.num_joints() / 2;
        std::printf("  juntas de teste: pelvis=%d hand_r=%d foot_l=%d\n", hips, hand, foot);
        // amostragem: idle e walk em 9 instantes; tudo finito
        float walkMove = 0, idleMove = 0, idleVsWalk = 0, p0[3], p1[3], q[3];
        auto idle0 = pose(sk, idle, 0.0f), walk0 = pose(sk, walk, 0.0f);
        bool finite = true;
        for (int i = 1; i <= 8; ++i) {
            float t = float(i) / 8.0f;
            auto mi = pose(sk, idle, t * idle.duration()), mw = pose(sk, walk, t * walk.duration());
            for (int j = 0; j < sk.num_joints(); ++j) {
                jointPos(mi, j, q); if (!std::isfinite(q[0] + q[1] + q[2])) finite = false;
                jointPos(mw, j, q); if (!std::isfinite(q[0] + q[1] + q[2])) finite = false;
            }
            // deslocamento do pe esquerdo e da mao direita (ciclo de caminhada x respiracao do idle)
            jointPos(walk0, foot, p0); jointPos(mw, foot, p1);
            walkMove = std::fmax(walkMove, std::sqrt((p1[0] - p0[0]) * (p1[0] - p0[0]) + (p1[1] - p0[1]) * (p1[1] - p0[1]) + (p1[2] - p0[2]) * (p1[2] - p0[2])));
            jointPos(idle0, foot, p0); jointPos(mi, foot, p1);
            idleMove = std::fmax(idleMove, std::sqrt((p1[0] - p0[0]) * (p1[0] - p0[0]) + (p1[1] - p0[1]) * (p1[1] - p0[1]) + (p1[2] - p0[2]) * (p1[2] - p0[2])));
            jointPos(mi, hand, p0); jointPos(mw, hand, p1);
            idleVsWalk = std::fmax(idleVsWalk, std::sqrt((p1[0] - p0[0]) * (p1[0] - p0[0]) + (p1[1] - p0[1]) * (p1[1] - p0[1]) + (p1[2] - p0[2]) * (p1[2] - p0[2])));
        }
        std::printf("  pe esq.: walk move %.3f m, idle move %.3f m; mao dir. idle x walk %.3f m\n", walkMove, idleMove, idleVsWalk);
        CHECK(finite);
        CHECK(walkMove > 0.15f);                 // a perna se mexe de verdade na caminhada
        CHECK(walkMove > idleMove * 3.0f);       // e muito mais que no idle
        CHECK(idleVsWalk > 0.02f);               // poses idle e walk diferem

        // ---- malhas: contagens contra o ART_PIPELINE e LODs ----
        SkinnedMesh m0, m1, m2;
        CHECK(loadEvMesh(out + "/mesh_lod0.evmesh", m0, &err));
        CHECK(loadEvMesh(out + "/mesh_lod1.evmesh", m1, &err));
        CHECK(loadEvMesh(out + "/mesh_lod2.evmesh", m2, &err));
        CHECK(m0.jointCount == 53 && m1.jointCount == 53 && m2.jointCount == 53);
        CHECK(m0.triangleTotal() > m1.triangleTotal() && m1.triangleTotal() > m2.triangleTotal());
        CHECK(m0.triangleTotal() < 25000 && m1.triangleTotal() < 16000);
        CHECK(m2.triangleTotal() < m0.triangleTotal() * 0.4);
        CHECK(rep.lods[2].relError <= 0.05f + 1e-6f);
        // pesos somam 1; juntas < 53; indices validos
        bool wOk = true, jOk = true;
        for (auto& s : m0.subs) for (size_t v = 0; v < s.vertexCount(); ++v) {
            float sum = 0;
            for (int k = 0; k < 4; ++k) { sum += s.weights[v * 4 + k]; if (s.joints[v * 4 + k] >= 53) jOk = false; }
            if (std::fabs(sum - 1.0f) > 1e-3f) wOk = false;
        }
        CHECK(wOk && jOk);
        // skinning CPU na pose idle: altura humana plausivel e pes perto do chao; walk idem
        for (const SkinnedMesh* m : {&m0, &m1, &m2}) {
            float lo, hi; bool fin;
            skinBounds(*m, idle0, lo, hi, fin);
            CHECK(fin);
            CHECK_MSG(hi - lo > 1.4f && hi - lo < 2.4f && std::fabs(lo) < 0.25f, "altura %.2f lo=%.2f", hi - lo, lo);
            auto mw = pose(sk, walk, walk.duration() * 0.3f);
            float lo2, hi2; skinBounds(*m, mw, lo2, hi2, fin);
            CHECK(fin && hi2 - lo2 > 1.4f && hi2 - lo2 < 2.4f);
            if (m == &m0) std::printf("  LOD0 skinado idle: y=[%.2f, %.2f] (altura %.2f m)\n", lo, hi, hi - lo);
        }
        // vertices do LOD2 sao subconjunto exato do LOD0 (mesmas posicoes/pesos)
        {
            size_t found = 0, total = 0;
            for (size_t si = 0; si < m2.subs.size() && si < m0.subs.size(); ++si) {
                std::map<std::tuple<float, float, float>, int> idx;
                for (size_t v = 0; v < m0.subs[si].vertexCount(); ++v) idx[{m0.subs[si].pos[v * 3], m0.subs[si].pos[v * 3 + 1], m0.subs[si].pos[v * 3 + 2]}] = 1;
                for (size_t v = 0; v < m2.subs[si].vertexCount(); ++v) { ++total; found += idx.count({m2.subs[si].pos[v * 3], m2.subs[si].pos[v * 3 + 1], m2.subs[si].pos[v * 3 + 2]}); }
            }
            CHECK_MSG(found == total && total > 0, "%zu/%zu", found, total);
        }
        // arquivos invalidos sao rejeitados
        SkinnedMesh bad;
        CHECK(!loadEvMesh(out + "/manifest.json", bad, &err));
        CHECK(!loadEvMesh(out + "/nao_existe.evmesh", bad, &err));
    }
    TEST_MAIN_END("charpipe");
}
