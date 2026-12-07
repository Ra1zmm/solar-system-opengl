#version 330 core
// Round, soft-edged point sprites (additively blended onto black space).

in vec3 vColor;
out vec4 FragColor;

void main() {
    float d = length(gl_PointCoord - vec2(0.5)); // 0 centre .. 0.5 edge
    float falloff = 1.0 - smoothstep(0.1, 0.5, d);
    if (falloff <= 0.0) discard;
    FragColor = vec4(pow(vColor * falloff, vec3(1.0 / 2.2)), 1.0);
}
