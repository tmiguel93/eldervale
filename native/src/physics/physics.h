#pragma once
// Fisica com Jolt: corpos estaticos/dinamicos + personagem kinematico (CharacterVirtual).
// Passo fixo de 20 Hz (kFixedDt), igual ao servidor Godot.
#include <memory>
#include <vector>

#include "common/types.h"

namespace en {

class PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // Estaticos
    void addStaticMesh(const std::vector<float>& verts, const std::vector<int>& tris);
    void addStaticBox(Vec3 center, Vec3 halfExtents, float rotZRadians = 0.0f);

    // Dinamico (esfera) -> id
    uint32_t addDynamicSphere(Vec3 pos, float radius);
    Vec3 bodyPosition(uint32_t id) const;
    Vec3 bodyVelocity(uint32_t id) const;

    // Personagem (capsula) controlado pelo jogo
    void createCharacter(Vec3 feetPos, float height = 1.8f, float radius = 0.4f, float maxSlopeDeg = 50.0f);
    // Velocidade horizontal desejada (m/s); a vertical vem da gravidade/suporte.
    void setCharacterWish(float vx, float vz);
    Vec3 characterPosition() const;  // pes
    bool characterGrounded() const;
    Vec3 characterVelocity() const;

    // Um passo fixo (kFixedDt).
    void step();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace en
