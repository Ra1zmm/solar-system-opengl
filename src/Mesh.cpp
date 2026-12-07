#include "Mesh.h"

#include <glm/gtc/constants.hpp>

#include <cmath>
#include <cstddef>
#include <utility>

namespace {

// glVertexAttribPointer takes a byte offset disguised as a pointer.
const void* attribOffset(std::size_t bytes) { return reinterpret_cast<const void*>(bytes); }

} // namespace

Mesh::Mesh(const std::vector<Vertex>& vertices, const std::vector<GLuint>& indices, GLenum primitive)
    : indexCount_(static_cast<GLsizei>(indices.size())), primitive_(primitive) {
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_); // recorded in the VAO
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(GLuint)),
                 indices.data(), GL_STATIC_DRAW);

    constexpr auto stride = static_cast<GLsizei>(sizeof(Vertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, attribOffset(offsetof(Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, attribOffset(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, attribOffset(offsetof(Vertex, uv)));

    glBindVertexArray(0);
}

Mesh::~Mesh() { release(); }

Mesh::Mesh(Mesh&& other) noexcept
    : vao_(std::exchange(other.vao_, 0)),
      vbo_(std::exchange(other.vbo_, 0)),
      ebo_(std::exchange(other.ebo_, 0)),
      indexCount_(std::exchange(other.indexCount_, 0)),
      primitive_(other.primitive_) {}

Mesh& Mesh::operator=(Mesh&& other) noexcept {
    if (this != &other) {
        release();
        vao_ = std::exchange(other.vao_, 0);
        vbo_ = std::exchange(other.vbo_, 0);
        ebo_ = std::exchange(other.ebo_, 0);
        indexCount_ = std::exchange(other.indexCount_, 0);
        primitive_ = other.primitive_;
    }
    return *this;
}

void Mesh::release() noexcept {
    if (ebo_ != 0) glDeleteBuffers(1, &ebo_);
    if (vbo_ != 0) glDeleteBuffers(1, &vbo_);
    if (vao_ != 0) glDeleteVertexArrays(1, &vao_);
    vao_ = vbo_ = ebo_ = 0;
}

void Mesh::draw() const {
    glBindVertexArray(vao_);
    glDrawElements(primitive_, indexCount_, GL_UNSIGNED_INT, nullptr);
}

// UV sphere: stack i goes from the north pole (phi = 0) to the south pole
// (phi = pi); sector j sweeps the longitude theta in [0, 2pi].
//   position = (sin(phi) cos(theta), cos(phi), -sin(phi) sin(theta))
// With this sign choice longitude increases counter-clockwise seen from +Y
// (north), i.e. the same direction as prograde spin and orbits, so the
// equirectangular texture is not mirrored. v = 0 is the north pole because
// stb_image returns the top image row first.
Mesh Mesh::makeSphere(int stacks, int sectors) {
    std::vector<Vertex> vertices;
    vertices.reserve(static_cast<std::size_t>((stacks + 1) * (sectors + 1)));
    for (int i = 0; i <= stacks; ++i) {
        const float v = static_cast<float>(i) / static_cast<float>(stacks);
        const float phi = v * glm::pi<float>();
        for (int j = 0; j <= sectors; ++j) { // duplicate seam column: u = 0 and u = 1
            const float u = static_cast<float>(j) / static_cast<float>(sectors);
            const float theta = u * glm::two_pi<float>();
            const glm::vec3 p{std::sin(phi) * std::cos(theta), std::cos(phi),
                              -std::sin(phi) * std::sin(theta)};
            vertices.push_back({p, p, {u, v}}); // unit sphere: normal == position
        }
    }

    std::vector<GLuint> indices;
    indices.reserve(static_cast<std::size_t>(stacks * sectors * 6));
    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < sectors; ++j) {
            const auto k1 = static_cast<GLuint>(i * (sectors + 1) + j); // upper row
            const auto k2 = static_cast<GLuint>(k1 + sectors + 1);      // lower row
            // Two CCW triangles per quad (seen from outside). The pole rows
            // produce one degenerate triangle each, which the GPU discards.
            indices.insert(indices.end(), {k1, k2, k1 + 1});
            indices.insert(indices.end(), {k1 + 1, k2, k2 + 1});
        }
    }
    return Mesh(vertices, indices, GL_TRIANGLES);
}

Mesh Mesh::makeRing(float innerRadius, float outerRadius, int segments) {
    std::vector<Vertex> vertices;
    std::vector<GLuint> indices;
    const glm::vec3 up{0.0f, 1.0f, 0.0f};
    for (int s = 0; s <= segments; ++s) {
        const float t = static_cast<float>(s) / static_cast<float>(segments);
        const float angle = t * glm::two_pi<float>();
        const glm::vec3 dir{std::cos(angle), 0.0f, -std::sin(angle)};
        vertices.push_back({dir * innerRadius, up, {0.0f, t}});
        vertices.push_back({dir * outerRadius, up, {1.0f, t}});
    }
    for (int s = 0; s < segments; ++s) {
        const auto a = static_cast<GLuint>(2 * s);
        indices.insert(indices.end(), {a, a + 1, a + 2, a + 2, a + 1, a + 3});
    }
    return Mesh(vertices, indices, GL_TRIANGLES); // drawn with culling disabled
}

Mesh Mesh::makeCircle(int segments) {
    std::vector<Vertex> vertices;
    std::vector<GLuint> indices;
    for (int s = 0; s < segments; ++s) {
        const float angle = glm::two_pi<float>() * static_cast<float>(s) / static_cast<float>(segments);
        vertices.push_back({{std::cos(angle), 0.0f, -std::sin(angle)}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f}});
        indices.push_back(static_cast<GLuint>(s));
    }
    return Mesh(vertices, indices, GL_LINE_LOOP);
}

Mesh Mesh::makePoints(const std::vector<Vertex>& points) {
    std::vector<GLuint> indices(points.size());
    for (std::size_t i = 0; i < points.size(); ++i) indices[i] = static_cast<GLuint>(i);
    return Mesh(points, indices, GL_POINTS);
}
