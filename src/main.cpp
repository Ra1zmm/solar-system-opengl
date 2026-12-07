// Solar System - C++17 / OpenGL 3.3 core
// Entry point: window + context creation, input handling, main loop.

#include <glad/glad.h> // must precede GLFW (it provides the GL headers)
#include <GLFW/glfw3.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include "Camera.h"
#include "Config.h"
#include "SolarSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef SOLAR_RESOURCE_DIR
#define SOLAR_RESOURCE_DIR "."
#endif

namespace {

namespace fs = std::filesystem;

// ---- Command line (used for headless screenshots in the report) -------------
struct Options {
    std::string screenshotPath; // render one frame, save it as PNG and exit
    int focus = cfg::kSunIndex;
    std::optional<float> yaw;
    std::optional<float> pitch;
    std::optional<float> distance;
    float advanceSeconds = 0.0f; // simulated time before the screenshot
    bool noShadows = false;
    bool noOrbits = false;
    bool flat = false;
};

void printUsage() {
    std::cout << "Usage: SolarSystem [--screenshot file.png] [--focus 0-9] [--yaw deg] [--pitch deg]\n"
                 "                   [--distance d] [--advance seconds] [--no-shadows] [--no-orbits] [--flat]\n";
}

Options parseOptions(int argc, char** argv) {
    Options options;
    const std::vector<std::string> args(argv + 1, argv + argc);
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        auto value = [&]() -> const std::string& {
            if (i + 1 >= args.size()) throw std::invalid_argument("missing value after " + arg);
            return args[++i];
        };
        if (arg == "--screenshot") options.screenshotPath = value();
        else if (arg == "--focus") options.focus = std::stoi(value());
        else if (arg == "--yaw") options.yaw = std::stof(value());
        else if (arg == "--pitch") options.pitch = std::stof(value());
        else if (arg == "--distance") options.distance = std::stof(value());
        else if (arg == "--advance") options.advanceSeconds = std::stof(value());
        else if (arg == "--no-shadows") options.noShadows = true;
        else if (arg == "--no-orbits") options.noOrbits = true;
        else if (arg == "--flat") options.flat = true;
        else if (arg == "--help" || arg == "-h") { printUsage(); std::exit(EXIT_SUCCESS); }
        else throw std::invalid_argument("unknown option " + arg);
    }
    return options;
}

// shaders/ and assets/ are looked up in the working directory first, then in
// the source tree recorded at build time.
fs::path findResourceRoot() {
    for (const fs::path& candidate : {fs::current_path(), fs::path(SOLAR_RESOURCE_DIR)}) {
        if (fs::exists(candidate / "shaders" / "planet.vert")) return candidate;
    }
    throw std::runtime_error("Cannot find the shaders/ folder. Run the program from the project root.");
}

void printControls() {
    std::cout << "Controls:\n"
                 "  Left mouse drag / arrow keys  orbit camera\n"
                 "  Mouse wheel / W S / PgUp PgDn zoom\n"
                 "  0 Sun, 1-8 planets, 9 Moon    focus camera on a body\n"
                 "  C                             reset camera\n"
                 "  Space                         pause / resume all motion\n"
                 "  T / R                         toggle orbital motion / axial rotation\n"
                 "  + / -                         speed up / slow down time\n"
                 "  K  shadows   O  orbit paths   V  textures <-> flat colours\n"
                 "  P  screenshot (PNG)           H  help          Esc  quit\n";
}

// ---- RAII helpers for GLFW --------------------------------------------------
struct GlfwSession {
    GlfwSession() {
        glfwSetErrorCallback([](int code, const char* message) {
            std::cerr << "[glfw] error " << code << ": " << message << '\n';
        });
        if (glfwInit() != GLFW_TRUE) throw std::runtime_error("glfwInit failed");
    }
    ~GlfwSession() { glfwTerminate(); }
    GlfwSession(const GlfwSession&) = delete;
    GlfwSession& operator=(const GlfwSession&) = delete;
};

struct WindowDeleter {
    void operator()(GLFWwindow* window) const { glfwDestroyWindow(window); }
};
using WindowPtr = std::unique_ptr<GLFWwindow, WindowDeleter>;

// ---- Per-window application state (reached from GLFW callbacks) -------------
struct App {
    SolarSystem* scene = nullptr;
    Camera* camera = nullptr;
    int focus = cfg::kSunIndex;
    bool dragging = false;
    double lastCursorX = 0.0;
    double lastCursorY = 0.0;
    int framebufferWidth = 0;
    int framebufferHeight = 0;
    bool screenshotRequested = false;
    int screenshotCounter = 0;
};

App& appOf(GLFWwindow* window) { return *static_cast<App*>(glfwGetWindowUserPointer(window)); }

void focusBody(App& app, int index) {
    app.focus = index;
    const float radius = app.scene->bodyRadius(index);
    app.camera->focusOn(app.scene->bodyPosition(index), app.scene->focusMinDistance(index),
                        radius * cfg::kCameraFocusDistanceFactor);
    std::cout << "Focus: " << app.scene->bodyName(index) << '\n';
}

bool saveScreenshot(const std::string& path, int width, int height) {
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    stbi_flip_vertically_on_write(1); // GL rows start at the bottom
    const bool ok = stbi_write_png(path.c_str(), width, height, 3, pixels.data(), width * 3) != 0;
    std::cout << (ok ? "Saved " : "FAILED to save ") << path << '\n';
    return ok;
}

// ---- Callbacks ----------------------------------------------------------------
void onFramebufferSize(GLFWwindow* window, int width, int height) {
    App& app = appOf(window);
    app.framebufferWidth = width; // viewport + projection aspect follow next frame
    app.framebufferHeight = height;
}

void onKey(GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/) {
    if (action != GLFW_PRESS) return;
    App& app = appOf(window);
    SolarSystem& scene = *app.scene;
    switch (key) {
    case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(window, GLFW_TRUE); break;
    case GLFW_KEY_SPACE: scene.togglePause(); break;
    case GLFW_KEY_T: scene.toggleOrbit(); break;
    case GLFW_KEY_R: scene.toggleSpin(); break;
    case GLFW_KEY_K: scene.toggleShadows(); break;
    case GLFW_KEY_O: scene.toggleOrbitPaths(); break;
    case GLFW_KEY_V: scene.toggleTextures(); break;
    case GLFW_KEY_EQUAL:
    case GLFW_KEY_KP_ADD: scene.changeTimeScale(2.0f); break;
    case GLFW_KEY_MINUS:
    case GLFW_KEY_KP_SUBTRACT: scene.changeTimeScale(0.5f); break;
    case GLFW_KEY_C:
        app.focus = cfg::kSunIndex;
        app.camera->reset();
        break;
    case GLFW_KEY_P: app.screenshotRequested = true; break;
    case GLFW_KEY_H: printControls(); break;
    default:
        if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9 && key - GLFW_KEY_0 < scene.bodyCount()) {
            focusBody(app, key - GLFW_KEY_0);
        }
        break;
    }
}

void onScroll(GLFWwindow* window, double /*xoffset*/, double yoffset) {
    // Multiplicative zoom: each notch covers the same *fraction* of the
    // distance, which feels uniform from 2 to 450 units.
    appOf(window).camera->zoom(std::pow(cfg::kScrollZoomStep, static_cast<float>(-yoffset)));
}

void onMouseButton(GLFWwindow* window, int button, int action, int /*mods*/) {
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;
    App& app = appOf(window);
    app.dragging = action == GLFW_PRESS;
    glfwGetCursorPos(window, &app.lastCursorX, &app.lastCursorY);
}

void onCursorPos(GLFWwindow* window, double x, double y) {
    App& app = appOf(window);
    if (!app.dragging) return;
    const auto dx = static_cast<float>(x - app.lastCursorX);
    const auto dy = static_cast<float>(y - app.lastCursorY);
    app.lastCursorX = x;
    app.lastCursorY = y;
    app.camera->orbit(dx * cfg::kMouseSensitivity, dy * cfg::kMouseSensitivity);
}

// Held keys give continuous, frame-rate independent camera motion.
void processHeldKeys(GLFWwindow* window, Camera& camera, float dt) {
    auto down = [window](int key) { return glfwGetKey(window, key) == GLFW_PRESS; };
    float yaw = 0.0f;
    float pitch = 0.0f;
    if (down(GLFW_KEY_LEFT)) yaw += 1.0f;
    if (down(GLFW_KEY_RIGHT)) yaw -= 1.0f;
    if (down(GLFW_KEY_UP)) pitch += 1.0f;
    if (down(GLFW_KEY_DOWN)) pitch -= 1.0f;
    if (yaw != 0.0f || pitch != 0.0f) camera.orbit(yaw * cfg::kKeyOrbitSpeed * dt, pitch * cfg::kKeyOrbitSpeed * dt);
    if (down(GLFW_KEY_W) || down(GLFW_KEY_PAGE_UP)) camera.zoom(std::pow(cfg::kKeyZoomSpeed, -dt));
    if (down(GLFW_KEY_S) || down(GLFW_KEY_PAGE_DOWN)) camera.zoom(std::pow(cfg::kKeyZoomSpeed, dt));
}

void configureGlState() {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL); // stars are drawn exactly on the far plane (depth 1.0)
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_PROGRAM_POINT_SIZE);        // star size from the vertex shader
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS); // no seams between shadow cube faces
}

int run(const Options& options) {
    GlfwSession glfw;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_SAMPLES, cfg::kMsaaSamples);

    WindowPtr window(glfwCreateWindow(cfg::kWindowWidth, cfg::kWindowHeight, cfg::kWindowTitle, nullptr, nullptr));
    if (!window) throw std::runtime_error("Cannot create an OpenGL 3.3 core window (driver too old?)");
    glfwMakeContextCurrent(window.get());
    glfwSwapInterval(1); // VSync

    if (gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)) == 0) {
        throw std::runtime_error("gladLoadGLLoader failed");
    }
    std::cout << "OpenGL " << glGetString(GL_VERSION) << " | " << glGetString(GL_RENDERER) << '\n';
    configureGlState();

    const fs::path root = findResourceRoot();
    SolarSystem scene(root); // GL resources: destroyed before the window
    Camera camera;

    App app;
    app.scene = &scene;
    app.camera = &camera;
    glfwGetFramebufferSize(window.get(), &app.framebufferWidth, &app.framebufferHeight);
    glfwSetWindowUserPointer(window.get(), &app);

    if (options.noShadows) scene.toggleShadows();
    if (options.noOrbits) scene.toggleOrbitPaths();
    if (options.flat) scene.toggleTextures();
    if (options.focus < 0 || options.focus >= scene.bodyCount()) throw std::invalid_argument("--focus out of range");

    // ---- Headless screenshot mode ----------------------------------------
    if (!options.screenshotPath.empty()) {
        constexpr float step = 1.0f / 60.0f;
        for (float t = 0.0f; t < options.advanceSeconds; t += step) scene.update(step);
        focusBody(app, options.focus);
        camera.setView(options.yaw.value_or(cfg::kCameraDefaultYaw), options.pitch.value_or(cfg::kCameraDefaultPitch),
                       options.distance.value_or(options.focus == cfg::kSunIndex ? cfg::kCameraDefaultDistance
                                                                                 : camera.minDistance() * 2.4f));
        camera.snap();
        camera.update(0.0f, scene.bodyPosition(app.focus), scene.keepOutSpheres());
        scene.render(camera, app.framebufferWidth, app.framebufferHeight);
        glFinish();
        return saveScreenshot(options.screenshotPath, app.framebufferWidth, app.framebufferHeight) ? EXIT_SUCCESS
                                                                                                   : EXIT_FAILURE;
    }

    // ---- Interactive mode -------------------------------------------------
    glfwSetFramebufferSizeCallback(window.get(), onFramebufferSize);
    glfwSetKeyCallback(window.get(), onKey);
    glfwSetScrollCallback(window.get(), onScroll);
    glfwSetMouseButtonCallback(window.get(), onMouseButton);
    glfwSetCursorPosCallback(window.get(), onCursorPos);
    printControls();

    double lastTime = glfwGetTime();
    double fpsTimer = 0.0;
    int fpsFrames = 0;
    while (glfwWindowShouldClose(window.get()) == GLFW_FALSE) {
        const double now = glfwGetTime();
        // Delta-time drives all motion; clamped so a stall (window drag,
        // breakpoint) does not make planets jump.
        const double frameTime = now - lastTime;
        const float dt = std::min(static_cast<float>(frameTime), cfg::kMaxFrameDelta);
        lastTime = now;
        glfwPollEvents();

        if (app.framebufferWidth <= 0 || app.framebufferHeight <= 0) { // minimised
            glfwWaitEvents();
            lastTime = glfwGetTime();
            continue;
        }

        processHeldKeys(window.get(), camera, dt);
        scene.update(dt);
        camera.update(dt, scene.bodyPosition(app.focus), scene.keepOutSpheres());
        scene.render(camera, app.framebufferWidth, app.framebufferHeight);

        if (app.screenshotRequested) {
            app.screenshotRequested = false;
            saveScreenshot("screenshot_" + std::to_string(++app.screenshotCounter) + ".png", app.framebufferWidth,
                           app.framebufferHeight);
        }
        glfwSwapBuffers(window.get());

        ++fpsFrames;
        fpsTimer += frameTime; // unclamped, so the FPS shown is the real one
        if (fpsTimer >= 0.5) {
            std::ostringstream title;
            title << cfg::kWindowTitle << " | " << static_cast<int>(fpsFrames / fpsTimer + 0.5) << " FPS | "
                  << scene.bodyName(app.focus) << " | " << scene.statusText();
            glfwSetWindowTitle(window.get(), title.str().c_str());
            fpsTimer = 0.0;
            fpsFrames = 0;
        }
    }
    return EXIT_SUCCESS;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(parseOptions(argc, argv));
    } catch (const std::exception& error) {
        std::cerr << "Fatal: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
