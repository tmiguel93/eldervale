#include "charpipe/baked_character.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/blending_job.h>
#include <ozz/animation/runtime/local_to_model_job.h>
#include <ozz/animation/runtime/sampling_job.h>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/io/archive.h>
#include <ozz/base/io/stream.h>
#include <ozz/base/maths/simd_math.h>
#include <ozz/base/maths/soa_transform.h>

#include "charpipe/char_bake.h"

namespace en {
using ozz::math::Float4x4;

struct BakedCharacter::Impl {
    std::string dir;
    ozz::animation::Skeleton skeleton;
    std::map<std::string, ozz::animation::Animation> anims;
    std::vector<charpipe::SkinnedMesh> lods;
    std::map<std::string, std::unique_ptr<ozz::animation::SamplingJob::Context>> ctx;
    std::vector<ozz::math::SoaTransform> locals, tA, tB, tC;
    std::vector<Float4x4> model;
    std::vector<float> skinMat;   // 16 floats por junta: model * invBind (por LOD, recalculado em update)
    std::vector<std::vector<float>> skinPerLod;
    float move = 0, tIdle = 0, tWalk = 0, tRun = 0, tOne = 0;
    std::string oneShot;
    const ozz::animation::Animation* idle = nullptr; const ozz::animation::Animation* walk = nullptr; const ozz::animation::Animation* run = nullptr;

    ozz::animation::SamplingJob::Context& context(const std::string& n) {
        auto& c = ctx[n];
        if (!c) c.reset(new ozz::animation::SamplingJob::Context(skeleton.num_joints()));
        return *c;
    }
    bool sample(const std::string& name, const ozz::animation::Animation& a, float t, bool loop, std::vector<ozz::math::SoaTransform>& out) {
        float ratio = a.duration() > 0 ? (loop ? std::fmod(t, a.duration()) / a.duration() : std::min(t / a.duration(), 1.0f)) : 0.0f;
        ozz::animation::SamplingJob sj;
        sj.animation = &a; sj.context = &context(name); sj.ratio = ratio; sj.output = ozz::make_span(out);
        return sj.Run();
    }
    void evaluate() {
        std::vector<ozz::animation::BlendingJob::Layer> layers;
        ozz::animation::BlendingJob::Layer l[4];
        int n = 0;
        const bool oneShotOn = !oneShot.empty();
        if (oneShotOn) {
            const auto& a = anims.at(oneShot);
            sample(oneShot, a, tOne, false, tC);
            float fade = std::min({tOne / 0.12f, (a.duration() - tOne) / 0.15f, 1.0f});
            l[n].weight = std::clamp(fade, 0.0f, 1.0f); l[n].transform = ozz::make_span(tC); ++n;
        }
        const float wRun = std::clamp((move - 0.5f) * 2.0f, 0.0f, 1.0f), wWalk = move <= 0.5f ? move * 2.0f : 1.0f - wRun, wIdle = std::max(0.0f, 1.0f - move * 2.0f);
        std::vector<ozz::math::SoaTransform>* bufs[3] = {&locals, &tA, &tB};
        struct { const char* nm; const ozz::animation::Animation* a; float t; float w; } ls[3] = {
            {"idle", idle, tIdle, wIdle}, {"walk", walk, tWalk, wWalk}, {"run", run, tRun, wRun}};
        for (int i = 0; i < 3; ++i) {
            if (!ls[i].a || ls[i].w <= 0.0f) continue;
            sample(ls[i].nm, *ls[i].a, ls[i].t, true, *bufs[i]);
            l[n].weight = ls[i].w; l[n].transform = ozz::make_span(*bufs[i]); ++n;
        }
        if (n == 0) { sample("idle", *idle, tIdle, true, locals); l[n].weight = 1; l[n].transform = ozz::make_span(locals); ++n; }
        std::vector<ozz::math::SoaTransform> blended(skeleton.num_soa_joints());
        ozz::animation::BlendingJob bj;
        bj.rest_pose = skeleton.joint_rest_poses();
        bj.layers = ozz::span<const ozz::animation::BlendingJob::Layer>(l, size_t(n));
        bj.output = ozz::make_span(blended);
        bj.Run();
        ozz::animation::LocalToModelJob lj;
        lj.skeleton = &skeleton; lj.input = ozz::make_span(blended); lj.output = ozz::make_span(model);
        lj.Run();
        // matrizes de skin por LOD (todos compartilham o esqueleto; o invBind e igual, mas calculamos por LOD por seguranca)
        skinPerLod.resize(lods.size());
        for (size_t li = 0; li < lods.size(); ++li) {
            auto& sm = skinPerLod[li];
            sm.resize(size_t(skeleton.num_joints()) * 16);
            for (int j = 0; j < skeleton.num_joints(); ++j) {
                Float4x4 inv;
                for (int c = 0; c < 4; ++c) inv.cols[c] = ozz::math::simd_float4::LoadPtrU(&lods[li].invBind[size_t(j) * 16 + c * 4]);
                Float4x4 s = model[j] * inv;
                for (int c = 0; c < 4; ++c) ozz::math::StorePtrU(s.cols[c], &sm[size_t(j) * 16 + c * 4]);
            }
        }
    }
};

BakedCharacter::BakedCharacter() : impl_(new Impl) {}
BakedCharacter::~BakedCharacter() = default;

bool BakedCharacter::load(const std::string& dir, std::string* err) {
    auto fail = [&](const std::string& m) { if (err) *err = m; return false; };
    impl_->dir = dir;
    {
        ozz::io::File f((dir + "/skeleton.ozz").c_str(), "rb");
        if (!f.opened()) return fail("sem skeleton.ozz em " + dir);
        ozz::io::IArchive ar(&f);
        if (!ar.TestTag<ozz::animation::Skeleton>()) return fail("skeleton.ozz invalido");
        ar >> impl_->skeleton;
    }
    for (const char* n : {"idle", "walk", "run", "attack1", "attack2", "attack3", "cast", "cast_raise", "shoot", "hit", "death", "dodge", "block"}) {
        ozz::io::File f((dir + "/anim_" + n + ".ozz").c_str(), "rb");
        if (!f.opened()) continue;
        ozz::io::IArchive ar(&f);
        if (!ar.TestTag<ozz::animation::Animation>()) continue;
        ar >> impl_->anims[n];
    }
    if (!impl_->anims.count("idle")) return fail("clipe idle ausente");
    for (int i = 0; i < 3; ++i) {
        charpipe::SkinnedMesh m;
        std::string e;
        if (charpipe::loadEvMesh(dir + "/mesh_lod" + std::to_string(i) + ".evmesh", m, &e)) impl_->lods.push_back(std::move(m));
        else if (i == 0) return fail(e);
    }
    const int nj = impl_->skeleton.num_joints();
    for (auto& a : impl_->anims) if (a.second.num_tracks() != nj) return fail("clipe com numero de trilhas diferente do esqueleto");
    impl_->idle = &impl_->anims.at("idle");
    impl_->walk = impl_->anims.count("walk") ? &impl_->anims.at("walk") : nullptr;
    impl_->run = impl_->anims.count("run") ? &impl_->anims.at("run") : nullptr;
    auto sz = impl_->skeleton.num_soa_joints();
    impl_->locals.resize(sz); impl_->tA.resize(sz); impl_->tB.resize(sz); impl_->tC.resize(sz);
    impl_->model.resize(nj);
    impl_->evaluate();
    return true;
}
int BakedCharacter::jointCount() const { return impl_->skeleton.num_joints(); }
bool BakedCharacter::hasClip(const std::string& n) const { return impl_->anims.count(n) > 0; }
float BakedCharacter::clipDuration(const std::string& n) const { auto it = impl_->anims.find(n); return it == impl_->anims.end() ? 0.0f : it->second.duration(); }
int BakedCharacter::lodCount() const { return int(impl_->lods.size()); }
size_t BakedCharacter::submeshCount() const { return impl_->lods.empty() ? 0 : impl_->lods[0].subs.size(); }
const std::string& BakedCharacter::albedoFile(size_t s) const { return impl_->lods[0].subs[s].albedoFile; }
const std::string& BakedCharacter::normalFile(size_t s) const { return impl_->lods[0].subs[s].normalFile; }
const std::string& BakedCharacter::ormFile(size_t s) const { return impl_->lods[0].subs[s].ormFile; }
std::string BakedCharacter::dir() const { return impl_->dir; }
void BakedCharacter::setMove(float s) { impl_->move = std::clamp(s, 0.0f, 1.0f); }
bool BakedCharacter::triggerOneShot(const std::string& clip) {
    if (!hasClip(clip)) return false;
    impl_->oneShot = clip; impl_->tOne = 0;
    return true;
}
bool BakedCharacter::oneShotActive() const { return !impl_->oneShot.empty(); }
void BakedCharacter::update(float dt) {
    auto& I = *impl_;
    I.tIdle += dt; I.tWalk += dt * (0.6f + I.move); I.tRun += dt;
    if (!I.oneShot.empty()) {
        I.tOne += dt;
        if (I.tOne >= I.anims.at(I.oneShot).duration()) I.oneShot.clear();
    }
    I.evaluate();
}
void BakedCharacter::buildSubmesh(int lod, size_t sub, MeshData& out, float scale, float yaw, Vec3 pos) const {
    const auto& I = *impl_;
    lod = std::clamp(lod, 0, int(I.lods.size()) - 1);
    const auto& s = I.lods[lod].subs[sub];
    const auto& skin = I.skinPerLod[lod];
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const size_t nv = s.vertexCount();
    out.vertices.resize(nv);
    for (size_t v = 0; v < nv; ++v) {
        float p[3] = {0, 0, 0}, nrm[3] = {0, 0, 0};
        for (int k = 0; k < 4; ++k) {
            const float w = s.weights[v * 4 + k];
            if (w <= 0) continue;
            const float* M = &skin[size_t(s.joints[v * 4 + k]) * 16];
            const float* P = &s.pos[v * 3];
            const float* N = &s.nor[v * 3];
            for (int r = 0; r < 3; ++r) {
                p[r] += w * (M[r] * P[0] + M[4 + r] * P[1] + M[8 + r] * P[2] + M[12 + r]);
                nrm[r] += w * (M[r] * N[0] + M[4 + r] * N[1] + M[8 + r] * N[2]);
            }
        }
        float nl = std::sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
        if (nl > 1e-6f) { nrm[0] /= nl; nrm[1] /= nl; nrm[2] /= nl; }
        Vertex& o = out.vertices[v];
        o.px = (p[0] * cy + p[2] * sy) * scale + pos.x; o.py = p[1] * scale + pos.y; o.pz = (-p[0] * sy + p[2] * cy) * scale + pos.z;
        o.nx = nrm[0] * cy + nrm[2] * sy; o.ny = nrm[1]; o.nz = -nrm[0] * sy + nrm[2] * cy;
        o.abgr = 0xffffffffu; o.u = s.uv[v * 2]; o.v = s.uv[v * 2 + 1];
    }
    out.indices = s.indices;
}

}  // namespace en
