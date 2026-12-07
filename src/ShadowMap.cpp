#include "ShadowMap.h"

#include <glm/gtc/matrix_transform.hpp>

#include <stdexcept>

ShadowMap::ShadowMap(int size, float nearPlane, float farPlane) : size_(size), near_(nearPlane), far_(farPlane) {
    glGenTextures(1, &cubeMap_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubeMap_);
    for (int face = 0; face < 6; ++face) {
        glTexImage2D(static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), 0, GL_DEPTH_COMPONENT24,
                     size_, size_, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    }
    // Depth-compare mode: sampling with samplerCubeShadow returns the fraction
    // of the 2x2 nearest texels whose stored distance >= the reference, i.e.
    // LINEAR filtering interpolates comparison *results*, not depths.
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X, cubeMap_, 0);
    glDrawBuffer(GL_NONE); // depth only
    glReadBuffer(GL_NONE);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        glDeleteFramebuffers(1, &fbo_);
        glDeleteTextures(1, &cubeMap_);
        throw std::runtime_error("Shadow map framebuffer is incomplete");
    }
}

ShadowMap::~ShadowMap() {
    glDeleteFramebuffers(1, &fbo_);
    glDeleteTextures(1, &cubeMap_);
}

std::array<glm::mat4, 6> ShadowMap::faceMatrices(const glm::vec3& light) const {
    // 90-degree FOV and square aspect: the six frusta tile the full sphere.
    const glm::mat4 projection = glm::perspective(glm::radians(90.0f), 1.0f, near_, far_);
    // Directions/up vectors follow the cube-map face convention (the face
    // images are addressed with t pointing down, hence the -Y "up" vectors).
    return {
        projection * glm::lookAt(light, light + glm::vec3(1, 0, 0), glm::vec3(0, -1, 0)),
        projection * glm::lookAt(light, light + glm::vec3(-1, 0, 0), glm::vec3(0, -1, 0)),
        projection * glm::lookAt(light, light + glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)),
        projection * glm::lookAt(light, light + glm::vec3(0, -1, 0), glm::vec3(0, 0, -1)),
        projection * glm::lookAt(light, light + glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)),
        projection * glm::lookAt(light, light + glm::vec3(0, 0, -1), glm::vec3(0, -1, 0)),
    };
}

void ShadowMap::beginFace(int face) const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                           static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), cubeMap_, 0);
    glViewport(0, 0, size_, size_);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void ShadowMap::bindTexture(int unit) const {
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubeMap_);
}
