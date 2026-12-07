#pragma once
// =============================================================================
//  Config.h - ALL tunable constants of the simulation live in this file:
//  window, camera limits, projection planes, time and size scaling laws,
//  lighting, shadows, and the table of celestial bodies (real data + looks).
// =============================================================================

#include <glm/glm.hpp>

#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace cfg {

// ---- Window -----------------------------------------------------------------
inline constexpr int kWindowWidth = 1280;
inline constexpr int kWindowHeight = 720;
inline constexpr int kMsaaSamples = 4;
inline constexpr const char* kWindowTitle = "Solar System - OpenGL 3.3";

// ---- Projection -------------------------------------------------------------
inline constexpr float kFovYDegrees = 45.0f;
// The closest the eye can get to any surface is ~0.9 units (Mercury focus,
// see kCameraMinDistanceFactor), so a 0.1 near plane never cuts geometry.
inline constexpr float kNearPlane = 0.1f;
// Must exceed max camera distance (450) + outermost orbit (~134).
inline constexpr float kFarPlane = 2000.0f;

// ---- Orbit camera -----------------------------------------------------------
inline constexpr float kCameraDefaultYaw = -62.0f;      // degrees
inline constexpr float kCameraDefaultPitch = 30.0f;     // degrees
inline constexpr float kCameraDefaultDistance = 250.0f; // scene units
inline constexpr float kCameraMaxDistance = 450.0f;
inline constexpr float kCameraMinDistanceFactor = 2.5f;   // min distance = body radius * factor
inline constexpr float kCameraFocusDistanceFactor = 6.0f; // distance used when focusing a body
inline constexpr float kCameraPitchLimit = 89.0f;         // avoids lookAt flip at the poles
inline constexpr float kCameraSmoothing = 8.0f;           // exponential smoothing rate (1/s)
inline constexpr float kMouseSensitivity = 0.25f;         // degrees per pixel
inline constexpr float kKeyOrbitSpeed = 70.0f;            // degrees per second
inline constexpr float kKeyZoomSpeed = 2.0f;              // distance factor per second
inline constexpr float kScrollZoomStep = 1.12f;           // distance factor per wheel notch
inline constexpr float kKeepOutFactor = 1.6f;             // eye stays >= radius * factor from every body

// ---- Time scaling -----------------------------------------------------------
// Real periods are compressed with a power law so that every planet visibly
// moves while the ordering (and ratios, compressed) of real periods is kept:
//   T_visual = T_ref_visual * (T_real / T_ref_real) ^ kTimeExponent
inline constexpr float kEarthYearDays = 365.256f;
inline constexpr float kEarthDayHours = 23.934f;
inline constexpr float kEarthYearSeconds = 40.0f; // one visual Earth orbit
inline constexpr float kEarthDaySeconds = 5.0f;   // one visual Earth spin
inline constexpr float kTimeExponent = 0.5f;
inline constexpr float kMinTimeScale = 0.125f;
inline constexpr float kMaxTimeScale = 16.0f;
inline constexpr float kMaxFrameDelta = 0.1f; // clamp dt after stalls (window drag...)

// ---- Size / distance scaling ------------------------------------------------
//   r_visual = kEarthVisualRadius * (r_km / 6371) ^ kRadiusExponent
//   d_visual = kOrbitScale * (a_AU) ^ kOrbitExponent
inline constexpr float kEarthRadiusKm = 6371.0f;
inline constexpr float kEarthVisualRadius = 1.0f;
inline constexpr float kRadiusExponent = 0.5f;
inline constexpr float kSunVisualRadius = 5.0f; // the law would give 10.5: too big
inline constexpr float kOrbitScale = 24.0f;
inline constexpr float kOrbitExponent = 0.5f;
inline constexpr float kMoonVisualDistance = 2.0f; // the law would put the Moon inside Earth

// ---- Lighting ---------------------------------------------------------------
inline const glm::vec3 kSunLightColor{1.0f, 0.96f, 0.90f};
// 1 / (c + l*d + q*d^2): mild on purpose, a physical 1/d^2 would leave
// Neptune black at these compressed distances.
inline const glm::vec3 kLightAttenuation{1.0f, 0.0025f, 0.00002f};
inline constexpr float kSunEmissiveIntensity = 1.35f;
inline constexpr float kOrbitPathBrightness = 0.45f;

// ---- Shadows (omnidirectional cube shadow map at the Sun) -------------------
inline constexpr int kShadowMapSize = 2048;  // per cube face (texel ~ distance / 1024)
inline constexpr float kShadowNear = 1.0f;   // inside the Sun: nothing is closer
inline constexpr float kShadowFar = 160.0f;  // beyond Neptune's orbit (~132)
inline constexpr float kShadowBias = 0.04f;  // world units, see planet.frag

// ---- Geometry ---------------------------------------------------------------
inline constexpr int kSphereStacks = 64;
inline constexpr int kSphereSectors = 128;
inline constexpr int kRingSegments = 128;
inline constexpr int kOrbitSegments = 256;

// ---- Starfield --------------------------------------------------------------
inline constexpr int kStarCount = 9000;
inline constexpr float kMilkyWayFraction = 0.4f; // share of stars packed in a band
inline constexpr unsigned kStarSeed = 1337u;

// ---- Procedural texture fallback --------------------------------------------
inline constexpr int kProceduralWidth = 512;
inline constexpr int kProceduralHeight = 256;

// =============================================================================
//  Celestial bodies
// =============================================================================
enum class Procedural { rocky, earth, earth_night, clouds, banded, ice_giant, sun, ring };

// Blinn-Phong material coefficients.
struct Material {
    float ambient;
    float diffuse;
    float specular;
    float shininess;
};

struct BodyConfig {
    std::string name;
    int parent = -1;           // index of the body it orbits (-1: fixed at the origin)
    float radiusKm = 0.0f;     // real mean radius
    float orbitAU = 0.0f;      // real semi-major axis
    float orbitDays = 0.0f;    // real sidereal orbital period
    // Real sidereal rotation period, always positive. Retrograde spin (Venus,
    // Uranus) is expressed by an axial tilt > 90 degrees (IAU convention).
    float rotationHours = 0.0f;
    float axialTiltDeg = 0.0f;
    float startAngleDeg = 0.0f; // orbital phase at t = 0
    glm::vec3 color{1.0f};      // flat colour mode, procedural palette, orbit path
    Procedural style = Procedural::rocky;
    std::string texture;        // file in assets/textures; procedural if missing
    Material material{0.02f, 1.0f, 0.1f, 16.0f};

    // Optional extras
    float radiusOverride = 0.0f; // > 0: visual radius instead of the scaling law
    float orbitOverride = 0.0f;  // > 0: visual orbit radius instead of the law
    std::string nightTexture;    // emissive night-side map (Earth city lights)
    std::string ringTexture;
    float ringInner = 0.0f;      // ring radii in planet radii (0 = no ring)
    float ringOuter = 0.0f;
    glm::vec3 atmosphere{0.0f};  // rim-light colour, black = no atmosphere
    bool isStar = false;
    bool tidallyLocked = false;  // spin locked to the orbit (Moon)
    bool oceanSpecular = false;  // restrict highlights to water (Earth)
};

inline constexpr int kSunIndex = 0;
inline constexpr int kEarthIndex = 3;
inline constexpr int kMoonIndex = 9;

inline float visualRadius(const BodyConfig& b) {
    if (b.radiusOverride > 0.0f) return b.radiusOverride;
    return kEarthVisualRadius * std::pow(b.radiusKm / kEarthRadiusKm, kRadiusExponent);
}

inline float visualOrbitRadius(const BodyConfig& b) {
    if (b.orbitOverride > 0.0f) return b.orbitOverride;
    return b.orbitAU > 0.0f ? kOrbitScale * std::pow(b.orbitAU, kOrbitExponent) : 0.0f;
}

// Seconds of animation for one full orbit (0 = does not orbit).
inline float visualOrbitPeriodSeconds(const BodyConfig& b) {
    if (b.orbitDays <= 0.0f) return 0.0f;
    return kEarthYearSeconds * std::pow(b.orbitDays / kEarthYearDays, kTimeExponent);
}

// Seconds of animation for one full turn on its axis (0 = does not spin).
inline float visualSpinPeriodSeconds(const BodyConfig& b) {
    if (b.rotationHours <= 0.0f) return 0.0f;
    return kEarthDaySeconds * std::pow(b.rotationHours / kEarthDayHours, kTimeExponent);
}

inline BodyConfig makeBody(std::string name, int parent, float radiusKm, float orbitAU,
                           float orbitDays, float rotationHours, float axialTiltDeg,
                           float startAngleDeg, glm::vec3 color, Procedural style,
                           std::string texture, Material material) {
    BodyConfig b;
    b.name = std::move(name);
    b.parent = parent;
    b.radiusKm = radiusKm;
    b.orbitAU = orbitAU;
    b.orbitDays = orbitDays;
    b.rotationHours = rotationHours;
    b.axialTiltDeg = axialTiltDeg;
    b.startAngleDeg = startAngleDeg;
    b.color = color;
    b.style = style;
    b.texture = std::move(texture);
    b.material = material;
    return b;
}

// Index in this vector == number key used to focus the camera on the body.
// Real data: NASA planetary fact sheets. Textures: Solar System Scope (CC BY 4.0).
inline std::vector<BodyConfig> solarSystemBodies() {
    using P = Procedural;
    std::vector<BodyConfig> bodies;
    bodies.reserve(10);

    //                    name       parent radius km   AU      days      hours   tilt    start  colour                        style           texture                    material {amb, diff, spec, shin}
    BodyConfig sun = makeBody("Sun",     -1, 696340.0f, 0.0f,   0.0f,     609.12f, 7.25f,  0.0f,  {1.00f, 0.82f, 0.45f}, P::sun,       "2k_sun.jpg",              {1.0f, 0.0f, 0.0f, 1.0f});
    sun.radiusOverride = kSunVisualRadius;
    sun.isStar = true;
    bodies.push_back(sun);

    BodyConfig mercury = makeBody("Mercury", 0, 2439.7f, 0.387f, 87.969f, 1407.6f, 0.034f, 20.0f,  {0.60f, 0.58f, 0.55f}, P::rocky,     "2k_mercury.jpg",          {0.02f, 1.0f, 0.05f, 8.0f});
    bodies.push_back(mercury);

    BodyConfig venus = makeBody("Venus",     0, 6051.8f, 0.723f, 224.701f, 5832.5f, 177.36f, 140.0f, {0.90f, 0.80f, 0.55f}, P::clouds,   "2k_venus_atmosphere.jpg", {0.02f, 1.0f, 0.15f, 16.0f});
    venus.atmosphere = {0.95f, 0.80f, 0.50f};
    bodies.push_back(venus);

    BodyConfig earth = makeBody("Earth",     0, 6371.0f, 1.000f, 365.256f, 23.934f, 23.44f, 250.0f, {0.25f, 0.45f, 0.80f}, P::earth,    "2k_earth_daymap.jpg",     {0.015f, 1.0f, 0.6f, 48.0f});
    earth.nightTexture = "2k_earth_nightmap.jpg";
    earth.atmosphere = {0.35f, 0.60f, 1.00f};
    earth.oceanSpecular = true;
    bodies.push_back(earth);

    BodyConfig mars = makeBody("Mars",       0, 3389.5f, 1.524f, 686.980f, 24.623f, 25.19f, 75.0f,  {0.80f, 0.40f, 0.22f}, P::rocky,     "2k_mars.jpg",             {0.02f, 1.0f, 0.08f, 12.0f});
    mars.atmosphere = {0.80f, 0.50f, 0.35f};
    bodies.push_back(mars);

    BodyConfig jupiter = makeBody("Jupiter", 0, 69911.0f, 5.203f, 4332.59f, 9.925f, 3.13f, 310.0f, {0.85f, 0.72f, 0.55f}, P::banded,    "2k_jupiter.jpg",          {0.02f, 1.0f, 0.10f, 16.0f});
    bodies.push_back(jupiter);

    BodyConfig saturn = makeBody("Saturn",   0, 58232.0f, 9.537f, 10759.22f, 10.656f, 26.73f, 200.0f, {0.90f, 0.82f, 0.60f}, P::banded,  "2k_saturn.jpg",           {0.02f, 1.0f, 0.10f, 16.0f});
    saturn.ringTexture = "2k_saturn_ring_alpha.png";
    saturn.ringInner = 1.2f;
    saturn.ringOuter = 2.3f;
    bodies.push_back(saturn);

    BodyConfig uranus = makeBody("Uranus",   0, 25362.0f, 19.191f, 30688.5f, 17.24f, 97.77f, 30.0f, {0.60f, 0.85f, 0.90f}, P::ice_giant, "2k_uranus.jpg",           {0.03f, 1.0f, 0.25f, 32.0f});
    uranus.atmosphere = {0.50f, 0.85f, 0.90f};
    bodies.push_back(uranus);

    BodyConfig neptune = makeBody("Neptune", 0, 24622.0f, 30.07f, 60182.0f, 16.11f, 28.32f, 120.0f, {0.30f, 0.45f, 0.95f}, P::ice_giant, "2k_neptune.jpg",         {0.03f, 1.0f, 0.25f, 32.0f});
    neptune.atmosphere = {0.35f, 0.50f, 1.00f};
    bodies.push_back(neptune);

    // Moon: orbits Earth in the ecliptic plane (real inclination 5.1 deg is
    // dropped, so eclipses happen every lunar orbit: good for showing shadows).
    BodyConfig moon = makeBody("Moon", kEarthIndex, 1737.4f, 0.0f, 27.322f, 0.0f, 1.54f, 0.0f, {0.70f, 0.70f, 0.70f}, P::rocky,       "2k_moon.jpg",             {0.02f, 1.0f, 0.03f, 8.0f});
    moon.orbitOverride = kMoonVisualDistance;
    moon.tidallyLocked = true;
    bodies.push_back(moon);

    return bodies;
}

} // namespace cfg
