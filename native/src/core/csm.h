#pragma once
// Sombras em cascata (CSM): matematica pura (sem bgfx), testavel headless.
// Matrizes 4x4 coluna-maior (convencao bx/bgfx: m[col*4+row]).
#include <cstdint>

namespace en {

struct CsmParams {
    int cascades = 3;           // 1..4
    float rangeNear = 0.0f;     // profundidade de visao (m) onde comecam as cascatas; <=0 => near da camera
    float rangeFar = 0.0f;      // idem fim; <=0 => far da camera
    float splitLambda = 0.5f;   // 0 = divisao linear, 1 = logaritmica (so faz diferenca em camera perspectiva)
    int mapSize = 1024;         // lado da shadow map (px), para o snap em texels
    float casterExtend = 60.0f; // quanto atras da cascata (rumo a luz) procurar casters (m)
    bool homogeneousDepth = true;  // true = clip z em [-1,1] (OpenGL); false = [0,1] (D3D/Metal)
};

struct Cascade {
    float view[16];
    float proj[16];
    float viewProj[16];
    float nearDepth = 0, farDepth = 0;  // faixa de profundidade da camera coberta (m)
    float radius = 0;                   // raio da esfera envolvente (m)
    float texelSize = 0;                // metros por texel
    float center[3] = {0, 0, 0};        // centro (ja ajustado ao grid de texels), mundo
};

struct CsmResult {
    Cascade c[4];
    int count = 0;
};

// toLight: direcao NORMALIZADA apontando do mundo PARA a luz. Devolve false se a entrada for degenerada.
bool computeCsm(const float* camView, const float* camProj, const float toLight[3], const CsmParams& p, CsmResult& out);

// Utilidades de matriz expostas para testes e para o renderer.
void mat4Mul(const float* a, const float* b, float* out);  // out = a * b
bool mat4Invert(const float* m, float* out);
void mat4MulPoint(const float* m, const float p[3], float out4[4]);

}  // namespace en
