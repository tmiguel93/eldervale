#pragma once
// Personagem animado: glTF (cgltf) -> esqueleto/clipes ozz-animation -> mistura idle/run/one-shot
// -> skinning na CPU. Sem gltf2ozz: o esqueleto e os clipes sao construidos em memoria
// (ozz offline builders), entao nenhum arquivo intermediario e necessario.
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "common/types.h"

namespace en {

class Rig {
public:
    Rig();
    ~Rig();
    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;

    bool load(const std::string& glbPath, std::string* err = nullptr);

    int jointCount() const;
    const std::vector<std::string>& clipNames() const;
    bool hasClip(const std::string& name) const;
    float clipDuration(const std::string& name) const;
    // PNG embutido (textura base), vazio se nao houver.
    const std::vector<uint8_t>& textureBytes() const;

    // Clipes usados na mistura de locomocao (padroes: "Idle" e "Running_A").
    void setLocomotionClips(const std::string& idle, const std::string& run);
    // 0 = idle, 1 = correndo (mistura continua).
    void setMove(float speed01);
    // Dispara um clipe de ataque/acao sobreposto (blend de entrada/saida). false se clipe desconhecido.
    bool triggerOneShot(const std::string& clip);
    bool oneShotActive() const;
    void update(float dt);

    // Props rigidos (machado, escudo...) presos a juntas; desligados por padrao.
    std::vector<std::string> propNames() const;
    void enableProp(const std::string& name, bool on = true);

    // Gera a malha skinada na pose atual, em espaco de modelo glTF.
    // Transformada final: escala uniforme + rotacao Y + translacao.
    void buildMesh(MeshData& out, float scale, float yawRadians, Vec3 pos) const;

    // Posicao (espaco de modelo) de uma junta pelo nome; false se nao existe.
    bool jointPosition(const std::string& name, Vec3& out) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace en
