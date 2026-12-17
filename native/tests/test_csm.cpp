#include <cmath>
#include <cstdio>

#include "core/csm.h"
#include "test_common.h"

using namespace en;

// view/proj equivalentes a game/iso_camera (yaw 45, pitch 50, ortografica 14 m, distancia 30), em GL ([-1,1])
static void isoMatrices(float fx, float fz, float* view, float* proj, float aspect = 16.0f / 9.0f, bool homog = true) {
    const float yaw = 45.0f * 3.14159265f / 180, pitch = 50.0f * 3.14159265f / 180;
    // direcao de visao (da camera ao alvo)
    float f[3] = {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    float eye[3] = {fx - f[0] * 30, 0.9f - f[1] * 30, fz - f[2] * 30};
    float up[3] = {0, 1, 0};
    float r[3] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]};
    float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    for (float& v : r) v /= rl;
    float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    auto d = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    float V[16] = {r[0], u[0], -f[0], 0, r[1], u[1], -f[1], 0, r[2], u[2], -f[2], 0, -d(r, eye), -d(u, eye), d(f, eye), 1};
    for (int i = 0; i < 16; ++i) view[i] = V[i];
    const float h = 7.0f, w = h * aspect, n = 0.1f, fa = 120.0f;
    float P[16] = {0};
    P[0] = 1 / w; P[5] = 1 / h;
    if (homog) { P[10] = -2 / (fa - n); P[14] = -(fa + n) / (fa - n); } else { P[10] = -1 / (fa - n); P[14] = -n / (fa - n); }
    P[15] = 1;
    for (int i = 0; i < 16; ++i) proj[i] = P[i];
}

int main() {
    float view[16], proj[16];
    isoMatrices(3.0f, -2.0f, view, proj);
    float L[3] = {0.45f, 0.78f, 0.30f};
    float ll = std::sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
    for (float& v : L) v /= ll;

    // matrizes: inversa
    float vp[16], inv[16], id[16];
    mat4Mul(proj, view, vp);
    CHECK(mat4Invert(vp, inv));
    mat4Mul(vp, inv, id);
    bool isId = true;
    for (int i = 0; i < 16; ++i) if (std::fabs(id[i] - ((i % 5 == 0) ? 1.0f : 0.0f)) > 1e-3f) isId = false;
    CHECK(isId);

    CsmParams p;
    p.cascades = 3; p.rangeNear = 12; p.rangeFar = 50; p.mapSize = 1024;
    CsmResult r;
    CHECK(computeCsm(view, proj, L, p, r));
    CHECK(r.count == 3);
    for (int i = 0; i < 3; ++i) std::printf("  cascata %d: profundidade %.1f..%.1f m, raio %.2f m, texel %.4f m\n", i, r.c[i].nearDepth, r.c[i].farDepth, r.c[i].radius, r.c[i].texelSize);
    // divisoes contiguas e dentro da faixa pedida
    CHECK(std::fabs(r.c[0].nearDepth - 12) < 1e-2f && std::fabs(r.c[2].farDepth - 50) < 1e-2f);
    CHECK(std::fabs(r.c[0].farDepth - r.c[1].nearDepth) < 1e-4f && std::fabs(r.c[1].farDepth - r.c[2].nearDepth) < 1e-4f);
    CHECK(r.c[0].farDepth > r.c[0].nearDepth && r.c[1].farDepth > r.c[1].nearDepth && r.c[2].farDepth > r.c[2].nearDepth);

    // todo ponto da fatia (varre a grade da tela x profundidade) cai dentro de [-1,1]^2 e z em [-1,1] da cascata
    int outside = 0, total = 0;
    float maxZ = -2, minZ = 2;
    for (int ci = 0; ci < 3; ++ci)
        for (int ix = 0; ix <= 8; ++ix)
            for (int iy = 0; iy <= 8; ++iy)
                for (int iz = 0; iz <= 4; ++iz) {
                    // ponto do mundo = inversa de (ndcx, ndcy, ndcz) com profundidade de visao dentro da fatia
                    float depth = r.c[ci].nearDepth + (r.c[ci].farDepth - r.c[ci].nearDepth) * iz / 4.0f;
                    float ndcz = (depth - 0.1f) / (120.0f - 0.1f) * 2.0f - 1.0f;   // ortografica: linear
                    float ndc[3] = {-1 + ix / 4.0f, -1 + iy / 4.0f, ndcz}, w[4];
                    mat4MulPoint(inv, ndc, w);
                    float pw[3] = {w[0] / w[3], w[1] / w[3], w[2] / w[3]}, c4[4];
                    mat4MulPoint(r.c[ci].viewProj, pw, c4);
                    ++total;
                    if (std::fabs(c4[0]) > 1.0001f || std::fabs(c4[1]) > 1.0001f || c4[2] < -1.0001f || c4[2] > 1.0001f) ++outside;
                    maxZ = std::max(maxZ, c4[2]); minZ = std::min(minZ, c4[2]);
                }
    std::printf("  %d pontos da fatia testados, %d fora do volume da cascata (z da luz em [%.2f, %.2f])\n", total, outside, minZ, maxZ);
    CHECK(outside == 0);

    // casters entre a fatia e a luz tambem ficam dentro (z): um ponto 40 m rumo a luz continua em z>=-1
    {
        float pt[3] = {3.0f + L[0] * 40, 0.9f + L[1] * 40, -2.0f + L[2] * 40}, c4[4];
        mat4MulPoint(r.c[0].viewProj, pt, c4);
        CHECK(c4[2] >= -1.0f && c4[2] <= 1.0f);
    }

    // estabilidade: o centro fica preso ao grid de texels; mover a camera em 20 passos de 0.1 texel (2 texels no total)
    // muda a matriz poucas vezes (sem snap mudaria em todos os 20 passos) => sombras nao "tremem"
    {
        int distinct = 1;
        CsmResult prev = r;
        bool onGrid = true;
        for (int s = 1; s <= 20; ++s) {
            float v2[16], p2[16];
            isoMatrices(3.0f + r.c[0].texelSize * 0.1f * float(s), -2.0f, v2, p2);
            CsmResult r2;
            CHECK(computeCsm(v2, p2, L, p, r2));
            double diff = 0;
            for (int i = 0; i < 16; ++i) diff += std::fabs(prev.c[0].viewProj[i] - r2.c[0].viewProj[i]);
            if (diff > 1e-4) ++distinct;
            prev = r2;
            // coordenadas do centro no espaco da luz sao multiplos inteiros do texel
            const float* V = r2.c[0].view;   // linhas: r, u
            float cr = V[0] * r2.c[0].center[0] + V[4] * r2.c[0].center[1] + V[8] * r2.c[0].center[2];
            float cu = V[1] * r2.c[0].center[0] + V[5] * r2.c[0].center[1] + V[9] * r2.c[0].center[2];
            float qr = cr / r2.c[0].texelSize, qu = cu / r2.c[0].texelSize;
            if (std::fabs(qr - std::round(qr)) > 2e-3f * std::max(1.0f, std::fabs(qr)) || std::fabs(qu - std::round(qu)) > 2e-3f * std::max(1.0f, std::fabs(qu))) onGrid = false;
            CHECK(std::fabs(r2.c[1].radius - r.c[1].radius) < 1e-4f);   // raio nao oscila
        }
        std::printf("  20 passos de 0.1 texel -> %d matrizes distintas\n", distinct);
        CHECK(distinct <= 6);
        CHECK(onGrid);
        float v2[16], p2[16];
        isoMatrices(3.0f + 5.0f, -2.0f, v2, p2);
        CsmResult r2;
        computeCsm(v2, p2, L, p, r2);
        double diff = 0;
        for (int i = 0; i < 16; ++i) diff += std::fabs(r.c[0].viewProj[i] - r2.c[0].viewProj[i]);
        CHECK(diff > 1e-2);   // mover 5 m muda
    }

    // convencao D3D ([0,1]): mesmos raios/texels; z da luz em [0,1]
    {
        float v3[16], p3[16];
        isoMatrices(3.0f, -2.0f, v3, p3, 16.0f / 9.0f, false);
        CsmParams pd = p; pd.homogeneousDepth = false;
        CsmResult r3;
        CHECK(computeCsm(v3, p3, L, pd, r3));
        CHECK(std::fabs(r3.c[1].radius - r.c[1].radius) < 1e-3f);
        float pt[3] = {r3.c[1].center[0], r3.c[1].center[1], r3.c[1].center[2]}, c4[4];
        mat4MulPoint(r3.c[1].viewProj, pt, c4);
        CHECK(c4[2] >= 0.0f && c4[2] <= 1.0f && std::fabs(c4[0]) < 1e-3f && std::fabs(c4[1]) < 1e-3f);
    }

    // perspectiva: fatias crescem com a distancia (lambda); cobre o frustum
    {
        float vv[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, -5, 1};   // camera em z=+5 olhando -z
        float pp[16] = {0};
        float fovy = 1.0f, aspect = 1.5f, n = 0.5f, f = 100.0f, t = 1.0f / std::tan(fovy * 0.5f);
        pp[0] = t / aspect; pp[5] = t; pp[10] = -(f + n) / (f - n); pp[11] = -1; pp[14] = -2 * f * n / (f - n);
        CsmParams pq; pq.cascades = 4; pq.rangeFar = 80; pq.splitLambda = 0.8f; pq.mapSize = 2048;
        CsmResult rq;
        CHECK(computeCsm(vv, pp, L, pq, rq));
        CHECK(rq.count == 4);
        float w0 = rq.c[0].farDepth - rq.c[0].nearDepth, w3 = rq.c[3].farDepth - rq.c[3].nearDepth;
        CHECK(w3 > w0 * 2.0f);
        CHECK(rq.c[3].radius > rq.c[0].radius);
    }

    // entradas invalidas
    {
        CsmResult rr;
        float z[3] = {0, 0, 0};
        CHECK(!computeCsm(view, proj, z, p, rr));
        CsmParams bad = p; bad.cascades = 0;
        CHECK(!computeCsm(view, proj, L, bad, rr));
        bad = p; bad.rangeNear = 60; bad.rangeFar = 40;
        CHECK(!computeCsm(view, proj, L, bad, rr));
    }
    TEST_MAIN_END("test_csm");
}
