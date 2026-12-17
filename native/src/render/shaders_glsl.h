#pragma once
namespace en::shaders {
extern const char* const kSceneVertex;     // PBR-lite (vertex)
extern const char* const kSceneFragment;   // PBR-lite + CSM + neblina -> alvo HDR linear
extern const char* const kShadowVertex;
extern const char* const kShadowFragment;  // profundidade empacotada em RGBA8
extern const char* const kFullscreenVertex;
extern const char* const kBrightFragment;
extern const char* const kBlurFragment;
extern const char* const kCompositeFragment;  // bloom + tonemap filmico (ACES) + gradacao + vinheta + gama
}  // namespace en::shaders
