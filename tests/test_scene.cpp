// Self-test for the scene maths (no window / GL context needed).
// Build target: SolarSystemTests  -  run with `ctest` or directly.

#include "Camera.h"
#include "Config.h"
#include "Planet.h"
#include "Texture.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    std::printf("%s %s\n", condition ? "ok  " : "FAIL", what);
    if (!condition) ++failures;
}

bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

} // namespace

int main() {
    const std::vector<cfg::BodyConfig> bodies = cfg::solarSystemBodies();

    // 1. Time scaling anchors: one Earth year == kEarthYearSeconds.
    check(near(cfg::visualOrbitPeriodSeconds(bodies[cfg::kEarthIndex]), cfg::kEarthYearSeconds),
          "Earth's visual year equals kEarthYearSeconds");

    // 2. Ordering of real data is preserved by the non-linear scaling laws.
    bool ordered = true;
    for (int i = 2; i <= 8; ++i) {
        ordered = ordered && cfg::visualOrbitRadius(bodies[i]) > cfg::visualOrbitRadius(bodies[i - 1]) &&
                  cfg::visualOrbitPeriodSeconds(bodies[i]) > cfg::visualOrbitPeriodSeconds(bodies[i - 1]);
    }
    check(ordered, "orbit radii and periods increase from Mercury to Neptune");
    check(cfg::visualRadius(bodies[5]) > cfg::visualRadius(bodies[6]) &&
              cfg::visualRadius(bodies[6]) > cfg::visualRadius(bodies[3]),
          "size order kept (Jupiter > Saturn > Earth)");

    // 3. No two orbits overlap: each planet sweeps an annulus
    //    [orbit - extent, orbit + extent], extent including rings and moons.
    std::vector<float> extent(bodies.size(), 0.0f);
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        extent[i] = cfg::visualRadius(bodies[i]) * std::max(1.0f, bodies[i].ringOuter);
    }
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        const int parent = bodies[i].parent;
        if (parent > 0) {
            const float moonReach = cfg::visualOrbitRadius(bodies[i]) + cfg::visualRadius(bodies[i]);
            extent[static_cast<std::size_t>(parent)] = std::max(extent[static_cast<std::size_t>(parent)], moonReach);
        }
    }
    bool separated = cfg::visualOrbitRadius(bodies[1]) - extent[1] > cfg::kSunVisualRadius;
    for (int i = 2; i <= 8; ++i) {
        separated = separated && cfg::visualOrbitRadius(bodies[i - 1]) + extent[static_cast<std::size_t>(i - 1)] <
                                     cfg::visualOrbitRadius(bodies[i]) - extent[static_cast<std::size_t>(i)];
    }
    check(separated, "no body (with rings / moons) can collide with the Sun or a neighbour");

    const float moonGap = cfg::kMoonVisualDistance - cfg::visualRadius(bodies[cfg::kEarthIndex]) -
                          cfg::visualRadius(bodies[cfg::kMoonIndex]);
    check(moonGap > 0.0f, "Moon orbit clears Earth's surface");

    check(cfg::visualOrbitRadius(bodies[8]) + extent[8] < cfg::kShadowFar, "shadow far plane covers Neptune");

    // 4. Orbital pivot == translation by the rotated radius, with no net rotation.
    const glm::vec3 parent{1.0f, 2.0f, 3.0f};
    const float angle = 0.7f;
    const glm::mat4 pivot = orbitPivot(parent, angle, 10.0f);
    const glm::vec3 expected =
        parent + glm::vec3(glm::rotate(glm::mat4(1.0f), angle, glm::vec3(0, 1, 0)) * glm::vec4(10, 0, 0, 1));
    const glm::vec3 got{pivot[3]};
    check(near(got.x, expected.x) && near(got.y, expected.y) && near(got.z, expected.z),
          "orbitPivot translation = parent + Ry(angle) * (r, 0, 0)");
    const glm::mat3 rotation{pivot};
    bool identity = true;
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r) identity = identity && near(rotation[c][r], c == r ? 1.0f : 0.0f);
    check(identity, "orbitPivot leaves orientation unchanged (axial tilt fixed in space)");

    // 5. Camera can never enter the Sun.
    const float keepOut = cfg::kSunVisualRadius * cfg::kKeepOutFactor;
    const std::vector<glm::vec4> sunKeepOut{glm::vec4(0.0f, 0.0f, 0.0f, keepOut)};
    {
        // Focus Mercury and look at it from the far side of the Sun, at a
        // distance that would put the eye exactly at the Sun's centre.
        const float mercuryOrbit = cfg::visualOrbitRadius(bodies[1]);
        const glm::vec3 mercury{mercuryOrbit, 0.0f, 0.0f};
        Camera camera;
        camera.focusOn(mercury, cfg::visualRadius(bodies[1]) * cfg::kCameraMinDistanceFactor, mercuryOrbit);
        camera.setView(180.0f, 0.0f, mercuryOrbit);
        camera.snap();
        camera.update(0.0f, mercury, sunKeepOut);
        check(glm::length(camera.position()) >= keepOut - 1e-3f, "eye pushed out of the Sun's keep-out sphere");
    }
    {
        Camera camera; // default: centred on the Sun
        camera.zoom(1e-6f);
        camera.snap();
        camera.update(0.0f, glm::vec3(0.0f));
        check(camera.distance() - cfg::kSunVisualRadius > cfg::kNearPlane,
              "max zoom on the Sun keeps the surface beyond the near plane");
        camera.zoom(1e9f);
        camera.snap();
        camera.update(0.0f, glm::vec3(0.0f));
        check(camera.distance() + cfg::visualOrbitRadius(bodies[8]) < cfg::kFarPlane,
              "min zoom keeps Neptune inside the far plane");
    }

    // 6. Procedural fallback produces a full opaque image.
    const auto pixels = generateProceduralPixels(cfg::Procedural::earth, bodies[3].color, 1u, 64, 32);
    bool opaque = pixels.size() == 64u * 32u * 4u;
    for (std::size_t i = 3; opaque && i < pixels.size(); i += 4) opaque = pixels[i] == 255;
    check(opaque, "procedural texture is 64x32 RGBA and opaque");

    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
