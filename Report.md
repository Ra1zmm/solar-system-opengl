---
title: "3D Solar System in C++17 and OpenGL 3.3"
subtitle: "Computer Graphics mini-project report"
date: "December 2026"
---

# 1. Introduction & objectives

This project is a real-time, interactive 3D model of the Solar System. It is written in
**C++17** on the **OpenGL 3.3 core profile**, with GLFW (window and input), GLAD (function
loader), GLM (maths) and stb_image (textures).

The objectives, taken from the assignment, are:

1. Model the Sun, the eight planets (and the Moon) as 3D spheres with a readable,
   non-linear scale.
2. Give every body its own colour **and** texture, with a fallback if an image is missing.
3. Surround the scene with a visible starfield.
4. Light the scene from the Sun (a point light) with ambient + diffuse + specular shading.
5. Show the day/night terminator on Earth.
6. Cast shadows between bodies with shadow mapping.
7. Use per-planet material parameters.
8. Animate the orbits at speeds that follow the real periods.
9. Spin each planet on its own tilted axis.
10. Provide an orbit camera with zoom and smooth motion that stays coherent from any viewpoint.
11. Pause and resume all motion with Space.
12. Render correctly from every viewpoint: depth, culling, near/far planes, resizing.

All 12 requirements are implemented. §14 maps each one to the file and function that
implements it. The program was compiled and run, and the screenshots in §11 are real frames
produced by the program itself (see §11 for how).

# 2. Architecture overview

```
                 +-------------------- main.cpp --------------------+
                 | GLFW window + GL 3.3 context, GLAD, input        |
                 | callbacks, main loop (dt), CLI screenshot mode   |
                 +-----------+---------------------------+----------+
                             |                           |
                       Camera (orbit)              SolarSystem (scene)
                       yaw/pitch/dist,             owns everything below,
                       smoothing, clamps           update(dt), render()
                                                         |
       +-------------+-------------+-----------+---------+---------+
       |             |             |           |                   |
    Planet x10     Mesh          Shader x4   ShadowMap           Texture
  orbit + spin   sphere, ring,   planet,     depth cube map      stb_image +
  model matrices circle, stars   sun, skybox, FBO, 6 face        procedural
  (orbit pivot)  VAO/VBO/EBO     depth       matrices            fallback
       \______________________ Config.h: every constant + body table ______/
```

| File | Responsibility |
|----|------------|
| `src/Config.h` | The single configuration section. It holds the window, projection planes, camera limits, the time/size scaling laws, lighting, shadow settings, the star count, and the table of bodies (real NASA data + look: texture, colour, material). |
| `src/main.cpp` | Creates the context (3.3 core, 4× MSAA, VSync). Handles input (mouse drag, wheel, keys), the delta-time main loop, the FPS in the title, the resize callback, and headless screenshots. |
| `src/Camera.*` | Orbit camera: spherical coordinates, exponential smoothing, zoom/pitch clamps, focus transitions, per-body keep-out spheres, view/projection matrices. |
| `src/Planet.*` | One body: orbital angle, spin angle, tilt. Builds the model matrices with the orbital pivot technique. Owns its textures (and its ring). |
| `src/SolarSystem.*` | Scene setup from `Config.h`, the per-frame `update(dt)`, and the five render passes (shadow, stars, Sun, orbit paths, planets, rings). |
| `src/Mesh.*` | RAII VAO/VBO/EBO plus generators: UV sphere, ring annulus, orbit circle, point cloud. |
| `src/Shader.*` | RAII GLSL program. Compile/link errors throw with the driver log. Typed uniform setters. |
| `src/Texture.*` | RAII 2D texture (sRGB, mipmaps), stb_image loader, procedural generator. |
| `src/ShadowMap.*` | Depth cube-map framebuffer and the six light-space matrices. |
| `shaders/*.vert/.frag` | `planet` (Blinn-Phong + shadows + night side), `sun` (emissive), `skybox` (stars), `depth` (shadow pass). |
| `tests/test_scene.cpp` | Self-test of the maths, runnable without a GPU. |

Every GPU resource (program, buffer, texture, framebuffer) belongs to exactly one move-only
RAII object. Destruction order is guaranteed: the scene is destroyed before the window and
the GLFW session, so no GL object outlives its context. All headers use `#pragma once`, and no
raw `new`/`delete` is used.

# 3. Modelling techniques

## 3.1 UV-sphere tessellation

Every body uses one shared unit sphere (`Mesh::makeSphere`) with 64 stacks × 128 sectors
(8 385 vertices, 16 384 triangles). For stack *i* and sector *j*:

$$\varphi = \pi\,\tfrac{i}{\text{stacks}},\quad \theta = 2\pi\,\tfrac{j}{\text{sectors}},\quad
\mathbf p = (\sin\varphi\cos\theta,\ \cos\varphi,\ -\sin\varphi\sin\theta),\quad
\mathbf n = \mathbf p,\quad (u,v)=\left(\tfrac{j}{\text{sectors}}, \tfrac{i}{\text{stacks}}\right)$$

* The minus sign on *z* makes longitude grow counter-clockwise seen from the north (+Y). That
  is the direction of prograde rotation, so equirectangular maps are not mirrored. You can
  check this in the screenshots: Australia lies south-east of Asia, and Jupiter's Great Red Spot
  is in the southern hemisphere.
* The seam column is duplicated (u = 0 and u = 1). Each quad becomes two triangles
  `(k1, k2, k1+1)` and `(k1+1, k2, k2+1)`, both counter-clockwise seen from outside, which
  is what back-face culling needs. Pole rows produce degenerate triangles, which the GPU drops.
* Because the mesh is a unit sphere, the normal is the position. Each body scales the sphere
  in its model matrix.

Rings (`Mesh::makeRing`) are a flat annulus in the XZ plane between 1.2 and 2.3 planet radii.
They use *u* = radial position, which matches the 1-D ring texture. Orbit paths are a
256-segment unit circle drawn as `GL_LINE_LOOP` and scaled by the orbit radius.

## 3.2 Scale strategy

At true scale the planets would be invisible: Earth would be 1/23 000 of its orbit radius.
Linear rescaling also fails, because Jupiter's orbit would be 130× Mercury's. The project
therefore uses **power laws**, which compress large ranges but **keep the ordering**:

$$r_\text{vis} = 1.0\left(\frac{r_\text{km}}{6371}\right)^{0.5},\qquad
d_\text{vis} = 24\,a_\text{AU}^{\;0.5}$$

Two documented exceptions apply. The Sun's radius is fixed at 5 (the law would give 10.5 and
swallow Mercury). The Moon's distance is fixed at 2 (the law would put it inside Earth).

| Body | real radius (km) | r_vis | a (AU) | d_vis | T orbit (d) | T_vis (s) | T rot (h) | spin_vis (s) | tilt |
|---|---|---|---|---|---|---|---|---|---|
| Sun | 696 340 | 5.00 | — | 0 | — | — | 609.1 | 25.2 | 7.25° |
| Mercury | 2 439.7 | 0.62 | 0.387 | 14.93 | 87.97 | 19.6 | 1 407.6 | 38.3 | 0.03° |
| Venus | 6 051.8 | 0.97 | 0.723 | 20.41 | 224.7 | 31.4 | 5 832.5 | 78.1 | 177.4° |
| Earth | 6 371 | 1.00 | 1.000 | 24.00 | 365.26 | 40.0 | 23.93 | 5.0 | 23.44° |
| Mars | 3 389.5 | 0.73 | 1.524 | 29.63 | 686.98 | 54.9 | 24.62 | 5.1 | 25.19° |
| Jupiter | 69 911 | 3.31 | 5.203 | 54.74 | 4 332.6 | 137.8 | 9.93 | 3.2 | 3.13° |
| Saturn | 58 232 | 3.02 | 9.537 | 74.12 | 10 759 | 217.1 | 10.66 | 3.3 | 26.73° |
| Uranus | 25 362 | 2.00 | 19.19 | 105.14 | 30 689 | 366.6 | 17.24 | 4.2 | 97.77° |
| Neptune | 24 622 | 1.97 | 30.07 | 131.61 | 60 182 | 513.4 | 16.11 | 4.1 | 28.32° |
| Moon | 1 737.4 | 0.52 | (Earth) | 2.00 | 27.32 | 10.9 | locked | 10.9 | 1.54° |

The self-test verifies that, with Saturn's rings and the Moon's orbit included, **no two
bodies can ever touch** and Mercury never reaches the Sun.

## 3.3 Starfield

Requirement 3 is met with a "skybox of points": 9 000 stars (`makeStarfield` in
`SolarSystem.cpp`) are directions on the unit sphere.

* 60 % are spread uniformly (*z* uniform in [−1, 1], azimuth uniform; this is the correct way
  to get a uniform density on a sphere).
* 40 % are packed around a great circle tilted 60° from the ecliptic, with a Gaussian spread
  of 0.12, which suggests the Milky Way.
* Brightness follows `u^4` (many faint stars, few bright ones). It sets both the point size
  (1–4 px) and the intensity. Colour is drawn from five stellar classes, from blue-white to
  orange.
* `skybox.vert` draws them with the **view matrix stripped of its translation** and outputs
  `gl_Position = clip.xyww`. After the perspective divide the depth is exactly 1.0, so the
  stars sit on the far plane, behind everything, and are never clipped. `skybox.frag`
  turns each `GL_POINTS` sprite into a soft disc using `gl_PointCoord`. A small per-star
  sinusoid makes the stars twinkle.

# 4. Transformations

## 4.1 The pipeline

For every vertex, `planet.vert` computes

$$\mathbf p_\text{clip} = P\;V\;M\;\mathbf p_\text{local}$$

where *M* (model) takes the unit sphere to world space, *V* (view) takes world space to
camera space, and *P* (projection) takes camera space to clip space. GLM matrices are
column-major and act on column vectors, so **the right-most matrix is applied first**.

## 4.2 Model matrix: scale → spin → tilt → orbit

`Planet::modelMatrix()` builds

$$M = \underbrace{T(\mathbf c)\,R_y(\alpha)\,T(d,0,0)\,R_y(-\alpha)}_{\text{orbit (pivot)}}\;
      R_z(\varepsilon)\;R_y(\omega)\;S(r)$$

Read from right to left:

1. **S(r)**: scale the unit sphere to the body's visual radius.
2. **R_y(ω)**: spin about the body's own Y axis by the rotation angle ω.
3. **R_z(ε)**: tilt that axis by the obliquity ε. Venus (177°) and Uranus (98°) use a
   tilt greater than 90°, which turns their spin retrograde (IAU convention). Rotation
   periods therefore stay positive.
4. **Orbit**: place the body on its orbit around the parent position **c** (the Sun at the
   origin, or Earth for the Moon).

Spin must be applied *before* tilt. Otherwise the planet would spin about the world's Y axis
and the tilted axis would wobble around it.

## 4.3 The orbital pivot technique

The orbit part (`orbitPivot` in `Planet.cpp`) is the classic *rotate-then-translate*
construction:

* **T(c)** moves the pivot onto the parent.
* **R_y(α)** rotates the coordinate frame about the parent by the orbital angle α.
* **T(d,0,0)** pushes the body out along the *rotated* X axis, so it now lies on a circle
  of radius *d*.
* **R_y(−α)** undoes the frame rotation for the body itself.

Without the last factor the body would turn once per orbit around the Sun's axis, like a
tidally locked moon, and its tilted axis would sweep around (no seasons). With it, the product
of the rotations is the identity, so the net transform is a pure translation:

$$T(\mathbf c)\,R_y(\alpha)\,T(d,0,0)\,R_y(-\alpha) = T\big(\mathbf c + R_y(\alpha)\,(d,0,0)^T\big)
= T\big(\mathbf c + (d\cos\alpha,\,0,\,-d\sin\alpha)\big)$$

The axis therefore keeps a fixed direction in space all year round, which is what produces
seasons. The self-test checks this identity numerically. The Moon is the deliberate exception:
`tidallyLocked` sets its spin equal to its orbital angle, so the same hemisphere always faces
Earth. Saturn's ring uses the same matrix without the spin factor
(`ringMatrix`), so it lies in the tilted equatorial plane.

Normals are transformed by the **normal matrix** $(M_{3\times3}^{-1})^T$, computed on the
CPU. For the uniformly scaled spheres it equals the rotation, but it stays correct for any model matrix.

## 4.4 View and projection

The view matrix is `glm::lookAt(eye, centre, up=(0,1,0))`: the inverse of the camera's
world transform, built from an orthonormal basis (forward = normalise(centre − eye),
right = forward × up, true up = right × forward). Pitch is clamped to ±89°, so *up* is never
parallel to *forward* and the basis never degenerates.

The projection is `glm::perspective(45°, aspect, 0.1, 2000)`. It maps the view frustum to
the clip cube. The aspect ratio is always the current framebuffer width / height (§8).

# 5. Lighting

## 5.1 Point light and Blinn-Phong

The Sun is a **point light** at its own position (the origin). `planet.frag` computes
everything in world space:

$$\mathbf L = \frac{\mathbf x_\text{light}-\mathbf x}{\lVert\cdot\rVert},\quad
\mathbf V = \frac{\mathbf x_\text{eye}-\mathbf x}{\lVert\cdot\rVert},\quad
\mathbf H = \frac{\mathbf L+\mathbf V}{\lVert\mathbf L+\mathbf V\rVert}$$

$$I = k_a\,\mathbf C \;+\; (1-s)\;\text{att}(d)\;\mathbf I_\text{sun}\Big(k_d\,\max(\mathbf N\!\cdot\!\mathbf L,0)\,\mathbf C
\;+\; k_s\,\max(\mathbf N\!\cdot\!\mathbf H,0)^{n}\Big)$$

* **C** is the albedo (texture, or the flat colour when V is pressed).
* $k_a, k_d, k_s, n$ come from each body's `Material` (requirement 7). Examples: Earth has
  $k_s = 0.6$, $n = 48$ (ocean glint); Mercury has $k_s = 0.05$, $n = 8$ (dusty rock); the gas
  giants have $k_s = 0.10$.
* *s* is the shadow factor (§5.3).
* $\text{att}(d) = 1/(1 + 0.0025 d + 0.00002 d^2)$. This is a deliberately mild attenuation.
  A physical $1/d^2$ would make Neptune 900× darker than Mercury at these compressed distances.
* Blinn-Phong's half vector **H** avoids Phong's artefacts when the angle between view and
  reflection exceeds 90°, and it is cheaper.
* Earth's specular term is masked to the oceans (blue-dominant albedo), so continents stay
  matte. This is visible as the bright glint in screenshot 3.
* A thin "atmosphere" rim, $(1-\mathbf N\cdot\mathbf V)^3$, is added on the sunlit side of
  bodies that have one (Venus, Earth, Mars, Uranus, Neptune).
* Textures are uploaded as **sRGB** (`GL_SRGB8_ALPHA8`), so sampling returns linear values.
  Lighting is done in linear space, and the result is gamma-encoded (`pow(c, 1/2.2)`) in the
  shader. This gives a physically plausible fall-off across the terminator on every driver.

The Sun itself is drawn with `sun.frag`: it is **emissive** (not lit) and applies limb
darkening, $0.45 + 0.55\,\mu^{0.45}$ with a reddening toward the edge, so the disc reads as a
sphere.

## 5.2 Day/night terminator (requirement 5)

The terminator follows directly from the lighting model: it is the curve **N·L = 0**. The
diffuse term goes to zero there and the night side keeps only the ambient term
($k_a = 0.015$ for Earth). On top of this, Earth has an emissive **night map** (city
lights), blended in with

$$w_\text{night} = 1 - \text{smoothstep}(-0.15,\ 0.10,\ \mathbf N\cdot\mathbf L)$$

The lights are fully on in the night hemisphere, fade out through a twilight band, and are
absent on the day side (screenshot 3). Because **N·L** is evaluated per fragment with the real
Sun direction, the terminator moves correctly as Earth spins and orbits.

## 5.3 Shadow mapping (requirement 6)

A point light sees in every direction, so a single 2-D shadow map is not enough. The project
uses an **omnidirectional shadow map**: a depth **cube map** (6 faces of 2048², `ShadowMap`).

1. **Shadow pass** (`renderShadowPass`). For each face, render all bodies except the Sun
   into that face. Each face uses a 90° perspective matrix (aspect 1, near 1, far 160) and a
   `lookAt` along ±X, ±Y or ±Z, using the cube-map orientation convention. `depth.frag`
   writes the **linear distance** `length(x − light) / far` instead of the perspective
   depth. That gives the same metric on all six faces and an even precision distribution.
2. **Lighting pass**. `planet.frag` uses the light-to-fragment vector as the cube-map
   lookup direction and compares `length(x − light)` with the stored distance.
3. **Soft edges**. The cube is sampled through a `samplerCubeShadow` with
   `GL_COMPARE_REF_TO_TEXTURE` and `GL_LINEAR`. Each lookup is therefore a hardware-filtered
   2×2 comparison. Twenty such taps, spread over about 1.5 texels, produce a smooth penumbra.
   The first version used plain `NEAREST` depth reads and showed visible texel staircases on
   eclipse edges. Switching to hardware comparison fixed them (this issue was found while
   checking the screenshots).
4. **Acne control**. (a) The shadow pass culls **front** faces, so each sphere stores its far
   side and its lit side can never self-shadow. (b) A slope-scaled bias,
   $b = 0.04\,(1 + 2(1 - \mathbf N\cdot\mathbf L))$ world units, handles grazing angles where one
   texel spans more depth.

Visible results: **solar eclipses** (the Moon's shadow on Earth, screenshot 4), **lunar
eclipses** (Earth's shadow on the Moon, screenshots 5–6), Saturn's shadow on its rings
(screenshot 7) and inner planets transiting the Sun.

**Limitations for a point light at the Sun.**

* Six render passes per frame (cheap here: 9 spheres, but the cost scales as 6 × objects).
* Texel size grows linearly with distance (about distance/1024 world units). Shadows are
  crisp at Earth (0.02 units) but coarser at Neptune (0.13). Nothing casts shadows that far
  out, so this is harmless.
* The Sun is modelled as a point. A real Sun has an angular size, which gives a
  geometric penumbra whose width depends on the distance ratio. Here the penumbra width is a
  fixed PCF kernel, not physical.
* The far plane (160) bounds the shadowed region. The self-test asserts it covers Neptune.
* The rings receive shadows but do not cast them (they are alpha-blended and excluded from
  the depth pass, so the planet would otherwise be shadowed by fully transparent gaps).
* The Moon orbits in the ecliptic plane (the real orbit is inclined 5.1°), so eclipses happen
  every lunar month instead of twice a year. This is a deliberate simplification that makes
  shadows easy to observe.

# 6. Animation

* **Delta-time.** The main loop measures `dt = now − last` with `glfwGetTime()`. Every motion
  is `angle += speed × dt`, which is independent of frame rate. `dt` is clamped to 0.1 s so
  that a stall (dragging the window, a breakpoint) does not make the planets jump.
* **Period scaling.** Real periods are compressed with the same kind of power law as sizes:

$$T_\text{orbit,vis} = 40\,\text{s}\left(\frac{T_\text{days}}{365.256}\right)^{0.5},\qquad
T_\text{spin,vis} = 5\,\text{s}\left(\frac{T_\text{hours}}{23.934}\right)^{0.5}$$

  Angular speed is $\omega = 2\pi / T_\text{vis}$ (rad/s). The ordering of all periods is
  preserved: Mercury laps the Sun every 19.6 s and Neptune every 8.6 min. A linear scale that
  kept Neptune moving would make Mercury a blur. Orbits and spins use separate references,
  because a real day is 1/365 of a year and would be invisible at the same scale.
* **Time control.** `+`/`−` multiply `dt` by a time scale between 0.125 and 16.
* **Pause / resume (requirement 11).** **Space** toggles `SolarSystem::paused_`. When it is
  set, `update()` returns before touching any body, so **both** orbital angles and spin angles
  freeze, together with the Moon. The camera and star twinkle keep running, so the paused
  scene can still be explored. Resuming continues from the same angles, because no wall-clock
  time is used. `T` and `R` freeze only revolution or only rotation (optional part of the
  requirement).
* Angles are wrapped to [0, 2π) every update to keep float precision over long sessions.
* Bodies are stored parents-first, so the Moon is updated after Earth and uses Earth's new
  position in the same frame (no one-frame lag).

# 7. Camera implementation

The orbit camera (`Camera`) stores **yaw** ψ, **pitch** θ and **distance** ρ around a
look-at centre **c**:

$$\mathbf{eye} = \mathbf c + \rho\,(\cos\theta\cos\psi,\ \sin\theta,\ \cos\theta\sin\psi)$$

* **Orbit**: mouse drag (0.25°/px) or the arrow keys (70°/s) change the *target* yaw and pitch.
  Pitch is clamped to ±89°.
* **Zoom**: the mouse wheel multiplies the target distance by 1.12 per notch. W/S do the same
  continuously. Multiplicative zoom feels uniform between 1.5 and 450 units. Distance is
  clamped to `[d_min, 450]` with d_min = 2.5·radius of the focused body. Around the Sun
  d_min is 12.5, which is 7.5 units above its surface and far beyond the 0.1 near plane.
  A body with a satellite also keeps the camera outside that satellite's orbit:
  d_min = max(2.5·r, 1.15·(orbit + r_satellite)). For Earth this gives 2.9 instead of 2.5,
  so following Earth at maximum zoom never puts the eye inside the Moon.
* **Smooth movement**: each frame, current values move toward targets by
  $\alpha = 1 - e^{-8\,dt}$. This exponential smoothing is frame-rate independent and has no
  overshoot.
* **Focus (keys 0–9)**: on a focus change, the old centre is stored as an offset relative to
  the new body. The offset decays with the same α, so the view glides to the planet and then
  tracks it **exactly**, with no lag even though the planet keeps moving.
* **Keep-out spheres**: when you follow a body, the eye can still swing through *another* one,
  for example through the Sun while following Mercury from the far side, or through a moving
  Moon. After the eye is computed, it is tested against one sphere per body (centre = body
  position, radius = 1.6·body radius). If it lies inside one, it is pushed out radially to
  that sphere's surface. The self-test reproduces the worst case (Mercury viewed through
  the Sun at exactly its orbital distance) and checks the eye stays outside.

# 8. Visual coherence

| Issue | Measure |
|----|-------------|
| Hidden surfaces | `GL_DEPTH_TEST` with a 24-bit depth buffer. `GL_LEQUAL` lets the stars sit exactly on the far plane. |
| Back faces | `GL_CULL_FACE` / `GL_BACK` with CCW winding (verified in §3.1). Culling is disabled only for the two-sided ring and inverted (front culling) in the shadow pass. |
| Transparency | The ring is drawn last, alpha-blended, depth-tested but with depth writes off, so it is hidden behind Saturn yet lets Saturn show through its gaps. Stars are additive and never write depth. |
| Near / far planes | near 0.1, far 2000. The near plane is below the closest possible surface distance (0.93 units at Mercury's minimum zoom). The far plane exceeds the maximum eye distance plus Neptune's orbit (≈ 585). Depth resolution is about d²/(near·2²⁴): 0.04 units at 250 units from the eye and 0.2 at the extreme 585. Both are below the smallest gap between two surfaces (0.48, Earth–Moon), so **no z-fighting** is possible. Orbit lines are separate geometry and are depth-tested against the planets. |
| Resize / aspect | The framebuffer-size callback stores the new size. Each frame calls `glViewport` and rebuilds the projection with `aspect = width/height`, so nothing stretches. A minimised window (0×0) is detected, and the loop waits for events instead of dividing by zero. HiDPI is handled because the *framebuffer* size is used, not the window size. |
| Anti-aliasing | 4× MSAA (`GLFW_SAMPLES`), mipmapped textures, and soft round star sprites. |
| Gamma | Linear lighting with explicit gamma encoding in every shader gives the same look on every driver. |

# 9. Controls

| Input | Action |
|---|---|
| Left-drag / arrow keys | Orbit camera |
| Wheel, W/S, PgUp/PgDn | Zoom |
| 0 / 1–8 / 9 | Focus Sun / planets / Moon |
| C | Reset camera |
| **Space** | **Pause / resume all motion** |
| T / R | Toggle orbital motion / axial rotation |
| + / − | Simulation speed ×2 / ×½ |
| K / O / V | Shadows / orbit paths / textures vs flat colours |
| P / H / Esc | Screenshot / help / quit |

# 10. Build & run

Dependencies use **one approach: CMake FetchContent**. GLFW 3.4, GLM 1.0.1 and a pinned
stb commit are downloaded as tarballs on the first configure. GLAD's *generated* OpenGL 3.3
core loader (no extensions) is plain C source committed in `external/glad`. Nothing needs to
be installed except a compiler and CMake (plus the X11 development headers on Linux).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release      # Windows: -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
./build/SolarSystem            (Windows: build\Release\SolarSystem.exe)
ctest --test-dir build -C Release                   # 12-check self-test
```

**Verification performed.** The project was built from a clean tree on Ubuntu 24.04
(GCC 13, CMake 3.28) with `-Wall -Wextra -Wpedantic`: **0 warnings**, self-test 12/12 passed.
It was then run under Xvfb with Mesa llvmpipe (OpenGL 4.5 core, which accepts 3.3 core
programs) to produce the screenshots below. The Windows/MSVC build uses the same CMake script
with `/W4 /permissive-`.

# 11. Results

All images are 1280×720 frames rendered by the program itself in headless mode
(`--screenshot`, see README). They are not mock-ups.

![1 · Overview: Sun, 8 planets, the Moon, orbit paths and the starfield (default camera).](docs/screenshots/01_overview.png){width=88%}

![2 · Inner system. Mercury, between camera and Sun, shows its unlit side; Venus, Earth+Moon, Mars, Jupiter and Saturn with rings.](docs/screenshots/02_inner.png){width=88%}

![3 · Day/night terminator on Earth: city lights on the night side, ocean-only specular glint, atmosphere rim, and the Moon's own terminator.](docs/screenshots/03_earth_terminator.png){width=88%}

![4 · Solar eclipse: the Moon's shadow on Africa and Arabia, with a soft penumbra from the hardware-filtered PCF.](docs/screenshots/04_solar_eclipse.png){width=88%}

![5 · Lunar eclipse (shadows on): the Moon sits in Earth's shadow and only ambient light remains.](docs/screenshots/05_lunar_eclipse.png){width=88%}

![6 · Same frame with shadows off (K): the Moon is fully lit, which shows the shadow map is doing the work in image 5.](docs/screenshots/06_lunar_eclipse_noshadow.png){width=88%}

![7 · Saturn: tilted, alpha-blended rings in the equatorial plane, with Saturn's shadow cast on the rings.](docs/screenshots/07_saturn.png){width=88%}

![8 · Jupiter: real texture (Great Red Spot in the south confirms correct UV orientation), 3.1° tilt.](docs/screenshots/08_jupiter.png){width=88%}

![9 · Flat per-planet colours (V): requirement 2's colour mode, same lighting and shadows.](docs/screenshots/09_flat_colours.png){width=88%}

![10 · Uranus: Blinn-Phong highlight on an ice giant ($k_s = 0.25$, $n = 32$).](docs/screenshots/10_uranus.png){width=88%}

![11 · Fallback: the same scene started with an empty assets/ folder. Every texture is generated procedurally.](docs/screenshots/11_procedural_fallback.png){width=88%}

![12 · Procedural Earth: noise continents, ice caps and generated city lights on land only (same seed as the day map).](docs/screenshots/12_procedural_earth.png){width=88%}

# 12. Limitations & possible improvements

* **Orbits are circles in one plane.** Real orbits are ellipses (Mercury e = 0.21) with
  inclinations. Kepler's equation could position bodies on ellipses, and an inclination
  rotation could be applied in `orbitPivot`.
* **Scale is not physical.** The power laws preserve order, not ratios. A "true scale" toggle
  with a logarithmic depth buffer would be an instructive comparison.
* **Shadows**: no physical penumbra (point light), rings do not cast shadows, and six passes
  per frame. A single-pass cube render with a geometry shader or layered rendering, or
  alpha-tested ring shadows, would improve this.
* **No HDR/bloom.** The Sun's glow could use an HDR target with a bloom pass and tone
  mapping, plus a corona billboard.
* **No clouds or normal maps** for Earth. A second, slowly rotating cloud sphere and
  normal/specular maps would add realism.
* **Moons**: only Earth's Moon is modelled. The data structure (`parent` index) already
  supports more (Galilean moons, Titan).
* **Text overlay**: status appears in the window title and console, not on screen.

# 13. Conclusion

The program meets the 12 requirements with a small, modular code base of about
2 400 lines across C++, GLSL and CMake. Each concern has its own class and all GPU resources
are owned by RAII objects. The scene uses real astronomical data, compressed by documented
power laws so that every planet stays visible and moving. It is lit by a single physical
light source, the Sun. Blinn-Phong shading, an emissive night side and omnidirectional
shadow mapping produce visible, physically motivated effects: terminators, eclipses and ring
shadows. The camera and the near/far planes are constrained so that the scene stays coherent
from every reachable viewpoint. A self-test, real compilation and rendered screenshots were
used to check the work, which is why the shadow-texel problem was found and fixed before
delivery.

# 14. Requirements → implementation

| # | Requirement | Where |
|-|-------|------------|
| 1 | Sun + 8 planets as spheres, non-linear scale | `Mesh::makeSphere` (Mesh.cpp); `cfg::visualRadius`, `cfg::visualOrbitRadius`, `solarSystemBodies` (Config.h) |
| 2 | Per-planet colours **and** textures, fallback | `BodyConfig::color/texture` (Config.h); `loadOrGenerate`, `generateProceduralPixels` (Texture.cpp); `uUseTexture`/`uColor` in planet.frag; `V` key |
| 3 | Starfield | `makeStarfield` (SolarSystem.cpp); `renderStars`; skybox.vert/.frag |
| 4 | Sun point light, Blinn-Phong ambient+diffuse+specular | planet.frag `main`; `setPlanetFrameUniforms` (SolarSystem.cpp); sun.frag (emissive) |
| 5 | Day/night terminator on Earth | planet.frag (N·L, night-map blend); `nightTexture` (Config.h) |
| 6 | Shadow mapping + limitations | `ShadowMap` (ShadowMap.cpp); `renderShadowPass`; depth.vert/.frag; `shadowFactor` (planet.frag); §5.3 |
| 7 | Per-planet materials | `Material` + table (Config.h); `uMaterial` uniforms in `renderPlanets` |
| 8 | Orbital animation, period-relative speeds | `visualOrbitPeriodSeconds` (Config.h); `Planet::update`; `SolarSystem::update` |
| 9 | Axial rotation with tilt and speed | `visualSpinPeriodSeconds`; `Planet::modelMatrix` (R_z(tilt)·R_y(spin)) |
| 10 | Orbit camera, zoom, smooth motion, no clipping into the Sun or any body | `Camera::orbit/zoom/focusOn/update` (Camera.cpp), `SolarSystem::focusMinDistance/keepOutSpheres`; input in main.cpp |
| 11 | Space pauses/resumes orbit + rotation | `onKey` → `SolarSystem::togglePause`; early return in `SolarSystem::update`; T/R keys |
| 12 | Depth, culling, no z-fighting, resize | `configureGlState`, `onFramebufferSize` (main.cpp); `SolarSystem::render` (viewport + aspect); near/far in Config.h |

*Texture credit: Solar System Scope (solarsystemscope.com/textures), CC BY 4.0, based on
NASA imagery. Planetary data: NASA planetary fact sheets.*
