#include "Texture.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>

// -----------------------------------------------------------------------------
// GL texture object
// -----------------------------------------------------------------------------
Texture::~Texture() {
    if (id_ != 0) glDeleteTextures(1, &id_);
}

Texture::Texture(Texture&& other) noexcept : id_(std::exchange(other.id_, 0)) {}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        if (id_ != 0) glDeleteTextures(1, &id_);
        id_ = std::exchange(other.id_, 0);
    }
    return *this;
}

Texture Texture::fromPixels(int width, int height, const std::vector<std::uint8_t>& rgba, bool srgb) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, width, height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    // Longitude wraps around the sphere (no seam with linear filtering);
    // latitude stops at the poles.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return Texture(id);
}

std::optional<Texture> Texture::fromFile(const std::filesystem::path& path, bool srgb) {
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* data = stbi_load(path.string().c_str(), &width, &height, &channels, STBI_rgb_alpha);
    if (data == nullptr) return std::nullopt;
    const std::vector<std::uint8_t> pixels(data, data + static_cast<std::size_t>(width) * height * 4);
    stbi_image_free(data);
    return fromPixels(width, height, pixels, srgb);
}

void Texture::bind(int unit) const {
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    glBindTexture(GL_TEXTURE_2D, id_);
}

// -----------------------------------------------------------------------------
// Procedural generation: 3D value noise sampled on the unit sphere, so the
// textures have no seam and no pole pinching artefacts in the noise itself.
// -----------------------------------------------------------------------------
namespace {

std::uint32_t hash3(std::int32_t x, std::int32_t y, std::int32_t z, std::uint32_t seed) {
    std::uint32_t h = seed * 0x9E3779B9u;
    h ^= static_cast<std::uint32_t>(x) * 0x85EBCA6Bu;
    h = (h << 13) | (h >> 19);
    h ^= static_cast<std::uint32_t>(y) * 0xC2B2AE35u;
    h = (h << 13) | (h >> 19);
    h ^= static_cast<std::uint32_t>(z) * 0x27D4EB2Fu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

float lattice(std::int32_t x, std::int32_t y, std::int32_t z, std::uint32_t seed) {
    return static_cast<float>(hash3(x, y, z, seed) & 0xFFFFFFu) / static_cast<float>(0xFFFFFF);
}

// Trilinear interpolation of random lattice values with a smoothstep fade.
float valueNoise(const glm::vec3& p, std::uint32_t seed) {
    const glm::vec3 cell = glm::floor(p);
    const glm::vec3 f = p - cell;
    const glm::vec3 w = f * f * (3.0f - 2.0f * f);
    const auto x = static_cast<std::int32_t>(cell.x);
    const auto y = static_cast<std::int32_t>(cell.y);
    const auto z = static_cast<std::int32_t>(cell.z);

    const float x00 = glm::mix(lattice(x, y, z, seed), lattice(x + 1, y, z, seed), w.x);
    const float x10 = glm::mix(lattice(x, y + 1, z, seed), lattice(x + 1, y + 1, z, seed), w.x);
    const float x01 = glm::mix(lattice(x, y, z + 1, seed), lattice(x + 1, y, z + 1, seed), w.x);
    const float x11 = glm::mix(lattice(x, y + 1, z + 1, seed), lattice(x + 1, y + 1, z + 1, seed), w.x);
    return glm::mix(glm::mix(x00, x10, w.y), glm::mix(x01, x11, w.y), w.z);
}

// Fractal Brownian motion in [0, 1].
float fbm(glm::vec3 p, int octaves, std::uint32_t seed) {
    float sum = 0.0f;
    float amplitude = 0.5f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * valueNoise(p, seed + static_cast<std::uint32_t>(i) * 101u);
        norm += amplitude;
        amplitude *= 0.5f;
        p *= 2.03f;
    }
    return sum / norm;
}

float smooth(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Shared by the Earth day and night maps so city lights sit on land.
float earthHeight(const glm::vec3& dir, std::uint32_t seed) { return fbm(dir * 2.2f, 6, seed); }
constexpr float kSeaLevel = 0.53f;

glm::vec4 shadeSphere(cfg::Procedural style, const glm::vec3& dir, const glm::vec3& color,
                      std::uint32_t seed) {
    using P = cfg::Procedural;
    switch (style) {
    case P::sun: {
        const float n = fbm(dir * 8.0f, 5, seed);
        return {glm::mix(color * 0.8f, glm::vec3(1.0f, 0.95f, 0.7f), n), 1.0f};
    }
    case P::earth: {
        const float h = earthHeight(dir, seed);
        const float detail = fbm(dir * 9.0f, 4, seed + 7u);
        glm::vec3 c;
        if (h < kSeaLevel) {
            c = glm::mix(glm::vec3(0.02f, 0.07f, 0.22f), glm::vec3(0.06f, 0.25f, 0.45f),
                         smooth(0.40f, kSeaLevel, h));
        } else {
            c = glm::mix(glm::vec3(0.16f, 0.33f, 0.11f), glm::vec3(0.55f, 0.45f, 0.28f),
                         smooth(0.55f, 0.68f, h + 0.15f * (detail - 0.5f)));
        }
        if (std::abs(dir.y) + 0.15f * (detail - 0.5f) > 0.82f) c = glm::vec3(0.92f, 0.95f, 0.98f);
        return {c, 1.0f};
    }
    case P::earth_night: {
        const float h = earthHeight(dir, seed);
        const bool land = h >= kSeaLevel && std::abs(dir.y) < 0.75f;
        const float cities = smooth(0.62f, 0.78f, fbm(dir * 24.0f, 3, seed + 99u));
        return {land ? glm::vec3(1.0f, 0.78f, 0.42f) * cities : glm::vec3(0.0f), 1.0f};
    }
    case P::clouds: {
        const float warp = fbm(dir * 3.0f, 3, seed + 3u);
        const float n = fbm(glm::vec3(dir.x * 2.0f, dir.y * 6.0f + warp * 2.0f, dir.z * 2.0f), 5, seed);
        return {color * (0.75f + 0.35f * n), 1.0f};
    }
    case P::banded: {
        const float warp = fbm(dir * 3.0f, 4, seed);
        const float band = 0.5f + 0.5f * std::sin(dir.y * 18.0f + warp * 6.0f);
        const glm::vec3 dark = color * glm::vec3(0.75f, 0.62f, 0.50f);
        const float grain = 0.9f + 0.2f * fbm(dir * 10.0f, 3, seed + 5u);
        return {glm::mix(dark, color * 1.1f, band) * grain, 1.0f};
    }
    case P::ice_giant: {
        const float band = std::sin(dir.y * 8.0f + 2.0f * fbm(dir * 2.0f, 3, seed));
        return {color * (0.92f + 0.08f * band), 1.0f};
    }
    case P::rocky:
    case P::ring: // ring is generated separately, keep the compiler happy
    default: {
        const float n = fbm(dir * 6.0f, 6, seed);
        const float maria = smooth(0.50f, 0.60f, fbm(dir * 1.5f + 7.0f, 3, seed + 11u));
        return {color * (0.55f + 0.7f * n) * glm::mix(1.0f, 0.7f, maria), 1.0f};
    }
    }
}

// Rings: u = radial position (0 inner edge .. 1 outer edge).
glm::vec4 shadeRing(float u, const glm::vec3& color, std::uint32_t seed) {
    const float n = fbm(glm::vec3(u * 40.0f, 0.5f, 0.5f), 4, seed);
    float alpha = smooth(0.30f, 0.60f, n) * smooth(0.0f, 0.05f, u) * smooth(1.0f, 0.95f, u);
    alpha *= smooth(0.0f, 0.03f, std::abs(u - 0.62f)); // Cassini-like division
    return {color * (0.8f + 0.3f * n), 0.25f + 0.7f * alpha};
}

std::uint8_t toByte(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

} // namespace

std::vector<std::uint8_t> generateProceduralPixels(cfg::Procedural style, const glm::vec3& color,
                                                   unsigned seed, int width, int height) {
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y) {
        const float phi = glm::pi<float>() * (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
        for (int x = 0; x < width; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
            const float theta = glm::two_pi<float>() * u;
            // Same parameterisation as Mesh::makeSphere.
            const glm::vec3 dir{std::sin(phi) * std::cos(theta), std::cos(phi), -std::sin(phi) * std::sin(theta)};
            const glm::vec4 c = style == cfg::Procedural::ring ? shadeRing(u, color, seed)
                                                               : shadeSphere(style, dir, color, seed);
            const std::size_t i = (static_cast<std::size_t>(y) * width + x) * 4;
            pixels[i + 0] = toByte(c.r);
            pixels[i + 1] = toByte(c.g);
            pixels[i + 2] = toByte(c.b);
            pixels[i + 3] = toByte(c.a);
        }
    }
    return pixels;
}

Texture loadOrGenerate(const std::filesystem::path& file, cfg::Procedural style,
                       const glm::vec3& color, unsigned seed) {
    if (std::filesystem::is_regular_file(file)) {
        if (auto texture = Texture::fromFile(file, true)) return std::move(*texture);
        std::cerr << "[texture] cannot decode " << file.string() << ", using procedural fallback\n";
    } else {
        std::cerr << "[texture] missing " << file.string() << ", using procedural fallback\n";
    }
    const int height = style == cfg::Procedural::ring ? 4 : cfg::kProceduralHeight;
    const auto pixels = generateProceduralPixels(style, color, seed, cfg::kProceduralWidth, height);
    return Texture::fromPixels(cfg::kProceduralWidth, height, pixels, true);
}
