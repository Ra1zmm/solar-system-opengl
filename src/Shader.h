#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <filesystem>

// RAII wrapper around a linked GLSL program (vertex + fragment stage).
// Throws std::runtime_error with the driver log if compilation or linking fails.
class Shader {
public:
    Shader(const std::filesystem::path& vertexPath, const std::filesystem::path& fragmentPath);
    ~Shader();

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;

    void use() const;

    void setInt(const char* name, int value) const;
    void setBool(const char* name, bool value) const;
    void setFloat(const char* name, float value) const;
    void setVec3(const char* name, const glm::vec3& value) const;
    void setMat3(const char* name, const glm::mat3& value) const;
    void setMat4(const char* name, const glm::mat4& value) const;

private:
    GLint location(const char* name) const;

    GLuint program_ = 0;
};
