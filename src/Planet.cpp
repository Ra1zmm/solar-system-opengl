#include "Planet.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <utility>

namespace {

const glm::vec3 kAxisY{0.0f, 1.0f, 0.0f};
const glm::vec3 kAxisZ{0.0f, 0.0f, 1.0f};

float angularSpeed(float periodSeconds) {
    return periodSeconds > 0.0f ? glm::two_pi<float>() / periodSeconds : 0.0f;
}

// Keep angles in [0, 2pi) so float precision does not degrade over long runs.
float wrapAngle(float angle) {
    const float wrapped = std::fmod(angle, glm::two_pi<float>());
    return wrapped < 0.0f ? wrapped + glm::two_pi<float>() : wrapped;
}

} // namespace

// Matrices compose right-to-left on a vertex, so read this bottom-up:
//   4. Ry(-angle)        undo the frame rotation: the body keeps a fixed
//                        orientation in space (axial tilt points the same way
//                        all year round -> seasons)
//   3. T(radius, 0, 0)   push the body out along the rotated +X axis
//   2. Ry(angle)         rotate the frame about the parent: the "pivot"
//   1. T(parent)         move the pivot to the parent (Sun or planet)
// Net effect: translation by parent + Ry(angle) * (radius, 0, 0), no rotation.
glm::mat4 orbitPivot(const glm::vec3& parentPosition, float orbitAngle, float orbitRadius) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), parentPosition);
    m = glm::rotate(m, orbitAngle, kAxisY);
    m = glm::translate(m, glm::vec3(orbitRadius, 0.0f, 0.0f));
    m = glm::rotate(m, -orbitAngle, kAxisY);
    return m;
}

Planet::Planet(cfg::BodyConfig config, Texture albedo, std::optional<Texture> night, std::optional<Ring> ring)
    : config_(std::move(config)),
      albedo_(std::move(albedo)),
      night_(std::move(night)),
      ring_(std::move(ring)),
      radius_(cfg::visualRadius(config_)),
      orbitRadius_(cfg::visualOrbitRadius(config_)),
      orbitSpeed_(angularSpeed(cfg::visualOrbitPeriodSeconds(config_))),
      spinSpeed_(angularSpeed(cfg::visualSpinPeriodSeconds(config_))),
      tilt_(glm::radians(config_.axialTiltDeg)),
      orbitAngle_(glm::radians(config_.startAngleDeg)) {
    update(0.0f, false, false, glm::vec3(0.0f));
}

void Planet::update(float dt, bool orbitEnabled, bool spinEnabled, const glm::vec3& parentPosition) {
    if (orbitEnabled) orbitAngle_ = wrapAngle(orbitAngle_ + orbitSpeed_ * dt);
    if (config_.tidallyLocked) {
        // One spin per orbit; with the sphere's UV layout this keeps the
        // texture's centre meridian (u = 0.5) facing the parent.
        spinAngle_ = orbitAngle_;
    } else if (spinEnabled) {
        spinAngle_ = wrapAngle(spinAngle_ + spinSpeed_ * dt);
    }
    parentPosition_ = parentPosition;
    position_ = glm::vec3(orbitPivot(parentPosition_, orbitAngle_, orbitRadius_)[3]);
}

// model = Orbit * Rz(tilt) * Ry(spin) * S(radius)
// Applied to a vertex of the unit sphere: scale to size, spin about the
// body's own Y axis, tilt that axis, then place the body on its orbit.
glm::mat4 Planet::modelMatrix() const {
    glm::mat4 m = orbitPivot(parentPosition_, orbitAngle_, orbitRadius_);
    m = glm::rotate(m, tilt_, kAxisZ);
    m = glm::rotate(m, spinAngle_, kAxisY);
    return glm::scale(m, glm::vec3(radius_));
}

glm::mat4 Planet::ringMatrix() const {
    glm::mat4 m = orbitPivot(parentPosition_, orbitAngle_, orbitRadius_);
    m = glm::rotate(m, tilt_, kAxisZ);
    return glm::scale(m, glm::vec3(radius_));
}

glm::mat4 Planet::orbitPathMatrix() const {
    return glm::scale(glm::translate(glm::mat4(1.0f), parentPosition_), glm::vec3(orbitRadius_));
}
