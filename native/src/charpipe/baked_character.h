#pragma once
// Runtime de personagem "baked": le a pasta gerada por eldervale_char_bake (skeleton.ozz, anim_*.ozz, mesh_lod*.evmesh,
// texturas) e faz mistura idle/walk/run + one-shot + skinning na CPU por submalha. So le; nao depende de cgltf.
#include <memory>
#include <string>
#include <vector>

#include "common/types.h"

namespace en {

class BakedCharacter {
public:
    BakedCharacter();
    ~BakedCharacter();
    BakedCharacter(const BakedCharacter&) = delete;
    BakedCharacter& operator=(const BakedCharacter&) = delete;

    bool load(const std::string& bakedDir, std::string* err = nullptr);
    int jointCount() const;
    bool hasClip(const std::string& name) const;
    float clipDuration(const std::string& name) const;
    int lodCount() const;
    size_t submeshCount() const;

    // Arquivos de textura da submalha (relativos a pasta baked); vazio = sem.
    const std::string& albedoFile(size_t sub) const;
    const std::string& normalFile(size_t sub) const;
    const std::string& ormFile(size_t sub) const;
    std::string dir() const;

    // 0 = idle, 1 = andando/correndo (mistura continua idle -> walk -> run).
    void setMove(float speed01);
    bool triggerOneShot(const std::string& clip);
    bool oneShotActive() const;
    void update(float dt);

    // Skinning CPU de uma submalha do LOD escolhido; transformacao final = escala + yaw (Y) + translacao.
    void buildSubmesh(int lod, size_t sub, MeshData& out, float scale, float yawRadians, Vec3 pos) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace en
