#version 330 core
// The Sun is the light source: it is not lit, it emits. Limb darkening (the
// disc edge looks darker and redder) makes the sphere read as 3D.

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;

out vec4 FragColor;

uniform sampler2D uTexture;
uniform bool uTextured;
uniform bool uLimbDarkening; // false for orbit lines
uniform vec3 uColor;
uniform float uIntensity;
uniform vec3 uViewPos;

void main() {
    vec3 color = uTextured ? texture(uTexture, vUV).rgb : uColor;
    color *= uIntensity;

    if (uLimbDarkening) {
        vec3 N = normalize(vNormal);
        vec3 V = normalize(uViewPos - vWorldPos);
        float mu = max(dot(N, V), 0.0);          // 1 at disc centre, 0 at the limb
        float limb = 0.45 + 0.55 * pow(mu, 0.45);
        color *= limb * mix(vec3(1.0, 0.75, 0.5), vec3(1.0), mu);
    }

    FragColor = vec4(pow(min(color, vec3(1.0)), vec3(1.0 / 2.2)), 1.0);
}
