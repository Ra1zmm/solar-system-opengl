#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <vector>

// Interleaved vertex layout shared by every mesh (attribute locations 0, 1, 2).
struct Vertex {
    glm::vec3 position;
    glm::vec3 normal; // starfield: star colour
    glm::vec2 uv;     // starfield: (point size, twinkle phase)
};

// RAII owner of a VAO + VBO + EBO. Move-only.
class Mesh {
public:
    Mesh(const std::vector<Vertex>& vertices, const std::vector<GLuint>& indices, GLenum primitive);
    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    void draw() const;

    // Unit UV sphere (radius 1), CCW winding seen from outside, equirectangular UVs.
    static Mesh makeSphere(int stacks, int sectors);
    // Flat annulus in the XZ plane, radii in planet radii; u = radial, v = angle.
    static Mesh makeRing(float innerRadius, float outerRadius, int segments);
    // Unit circle in the XZ plane drawn as a line loop (orbit paths).
    static Mesh makeCircle(int segments);
    // One GL_POINTS vertex per entry.
    static Mesh makePoints(const std::vector<Vertex>& points);

private:
    void release() noexcept;

    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint ebo_ = 0;
    GLsizei indexCount_ = 0;
    GLenum primitive_ = GL_TRIANGLES;
};
