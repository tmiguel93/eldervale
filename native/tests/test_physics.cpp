#include <cmath>
#include <cstdio>

#include "physics/physics.h"
#include "terrain/terrain.h"
#include "test_common.h"

using namespace en;

int main() {
    // 1) corpo dinamico cai e repousa no chao (malha do terreno)
    {
        Terrain t;
        std::vector<float> v;
        std::vector<int> tr;
        t.buildCollisionMesh(v, tr);
        PhysicsWorld w;
        w.addStaticMesh(v, tr);
        const float r = 0.5f;
        float gx = 20.0f, gz = -15.0f;
        uint32_t id = w.addDynamicSphere({gx, t.heightAt(gx, gz) + 6.0f, gz}, r);
        for (int i = 0; i < 20 * 8; ++i) w.step();  // 8 s a 20 Hz
        Vec3 p = w.bodyPosition(id), vel = w.bodyVelocity(id);
        float expected = t.heightAt(p.x, p.z) + r;
        std::printf("  esfera: y=%.3f (chao+raio=%.3f) |v|=%.4f\n", p.y, expected, std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z));
        CHECK_MSG(p.y > t.heightAt(p.x, p.z) && p.y < expected + 0.35f, "y=%.3f (esfera em declive: pode estar rolando)", p.y);
        CHECK(p.y > -1.0f);  // nao atravessou
        // Na area plana do spawn a esfera DEVE repousar (velocidade ~0, apoiada no chao).
        uint32_t id2 = w.addDynamicSphere({2.0f, t.heightAt(2, 3) + 6.0f, 3.0f}, r);
        for (int i = 0; i < 20 * 10; ++i) w.step();
        Vec3 p2 = w.bodyPosition(id2), v2 = w.bodyVelocity(id2);
        float sp2 = std::sqrt(v2.x * v2.x + v2.y * v2.y + v2.z * v2.z);
        std::printf("  esfera no spawn plano: y=%.3f (chao+raio=%.3f) |v|=%.5f\n", p2.y, t.heightAt(p2.x, p2.z) + r, sp2);
        CHECK_MSG(std::fabs(p2.y - (t.heightAt(p2.x, p2.z) + r)) < 0.05f, "y=%.3f", p2.y);
        CHECK_MSG(sp2 < 0.05f, "|v|=%.4f", sp2);
    }
    // 2) personagem sobe rampa e para na parede
    {
        PhysicsWorld w;
        w.addStaticBox({0, -0.5f, 0}, {80, 0.5f, 30});               // chao (topo em y=0)
        const float ang = 15.0f * 3.14159265f / 180.0f;
        w.addStaticBox({8.0f, 1.0f, 0}, {5.0f, 0.25f, 3.0f}, ang);    // rampa 15 graus
        w.addStaticBox({40.0f, 2.0f, 0}, {0.5f, 2.0f, 10.0f});        // parede em x=39.5
        w.createCharacter({0, 0.05f, 0});
        for (int i = 0; i < 10; ++i) w.step();  // assenta
        CHECK(w.characterGrounded());
        float maxY = 0;
        w.setCharacterWish(4.0f, 0);
        for (int i = 0; i < 20 * 3; ++i) { w.step(); maxY = std::fmax(maxY, w.characterPosition().y); }
        std::printf("  rampa: altura max dos pes=%.3f x=%.3f\n", maxY, w.characterPosition().x);
        CHECK_MSG(maxY > 0.8f, "personagem deve subir a rampa (maxY=%.3f)", maxY);
        for (int i = 0; i < 20 * 12; ++i) w.step();
        Vec3 p = w.characterPosition();
        std::printf("  parede: x final=%.3f (parede em 39.5, raio 0.4) y=%.3f grounded=%d\n", p.x, p.y, w.characterGrounded());
        CHECK_MSG(p.x < 39.5f && p.x > 38.0f, "x=%.3f", p.x);
        Vec3 before = p;
        for (int i = 0; i < 20; ++i) w.step();
        CHECK(std::fabs(w.characterPosition().x - before.x) < 0.05f);  // continua parado
        // sem correr: fica parado no lugar
        w.setCharacterWish(0, 0);
        for (int i = 0; i < 20; ++i) w.step();
        CHECK(w.characterGrounded());
    }
    // 3) personagem sobre terreno de ruido acompanha a altura
    {
        Terrain t;
        std::vector<float> v;
        std::vector<int> tr;
        t.buildCollisionMesh(v, tr);
        PhysicsWorld w;
        w.addStaticMesh(v, tr);
        w.createCharacter({0, t.heightAt(0, 0) + 0.2f, 0});
        for (int i = 0; i < 10; ++i) w.step();
        w.setCharacterWish(3.0f, 3.0f);
        double maxErr = 0;
        for (int i = 0; i < 20 * 6; ++i) {
            w.step();
            Vec3 p = w.characterPosition();
            maxErr = std::fmax(maxErr, std::fabs(p.y - t.heightAt(p.x, p.z)));
        }
        std::printf("  terreno: erro max pes-vs-altura=%.3f m\n", maxErr);
        CHECK_MSG(maxErr < 0.5, "erro=%.3f", maxErr);
    }
    TEST_MAIN_END("physics");
}
