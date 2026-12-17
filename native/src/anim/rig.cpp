#include "anim/rig.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <array>
#include <functional>
#include <map>
#include <set>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include <ozz/animation/offline/animation_builder.h>
#include <ozz/animation/offline/raw_animation.h>
#include <ozz/animation/offline/raw_skeleton.h>
#include <ozz/animation/offline/skeleton_builder.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/blending_job.h>
#include <ozz/animation/runtime/local_to_model_job.h>
#include <ozz/animation/runtime/sampling_job.h>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/maths/simd_math.h>
#include <ozz/base/maths/soa_transform.h>
#include <ozz/base/memory/unique_ptr.h>

namespace en {
namespace {

using ozz::math::Float4x4;
namespace off = ozz::animation::offline;

Float4x4 fromGltf(const float* m) {
    Float4x4 r;
    for (int c = 0; c < 4; ++c) r.cols[c] = ozz::math::simd_float4::LoadPtrU(m + c * 4);
    return r;
}
void toArray(const Float4x4& m, float* o) {
    for (int c = 0; c < 4; ++c) ozz::math::StorePtrU(m.cols[c], o + c * 4);
}

ozz::math::Transform nodeTRS(const cgltf_node* n) {
    ozz::math::Transform t = ozz::math::Transform::identity();
    if (n->has_translation) t.translation = {n->translation[0], n->translation[1], n->translation[2]};
    if (n->has_rotation) t.rotation = {n->rotation[0], n->rotation[1], n->rotation[2], n->rotation[3]};
    if (n->has_scale) t.scale = {n->scale[0], n->scale[1], n->scale[2]};
    return t;
}

struct SkinPrim {
    std::vector<Vertex> rest;
    std::vector<std::array<uint16_t, 4>> joints;
    std::vector<std::array<float, 4>> weights;
    std::vector<uint32_t> indices;
};
struct PropPrim {
    std::string name;
    std::vector<Vertex> verts;
    std::vector<uint32_t> indices;
    int joint = -1;
    float local[16];
    bool enabled = false;
};

}  // namespace

struct Rig::Impl {
    ozz::unique_ptr<ozz::animation::Skeleton> skeleton;
    std::vector<ozz::unique_ptr<ozz::animation::Animation>> anims;
    std::vector<std::string> clipNames;
    std::map<std::string, int> clipIndex;
    std::vector<std::unique_ptr<ozz::animation::SamplingJob::Context>> contexts;
    std::vector<Float4x4> invBind;  // por junta ozz
    Float4x4 parentWorld = Float4x4::identity();
    std::vector<SkinPrim> skinPrims;
    std::vector<PropPrim> props;
    std::vector<uint8_t> png;

    // estado de animacao
    int idleClip = -1, runClip = -1, oneShotClip = -1;
    float move = 0, tLoco = 0, tOne = 0;
    std::vector<ozz::math::SoaTransform> locals, tmpA, tmpB, tmpC;
    std::vector<Float4x4> model;

    int jointIndex(const std::string& n) const {
        auto names = skeleton->joint_names();
        for (int i = 0; i < int(names.size()); ++i)
            if (n == names[i]) return i;
        return -1;
    }
    void evaluate();
};

Rig::Rig() : impl_(new Impl) {}
Rig::~Rig() = default;
int Rig::jointCount() const { return impl_->skeleton ? impl_->skeleton->num_joints() : 0; }
const std::vector<std::string>& Rig::clipNames() const { return impl_->clipNames; }
bool Rig::hasClip(const std::string& n) const { return impl_->clipIndex.count(n) > 0; }
float Rig::clipDuration(const std::string& n) const {
    auto it = impl_->clipIndex.find(n);
    return it == impl_->clipIndex.end() ? 0.0f : impl_->anims[it->second]->duration();
}
const std::vector<uint8_t>& Rig::textureBytes() const { return impl_->png; }

bool Rig::load(const std::string& path, std::string* err) {
    auto fail = [&](const std::string& m) { if (err) *err = m; return false; };
    cgltf_options opts{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&opts, path.c_str(), &data) != cgltf_result_success) return fail("cgltf_parse_file: " + path);
    struct Guard { cgltf_data* d; ~Guard() { cgltf_free(d); } } guard{data};
    if (cgltf_load_buffers(&opts, data, path.c_str()) != cgltf_result_success) return fail("cgltf_load_buffers");
    if (data->skins_count < 1) return fail("glTF sem skin");
    const cgltf_skin* skin = &data->skins[0];

    std::set<const cgltf_node*> isJoint;
    for (size_t i = 0; i < skin->joints_count; ++i) isJoint.insert(skin->joints[i]);

    // ---- esqueleto ----
    off::RawSkeleton raw;
    std::map<std::string, ozz::math::Transform> rest;
    std::function<void(const cgltf_node*, off::RawSkeleton::Joint&)> build =
        [&](const cgltf_node* n, off::RawSkeleton::Joint& j) {
            j.name = n->name ? n->name : "joint";
            j.transform = nodeTRS(n);
            rest[j.name.c_str()] = j.transform;
            for (size_t c = 0; c < n->children_count; ++c) {
                if (!isJoint.count(n->children[c])) continue;
                off::RawSkeleton::Joint child;
                build(n->children[c], child);
                j.children.push_back(std::move(child));
            }
        };
    const cgltf_node* rootParent = nullptr;
    for (size_t i = 0; i < skin->joints_count; ++i) {
        const cgltf_node* n = skin->joints[i];
        if (n->parent && isJoint.count(n->parent)) continue;
        rootParent = n->parent;
        off::RawSkeleton::Joint rj;
        build(n, rj);
        raw.roots.push_back(std::move(rj));
    }
    if (!raw.Validate()) return fail("RawSkeleton invalido");
    impl_->skeleton = off::SkeletonBuilder()(raw);
    if (!impl_->skeleton) return fail("SkeletonBuilder falhou");
    const int nj = impl_->skeleton->num_joints();
    if (rootParent) {
        float w[16];
        cgltf_node_transform_world(rootParent, w);
        impl_->parentWorld = fromGltf(w);
    }

    // glTF skin joint index -> ozz joint index; inverse bind por junta ozz
    std::vector<int> gl2ozz(skin->joints_count, -1);
    impl_->invBind.assign(nj, Float4x4::identity());
    for (size_t i = 0; i < skin->joints_count; ++i) {
        int oj = impl_->jointIndex(skin->joints[i]->name ? skin->joints[i]->name : "");
        gl2ozz[i] = oj;
        if (oj >= 0 && skin->inverse_bind_matrices) {
            float m[16];
            cgltf_accessor_read_float(skin->inverse_bind_matrices, i, m, 16);
            impl_->invBind[oj] = fromGltf(m);
        }
    }

    // ---- animacoes ----
    for (size_t ai = 0; ai < data->animations_count; ++ai) {
        const cgltf_animation& a = data->animations[ai];
        off::RawAnimation ra;
        ra.tracks.resize(nj);
        float duration = 0.0f;
        for (size_t ci = 0; ci < a.channels_count; ++ci) {
            const cgltf_animation_channel& ch = a.channels[ci];
            if (!ch.target_node || !ch.target_node->name) continue;
            int oj = impl_->jointIndex(ch.target_node->name);
            if (oj < 0) continue;
            const cgltf_accessor* in = ch.sampler->input;
            const cgltf_accessor* outA = ch.sampler->output;
            std::vector<float> times(in->count), vals(outA->count * cgltf_num_components(outA->type));
            cgltf_accessor_unpack_floats(in, times.data(), times.size());
            cgltf_accessor_unpack_floats(outA, vals.data(), vals.size());
            if (!times.empty()) duration = std::max(duration, times.back());
            auto& tr = ra.tracks[oj];
            // cubic spline guarda 3 valores/chave; usamos so o valor central
            size_t stride = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline ? 3 : 1;
            size_t off = stride == 3 ? 1 : 0;
            for (size_t k = 0; k < times.size(); ++k) {
                float t = std::max(0.0f, times[k]);
                if (ch.target_path == cgltf_animation_path_type_translation) {
                    const float* v = &vals[(k * stride + off) * 3];
                    tr.translations.push_back({t, {v[0], v[1], v[2]}});
                } else if (ch.target_path == cgltf_animation_path_type_rotation) {
                    const float* v = &vals[(k * stride + off) * 4];
                    ozz::math::Quaternion q{v[0], v[1], v[2], v[3]};
                    tr.rotations.push_back({t, q});
                } else if (ch.target_path == cgltf_animation_path_type_scale) {
                    const float* v = &vals[(k * stride + off) * 3];
                    tr.scales.push_back({t, {v[0], v[1], v[2]}});
                }
            }
        }
        ra.duration = std::max(duration, 0.001f);
        auto names = impl_->skeleton->joint_names();
        for (int j = 0; j < nj; ++j) {
            auto& tr = ra.tracks[j];
            ozz::math::Transform r = rest.count(names[j]) ? rest[names[j]] : ozz::math::Transform::identity();
            if (tr.translations.empty()) tr.translations.push_back({0.0f, r.translation});
            if (tr.rotations.empty()) tr.rotations.push_back({0.0f, r.rotation});
            if (tr.scales.empty()) tr.scales.push_back({0.0f, r.scale});
        }
        ra.name = a.name ? a.name : "clip";
        if (!ra.Validate()) continue;  // pula clipe invalido (reportado via clipNames menor)
        auto anim = off::AnimationBuilder()(ra);
        if (!anim) continue;
        impl_->clipIndex[ra.name.c_str()] = int(impl_->anims.size());
        impl_->clipNames.push_back(ra.name.c_str());
        impl_->anims.push_back(std::move(anim));
        impl_->contexts.emplace_back(new ozz::animation::SamplingJob::Context(nj));
    }

    // ---- malhas ----
    for (size_t ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* n = &data->nodes[ni];
        if (!n->mesh) continue;
        bool skinned = n->skin != nullptr;
        PropPrim prop;
        if (!skinned) {
            prop.name = n->name ? n->name : "prop";
            // junta ancestral mais proxima + matriz local acumulada
            std::vector<const cgltf_node*> chain;
            const cgltf_node* a = n;
            while (a && !isJoint.count(a)) { chain.push_back(a); a = a->parent; }
            Float4x4 L = Float4x4::identity();
            if (a) {
                prop.joint = impl_->jointIndex(a->name);
                for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
                    float m[16];
                    cgltf_node_transform_local(*it, m);
                    L = L * fromGltf(m);
                }
            } else {
                float m[16];
                cgltf_node_transform_world(n, m);
                L = fromGltf(m);
            }
            toArray(L, prop.local);
        }
        for (size_t pi = 0; pi < n->mesh->primitives_count; ++pi) {
            const cgltf_primitive& pr = n->mesh->primitives[pi];
            if (pr.type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor *pos = nullptr, *nor = nullptr, *uv = nullptr, *jn = nullptr, *wt = nullptr;
            for (size_t k = 0; k < pr.attributes_count; ++k) {
                const auto& at = pr.attributes[k];
                if (at.type == cgltf_attribute_type_position) pos = at.data;
                else if (at.type == cgltf_attribute_type_normal) nor = at.data;
                else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) uv = at.data;
                else if (at.type == cgltf_attribute_type_joints && at.index == 0) jn = at.data;
                else if (at.type == cgltf_attribute_type_weights && at.index == 0) wt = at.data;
            }
            if (!pos) continue;
            std::vector<Vertex> vs(pos->count);
            for (size_t v = 0; v < pos->count; ++v) {
                float p[3] = {0, 0, 0}, nn[3] = {0, 1, 0}, t[2] = {0, 0};
                cgltf_accessor_read_float(pos, v, p, 3);
                if (nor) cgltf_accessor_read_float(nor, v, nn, 3);
                if (uv) cgltf_accessor_read_float(uv, v, t, 2);
                vs[v] = Vertex{p[0], p[1], p[2], nn[0], nn[1], nn[2], 0xffffffffu, t[0], t[1]};
            }
            std::vector<uint32_t> idx;
            if (pr.indices) {
                idx.resize(pr.indices->count);
                for (size_t k = 0; k < idx.size(); ++k) idx[k] = uint32_t(cgltf_accessor_read_index(pr.indices, k));
            } else {
                for (size_t k = 0; k < vs.size(); ++k) idx.push_back(uint32_t(k));
            }
            if (skinned && jn && wt) {
                SkinPrim sp;
                sp.rest = std::move(vs);
                sp.indices = std::move(idx);
                sp.joints.resize(sp.rest.size());
                sp.weights.resize(sp.rest.size());
                for (size_t v = 0; v < sp.rest.size(); ++v) {
                    cgltf_uint j4[4] = {0, 0, 0, 0};
                    float w4[4] = {1, 0, 0, 0};
                    cgltf_accessor_read_uint(jn, v, j4, 4);
                    cgltf_accessor_read_float(wt, v, w4, 4);
                    float sum = w4[0] + w4[1] + w4[2] + w4[3];
                    for (int k = 0; k < 4; ++k) {
                        int oj = j4[k] < gl2ozz.size() ? gl2ozz[j4[k]] : -1;
                        sp.joints[v][k] = uint16_t(oj < 0 ? 0 : oj);
                        sp.weights[v][k] = sum > 0 ? w4[k] / sum : (k == 0 ? 1.0f : 0.0f);
                    }
                }
                impl_->skinPrims.push_back(std::move(sp));
            } else if (!skinned) {
                size_t base = prop.verts.size();
                prop.verts.insert(prop.verts.end(), vs.begin(), vs.end());
                for (uint32_t k : idx) prop.indices.push_back(uint32_t(base + k));
            }
        }
        if (!skinned && !prop.verts.empty()) impl_->props.push_back(std::move(prop));
    }

    // ---- textura embutida ----
    if (data->images_count > 0 && data->images[0].buffer_view) {
        const cgltf_buffer_view* bv = data->images[0].buffer_view;
        const uint8_t* p = static_cast<const uint8_t*>(bv->buffer->data) + bv->offset;
        impl_->png.assign(p, p + bv->size);
    }

    impl_->locals.resize(impl_->skeleton->num_soa_joints());
    impl_->tmpA.resize(impl_->skeleton->num_soa_joints());
    impl_->tmpB.resize(impl_->skeleton->num_soa_joints());
    impl_->tmpC.resize(impl_->skeleton->num_soa_joints());
    impl_->model.resize(nj);
    setLocomotionClips("Idle", "Running_A");
    impl_->evaluate();
    return true;
}

void Rig::setLocomotionClips(const std::string& idle, const std::string& run) {
    impl_->idleClip = hasClip(idle) ? impl_->clipIndex[idle] : -1;
    impl_->runClip = hasClip(run) ? impl_->clipIndex[run] : -1;
}
void Rig::setMove(float s) { impl_->move = std::clamp(s, 0.0f, 1.0f); }
bool Rig::triggerOneShot(const std::string& clip) {
    if (!hasClip(clip)) return false;
    impl_->oneShotClip = impl_->clipIndex[clip];
    impl_->tOne = 0.0f;
    return true;
}
bool Rig::oneShotActive() const { return impl_->oneShotClip >= 0; }

void Rig::update(float dt) {
    auto& I = *impl_;
    I.tLoco += dt;
    if (I.oneShotClip >= 0) {
        I.tOne += dt;
        if (I.tOne >= I.anims[I.oneShotClip]->duration()) I.oneShotClip = -1;
    }
    I.evaluate();
}

void Rig::Impl::evaluate() {
    using namespace ozz::animation;
    const int nsoa = skeleton->num_soa_joints();
    auto sample = [&](int clip, float t, std::vector<ozz::math::SoaTransform>& out, bool loop) {
        float dur = anims[clip]->duration();
        float ratio = loop ? std::fmod(t, dur) / dur : std::min(t / dur, 1.0f);
        SamplingJob job;
        job.animation = anims[clip].get();
        job.context = contexts[clip].get();
        job.ratio = ratio;
        job.output = ozz::make_span(out);
        job.Run();
    };
    ozz::vector<BlendingJob::Layer> layers;
    float a = 0.0f;  // peso do one-shot (fade 0.12 s)
    if (oneShotClip >= 0) {
        float d = anims[oneShotClip]->duration();
        a = std::min({tOne / 0.12f, (d - tOne) / 0.12f, 1.0f});
        a = std::max(a, 0.0f);
    }
    if (idleClip >= 0) {
        sample(idleClip, tLoco, tmpA, true);
        BlendingJob::Layer l; l.weight = (1.0f - move) * (1.0f - a); l.transform = ozz::make_span(tmpA); layers.push_back(l);
    }
    if (runClip >= 0) {
        sample(runClip, tLoco, tmpB, true);
        BlendingJob::Layer l; l.weight = move * (1.0f - a); l.transform = ozz::make_span(tmpB); layers.push_back(l);
    }
    if (oneShotClip >= 0) {
        sample(oneShotClip, tOne, tmpC, false);
        BlendingJob::Layer l; l.weight = a; l.transform = ozz::make_span(tmpC); layers.push_back(l);
    }
    BlendingJob blend;
    blend.layers = ozz::make_span(layers);
    blend.rest_pose = skeleton->joint_rest_poses();
    blend.output = ozz::make_span(locals);
    blend.Run();
    LocalToModelJob ltm;
    ltm.skeleton = skeleton.get();
    ltm.input = ozz::make_span(locals);
    ltm.output = ozz::make_span(model);
    ltm.Run();
    (void)nsoa;
}

std::vector<std::string> Rig::propNames() const {
    std::vector<std::string> n;
    for (auto& p : impl_->props) n.push_back(p.name);
    return n;
}
void Rig::enableProp(const std::string& name, bool on) {
    for (auto& p : impl_->props) if (p.name == name) p.enabled = on;
}

bool Rig::jointPosition(const std::string& name, Vec3& out) const {
    int j = impl_->jointIndex(name);
    if (j < 0) return false;
    Float4x4 w = impl_->parentWorld * impl_->model[j];
    float m[16];
    toArray(w, m);
    out = {m[12], m[13], m[14]};
    return true;
}

void Rig::buildMesh(MeshData& out, float scale, float yaw, Vec3 pos) const {
    const auto& I = *impl_;
    out.vertices.clear();
    out.indices.clear();
    const int nj = I.skeleton->num_joints();
    std::vector<std::array<float, 16>> skinM(nj), jointW(nj);
    for (int j = 0; j < nj; ++j) {
        Float4x4 w = I.parentWorld * I.model[j];
        toArray(w, jointW[j].data());
        toArray(w * I.invBind[j], skinM[j].data());
    }
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    auto emit = [&](float px, float py, float pz, float nx, float ny, float nz, const Vertex& src) {
        Vertex v = src;
        v.px = (cy * px + sy * pz) * scale + pos.x;
        v.py = py * scale + pos.y;
        v.pz = (-sy * px + cy * pz) * scale + pos.z;
        v.nx = cy * nx + sy * nz; v.ny = ny; v.nz = -sy * nx + cy * nz;
        out.vertices.push_back(v);
    };
    for (const auto& sp : I.skinPrims) {
        uint32_t base = uint32_t(out.vertices.size());
        for (size_t v = 0; v < sp.rest.size(); ++v) {
            const Vertex& s = sp.rest[v];
            float p[3] = {0, 0, 0}, n[3] = {0, 0, 0};
            for (int k = 0; k < 4; ++k) {
                float w = sp.weights[v][k];
                if (w <= 0) continue;
                const float* m = skinM[sp.joints[v][k]].data();
                p[0] += w * (m[0] * s.px + m[4] * s.py + m[8] * s.pz + m[12]);
                p[1] += w * (m[1] * s.px + m[5] * s.py + m[9] * s.pz + m[13]);
                p[2] += w * (m[2] * s.px + m[6] * s.py + m[10] * s.pz + m[14]);
                n[0] += w * (m[0] * s.nx + m[4] * s.ny + m[8] * s.nz);
                n[1] += w * (m[1] * s.nx + m[5] * s.ny + m[9] * s.nz);
                n[2] += w * (m[2] * s.nx + m[6] * s.ny + m[10] * s.nz);
            }
            float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (l > 1e-6f) { n[0] /= l; n[1] /= l; n[2] /= l; }
            emit(p[0], p[1], p[2], n[0], n[1], n[2], s);
        }
        for (uint32_t i : sp.indices) out.indices.push_back(base + i);
    }
    for (const auto& pp : I.props) {
        if (!pp.enabled) continue;
        Float4x4 M = Float4x4::identity();
        float m[16];
        if (pp.joint >= 0) { toArray(I.parentWorld * I.model[pp.joint] * fromGltf(pp.local), m); }
        else std::memcpy(m, pp.local, sizeof(m));
        uint32_t base = uint32_t(out.vertices.size());
        for (const Vertex& s : pp.verts) {
            float px = m[0] * s.px + m[4] * s.py + m[8] * s.pz + m[12];
            float py = m[1] * s.px + m[5] * s.py + m[9] * s.pz + m[13];
            float pz = m[2] * s.px + m[6] * s.py + m[10] * s.pz + m[14];
            float nx = m[0] * s.nx + m[4] * s.ny + m[8] * s.nz;
            float ny = m[1] * s.nx + m[5] * s.ny + m[9] * s.nz;
            float nz = m[2] * s.nx + m[6] * s.ny + m[10] * s.nz;
            emit(px, py, pz, nx, ny, nz, s);
        }
        for (uint32_t i : pp.indices) out.indices.push_back(base + i);
        (void)M;
    }
}

}  // namespace en
