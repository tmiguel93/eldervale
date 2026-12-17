#pragma once
// Camera isometrica/top-down: porte direto de scripts/camera/iso_camera.gd (Godot).
// Yaw 45, pitch 50, ortografica de 14 m de altura visivel, distancia 30, seguindo o alvo.
#include "common/types.h"

namespace en {

class IsoCamera {
public:
    static constexpr float kOrthoSize = 14.0f;
    static constexpr float kOrthoDistance = 30.0f;
    static constexpr float kNear = 0.1f;
    static constexpr float kFar = 120.0f;
    static constexpr float kZoomMin = 0.5f, kZoomMax = 1.8f, kZoomStep = 0.1f;

    float yawDeg = 45.0f;
    float pitchDeg = 50.0f;
    float followSpeed = 8.0f;
    float targetHeight = 0.9f;
    float zoom = 1.0f;

    void snapTo(Vec3 target);
    void update(Vec3 target, float dt);  // seguimento suave: lerp com 1-exp(-k dt)
    void stepZoom(int direction);        // -1 aproxima, +1 afasta (igual ao Godot)
    Vec3 eye() const;
    Vec3 focus() const { return pos_; }
    void viewMatrix(float* out16) const;
    void projMatrix(float* out16, float aspect, bool homogeneousDepth) const;

private:
    Vec3 pos_{};
};

}  // namespace en
