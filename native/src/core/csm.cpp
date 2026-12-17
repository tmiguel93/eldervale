#include "core/csm.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace en {

void mat4Mul(const float* a, const float* b, float* out) {
    float r[16];
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a[k * 4 + row] * b[c * 4 + k];
            r[c * 4 + row] = s;
        }
    std::memcpy(out, r, sizeof(r));
}

bool mat4Invert(const float* m, float* out) {
    double a[16], inv[16];
    for (int i = 0; i < 16; ++i) a[i] = m[i];
    inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
    inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
    inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
    inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
    inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
    inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
    inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
    inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
    inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
    inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
    inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
    inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
    inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
    inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
    inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
    inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
    double det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
    if (std::fabs(det) < 1e-18) return false;
    det = 1.0 / det;
    for (int i = 0; i < 16; ++i) out[i] = float(inv[i] * det);
    return true;
}

void mat4MulPoint(const float* m, const float p[3], float o[4]) {
    for (int r = 0; r < 4; ++r) o[r] = m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r];
}

static void normalize3(float* v) {
    float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-12f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}
static float dot3(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

bool computeCsm(const float* camView, const float* camProj, const float toLightIn[3], const CsmParams& P, CsmResult& out) {
    out = CsmResult{};
    if (P.cascades < 1 || P.cascades > 4 || P.mapSize < 16) return false;
    float toLight[3] = {toLightIn[0], toLightIn[1], toLightIn[2]};
    float len = std::sqrt(dot3(toLight, toLight));
    if (len < 1e-6f) return false;
    normalize3(toLight);

    float vp[16], inv[16];
    mat4Mul(camProj, camView, vp);
    if (!mat4Invert(vp, inv)) return false;

    // cantos do frustum: z ndc near/far conforme a convencao da projecao
    const float zn = P.homogeneousDepth ? -1.0f : 0.0f, zf = 1.0f;
    float corners[8][3];
    for (int i = 0; i < 8; ++i) {
        float ndc[3] = {(i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? zf : zn};
        float w[4];
        mat4MulPoint(inv, ndc, w);
        if (std::fabs(w[3]) < 1e-12f) return false;
        for (int k = 0; k < 3; ++k) corners[i][k] = w[k] / w[3];
    }
    // profundidade de visao (m) do plano near/far: distancia ao longo do eixo de visao
    float fwd[3] = {-camView[2], -camView[6], -camView[10]};  // linha z da view = -forward
    normalize3(fwd);
    auto depthOf = [&](const float* p) {
        // view-space z negativo: depth = -(view * p).z
        float v[4];
        mat4MulPoint(camView, p, v);
        return -v[2];
    };
    const float camNear = depthOf(corners[0]), camFar = depthOf(corners[4]);
    const float dNear = P.rangeNear > 0 ? std::max(P.rangeNear, camNear) : camNear;
    const float dFar = P.rangeFar > 0 ? std::min(P.rangeFar, camFar) : camFar;
    if (!(dFar > dNear) || !(camFar > camNear)) return false;
    const bool ortho = std::fabs(camProj[15] - 1.0f) < 1e-4f;

    // divisoes (profundidade de visao)
    float splits[5];
    splits[0] = dNear;
    for (int i = 1; i <= P.cascades; ++i) {
        float t = float(i) / float(P.cascades);
        float lin = dNear + (dFar - dNear) * t;
        float lg = dNear > 1e-3f ? dNear * std::pow(dFar / dNear, t) : lin;
        splits[i] = ortho ? lin : (P.splitLambda * lg + (1.0f - P.splitLambda) * lin);
    }
    splits[P.cascades] = dFar;

    // base da luz (olha para -toLight)
    float f[3] = {-toLight[0], -toLight[1], -toLight[2]};
    float up[3] = {0, 1, 0};
    if (std::fabs(dot3(f, up)) > 0.98f) { up[0] = 0; up[1] = 0; up[2] = 1; }
    float r[3] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]};
    normalize3(r);
    float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};

    out.count = P.cascades;
    for (int ci = 0; ci < P.cascades; ++ci) {
        Cascade& C = out.c[ci];
        C.nearDepth = splits[ci];
        C.farDepth = splits[ci + 1];
        // cantos da fatia: interpolacao ao longo das arestas near->far e linear na profundidade de visao
        float s[8][3];
        const float t0 = (C.nearDepth - camNear) / (camFar - camNear), t1 = (C.farDepth - camNear) / (camFar - camNear);
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 3; ++k) {
                float a = corners[i][k], b = corners[i + 4][k];
                s[i][k] = a + (b - a) * t0;
                s[i + 4][k] = a + (b - a) * t1;
            }
        float c[3] = {0, 0, 0};
        for (auto& p : s) for (int k = 0; k < 3; ++k) c[k] += p[k] / 8.0f;
        float rad = 0;
        for (auto& p : s) {
            float d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]};
            rad = std::max(rad, std::sqrt(dot3(d, d)));
        }
        rad = std::ceil(rad * 16.0f) / 16.0f;  // estabiliza: o raio so muda em degraus de 1/16 m
        if (rad < 0.5f) rad = 0.5f;
        const float texel = 2.0f * rad / float(P.mapSize);
        // snap do centro ao grid de texels no espaco da luz
        float cr = dot3(c, r), cu = dot3(c, u), cf = dot3(c, f);
        cr = std::floor(cr / texel) * texel;
        cu = std::floor(cu / texel) * texel;
        for (int k = 0; k < 3; ++k) C.center[k] = r[k] * cr + u[k] * cu + f[k] * cf;
        C.radius = rad;
        C.texelSize = texel;

        // view da luz: olho recuado em direcao a luz
        const float back = rad + P.casterExtend;
        float eye[3] = {C.center[0] + toLight[0] * back, C.center[1] + toLight[1] * back, C.center[2] + toLight[2] * back};
        // lookAt (mao direita, olha para -z da view): linhas = r, u, -f
        float V[16] = {r[0], u[0], -f[0], 0, r[1], u[1], -f[1], 0, r[2], u[2], -f[2], 0,
                       -dot3(r, eye), -dot3(u, eye), dot3(f, eye), 1};
        std::memcpy(C.view, V, sizeof(V));
        // ortografica: x,y em [-rad,rad]; z (distancia) em [0, back + rad]
        const float zNear = 0.0f, zFar = back + rad;
        float Pm[16] = {0};
        Pm[0] = 1.0f / rad;
        Pm[5] = 1.0f / rad;
        if (P.homogeneousDepth) { Pm[10] = -2.0f / (zFar - zNear); Pm[14] = -(zFar + zNear) / (zFar - zNear); }
        else { Pm[10] = -1.0f / (zFar - zNear); Pm[14] = -zNear / (zFar - zNear); }
        Pm[15] = 1.0f;
        std::memcpy(C.proj, Pm, sizeof(Pm));
        mat4Mul(C.proj, C.view, C.viewProj);
    }
    return true;
}

}  // namespace en
