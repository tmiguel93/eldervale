#include "core/proc_tex.h"

#include <algorithm>
#include <cmath>

namespace en {
namespace {

float hash2(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFF) / float(0xFFFFFF);
}
// ruido de valor com interpolacao suave e malha periodica de `period` celulas
float vnoise(float x, float y, int period, uint32_t seed) {
    int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    float fx = x - float(x0), fy = y - float(y0);
    auto w = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    float sx = w(fx), sy = w(fy);
    auto m = [&](int v) { return ((v % period) + period) % period; };
    float a = hash2(m(x0), m(y0), seed), b = hash2(m(x0 + 1), m(y0), seed);
    float c = hash2(m(x0), m(y0 + 1), seed), d = hash2(m(x0 + 1), m(y0 + 1), seed);
    return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy;
}
float fbm(float u, float v, uint32_t seed) {  // u,v em [0,1) -> periodico
    float sum = 0, amp = 0.5f, norm = 0;
    int period = 4;
    for (int o = 0; o < 5; ++o) {
        sum += amp * vnoise(u * float(period), v * float(period), period, seed + uint32_t(o) * 101u);
        norm += amp;
        amp *= 0.5f;
        period *= 2;
    }
    return sum / norm;
}

}  // namespace

std::vector<uint8_t> makeDetailNormalMap(int size, uint32_t seed, float strength) {
    std::vector<float> h(size_t(size) * size_t(size));
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) h[size_t(y) * size + x] = fbm(float(x) / float(size), float(y) / float(size), seed);
    std::vector<uint8_t> out(size_t(size) * size_t(size) * 4);
    auto at = [&](int x, int y) { return h[size_t((y + size) % size) * size + size_t((x + size) % size)]; };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            float dx = (at(x + 1, y) - at(x - 1, y)) * strength * float(size) * 0.05f;
            float dy = (at(x, y + 1) - at(x, y - 1)) * strength * float(size) * 0.05f;
            float nx = -dx, ny = -dy, nz = 1.0f, l = std::sqrt(nx * nx + ny * ny + nz * nz);
            uint8_t* p = &out[(size_t(y) * size + x) * 4];
            p[0] = uint8_t(std::clamp((nx / l * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f));
            p[1] = uint8_t(std::clamp((ny / l * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f));
            p[2] = uint8_t(std::clamp((nz / l * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f));
            p[3] = 255;
        }
    return out;
}

std::vector<uint8_t> makeDetailAlbedo(int size, uint32_t seed) {
    std::vector<uint8_t> out(size_t(size) * size_t(size) * 4);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            float n = fbm(float(x) / float(size), float(y) / float(size), seed + 77u);
            uint8_t g = uint8_t(std::clamp((0.72f + 0.28f * n) * 255.0f, 0.0f, 255.0f));
            uint8_t* p = &out[(size_t(y) * size + x) * 4];
            p[0] = p[1] = p[2] = g;
            p[3] = 255;
        }
    return out;
}

}  // namespace en
