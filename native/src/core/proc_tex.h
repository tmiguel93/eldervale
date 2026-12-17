#pragma once
// Texturas procedurais ladrilhaveis (ruido de valor periodico): detalhe de terreno sem depender de arquivos.
#include <cstdint>
#include <vector>

namespace en {

// Mapa de normais RGBA8 (xyz codificado em [0,255], A=255) derivado de um campo de altura periodico. Ladrilha sem emenda.
std::vector<uint8_t> makeDetailNormalMap(int size, uint32_t seed, float strength);
// Multiplicador de albedo (cinza 0.72..1.0) periodico, RGBA8.
std::vector<uint8_t> makeDetailAlbedo(int size, uint32_t seed);

}  // namespace en
