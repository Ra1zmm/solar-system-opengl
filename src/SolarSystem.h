#pragma once

#include "Camera.h"
#include "Mesh.h"
#include "Planet.h"
#include "Shader.h"
#include "ShadowMap.h"

#include <glm/glm.hpp>

#include <filesystem>
#include <string>
#include <vector>

// Scene: owns every body, mesh, shader and the shadow map; advances the
// simulation and renders one frame. Requires a current OpenGL 3.3 context.
class SolarSystem {
public:
    explicit SolarSystem(const std::filesystem::path& resourceRoot);

    void update(float dt); // dt: real seconds since last frame
    void render(const Camera& camera, int framebufferWidth, int framebufferHeight);

    // Body access (index 0 = Sun, 1..8 = planets, 9 = Moon).
    int bodyCount() const { return static_cast<int>(bodies_.size()); }
    glm::vec3 bodyPosition(int index) const { return bodies_.at(static_cast<std::size_t>(index)).position(); }
    float bodyRadius(int index) const { return bodies_.at(static_cast<std::size_t>(index)).radius(); }
    const std::string& bodyName(int index) const { return bodies_.at(static_cast<std::size_t>(index)).config().name; }
    // Closest allowed camera distance when focusing a body: beyond its own
    // surface and beyond the orbits of its satellites (Earth -> Moon).
    float focusMinDistance(int index) const;
    // One sphere per body (xyz centre, w radius * kKeepOutFactor) for the camera.
    std::vector<glm::vec4> keepOutSpheres() const;

    // Controls
    void togglePause() { paused_ = !paused_; }
    void toggleOrbit() { orbitEnabled_ = !orbitEnabled_; }
    void toggleSpin() { spinEnabled_ = !spinEnabled_; }
    void toggleShadows() { shadowsEnabled_ = !shadowsEnabled_; }
    void toggleOrbitPaths() { orbitPathsVisible_ = !orbitPathsVisible_; }
    void toggleTextures() { texturesEnabled_ = !texturesEnabled_; }
    void changeTimeScale(float factor);

    std::string statusText() const;

private:
    void renderShadowPass();
    void renderStars(const glm::mat4& view, const glm::mat4& projection);
    void renderSun(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye);
    void renderOrbitPaths(const glm::mat4& view, const glm::mat4& projection);
    void renderPlanets(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye);
    void renderRings(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye);
    void setPlanetFrameUniforms(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye);

    Shader planetShader_;
    Shader sunShader_;
    Shader skyboxShader_;
    Shader depthShader_;
    Mesh sphere_;
    Mesh orbitCircle_;
    Mesh stars_;
    ShadowMap shadowMap_;
    std::vector<Planet> bodies_;

    float timeScale_ = 1.0f;
    float realTime_ = 0.0f; // drives star twinkle, keeps running when paused
    bool paused_ = false;
    bool orbitEnabled_ = true;
    bool spinEnabled_ = true;
    bool shadowsEnabled_ = true;
    bool orbitPathsVisible_ = true;
    bool texturesEnabled_ = true;
};
