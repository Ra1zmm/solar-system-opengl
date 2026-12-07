#pragma once

#include "Config.h"
#include "Mesh.h"
#include "Texture.h"

#include <glm/glm.hpp>

#include <optional>

// Orbital pivot technique (see Planet.cpp):
//   T(parent) * Ry(angle) * T(radius, 0, 0) * Ry(-angle)
// Places a body on a circular orbit around `parentPosition` while keeping its
// own orientation fixed in space (so the axial tilt does not wobble).
glm::mat4 orbitPivot(const glm::vec3& parentPosition, float orbitAngle, float orbitRadius);

// One celestial body: orbit + axial rotation state and its GPU resources.
class Planet {
public:
    struct Ring {
        Mesh mesh;
        Texture texture;
    };

    Planet(cfg::BodyConfig config, Texture albedo, std::optional<Texture> night, std::optional<Ring> ring);

    // Time-based update. dt is in (already time-scaled) seconds.
    void update(float dt, bool orbitEnabled, bool spinEnabled, const glm::vec3& parentPosition);

    glm::mat4 modelMatrix() const;     // scale -> spin -> tilt -> orbit
    glm::mat4 ringMatrix() const;      // tilt -> orbit (rings lie in the equator plane)
    glm::mat4 orbitPathMatrix() const; // unit circle -> this body's orbit

    glm::vec3 position() const { return position_; }
    float radius() const { return radius_; }
    float orbitRadius() const { return orbitRadius_; }
    const cfg::BodyConfig& config() const { return config_; }
    const Texture& albedo() const { return albedo_; }
    const Texture* night() const { return night_ ? &*night_ : nullptr; }
    const Ring* ring() const { return ring_ ? &*ring_ : nullptr; }

private:
    cfg::BodyConfig config_;
    Texture albedo_;
    std::optional<Texture> night_;
    std::optional<Ring> ring_;

    float radius_ = 1.0f;
    float orbitRadius_ = 0.0f;
    float orbitSpeed_ = 0.0f; // rad / s
    float spinSpeed_ = 0.0f;  // rad / s
    float tilt_ = 0.0f;       // rad
    float orbitAngle_ = 0.0f; // rad
    float spinAngle_ = 0.0f;  // rad
    glm::vec3 parentPosition_{0.0f};
    glm::vec3 position_{0.0f};
};
