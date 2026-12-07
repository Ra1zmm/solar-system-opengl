#include "SolarSystem.h"

#include "Config.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;

namespace {

// Thousands of stars on the unit sphere (rendered at infinity, see
// skybox.vert). A share of them is packed around a great circle tilted
// 60 degrees from the ecliptic to suggest the Milky Way band.
std::vector<Vertex> makeStarfield() {
    std::mt19937 rng(cfg::kStarSeed);
    std::uniform_real_distribution<float> uniform(0.0f, 1.0f);
    std::normal_distribution<float> gauss(0.0f, 1.0f);

    const float bandTilt = glm::radians(60.0f);
    const glm::vec3 bandNormal{0.0f, std::cos(bandTilt), std::sin(bandTilt)};
    const glm::vec3 bandU{1.0f, 0.0f, 0.0f}; // orthogonal to bandNormal (x = 0)
    const glm::vec3 bandV = glm::cross(bandNormal, bandU);

    // Rough stellar colour classes, from hot blue-white to cool orange.
    const glm::vec3 palette[] = {{0.70f, 0.80f, 1.00f}, {0.85f, 0.90f, 1.00f}, {1.00f, 1.00f, 1.00f},
                                 {1.00f, 0.95f, 0.80f}, {1.00f, 0.82f, 0.60f}};
    constexpr int paletteSize = static_cast<int>(sizeof(palette) / sizeof(palette[0]));

    std::vector<Vertex> stars;
    stars.reserve(cfg::kStarCount);
    for (int i = 0; i < cfg::kStarCount; ++i) {
        const bool inBand = uniform(rng) < cfg::kMilkyWayFraction;
        glm::vec3 dir;
        if (inBand) {
            const float a = glm::two_pi<float>() * uniform(rng);
            dir = glm::normalize(std::cos(a) * bandU + std::sin(a) * bandV + 0.12f * gauss(rng) * bandNormal);
        } else { // uniform on the sphere: z uniform in [-1, 1], azimuth uniform
            const float z = 2.0f * uniform(rng) - 1.0f;
            const float a = glm::two_pi<float>() * uniform(rng);
            const float r = std::sqrt(1.0f - z * z);
            dir = {r * std::cos(a), z, r * std::sin(a)};
        }
        // Skewed distribution: many faint stars, few bright ones.
        float brightness = std::pow(uniform(rng), 4.0f);
        if (inBand) brightness *= 0.6f;
        const int colorIndex = std::min(static_cast<int>(uniform(rng) * paletteSize), paletteSize - 1);
        const glm::vec3 color = palette[colorIndex] * (0.25f + 0.75f * brightness);
        const float pointSize = 1.0f + 3.0f * brightness;
        const float twinklePhase = glm::two_pi<float>() * uniform(rng);
        stars.push_back({dir, color, {pointSize, twinklePhase}});
    }
    return stars;
}

glm::mat3 normalMatrix(const glm::mat4& model) { return glm::transpose(glm::inverse(glm::mat3(model))); }

} // namespace

SolarSystem::SolarSystem(const fs::path& root)
    : planetShader_(root / "shaders" / "planet.vert", root / "shaders" / "planet.frag"),
      sunShader_(root / "shaders" / "sun.vert", root / "shaders" / "sun.frag"),
      skyboxShader_(root / "shaders" / "skybox.vert", root / "shaders" / "skybox.frag"),
      depthShader_(root / "shaders" / "depth.vert", root / "shaders" / "depth.frag"),
      sphere_(Mesh::makeSphere(cfg::kSphereStacks, cfg::kSphereSectors)),
      orbitCircle_(Mesh::makeCircle(cfg::kOrbitSegments)),
      stars_(Mesh::makePoints(makeStarfield())),
      shadowMap_(cfg::kShadowMapSize, cfg::kShadowNear, cfg::kShadowFar) {
    const fs::path textures = root / "assets" / "textures";
    std::vector<cfg::BodyConfig> configs = cfg::solarSystemBodies();
    bodies_.reserve(configs.size());

    for (std::size_t i = 0; i < configs.size(); ++i) {
        cfg::BodyConfig& c = configs[i];
        if (c.parent >= static_cast<int>(i)) {
            throw std::runtime_error("Config error: '" + c.name + "' is listed before the body it orbits");
        }
        const auto seed = static_cast<unsigned>(i + 1);
        Texture albedo = loadOrGenerate(textures / c.texture, c.style, c.color, seed);

        std::optional<Texture> night;
        if (!c.nightTexture.empty()) {
            night = loadOrGenerate(textures / c.nightTexture, cfg::Procedural::earth_night, c.color, seed);
        }
        std::optional<Planet::Ring> ring;
        if (c.ringOuter > 0.0f) {
            ring = Planet::Ring{Mesh::makeRing(c.ringInner, c.ringOuter, cfg::kRingSegments),
                                loadOrGenerate(textures / c.ringTexture, cfg::Procedural::ring, c.color, seed)};
        }
        bodies_.emplace_back(std::move(c), std::move(albedo), std::move(night), std::move(ring));
    }

    // Place satellites relative to their (already placed) parents.
    for (Planet& body : bodies_) {
        const int parent = body.config().parent;
        body.update(0.0f, false, false, parent >= 0 ? bodies_[static_cast<std::size_t>(parent)].position() : glm::vec3(0.0f));
    }

    // Sampler -> texture unit bindings never change.
    planetShader_.use();
    planetShader_.setInt("uAlbedoMap", 0);
    planetShader_.setInt("uNightMap", 1);
    planetShader_.setInt("uShadowMap", 2);
    sunShader_.use();
    sunShader_.setInt("uTexture", 0);
}

void SolarSystem::update(float dt) {
    realTime_ += dt;
    if (paused_) return; // Space: freezes orbits AND axial rotation

    const float simDt = dt * timeScale_;
    // Bodies are stored parents-first, so a moon sees its planet's new position.
    for (Planet& body : bodies_) {
        const int parent = body.config().parent;
        const glm::vec3 parentPosition =
            parent >= 0 ? bodies_[static_cast<std::size_t>(parent)].position() : glm::vec3(0.0f);
        body.update(simDt, orbitEnabled_, spinEnabled_, parentPosition);
    }
}

float SolarSystem::focusMinDistance(int index) const {
    float minDistance = bodyRadius(index) * cfg::kCameraMinDistanceFactor;
    for (const Planet& body : bodies_) {
        if (body.config().parent == index) {
            minDistance = std::max(minDistance, (body.orbitRadius() + body.radius()) * 1.15f);
        }
    }
    return minDistance;
}

std::vector<glm::vec4> SolarSystem::keepOutSpheres() const {
    std::vector<glm::vec4> spheres;
    spheres.reserve(bodies_.size());
    for (const Planet& body : bodies_) spheres.emplace_back(body.position(), body.radius() * cfg::kKeepOutFactor);
    return spheres;
}

void SolarSystem::changeTimeScale(float factor) {
    timeScale_ = std::clamp(timeScale_ * factor, cfg::kMinTimeScale, cfg::kMaxTimeScale);
}

std::string SolarSystem::statusText() const {
    std::ostringstream text;
    text << "time x" << std::setprecision(3) << timeScale_;
    if (paused_) text << " | PAUSED";
    if (!orbitEnabled_) text << " | orbits off";
    if (!spinEnabled_) text << " | rotation off";
    if (!shadowsEnabled_) text << " | shadows off";
    if (!texturesEnabled_) text << " | flat colours";
    return text.str();
}

// -----------------------------------------------------------------------------
// Rendering
// -----------------------------------------------------------------------------
void SolarSystem::render(const Camera& camera, int framebufferWidth, int framebufferHeight) {
    if (shadowsEnabled_) renderShadowPass();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, framebufferWidth, framebufferHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Aspect ratio comes from the *current* framebuffer, so resizing never stretches.
    const float aspect = static_cast<float>(framebufferWidth) / static_cast<float>(framebufferHeight);
    const glm::mat4 view = camera.viewMatrix();
    const glm::mat4 projection = camera.projectionMatrix(aspect);
    const glm::vec3 eye = camera.position();

    renderStars(view, projection);
    renderSun(view, projection, eye);
    if (orbitPathsVisible_) renderOrbitPaths(view, projection);
    renderPlanets(view, projection, eye);
    renderRings(view, projection, eye); // transparent: last
}

void SolarSystem::renderShadowPass() {
    const glm::vec3 lightPosition = bodies_[cfg::kSunIndex].position();
    const auto faces = shadowMap_.faceMatrices(lightPosition);

    depthShader_.use();
    depthShader_.setVec3("uLightPos", lightPosition);
    depthShader_.setFloat("uFarPlane", shadowMap_.farPlane());

    // Render back faces only: the stored depth is the far side of each
    // occluder, so a sphere's lit side can never shadow itself (no acne).
    glCullFace(GL_FRONT);
    for (int face = 0; face < 6; ++face) {
        shadowMap_.beginFace(face);
        depthShader_.setMat4("uLightSpace", faces[static_cast<std::size_t>(face)]);
        for (const Planet& body : bodies_) {
            if (body.config().isStar) continue; // the light source casts no shadow
            depthShader_.setMat4("uModel", body.modelMatrix());
            sphere_.draw();
        }
    }
    glCullFace(GL_BACK);
}

void SolarSystem::renderStars(const glm::mat4& view, const glm::mat4& projection) {
    glDepthMask(GL_FALSE); // background: never occludes anything
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE); // additive glow
    skyboxShader_.use();
    // Drop the translation: stars stay at infinity whatever the camera position.
    skyboxShader_.setMat4("uView", glm::mat4(glm::mat3(view)));
    skyboxShader_.setMat4("uProjection", projection);
    skyboxShader_.setFloat("uTime", realTime_);
    stars_.draw();
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}

void SolarSystem::renderSun(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye) {
    const Planet& sun = bodies_[cfg::kSunIndex];
    sunShader_.use();
    sunShader_.setMat4("uView", view);
    sunShader_.setMat4("uProjection", projection);
    sunShader_.setMat4("uModel", sun.modelMatrix());
    sunShader_.setVec3("uViewPos", eye);
    sunShader_.setBool("uTextured", texturesEnabled_);
    sunShader_.setBool("uLimbDarkening", true);
    sunShader_.setVec3("uColor", sun.config().color);
    sunShader_.setFloat("uIntensity", cfg::kSunEmissiveIntensity);
    sun.albedo().bind(0);
    sphere_.draw();
}

void SolarSystem::renderOrbitPaths(const glm::mat4& view, const glm::mat4& projection) {
    sunShader_.use(); // unlit colour is all an orbit line needs
    sunShader_.setMat4("uView", view);
    sunShader_.setMat4("uProjection", projection);
    sunShader_.setBool("uTextured", false);
    sunShader_.setBool("uLimbDarkening", false);
    sunShader_.setFloat("uIntensity", cfg::kOrbitPathBrightness);
    for (const Planet& body : bodies_) {
        if (body.orbitRadius() <= 0.0f) continue;
        sunShader_.setMat4("uModel", body.orbitPathMatrix());
        sunShader_.setVec3("uColor", body.config().color);
        orbitCircle_.draw();
    }
}

void SolarSystem::setPlanetFrameUniforms(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye) {
    planetShader_.use();
    planetShader_.setMat4("uView", view);
    planetShader_.setMat4("uProjection", projection);
    planetShader_.setVec3("uViewPos", eye);
    planetShader_.setVec3("uLightPos", bodies_[cfg::kSunIndex].position());
    planetShader_.setVec3("uLightColor", cfg::kSunLightColor);
    planetShader_.setVec3("uAttenuation", cfg::kLightAttenuation);
    planetShader_.setBool("uShadowsEnabled", shadowsEnabled_);
    planetShader_.setFloat("uShadowFar", shadowMap_.farPlane());
    planetShader_.setFloat("uShadowBias", cfg::kShadowBias);
    planetShader_.setBool("uUseTexture", texturesEnabled_);
    shadowMap_.bindTexture(2);
}

void SolarSystem::renderPlanets(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye) {
    setPlanetFrameUniforms(view, projection, eye);
    planetShader_.setBool("uIsRing", false);
    for (const Planet& body : bodies_) {
        if (body.config().isStar) continue;
        const cfg::BodyConfig& c = body.config();
        const glm::mat4 model = body.modelMatrix();
        planetShader_.setMat4("uModel", model);
        planetShader_.setMat3("uNormalMatrix", normalMatrix(model));
        planetShader_.setFloat("uMaterial.ambient", c.material.ambient);
        planetShader_.setFloat("uMaterial.diffuse", c.material.diffuse);
        planetShader_.setFloat("uMaterial.specular", c.material.specular);
        planetShader_.setFloat("uMaterial.shininess", c.material.shininess);
        planetShader_.setVec3("uColor", c.color);
        planetShader_.setVec3("uAtmosphere", c.atmosphere);
        planetShader_.setBool("uOceanSpecular", c.oceanSpecular);
        body.albedo().bind(0);
        const Texture* night = body.night();
        planetShader_.setBool("uHasNightMap", night != nullptr);
        if (night != nullptr) night->bind(1);
        sphere_.draw();
    }
}

void SolarSystem::renderRings(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& eye) {
    setPlanetFrameUniforms(view, projection, eye);
    planetShader_.setBool("uIsRing", true);
    planetShader_.setVec3("uAtmosphere", glm::vec3(0.0f));
    planetShader_.setBool("uOceanSpecular", false);
    planetShader_.setBool("uHasNightMap", false);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE); // visible from above and below
    glDepthMask(GL_FALSE);   // still depth-tested against the opaque planet
    for (const Planet& body : bodies_) {
        const Planet::Ring* ring = body.ring();
        if (ring == nullptr) continue;
        const glm::mat4 model = body.ringMatrix();
        planetShader_.setMat4("uModel", model);
        planetShader_.setMat3("uNormalMatrix", normalMatrix(model));
        planetShader_.setFloat("uMaterial.ambient", body.config().material.ambient);
        planetShader_.setFloat("uMaterial.diffuse", 1.0f);
        planetShader_.setFloat("uMaterial.specular", 0.0f);
        planetShader_.setFloat("uMaterial.shininess", 1.0f);
        planetShader_.setVec3("uColor", body.config().color);
        ring->texture.bind(0);
        ring->mesh.draw();
    }
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
}
