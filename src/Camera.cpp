#include "Camera.h"

#include "Config.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

Camera::Camera()
    : yaw_(cfg::kCameraDefaultYaw),
      pitch_(cfg::kCameraDefaultPitch),
      distance_(cfg::kCameraDefaultDistance),
      targetYaw_(yaw_),
      targetPitch_(pitch_),
      targetDistance_(distance_),
      minDistance_(cfg::kSunVisualRadius * cfg::kCameraMinDistanceFactor) {
    update(0.0f, glm::vec3(0.0f));
}

void Camera::orbit(float deltaYawDeg, float deltaPitchDeg) {
    targetYaw_ += deltaYawDeg;
    targetPitch_ = std::clamp(targetPitch_ + deltaPitchDeg, -cfg::kCameraPitchLimit, cfg::kCameraPitchLimit);
}

void Camera::zoom(float factor) {
    targetDistance_ = std::clamp(targetDistance_ * factor, minDistance_, cfg::kCameraMaxDistance);
}

void Camera::setView(float yawDeg, float pitchDeg, float distance) {
    targetYaw_ = yawDeg;
    targetPitch_ = std::clamp(pitchDeg, -cfg::kCameraPitchLimit, cfg::kCameraPitchLimit);
    targetDistance_ = std::clamp(distance, minDistance_, cfg::kCameraMaxDistance);
}

void Camera::focusOn(const glm::vec3& bodyPosition, float minDistance, float distance) {
    // Express the current centre relative to the new body; update() shrinks
    // this offset to zero, so the view glides over and then tracks the body
    // exactly (no lag even though the body keeps moving).
    centerOffset_ = center_ - bodyPosition;
    minDistance_ = minDistance;
    targetDistance_ = std::clamp(distance, minDistance_, cfg::kCameraMaxDistance);
}

void Camera::reset() {
    focusOn(glm::vec3(0.0f), cfg::kSunVisualRadius * cfg::kCameraMinDistanceFactor, cfg::kCameraDefaultDistance);
    setView(cfg::kCameraDefaultYaw, cfg::kCameraDefaultPitch, cfg::kCameraDefaultDistance);
}

void Camera::snap() {
    yaw_ = targetYaw_;
    pitch_ = targetPitch_;
    distance_ = targetDistance_;
    centerOffset_ = glm::vec3(0.0f);
}

void Camera::update(float dt, const glm::vec3& focusPosition, const std::vector<glm::vec4>& keepOut) {
    // Exponential smoothing: closes the same fraction of the gap per second
    // whatever the frame rate. alpha = 1 - e^(-k dt).
    const float alpha = 1.0f - std::exp(-cfg::kCameraSmoothing * dt);
    yaw_ += (targetYaw_ - yaw_) * alpha;
    pitch_ += (targetPitch_ - pitch_) * alpha;
    distance_ += (targetDistance_ - distance_) * alpha;
    centerOffset_ *= 1.0f - alpha;
    center_ = focusPosition + centerOffset_;

    // Spherical -> Cartesian: yaw around +Y measured from +X, pitch above XZ.
    const float yaw = glm::radians(yaw_);
    const float pitch = glm::radians(pitch_);
    const glm::vec3 direction{std::cos(pitch) * std::cos(yaw), std::sin(pitch), std::cos(pitch) * std::sin(yaw)};
    position_ = center_ + distance_ * direction;

    // Never let the eye enter a body (e.g. the Sun while orbiting an inner
    // planet with the Sun behind it, or Earth while following the Moon):
    // push it radially out of each body's keep-out sphere.
    for (const glm::vec4& sphere : keepOut) {
        const glm::vec3 centre{sphere};
        const glm::vec3 offset = position_ - centre;
        const float distance = glm::length(offset);
        if (distance < sphere.w) {
            position_ = centre + (distance > 1e-4f ? offset * (sphere.w / distance) : glm::vec3(0.0f, sphere.w, 0.0f));
        }
    }
}

// View matrix = inverse of the camera's world transform; lookAt builds it from
// eye, centre and world up. Pitch is limited to +-89 deg so `up` is never
// parallel to the viewing direction.
glm::mat4 Camera::viewMatrix() const {
    return glm::lookAt(position_, center_, glm::vec3(0.0f, 1.0f, 0.0f));
}

// Perspective projection: vertical FOV, framebuffer aspect ratio (updated on
// resize), near/far planes from Config.h.
glm::mat4 Camera::projectionMatrix(float aspect) const {
    return glm::perspective(glm::radians(cfg::kFovYDegrees), aspect, cfg::kNearPlane, cfg::kFarPlane);
}
