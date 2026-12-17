#pragma once
// Pipeline OFFLINE de personagens: .glb (cgltf) -> esqueleto + clipes ozz (.ozz, ozz::io) e malha skinada com LODs
// (meshoptimizer) em formato binario proprio ".evmesh". Sem gltf2ozz: usa a API offline do ozz (RawSkeleton/RawAnimation).
// Usada pela ferramenta native/tools/char_bake.cpp e pelo teste test_charpipe; o runtime so le os arquivos gerados.
#include <cstdint>
#include <string>
#include <vector>

namespace en::charpipe {

struct SubMesh {
    std::string material;                 // nome do material glTF
    std::string albedoFile, normalFile, ormFile;  // texturas extraidas pelo bake (nomes relativos a pasta de saida; vazio = sem)
    std::vector<float> pos, nor, uv;      // 3n, 3n, 2n
    std::vector<uint16_t> joints;         // 4n, indices de junta OZZ
    std::vector<float> weights;           // 4n, soma 1
    std::vector<uint32_t> indices;
    size_t vertexCount() const { return pos.size() / 3; }
};
struct SkinnedMesh {
    int jointCount = 0;
    std::vector<float> invBind;           // 16 * jointCount, coluna-maior, ordem OZZ
    std::vector<SubMesh> subs;
    size_t vertexTotal() const { size_t n = 0; for (auto& s : subs) n += s.vertexCount(); return n; }
    size_t triangleTotal() const { size_t n = 0; for (auto& s : subs) n += s.indices.size() / 3; return n; }
};

struct ClipInfo { std::string name; float duration = 0; };
struct BakeReport {
    int jointCount = 0;
    std::vector<ClipInfo> clips;
    std::vector<std::string> jointNames;
    struct Lod { std::string file; size_t vertices = 0, triangles = 0; float relError = 0; };
    std::vector<Lod> lods;                // lod0, lod1 (do .glb _lod1), lod2 (gerado)
    std::vector<std::string> warnings;
};

struct BakeOptions {
    float lod2Ratio = 0.25f;              // fracao de indices do LOD0 desejada no LOD gerado
    float lod2Error = 0.05f;              // erro relativo maximo permitido
};

// Le a malha skinada de `glb`; mapeia juntas para o esqueleto ozz construido do mesmo arquivo (`jointNamesOut` = ordem ozz).
// Se `texOutDir` nao for vazio, grava as imagens base/normal/ORM referenciadas (bytes JPEG/PNG originais) como
// `<texPrefix><indice>.<ext>` e preenche albedoFile/normalFile/ormFile.
bool loadSkinnedMesh(const std::string& glb, SkinnedMesh& out, std::vector<std::string>* jointNamesOut, std::string* err,
                     const std::string& texOutDir = "", const std::string& texPrefix = "");
// Simplificacao por submalha (bordas travadas; os vertices restantes sao subconjunto dos originais). Devolve o erro relativo maximo.
float simplifyMesh(const SkinnedMesh& in, float ratio, float maxRelError, SkinnedMesh& out);
// Otimiza cache/fetch de vertices (nao altera a geometria).
void optimizeMesh(SkinnedMesh& m);

bool saveEvMesh(const std::string& path, const SkinnedMesh& m, std::string* err);
bool loadEvMesh(const std::string& path, SkinnedMesh& m, std::string* err);

// Gera em `outDir`: skeleton.ozz, anim_<clip>.ozz (um por clipe), mesh_lod0.evmesh, mesh_lod1.evmesh (se lod1Glb),
// mesh_lod2.evmesh (simplificado do LOD0) e manifest.json.
bool bakeCharacter(const std::string& lod0Glb, const std::string& lod1Glb, const std::string& outDir,
                   const BakeOptions& opt, BakeReport& report, std::string* err);

}  // namespace en::charpipe
