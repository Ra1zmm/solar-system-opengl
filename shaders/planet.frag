#version 330 core
// Blinn-Phong shading lit by the Sun (point light), with
//  - omnidirectional shadow mapping (cube map + PCF),
//  - Earth's emissive night side faded in across the day/night terminator,
//  - per-planet material coefficients and an optional atmosphere rim,
//  - manual gamma correction (textures are sRGB, maths is linear).

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;

out vec4 FragColor;

struct Material {
    float ambient;
    float diffuse;
    float specular;
    float shininess;
};

uniform Material uMaterial;
uniform sampler2D uAlbedoMap;   // unit 0
uniform sampler2D uNightMap;    // unit 1
uniform samplerCubeShadow uShadowMap; // unit 2, hardware depth compare

uniform bool uUseTexture;    // false: flat per-planet colour (V key)
uniform bool uHasNightMap;
uniform bool uOceanSpecular; // highlights only on water (Earth)
uniform bool uIsRing;        // two-sided, alpha-blended
uniform bool uShadowsEnabled;

uniform vec3 uColor;
uniform vec3 uAtmosphere;
uniform vec3 uLightPos;
uniform vec3 uLightColor;
uniform vec3 uViewPos;
uniform vec3 uAttenuation; // constant, linear, quadratic
uniform float uShadowFar;
uniform float uShadowBias;

// 20 sample directions for percentage-closer filtering in the cube map.
const vec3 kPcfOffsets[20] = vec3[](
    vec3( 1,  1,  1), vec3( 1, -1,  1), vec3(-1, -1,  1), vec3(-1,  1,  1),
    vec3( 1,  1, -1), vec3( 1, -1, -1), vec3(-1, -1, -1), vec3(-1,  1, -1),
    vec3( 1,  1,  0), vec3( 1, -1,  0), vec3(-1, -1,  0), vec3(-1,  1,  0),
    vec3( 1,  0,  1), vec3(-1,  0,  1), vec3( 1,  0, -1), vec3(-1,  0, -1),
    vec3( 0,  1,  1), vec3( 0, -1,  1), vec3( 0, -1, -1), vec3( 0,  1, -1));

// Returns 0 (fully lit) .. 1 (fully in shadow).
float shadowFactor(vec3 worldPos, float nDotL) {
    if (!uShadowsEnabled) return 0.0;
    vec3 fromLight = worldPos - uLightPos;
    float current = length(fromLight); // linear distance, same metric as depth.frag
    if (current >= uShadowFar) return 0.0;
    // Slope-scaled bias: grazing angles cover more depth per texel.
    float bias = uShadowBias * (1.0 + 2.0 * (1.0 - clamp(nDotL, 0.0, 1.0)));
    // PCF kernel grows with distance because cube texels get bigger
    // (a 90-degree face of N texels covers 2*d/N world units at distance d).
    float radius = current * 0.0015; // ~1.5 texels of a 2048 face
    float reference = (current - bias) / uShadowFar;
    // samplerCubeShadow does the depth comparison in hardware and, with
    // LINEAR filtering, blends the 2x2 nearest results: each tap is already
    // a small PCF, the 20 taps soften the edge into a penumbra.
    float lit = 0.0;
    for (int i = 0; i < 20; ++i) {
        lit += texture(uShadowMap, vec4(fromLight + kPcfOffsets[i] * radius, reference));
    }
    return 1.0 - lit / 20.0;
}

// Earth's oceans are blue-dominant in the day map: use that as a water mask.
float oceanMask(vec3 albedo) {
    return smoothstep(0.02, 0.08, albedo.b - albedo.r);
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 toLight = uLightPos - vWorldPos;
    float dist = length(toLight);
    vec3 L = toLight / dist;
    vec3 V = normalize(uViewPos - vWorldPos);
    vec3 H = normalize(L + V); // Blinn-Phong half vector

    vec4 texel = texture(uAlbedoMap, vUV);
    vec3 albedo = uUseTexture ? texel.rgb : uColor;
    float alpha = uIsRing ? texel.a : 1.0;
    if (alpha < 0.01) discard;

    float nDotL = dot(N, L);
    if (uIsRing) {
        nDotL = abs(nDotL); // a thin ring is lit from either side
        N = faceforward(N, -L, N);
    }

    float attenuation = 1.0 / (uAttenuation.x + uAttenuation.y * dist + uAttenuation.z * dist * dist);
    float diffuse = max(nDotL, 0.0);
    float specular = nDotL > 0.0 ? pow(max(dot(N, H), 0.0), uMaterial.shininess) : 0.0;
    if (uOceanSpecular && uUseTexture) specular *= oceanMask(albedo);

    float shadow = shadowFactor(vWorldPos, nDotL);

    // I = ka*albedo + (1 - shadow) * att * Ilight * (kd*max(N.L,0)*albedo + ks*max(N.H,0)^n)
    vec3 color = uMaterial.ambient * albedo
               + (1.0 - shadow) * attenuation * uLightColor *
                 (uMaterial.diffuse * diffuse * albedo + uMaterial.specular * specular);

    // Day/night terminator: N.L > 0 is day. City lights fade in over a soft
    // band around N.L = 0 (twilight) and are full on the night side.
    if (uHasNightMap && uUseTexture) {
        float night = 1.0 - smoothstep(-0.15, 0.10, dot(N, L));
        color += texture(uNightMap, vUV).rgb * night * 1.2;
    }

    // Thin atmosphere: Fresnel-like rim, only on the sunlit side.
    float rim = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 3.0); // clamp: dot can exceed 1 by rounding
    color += uAtmosphere * rim * smoothstep(-0.2, 0.4, dot(N, L)) * 0.8 * (1.0 - shadow);

    FragColor = vec4(pow(color, vec3(1.0 / 2.2)), alpha); // linear -> display gamma
}
