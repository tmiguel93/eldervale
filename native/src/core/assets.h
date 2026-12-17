#pragma once
// Gerenciador de assets: le assets/ASSET_MANIFEST.json (ids + aliases), carrega glTF (cgltf), PNG/JPG (stb_image)
// e OGG (stb_vorbis) sob demanda e guarda em cache por id (a segunda chamada nao toca o disco).
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/types.h"

namespace en {

struct ImageData {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;  // 8 bits por canal, 4 canais
    size_t bytes() const { return rgba.size(); }
};

// PCM float estereo intercalado na taxa do motor.
struct SoundData {
    int sampleRate = 48000;
    std::vector<float> samples;  // L,R,L,R...
    size_t frames() const { return samples.size() / 2; }
    double seconds() const { return sampleRate ? double(frames()) / sampleRate : 0.0; }
};

struct SubMesh {
    MeshData mesh;          // espaco do modelo, transformacoes dos nos ja aplicadas; cor do vertice = baseColorFactor
    int baseColorImage = -1, normalImage = -1, metalRoughImage = -1;  // indices em ModelData::images
    float metallic = 0.0f, roughness = 1.0f;
    std::string name;
};

struct ModelData {
    std::vector<SubMesh> meshes;
    std::vector<ImageData> images;
    size_t vertexCount() const;
    size_t triangleCount() const;
    size_t bytes() const;
};

struct AssetStats {
    uint64_t hits = 0, misses = 0, failures = 0;
    size_t cachedBytes = 0;
};

// Decodificadores independentes do gerenciador (uteis para testes e ferramentas).
bool decodeImageMemory(const uint8_t* data, size_t size, ImageData& out, std::string* err = nullptr);
bool decodeOggMemory(const uint8_t* data, size_t size, int targetRate, SoundData& out, std::string* err = nullptr);
bool loadGltfStatic(const std::string& path, ModelData& out, std::string* err = nullptr);
// Mipmaps por filtro de caixa (cadeia completa ate 1x1). Devolve cada nivel (nivel 0 = original).
std::vector<ImageData> generateMips(const ImageData& base);

class AssetManager {
public:
    // gameRoot = raiz do repo (contem assets/ASSET_MANIFEST.json).
    bool loadManifest(const std::string& gameRoot, std::string* err = nullptr);
    void setAudioRate(int hz) { audioRate_ = hz; }

    bool has(const std::string& idOrAlias) const;
    // alias -> id real (ate 4 saltos). Devolve "" se nao existe.
    std::string resolveId(const std::string& idOrAlias) const;
    // caminho absoluto do arquivo; "" se nao existe.
    std::string pathOf(const std::string& idOrAlias) const;
    std::string categoryOf(const std::string& idOrAlias) const;
    std::vector<std::string> list(const std::string& category, const std::string& idPrefix = "") const;
    size_t assetCount() const { return assets_.size(); }
    size_t aliasCount() const { return aliases_.size(); }

    std::shared_ptr<const ImageData> image(const std::string& idOrAlias);
    std::shared_ptr<const SoundData> sound(const std::string& idOrAlias);
    std::shared_ptr<const ModelData> model(const std::string& idOrAlias);
    // Carrega por caminho absoluto (cache pela chave do caminho).
    std::shared_ptr<const ImageData> imageFromPath(const std::string& absPath);

    const AssetStats& stats() const { return stats_; }
    const std::string& lastError() const { return lastError_; }
    void clearCache();

private:
    struct Entry { std::string path, category; };
    std::string root_;
    std::unordered_map<std::string, Entry> assets_;
    std::map<std::string, std::string> aliases_;
    std::unordered_map<std::string, std::shared_ptr<ImageData>> images_;
    std::unordered_map<std::string, std::shared_ptr<SoundData>> sounds_;
    std::unordered_map<std::string, std::shared_ptr<ModelData>> models_;
    AssetStats stats_;
    std::string lastError_;
    int audioRate_ = 48000;
};

}  // namespace en
