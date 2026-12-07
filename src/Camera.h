#pragma once

#include <glm/glm.hpp>

#include <vector>

// Orbit camera: the eye sits on a sphere of radius `distance` around a look-at
// centre, parameterised by yaw (around +Y) and pitch (elevation).
// Input changes *target* values; update() eases the current values towards
// them (exponential smoothing), which gives smooth, frame-rate independent motion.
class Camera {
public:
    Camera();

    void orbit(float deltaYawDeg, float deltaPitchDeg);
    void zoom(float factor); // multiplies the target distance (clamped)
    void setView(float yawDeg, float pitchDeg, float distance);

    // Follow a new body. The look-at centre glides from the old centre to the
    // body; zoom is clamped to [minDistance, kCameraMaxDistance].
    void focusOn(const glm::vec3& bodyPosition, float minDistance, float distance);
    void reset(); // default overview of the whole system, centred on the Sun

    void snap(); // jump to the targets instantly (no easing)
    // keepOut: spheres (xyz centre, w radius) the eye is pushed out of.
    void update(float dt, const glm::vec3& focusPosition, const std::vector<glm::vec4>& keepOut = {});

    glm::mat4 viewMatrix() const;
    glm::mat4 projectionMatrix(float aspect) const;

    glm::vec3 position() const { return position_; }
    float distance() const { return distance_; }
    float minDistance() const { return minDistance_; }

private:
    float yaw_;
    float pitch_;
    float distance_;
    float targetYaw_;
    float targetPitch_;
    float targetDistance_;
    float minDistance_;

    glm::vec3 center_{0.0f};       // current look-at point
    glm::vec3 centerOffset_{0.0f}; // decays to 0 after a focus change
    glm::vec3 position_{0.0f};     // eye
};
