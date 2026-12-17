#pragma once
// Shaders GLSL (OpenGL 4.3 core) embutidos. O bgfx aceita o binario "raw" (sem shaderc):
// o contêiner e montado em Renderer::makeShader. Para D3D11/Vulkan, portar com shaderc (ver README).
namespace en::shaders {
extern const char* const kLitVertex;
extern const char* const kLitFragment;
}  // namespace en::shaders
