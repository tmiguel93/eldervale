#include "core/assets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include <cgltf.h>
#include <nlohmann/json.hpp>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_TGA
#include "stb/stb_image.h"

#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_STDIO
#include "stb/stb_vorbis.c"
#undef L
#undef C
#undef R

namespace en {

// ---------------------------------------------------------------- util
static bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::streamsize n = f.tellg();
    f.seekg(0);
    out.resize(size_t(n));
    return n == 0 || bool(f.read(reinterpret_cast<char*>(out.data()), n));
}

size_t ModelData::vertexCount() const { size_t n = 0; for (auto& m : meshes) n += m.mesh.vertices.size(); return n; }
size_t ModelData::triangleCount() const { size_t n = 0; for (auto& m : meshes) n += m.mesh.indices.size() / 3; return n; }
size_t ModelData::bytes() const {
    size_t n = 0;
    for (auto& m : meshes) n += m.mesh.vertices.size() * sizeof(Vertex) + m.mesh.indices.size() * 4;
    for (auto& i : images) n += i.bytes();
    return n;
}

// ---------------------------------------------------------------- imagem
bool decodeImageMemory(const uint8_t* data, size_t size, ImageData& out, std::string* err) {
    int w = 0, h = 0, c = 0;
    stbi_uc* px = stbi_load_from_memory(data, int(size), &w, &h, &c, 4);
    if (!px) { if (err) *err = std::string("stb_image: ") + stbi_failure_reason(); return false; }
    out.width = w;
    out.height = h;
    out.rgba.assign(px, px + size_t(w) * size_t(h) * 4);
    stbi_image_free(px);
    return true;
}

std::vector<ImageData> generateMips(const ImageData& base) {
    std::vector<ImageData> chain;
    chain.push_back(base);
    while (chain.back().width > 1 || chain.back().height > 1) {
        const ImageData& s = chain.back();
        ImageData d;
        d.width = std::max(1, s.width / 2);
        d.height = std::max(1, s.height / 2);
        d.rgba.resize(size_t(d.width) * size_t(d.height) * 4);
        for (int y = 0; y < d.height; ++y)
            for (int x = 0; x < d.width; ++x)
                for (int ch = 0; ch < 4; ++ch) {
                    int x0 = std::min(x * 2, s.width - 1), x1 = std::min(x * 2 + 1, s.width - 1);
                    int y0 = std::min(y * 2, s.height - 1), y1 = std::min(y * 2 + 1, s.height - 1);
                    int sum = s.rgba[(size_t(y0) * s.width + x0) * 4 + ch] + s.rgba[(size_t(y0) * s.width + x1) * 4 + ch] +
                              s.rgba[(size_t(y1) * s.width + x0) * 4 + ch] + s.rgba[(size_t(y1) * s.width + x1) * 4 + ch];
                    d.rgba[(size_t(y) * d.width + x) * 4 + ch] = uint8_t((sum + 2) / 4);
                }
        chain.push_back(std::move(d));
    }
    return chain;
}

// ---------------------------------------------------------------- audio
bool decodeOggMemory(const uint8_t* data, size_t size, int targetRate, SoundData& out, std::string* err) {
    int channels = 0, rate = 0;
    short* pcm = nullptr;
    int frames = stb_vorbis_decode_memory(data, int(size), &channels, &rate, &pcm);
    if (frames <= 0 || !pcm || channels <= 0) {
        if (pcm) free(pcm);
        if (err) *err = "stb_vorbis: falha ao decodificar OGG";
        return false;
    }
    // mono -> estereo; >2 canais: usa os dois primeiros
    std::vector<float> src(size_t(frames) * 2);
    for (int i = 0; i < frames; ++i) {
        float l = pcm[size_t(i) * channels] / 32768.0f;
        float r = channels > 1 ? pcm[size_t(i) * channels + 1] / 32768.0f : l;
        src[size_t(i) * 2] = l;
        src[size_t(i) * 2 + 1] = r;
    }
    free(pcm);
    out.sampleRate = targetRate;
    if (rate == targetRate || rate <= 0) {
        out.samples = std::move(src);
    } else {
        // reamostragem linear
        size_t outFrames = size_t(std::llround(double(frames) * targetRate / rate));
        out.samples.resize(outFrames * 2);
        for (size_t i = 0; i < outFrames; ++i) {
            double pos = double(i) * rate / targetRate;
            size_t i0 = std::min(size_t(pos), size_t(frames) - 1), i1 = std::min(i0 + 1, size_t(frames) - 1);
            float f = float(pos - double(i0));
            for (int c = 0; c < 2; ++c) out.samples[i * 2 + c] = src[i0 * 2 + c] * (1 - f) + src[i1 * 2 + c] * f;
        }
    }
    return true;
}

// ---------------------------------------------------------------- glTF
static bool decodeGltfImage(const cgltf_image* img, const std::string& dir, ImageData& out) {
    std::string err;
    if (img->buffer_view) {
        const uint8_t* base = static_cast<const uint8_t*>(img->buffer_view->buffer->data);
        if (!base) return false;
        return decodeImageMemory(base + img->buffer_view->offset, img->buffer_view->size, out, &err);
    }
    if (img->uri && std::strncmp(img->uri, "data:", 5) != 0) {
        std::string uri = img->uri;
        cgltf_decode_uri(uri.data());
        uri.resize(std::strlen(uri.c_str()));
        std::vector<uint8_t> bytes;
        if (!readFile(dir + uri, bytes)) return false;
        return decodeImageMemory(bytes.data(), bytes.size(), out, &err);
    }
    return false;
}

bool loadGltfStatic(const std::string& path, ModelData& out, std::string* err) {
    cgltf_options opt{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&opt, path.c_str(), &data) != cgltf_result_success) { if (err) *err = "cgltf_parse_file falhou: " + path; return false; }
    struct Free { cgltf_data* d; ~Free() { cgltf_free(d); } } guard{data};
    if (cgltf_load_buffers(&opt, data, path.c_str()) != cgltf_result_success) { if (err) *err = "cgltf_load_buffers falhou: " + path; return false; }
    std::string dir = path.substr(0, path.find_last_of("/\\") + 1);

    out = ModelData{};
    std::map<const cgltf_image*, int> imgIndex;
    auto imageOf = [&](const cgltf_texture_view& tv) -> int {
        if (!tv.texture || !tv.texture->image) return -1;
        auto it = imgIndex.find(tv.texture->image);
        if (it != imgIndex.end()) return it->second;
        ImageData im;
        int idx = -1;
        if (decodeGltfImage(tv.texture->image, dir, im)) { idx = int(out.images.size()); out.images.push_back(std::move(im)); }
        imgIndex[tv.texture->image] = idx;
        return idx;
    };

    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node& node = data->nodes[ni];
        if (!node.mesh) continue;
        float M[16];
        cgltf_node_transform_world(&node, M);  // coluna-maior
        for (cgltf_size pi = 0; pi < node.mesh->primitives_count; ++pi) {
            const cgltf_primitive& prim = node.mesh->primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor *apos = nullptr, *anor = nullptr, *auv = nullptr;
            for (cgltf_size ai = 0; ai < prim.attributes_count; ++ai) {
                const cgltf_attribute& a = prim.attributes[ai];
                if (a.type == cgltf_attribute_type_position) apos = a.data;
                else if (a.type == cgltf_attribute_type_normal) anor = a.data;
                else if (a.type == cgltf_attribute_type_texcoord && a.index == 0) auv = a.data;
            }
            if (!apos) continue;
            SubMesh sm;
            sm.name = node.name ? node.name : "";
            float bc[4] = {1, 1, 1, 1};
            if (prim.material && prim.material->has_pbr_metallic_roughness) {
                const auto& p = prim.material->pbr_metallic_roughness;
                std::memcpy(bc, p.base_color_factor, sizeof(bc));
                sm.metallic = p.metallic_factor;
                sm.roughness = p.roughness_factor;
                sm.baseColorImage = imageOf(p.base_color_texture);
                sm.metalRoughImage = imageOf(p.metallic_roughness_texture);
            }
            if (prim.material) sm.normalImage = imageOf(prim.material->normal_texture);
            auto cl = [](float v) { return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
            uint32_t col = packColor(cl(bc[0]), cl(bc[1]), cl(bc[2]), cl(bc[3]));
            const cgltf_size n = apos->count;
            sm.mesh.vertices.resize(n);
            for (cgltf_size v = 0; v < n; ++v) {
                float p[3] = {0, 0, 0}, nn[3] = {0, 1, 0}, uv[2] = {0, 0};
                cgltf_accessor_read_float(apos, v, p, 3);
                if (anor) cgltf_accessor_read_float(anor, v, nn, 3);
                if (auv) cgltf_accessor_read_float(auv, v, uv, 2);
                Vertex& o = sm.mesh.vertices[v];
                o.px = M[0] * p[0] + M[4] * p[1] + M[8] * p[2] + M[12];
                o.py = M[1] * p[0] + M[5] * p[1] + M[9] * p[2] + M[13];
                o.pz = M[2] * p[0] + M[6] * p[1] + M[10] * p[2] + M[14];
                float tx = M[0] * nn[0] + M[4] * nn[1] + M[8] * nn[2];
                float ty = M[1] * nn[0] + M[5] * nn[1] + M[9] * nn[2];
                float tz = M[2] * nn[0] + M[6] * nn[1] + M[10] * nn[2];
                float l = std::sqrt(tx * tx + ty * ty + tz * tz);
                if (l > 1e-8f) { tx /= l; ty /= l; tz /= l; }
                o.nx = tx; o.ny = ty; o.nz = tz;
                o.abgr = col;
                o.u = uv[0]; o.v = uv[1];
            }
            if (prim.indices) {
                sm.mesh.indices.resize(prim.indices->count);
                for (cgltf_size k = 0; k < prim.indices->count; ++k) sm.mesh.indices[k] = uint32_t(cgltf_accessor_read_index(prim.indices, k));
            } else {
                sm.mesh.indices.resize(n);
                for (cgltf_size k = 0; k < n; ++k) sm.mesh.indices[k] = uint32_t(k);
            }
            if (!anor) {  // normais planas por face (vertices compartilhados: aproximacao por acumulo)
                std::vector<float> acc(n * 3, 0.0f);
                for (size_t k = 0; k + 2 < sm.mesh.indices.size(); k += 3) {
                    const Vertex &a = sm.mesh.vertices[sm.mesh.indices[k]], &b = sm.mesh.vertices[sm.mesh.indices[k + 1]], &c = sm.mesh.vertices[sm.mesh.indices[k + 2]];
                    float ux = b.px - a.px, uy = b.py - a.py, uz = b.pz - a.pz, vx = c.px - a.px, vy = c.py - a.py, vz = c.pz - a.pz;
                    float fx = uy * vz - uz * vy, fy = uz * vx - ux * vz, fz = ux * vy - uy * vx;
                    for (int q = 0; q < 3; ++q) { acc[sm.mesh.indices[k + q] * 3] += fx; acc[sm.mesh.indices[k + q] * 3 + 1] += fy; acc[sm.mesh.indices[k + q] * 3 + 2] += fz; }
                }
                for (cgltf_size v = 0; v < n; ++v) {
                    float l = std::sqrt(acc[v * 3] * acc[v * 3] + acc[v * 3 + 1] * acc[v * 3 + 1] + acc[v * 3 + 2] * acc[v * 3 + 2]);
                    if (l > 1e-8f) { sm.mesh.vertices[v].nx = acc[v * 3] / l; sm.mesh.vertices[v].ny = acc[v * 3 + 1] / l; sm.mesh.vertices[v].nz = acc[v * 3 + 2] / l; }
                }
            }
            out.meshes.push_back(std::move(sm));
        }
    }
    if (out.meshes.empty()) { if (err) *err = "glTF sem malhas de triangulos: " + path; return false; }
    return true;
}

// ---------------------------------------------------------------- manager
bool AssetManager::loadManifest(const std::string& gameRoot, std::string* err) {
    root_ = gameRoot;
    while (!root_.empty() && (root_.back() == '/' || root_.back() == '\\')) root_.pop_back();
    std::vector<uint8_t> bytes;
    const std::string mp = root_ + "/assets/ASSET_MANIFEST.json";
    if (!readFile(mp, bytes)) { if (err) *err = "nao abriu " + mp; return false; }
    auto j = nlohmann::json::parse(bytes.begin(), bytes.end(), nullptr, false);
    if (j.is_discarded() || !j.contains("assets") || !j["assets"].is_object()) { if (err) *err = "manifesto invalido: " + mp; return false; }
    assets_.clear();
    aliases_.clear();
    for (auto& [id, v] : j["assets"].items())
        assets_[id] = {v.value("path", ""), v.value("category", "")};
    if (j.contains("aliases") && j["aliases"].is_object())
        for (auto& [a, t] : j["aliases"].items()) aliases_[a] = t.get<std::string>();
    clearCache();
    return !assets_.empty();
}

std::string AssetManager::resolveId(const std::string& id) const {
    std::string cur = id;
    for (int hop = 0; hop < 5; ++hop) {
        if (assets_.count(cur)) return cur;
        auto it = aliases_.find(cur);
        if (it == aliases_.end()) return "";
        cur = it->second;
    }
    return "";
}
bool AssetManager::has(const std::string& id) const { return !resolveId(id).empty(); }
std::string AssetManager::pathOf(const std::string& id) const {
    std::string r = resolveId(id);
    return r.empty() ? "" : root_ + "/" + assets_.at(r).path;
}
std::string AssetManager::categoryOf(const std::string& id) const {
    std::string r = resolveId(id);
    return r.empty() ? "" : assets_.at(r).category;
}
std::vector<std::string> AssetManager::list(const std::string& category, const std::string& prefix) const {
    std::vector<std::string> v;
    for (auto& [id, e] : assets_)
        if ((category.empty() || e.category == category) && id.rfind(prefix, 0) == 0) v.push_back(id);
    std::sort(v.begin(), v.end());
    return v;
}

void AssetManager::clearCache() {
    images_.clear(); sounds_.clear(); models_.clear();
    stats_ = AssetStats{};
}

std::shared_ptr<const ImageData> AssetManager::imageFromPath(const std::string& p) {
    auto it = images_.find(p);
    if (it != images_.end()) { ++stats_.hits; return it->second; }
    ++stats_.misses;
    std::vector<uint8_t> bytes;
    auto im = std::make_shared<ImageData>();
    if (!readFile(p, bytes)) { lastError_ = "nao abriu " + p; ++stats_.failures; return nullptr; }
    if (!decodeImageMemory(bytes.data(), bytes.size(), *im, &lastError_)) { lastError_ += " (" + p + ")"; ++stats_.failures; return nullptr; }
    stats_.cachedBytes += im->bytes();
    images_[p] = im;
    return im;
}

std::shared_ptr<const ImageData> AssetManager::image(const std::string& id) {
    std::string p = pathOf(id);
    if (p.empty()) { lastError_ = "asset desconhecido: " + id; ++stats_.failures; return nullptr; }
    return imageFromPath(p);
}

std::shared_ptr<const SoundData> AssetManager::sound(const std::string& id) {
    std::string p = pathOf(id);
    if (p.empty()) { lastError_ = "asset desconhecido: " + id; ++stats_.failures; return nullptr; }
    auto it = sounds_.find(p);
    if (it != sounds_.end()) { ++stats_.hits; return it->second; }
    ++stats_.misses;
    std::vector<uint8_t> bytes;
    auto s = std::make_shared<SoundData>();
    if (!readFile(p, bytes)) { lastError_ = "nao abriu " + p; ++stats_.failures; return nullptr; }
    if (!decodeOggMemory(bytes.data(), bytes.size(), audioRate_, *s, &lastError_)) { lastError_ += " (" + p + ")"; ++stats_.failures; return nullptr; }
    stats_.cachedBytes += s->samples.size() * sizeof(float);
    sounds_[p] = s;
    return s;
}

std::shared_ptr<const ModelData> AssetManager::model(const std::string& id) {
    std::string p = pathOf(id);
    if (p.empty()) { lastError_ = "asset desconhecido: " + id; ++stats_.failures; return nullptr; }
    auto it = models_.find(p);
    if (it != models_.end()) { ++stats_.hits; return it->second; }
    ++stats_.misses;
    auto m = std::make_shared<ModelData>();
    if (!loadGltfStatic(p, *m, &lastError_)) { ++stats_.failures; return nullptr; }
    stats_.cachedBytes += m->bytes();
    models_[p] = m;
    return m;
}

}  // namespace en
