#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <array>

// Omnidirectional shadow map for the Sun's point light: a depth cube map
// rendered in six passes (one 90-degree perspective view per face).
// Each texel stores the *linear* light-to-occluder distance / far plane.
class ShadowMap {
public:
    ShadowMap(int size, float nearPlane, float farPlane);
    ~ShadowMap();

    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;
    ShadowMap(ShadowMap&&) = delete;
    ShadowMap& operator=(ShadowMap&&) = delete;

    // projection * view for each cube face, in GL face order (+X, -X, +Y, -Y, +Z, -Z).
    std::array<glm::mat4, 6> faceMatrices(const glm::vec3& lightPosition) const;

    // Bind the FBO with `face` as depth attachment, set viewport, clear depth.
    void beginFace(int face) const;
    void bindTexture(int unit) const;

    float farPlane() const { return far_; }

private:
    GLuint fbo_ = 0;
    GLuint cubeMap_ = 0;
    int size_;
    float near_;
    float far_;
};
