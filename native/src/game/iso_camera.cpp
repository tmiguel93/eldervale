#include "game/iso_camera.h"

#include <bx/math.h>

#include <algorithm>
#include <cmath>

namespace en {

static constexpr float kDeg2Rad = 3.14159265358979f / 180.0f;

void IsoCamera::snapTo(Vec3 t) { pos_ = {t.x, t.y + targetHeight, t.z}; }

void IsoCamera::update(Vec3 t, float dt) {
    float w = 1.0f - std::exp(-followSpeed * dt);
    Vec3 g{t.x, t.y + targetHeight, t.z};
    pos_.x += (g.x - pos_.x) * w;
    pos_.y += (g.y - pos_.y) * w;
    pos_.z += (g.z - pos_.z) * w;
}

void IsoCamera::stepZoom(int dir) { zoom = std::clamp(zoom * (1.0f + kZoomStep * float(dir)), kZoomMin, kZoomMax); }

Vec3 IsoCamera::eye() const {
    float pitch = pitchDeg * kDeg2Rad, yaw = yawDeg * kDeg2Rad;
    float dh = std::cos(pitch) * kOrthoDistance, dv = std::sin(pitch) * kOrthoDistance;
    // Godot: Camera3D em (0, sin(p)*d, cos(p)*d) dentro de um no rotacionado por yaw em Y
    return {pos_.x + dh * std::sin(yaw), pos_.y + dv, pos_.z + dh * std::cos(yaw)};
}

void IsoCamera::viewMatrix(float* out) const {
    Vec3 e = eye();
    bx::mtxLookAt(out, bx::Vec3{e.x, e.y, e.z}, bx::Vec3{pos_.x, pos_.y, pos_.z}, bx::Vec3{0, 1, 0}, bx::Handedness::Right);
}

void IsoCamera::projMatrix(float* out, float aspect, bool homogeneousDepth) const {
    float hh = 0.5f * kOrthoSize * zoom, hw = hh * aspect;
    bx::mtxOrtho(out, -hw, hw, -hh, hh, kNear, kFar, 0.0f, homogeneousDepth, bx::Handedness::Right);
}

}  // namespace en
