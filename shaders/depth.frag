#version 330 core
// Store the *linear* light-to-fragment distance (normalised by the far plane)
// instead of the non-linear perspective depth. planet.frag compares it with
// length(fragment - light), which is the same metric in every cube face.

in vec3 vWorldPos;

uniform vec3 uLightPos;
uniform float uFarPlane;

void main() {
    gl_FragDepth = length(vWorldPos - uLightPos) / uFarPlane;
}
