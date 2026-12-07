# Solar System — C++17 / OpenGL 3.3 core

A real-time 3D model of the Solar System: the Sun, the eight planets and the Moon.
It has textured spheres, Blinn-Phong lighting from the Sun, soft omnidirectional
shadows (eclipses), Earth's day/night terminator with city lights, Saturn's rings,
a 9 000-star sky, and a smooth orbit camera.

![Overview](docs/screenshots/01_overview.png)

The full write-up (architecture, maths, lighting, results) is in **[Report.pdf](Report.pdf)**.
Its source is [Report.md](Report.md).

---

## 1. Requirements

| | Windows 10/11 | Linux (Ubuntu/Debian, Fedora…) |
|---|---|---|
| Compiler | Visual Studio 2022 ("Desktop development with C++") or MinGW-w64 GCC ≥ 9 | GCC ≥ 9 or Clang ≥ 10 |
| CMake | ≥ 3.16 | ≥ 3.16 |
| GPU / driver | OpenGL 3.3 core | OpenGL 3.3 core (Mesa ≥ 17 is fine) |
| Internet | first configure only (downloads GLFW, GLM, stb) | same |

Linux packages needed to build GLFW (X11 backend):

```bash
# Debian / Ubuntu
sudo apt install build-essential cmake libgl1-mesa-dev libx11-dev libxrandr-dev \
                 libxinerama-dev libxcursor-dev libxi-dev
# Fedora
sudo dnf install gcc-c++ cmake mesa-libGL-devel libX11-devel libXrandr-devel \
                 libXinerama-devel libXcursor-devel libXi-devel
```

## 2. Dependencies (one approach: CMake FetchContent)

| Library | Version | How it is obtained |
|---|---|---|
| GLFW | 3.4 | `FetchContent` downloads the release tarball |
| GLM | 1.0.1 | `FetchContent` downloads the release tarball |
| stb (`stb_image`, `stb_image_write`) | commit `6b5799b` | `FetchContent` downloads the pinned commit |
| GLAD | 0.1.36, GL 3.3 core, no extensions | already generated as plain C source in `external/glad/` (GLAD is a code generator, so nothing is downloaded) |

Nothing has to be installed by hand. The first `cmake` configure downloads about 3 MB into
`build/_deps`. No git is required, because only tarballs are fetched.

## 3. Build & run

### Windows (Visual Studio 2022)

```powershell
cd SolarSystem
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\SolarSystem.exe
```

You can also open the folder in Visual Studio (File ▸ Open ▸ Folder), select
`SolarSystem.exe` as the startup item and press F5.

### Linux / macOS / MinGW

```bash
cd SolarSystem
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/SolarSystem
```

The program finds `shaders/` and `assets/` in the current directory first. If they are
not there, it uses the source folder recorded at build time, so it starts from any working directory.

### Self-test

```bash
ctest --test-dir build -C Release --output-on-failure   # or run build/SolarSystemTests
```

The self-test checks 12 things without a window. These include the scaling laws, that no
orbits overlap, the orbital-pivot matrix, that the camera can never enter the Sun, the
near/far planes, and the procedural textures.

## 4. Controls

| Input | Action |
|---|---|
| Left mouse drag / arrow keys | Orbit the camera (yaw / pitch) |
| Mouse wheel, W / S, PgUp / PgDn | Zoom in / out (clamped) |
| `0` | Focus the Sun |
| `1` … `8` | Focus Mercury … Neptune (camera glides, then follows) |
| `9` | Focus the Moon |
| `C` | Reset camera to the overview |
| **Space** | **Pause / resume all motion (orbits + rotations)** |
| `T` | Toggle orbital revolution only |
| `R` | Toggle axial rotation only |
| `+` / `-` | Double / halve simulation speed (×0.125 … ×16) |
| `K` | Toggle shadows |
| `O` | Toggle orbit paths |
| `V` | Toggle textures ↔ flat per-planet colours |
| `P` | Save a screenshot (`screenshot_N.png`) |
| `H` | Print help in the console |
| Esc | Quit |

The window title shows the FPS, the focused body and the simulation state.

### Command line (headless screenshots)

```
SolarSystem --screenshot out.png [--focus 0-9] [--yaw deg] [--pitch deg] [--distance d]
            [--advance seconds] [--no-shadows] [--no-orbits] [--flat]
```

This renders one frame after advancing the simulation, saves it and exits. All images
in `docs/screenshots/` were made this way (see Report §11).

## 5. Project layout

```
SolarSystem/
  CMakeLists.txt         build: FetchContent deps, solar_core lib, app, self-test
  README.md  Report.md  Report.pdf
  src/
    main.cpp             window/context, input callbacks, main loop, CLI
    Config.h             ALL tunable constants + body table (real data)
    Shader.h/.cpp        GLSL program RAII wrapper
    Camera.h/.cpp        orbit camera (yaw/pitch/distance, smoothing, clamps)
    Mesh.h/.cpp          UV sphere, ring, orbit circle, star points (VAO/VBO/EBO)
    Planet.h/.cpp        orbit + spin state, model matrices (orbital pivot)
    SolarSystem.h/.cpp   scene setup, update loop, render passes
    Texture.h/.cpp       stb_image loading + procedural fallback generator
    ShadowMap.h/.cpp     depth cube map FBO for the Sun's point light
  shaders/               planet, sun, skybox (stars), depth (shadow pass)
  assets/textures/       2k planet maps (Solar System Scope, CC BY 4.0)
  external/glad/         generated OpenGL 3.3 core loader
  tests/test_scene.cpp   self-test
  docs/screenshots/      rendered results used in the report
```

## 6. Assets and fallbacks

Planet textures are the 2k maps from **[Solar System Scope](https://www.solarsystemscope.com/textures/)**,
licensed **CC BY 4.0**. They are based on NASA imagery. If any file is missing or cannot be
decoded, the program prints a warning and generates a procedural texture instead
(noise-based continents, gas bands, craters, rings). The program always runs, even with
an empty `assets/` folder (see `docs/screenshots/11_procedural_fallback.png`).

## 7. Troubleshooting

* **"Cannot create an OpenGL 3.3 core window"**: update the GPU driver. Inside a
  VM, enable 3D acceleration or use Mesa's llvmpipe.
* **"Cannot find the shaders/ folder"**: run the program from the `SolarSystem/` folder.
* **FetchContent download fails**: you need internet on the first configure. Behind a
  proxy, set `HTTPS_PROXY` before running `cmake`.
