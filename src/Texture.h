#pragma once

#include "Config.h"

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

// RAII owner of a 2D OpenGL texture (mipmapped, S repeat / T clamp). Move-only.
class Texture {
public:
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;

    // srgb: colour data stored in sRGB space (decoded to linear when sampled).
    static std::optional<Texture> fromFile(const std::filesystem::path& path, bool srgb);
    static Texture fromPixels(int width, int height, const std::vector<std::uint8_t>& rgba, bool srgb);

    void bind(int unit) const;

private:
    explicit Texture(GLuint id) : id_(id) {}

    GLuint id_ = 0;
};

// CPU-side procedural RGBA8 generator (no GL needed). Used when an image file
// is missing, so the program always runs with textured planets.
std::vector<std::uint8_t> generateProceduralPixels(cfg::Procedural style, const glm::vec3& color,
                                                   unsigned seed, int width, int height);

// Load `file` if it exists and decodes, otherwise generate the procedural style.
Texture loadOrGenerate(const std::filesystem::path& file, cfg::Procedural style,
                       const glm::vec3& color, unsigned seed);
