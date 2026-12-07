#version 330 core
// Starfield "skybox": stars are directions on the unit sphere. The view matrix
// arrives without its translation, so stars never move when the camera
// translates (they are infinitely far), only when it rotates.

layout(location = 0) in vec3 aDirection;
layout(location = 1) in vec3 aColor;
layout(location = 2) in vec2 aSizePhase; // x: point size (px), y: twinkle phase

uniform mat4 uView; // rotation only
uniform mat4 uProjection;
uniform float uTime;

out vec3 vColor;

void main() {
    vec4 clip = uProjection * uView * vec4(aDirection, 1.0);
    // z = w -> depth 1.0 after the perspective divide: always on the far
    // plane, behind every object, never clipped (depth func is LEQUAL).
    gl_Position = clip.xyww;
    gl_PointSize = aSizePhase.x;
    float twinkle = 0.85 + 0.15 * sin(uTime * 2.3 + aSizePhase.y);
    vColor = aColor * twinkle;
}
