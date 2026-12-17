#include "charpipe/char_bake.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <set>

#include <cgltf.h>   // a implementacao fica em anim/rig.cpp (CGLTF_IMPLEMENTATION)
#include <meshoptimizer.h>
#include <nlohmann/json.hpp>

#include <ozz/animation/offline/animation_builder.h>
#include <ozz/animation/offline/raw_animation.h>
#include <ozz/animation/offline/raw_skeleton.h>
#include <ozz/animation/offline/skeleton_builder.h>
#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/skeleton.h>
#include <ozz/base/io/archive.h>
#include <ozz/base/io/stream.h>
#include <ozz/base/maths/simd_math.h>

namespace en::charpipe {
namespace {
namespace off = ozz::animation::offline;
namespace fs = std::filesystem;

ozz::math::Transform nodeTRS(const cgltf_node* n) {
    ozz::math::Transform t = ozz::math::Transform::identity();
    if (n->has_translation) t.translation = {n->translation[0], n->translation[1], n->translation[2]};
    if (n->has_rotation) t.rotation = {n->rotation[0], n->rotation[1], n->rotation[2], n->rotation[3]};
    if (n->has_scale) t.scale = {n->scale[0], n->scale[1], n->scale[2]};
    return t;
}

struct Parsed {
    cgltf_data* data = nullptr;
    ~Parsed() { if (data) cgltf_free(data); }
};

bool parseGlb(const std::string& path, Parsed& p, std::string* err) {
    cgltf_options o{};
    if (cgltf_parse_file(&o, path.c_str(), &p.data) != cgltf_result_success) { if (err) *err = "cgltf_parse_file falhou: " + path; return false; }
    if (cgltf_load_buffers(&o, p.data, path.c_str()) != cgltf_result_success) { if (err) *err = "cgltf_load_buffers falhou: " + path; return false; }
    if (p.data->skins_count < 1) { if (err) *err = "glTF sem skin: " + path; return false; }
    return true;
}

// Esqueleto ozz a partir da skin 0 (ordem das juntas = ordem do SkeletonBuilder, deterministica).
bool buildSkeleton(const cgltf_data* data, ozz::unique_ptr<ozz::animation::Skeleton>& out,
                   std::map<std::string, ozz::math::Transform>& rest, std::string* err) {
    const cgltf_skin* skin = &data->skins[0];
    std::set<const cgltf_node*> isJoint;
    for (size_t i = 0; i < skin->joints_count; ++i) isJoint.insert(skin->joints[i]);
    off::RawSkeleton raw;
    std::function<void(const cgltf_node*, off::RawSkeleton::Joint&)> build = [&](const cgltf_node* n, off::RawSkeleton::Joint& j) {
        j.name = n->name ? n->name : "joint";
        j.transform = nodeTRS(n);
        rest[j.name.c_str()] = j.transform;
        for (size_t c = 0; c < n->children_count; ++c) {
            if (!isJoint.count(n->children[c])) continue;
            off::RawSkeleton::Joint ch;
            build(n->children[c], ch);
            j.children.push_back(std::move(ch));
        }
    };
    for (size_t i = 0; i < skin->joints_count; ++i) {
        const cgltf_node* n = skin->joints[i];
        if (n->parent && isJoint.count(n->parent)) continue;
        off::RawSkeleton::Joint rj;
        build(n, rj);
        raw.roots.push_back(std::move(rj));
    }
    if (!raw.Validate()) { if (err) *err = "RawSkeleton invalido"; return false; }
    out = off::SkeletonBuilder()(raw);
    if (!out) { if (err) *err = "SkeletonBuilder falhou"; return false; }
    return true;
}

int jointIndex(const ozz::animation::Skeleton& sk, const std::string& n) {
    auto names = sk.joint_names();
    for (int i = 0; i < int(names.size()); ++i) if (n == names[i]) return i;
    return -1;
}

bool saveOzz(const std::string& path, const ozz::animation::Skeleton* sk, const ozz::animation::Animation* an) {
    ozz::io::File f(path.c_str(), "wb");
    if (!f.opened()) return false;
    ozz::io::OArchive ar(&f);
    if (sk) ar << *sk;
    if (an) ar << *an;
    return true;
}

template <class T> void wr(std::FILE* f, const T& v) { std::fwrite(&v, sizeof(T), 1, f); }
template <class T> bool rd(std::FILE* f, T& v) { return std::fread(&v, sizeof(T), 1, f) == 1; }
template <class T> void wrv(std::FILE* f, const std::vector<T>& v) { if (!v.empty()) std::fwrite(v.data(), sizeof(T), v.size(), f); }
template <class T> bool rdv(std::FILE* f, std::vector<T>& v, size_t n) { v.resize(n); return n == 0 || std::fread(v.data(), sizeof(T), n, f) == n; }

}  // namespace

// ------------------------------------------------------------------ malha
static std::string extractImage(const cgltf_data* d, const cgltf_texture_view& tv, const std::string& dir, const std::string& prefix) {
    if (dir.empty() || !tv.texture || !tv.texture->image) return {};
    const cgltf_image* im = tv.texture->image;
    if (!im->buffer_view) return {};
    std::string ext = (im->mime_type && std::strstr(im->mime_type, "png")) ? "png" : "jpg";
    std::string name = prefix + std::to_string(im - d->images) + "." + ext;
    const uint8_t* p = static_cast<const uint8_t*>(im->buffer_view->buffer->data) + im->buffer_view->offset;
    std::FILE* f = std::fopen((dir + "/" + name).c_str(), "wb");
    if (!f) return {};
    std::fwrite(p, 1, im->buffer_view->size, f);
    std::fclose(f);
    return name;
}

bool loadSkinnedMesh(const std::string& glb, SkinnedMesh& out, std::vector<std::string>* namesOut, std::string* err,
                     const std::string& texOutDir, const std::string& texPrefix) {
    Parsed p;
    if (!parseGlb(glb, p, err)) return false;
    ozz::unique_ptr<ozz::animation::Skeleton> sk;
    std::map<std::string, ozz::math::Transform> rest;
    if (!buildSkeleton(p.data, sk, rest, err)) return false;
    const cgltf_skin* skin = &p.data->skins[0];
    const int nj = sk->num_joints();
    out = SkinnedMesh{};
    out.jointCount = nj;
    out.invBind.assign(size_t(nj) * 16, 0.0f);
    for (int j = 0; j < nj; ++j) out.invBind[size_t(j) * 16 + 0] = out.invBind[size_t(j) * 16 + 5] = out.invBind[size_t(j) * 16 + 10] = out.invBind[size_t(j) * 16 + 15] = 1.0f;
    std::vector<int> gl2ozz(skin->joints_count, -1);
    for (size_t i = 0; i < skin->joints_count; ++i) {
        int oj = jointIndex(*sk, skin->joints[i]->name ? skin->joints[i]->name : "");
        gl2ozz[i] = oj;
        if (oj >= 0 && skin->inverse_bind_matrices) cgltf_accessor_read_float(skin->inverse_bind_matrices, i, &out.invBind[size_t(oj) * 16], 16);
    }
    if (namesOut) {
        namesOut->clear();
        for (auto n : sk->joint_names()) namesOut->push_back(n);
    }
    for (size_t ni = 0; ni < p.data->nodes_count; ++ni) {
        const cgltf_node* n = &p.data->nodes[ni];
        if (!n->mesh || !n->skin) continue;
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
            if (!pos || !jn || !wt) continue;
            SubMesh sm;
            sm.material = pr.material && pr.material->name ? pr.material->name : "";
            if (pr.material && pr.material->has_pbr_metallic_roughness) {
                sm.albedoFile = extractImage(p.data, pr.material->pbr_metallic_roughness.base_color_texture, texOutDir, texPrefix);
                sm.ormFile = extractImage(p.data, pr.material->pbr_metallic_roughness.metallic_roughness_texture, texOutDir, texPrefix);
            }
            if (pr.material) sm.normalFile = extractImage(p.data, pr.material->normal_texture, texOutDir, texPrefix);
            const size_t nv = pos->count;
            sm.pos.resize(nv * 3); sm.nor.assign(nv * 3, 0.0f); sm.uv.assign(nv * 2, 0.0f);
            sm.joints.assign(nv * 4, 0); sm.weights.assign(nv * 4, 0.0f);
            for (size_t v = 0; v < nv; ++v) {
                cgltf_accessor_read_float(pos, v, &sm.pos[v * 3], 3);
                if (nor) cgltf_accessor_read_float(nor, v, &sm.nor[v * 3], 3); else sm.nor[v * 3 + 1] = 1.0f;
                if (uv) cgltf_accessor_read_float(uv, v, &sm.uv[v * 2], 2);
                cgltf_uint j4[4] = {0, 0, 0, 0};
                float w4[4] = {1, 0, 0, 0};
                cgltf_accessor_read_uint(jn, v, j4, 4);
                cgltf_accessor_read_float(wt, v, w4, 4);
                float sum = w4[0] + w4[1] + w4[2] + w4[3];
                for (int k = 0; k < 4; ++k) {
                    int oj = j4[k] < gl2ozz.size() ? gl2ozz[j4[k]] : -1;
                    sm.joints[v * 4 + k] = uint16_t(oj < 0 ? 0 : oj);
                    sm.weights[v * 4 + k] = sum > 0 ? w4[k] / sum : (k == 0 ? 1.0f : 0.0f);
                }
            }
            if (pr.indices) {
                sm.indices.resize(pr.indices->count);
                for (size_t k = 0; k < sm.indices.size(); ++k) sm.indices[k] = uint32_t(cgltf_accessor_read_index(pr.indices, k));
            } else {
                for (size_t k = 0; k < nv; ++k) sm.indices.push_back(uint32_t(k));
            }
            out.subs.push_back(std::move(sm));
        }
    }
    if (out.subs.empty()) { if (err) *err = "nenhuma primitiva skinada em " + glb; return false; }
    return true;
}

void optimizeMesh(SkinnedMesh& m) {
    for (auto& s : m.subs) {
        if (s.indices.empty()) continue;
        const size_t nv = s.vertexCount();
        std::vector<uint32_t> tmp(s.indices.size());
        meshopt_optimizeVertexCache(tmp.data(), s.indices.data(), s.indices.size(), nv);
        std::vector<uint32_t> remap(nv);
        size_t used = meshopt_optimizeVertexFetchRemap(remap.data(), tmp.data(), tmp.size(), nv);
        meshopt_remapIndexBuffer(s.indices.data(), tmp.data(), tmp.size(), remap.data());
        auto rv = [&](auto& v, size_t stride) {
            using T = typename std::remove_reference_t<decltype(v)>::value_type;
            std::vector<T> o(used * stride);
            meshopt_remapVertexBuffer(o.data(), v.data(), nv, stride * sizeof(T), remap.data());
            v.swap(o);
        };
        rv(s.pos, 3); rv(s.nor, 3); rv(s.uv, 2); rv(s.joints, 4); rv(s.weights, 4);
    }
}

float simplifyMesh(const SkinnedMesh& in, float ratio, float maxErr, SkinnedMesh& out) {
    out = SkinnedMesh{};
    out.jointCount = in.jointCount; out.invBind = in.invBind;
    float worst = 0;
    for (const auto& s : in.subs) {
        const size_t nv = s.vertexCount();
        // atributos para a metrica: normal (3) + uv (2)
        std::vector<float> attr(nv * 5);
        for (size_t v = 0; v < nv; ++v) {
            std::memcpy(&attr[v * 5], &s.nor[v * 3], 12);
            std::memcpy(&attr[v * 5 + 3], &s.uv[v * 2], 8);
        }
        const float aw[5] = {0.5f, 0.5f, 0.5f, 0.5f, 0.5f};
        size_t target = std::max<size_t>(size_t(double(s.indices.size()) * ratio) / 3 * 3, 3 * 4);
        std::vector<uint32_t> dst(s.indices.size());
        float err = 0;
        size_t n = meshopt_simplifyWithAttributes(dst.data(), s.indices.data(), s.indices.size(), s.pos.data(), nv, 12,
                                                  attr.data(), 20, aw, 5, nullptr, target, maxErr, meshopt_SimplifyLockBorder, &err);
        dst.resize(n);
        worst = std::max(worst, err);
        // compacta vertices usados
        std::vector<uint32_t> remap(nv, ~0u);
        SubMesh o;
        o.material = s.material; o.albedoFile = s.albedoFile; o.normalFile = s.normalFile; o.ormFile = s.ormFile;
        for (uint32_t& i : dst) {
            if (remap[i] == ~0u) {
                remap[i] = uint32_t(o.pos.size() / 3);
                o.pos.insert(o.pos.end(), &s.pos[i * 3], &s.pos[i * 3] + 3);
                o.nor.insert(o.nor.end(), &s.nor[i * 3], &s.nor[i * 3] + 3);
                o.uv.insert(o.uv.end(), &s.uv[i * 2], &s.uv[i * 2] + 2);
                o.joints.insert(o.joints.end(), &s.joints[i * 4], &s.joints[i * 4] + 4);
                o.weights.insert(o.weights.end(), &s.weights[i * 4], &s.weights[i * 4] + 4);
            }
            o.indices.push_back(remap[i]);
        }
        out.subs.push_back(std::move(o));
    }
    return worst;
}

bool saveEvMesh(const std::string& path, const SkinnedMesh& m, std::string* err) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { if (err) *err = "nao abriu " + path; return false; }
    std::fwrite("EVM2", 1, 4, f);
    wr<uint32_t>(f, uint32_t(m.jointCount));
    wr<uint32_t>(f, uint32_t(m.subs.size()));
    wrv(f, m.invBind);
    for (auto& s : m.subs) {
        for (const std::string* str : {&s.material, &s.albedoFile, &s.normalFile, &s.ormFile}) {
            wr<uint32_t>(f, uint32_t(str->size()));
            std::fwrite(str->data(), 1, str->size(), f);
        }
        wr<uint32_t>(f, uint32_t(s.vertexCount()));
        wr<uint32_t>(f, uint32_t(s.indices.size()));
        wrv(f, s.pos); wrv(f, s.nor); wrv(f, s.uv); wrv(f, s.joints); wrv(f, s.weights); wrv(f, s.indices);
    }
    bool ok = std::fclose(f) == 0;
    if (!ok && err) *err = "erro ao gravar " + path;
    return ok;
}

bool loadEvMesh(const std::string& path, SkinnedMesh& m, std::string* err) {
    auto fail = [&](const char* w) { if (err) *err = std::string(w) + ": " + path; return false; };
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return fail("nao abriu");
    struct G { std::FILE* f; ~G() { std::fclose(f); } } g{f};
    char magic[4];
    if (std::fread(magic, 1, 4, f) != 4 || std::memcmp(magic, "EVM2", 4) != 0) return fail("magic invalido");
    uint32_t nj, ns;
    if (!rd(f, nj) || !rd(f, ns) || nj > 1024 || ns > 256) return fail("cabecalho invalido");
    m = SkinnedMesh{};
    m.jointCount = int(nj);
    if (!rdv(f, m.invBind, size_t(nj) * 16)) return fail("invBind truncado");
    for (uint32_t i = 0; i < ns; ++i) {
        SubMesh s;
        uint32_t nv, ni;
        for (std::string* str : {&s.material, &s.albedoFile, &s.normalFile, &s.ormFile}) {
            uint32_t ml;
            if (!rd(f, ml) || ml > 4096) return fail("string invalida");
            str->resize(ml);
            if (ml && std::fread(str->data(), 1, ml, f) != ml) return fail("string truncada");
        }
        if (!rd(f, nv) || !rd(f, ni) || nv > (1u << 24) || ni > (1u << 26) || ni % 3) return fail("contagens invalidas");
        if (!rdv(f, s.pos, size_t(nv) * 3) || !rdv(f, s.nor, size_t(nv) * 3) || !rdv(f, s.uv, size_t(nv) * 2) ||
            !rdv(f, s.joints, size_t(nv) * 4) || !rdv(f, s.weights, size_t(nv) * 4) || !rdv(f, s.indices, ni)) return fail("dados truncados");
        for (uint32_t k : s.indices) if (k >= nv) return fail("indice fora de faixa");
        m.subs.push_back(std::move(s));
    }
    return true;
}

// ------------------------------------------------------------------ pipeline
bool bakeCharacter(const std::string& lod0Glb, const std::string& lod1Glb, const std::string& outDir,
                   const BakeOptions& opt, BakeReport& rep, std::string* err) {
    auto fail = [&](const std::string& m) { if (err) *err = m; return false; };
    std::error_code ec;
    fs::create_directories(outDir, ec);
    Parsed p;
    if (!parseGlb(lod0Glb, p, err)) return false;
    ozz::unique_ptr<ozz::animation::Skeleton> sk;
    std::map<std::string, ozz::math::Transform> rest;
    if (!buildSkeleton(p.data, sk, rest, err)) return false;
    const int nj = sk->num_joints();
    rep = BakeReport{};
    rep.jointCount = nj;
    for (auto n : sk->joint_names()) rep.jointNames.push_back(n);
    if (!saveOzz(outDir + "/skeleton.ozz", sk.get(), nullptr)) return fail("nao gravou skeleton.ozz");

    // ---- clipes ----
    for (size_t ai = 0; ai < p.data->animations_count; ++ai) {
        const cgltf_animation& a = p.data->animations[ai];
        off::RawAnimation ra;
        ra.tracks.resize(nj);
        float duration = 0;
        for (size_t ci = 0; ci < a.channels_count; ++ci) {
            const cgltf_animation_channel& ch = a.channels[ci];
            if (!ch.target_node || !ch.target_node->name) continue;
            int oj = jointIndex(*sk, ch.target_node->name);
            if (oj < 0) continue;
            const cgltf_accessor* in = ch.sampler->input;
            const cgltf_accessor* outA = ch.sampler->output;
            std::vector<float> times(in->count), vals(outA->count * cgltf_num_components(outA->type));
            cgltf_accessor_unpack_floats(in, times.data(), times.size());
            cgltf_accessor_unpack_floats(outA, vals.data(), vals.size());
            if (!times.empty()) duration = std::max(duration, times.back());
            auto& tr = ra.tracks[oj];
            const bool cubic = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline;
            const size_t stride = cubic ? 3 : 1, o = cubic ? 1 : 0;
            for (size_t k = 0; k < times.size(); ++k) {
                float t = std::max(0.0f, times[k]);
                if (ch.target_path == cgltf_animation_path_type_translation) {
                    const float* v = &vals[(k * stride + o) * 3]; tr.translations.push_back({t, {v[0], v[1], v[2]}});
                } else if (ch.target_path == cgltf_animation_path_type_rotation) {
                    const float* v = &vals[(k * stride + o) * 4];
                    ozz::math::Quaternion q{v[0], v[1], v[2], v[3]};
                    tr.rotations.push_back({t, ozz::math::Normalize(q)});
                } else if (ch.target_path == cgltf_animation_path_type_scale) {
                    const float* v = &vals[(k * stride + o) * 3]; tr.scales.push_back({t, {v[0], v[1], v[2]}});
                }
            }
        }
        ra.duration = std::max(duration, 0.001f);
        auto names = sk->joint_names();
        for (int j = 0; j < nj; ++j) {
            auto& tr = ra.tracks[j];
            ozz::math::Transform r = rest.count(names[j]) ? rest[names[j]] : ozz::math::Transform::identity();
            if (tr.translations.empty()) tr.translations.push_back({0.0f, r.translation});
            if (tr.rotations.empty()) tr.rotations.push_back({0.0f, r.rotation});
            if (tr.scales.empty()) tr.scales.push_back({0.0f, r.scale});
        }
        std::string name = a.name ? a.name : ("clip" + std::to_string(ai));
        ra.name = name.c_str();
        if (!ra.Validate()) { rep.warnings.push_back("clipe invalido ignorado: " + name); continue; }
        auto anim = off::AnimationBuilder()(ra);
        if (!anim) { rep.warnings.push_back("AnimationBuilder falhou: " + name); continue; }
        if (!saveOzz(outDir + "/anim_" + name + ".ozz", nullptr, anim.get())) return fail("nao gravou anim_" + name);
        rep.clips.push_back({name, anim->duration()});
    }

    // ---- malhas / LODs ----
    std::vector<std::string> namesLod0;
    SkinnedMesh m0;
    if (!loadSkinnedMesh(lod0Glb, m0, &namesLod0, err, outDir, "tex_lod0_")) return false;
    if (namesLod0 != rep.jointNames) return fail("ordem de juntas divergente em LOD0");
    optimizeMesh(m0);
    if (!saveEvMesh(outDir + "/mesh_lod0.evmesh", m0, err)) return false;
    rep.lods.push_back({"mesh_lod0.evmesh", m0.vertexTotal(), m0.triangleTotal(), 0.0f});
    if (!lod1Glb.empty()) {
        SkinnedMesh m1;
        std::vector<std::string> n1;
        if (!loadSkinnedMesh(lod1Glb, m1, &n1, err, outDir, "tex_lod1_")) return false;
        if (n1 != rep.jointNames) return fail("LOD1 tem esqueleto diferente do LOD0");
        optimizeMesh(m1);
        if (!saveEvMesh(outDir + "/mesh_lod1.evmesh", m1, err)) return false;
        rep.lods.push_back({"mesh_lod1.evmesh", m1.vertexTotal(), m1.triangleTotal(), 0.0f});
    }
    SkinnedMesh m2;
    float e2 = simplifyMesh(m0, opt.lod2Ratio, opt.lod2Error, m2);
    optimizeMesh(m2);
    if (!saveEvMesh(outDir + "/mesh_lod2.evmesh", m2, err)) return false;
    rep.lods.push_back({"mesh_lod2.evmesh", m2.vertexTotal(), m2.triangleTotal(), e2});

    // ---- manifest ----
    nlohmann::json j;
    j["source"] = fs::path(lod0Glb).filename().string();
    j["joint_count"] = rep.jointCount;
    j["joints"] = rep.jointNames;
    for (auto& c : rep.clips) j["clips"][c.name] = c.duration;
    for (auto& l : rep.lods) j["lods"].push_back({{"file", l.file}, {"vertices", l.vertices}, {"triangles", l.triangles}, {"rel_error", l.relError}});
    j["warnings"] = rep.warnings;
    std::FILE* f = std::fopen((outDir + "/manifest.json").c_str(), "wb");
    if (!f) return fail("nao gravou manifest.json");
    std::string s = j.dump(1);
    std::fwrite(s.data(), 1, s.size(), f);
    std::fclose(f);
    return true;
}

}  // namespace en::charpipe
