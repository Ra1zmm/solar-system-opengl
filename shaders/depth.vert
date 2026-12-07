#version 330 core
// Shadow pass: render occluders from the Sun into one cube-map face.

layout(location = 0) in vec3 aPosition;

uniform mat4 uModel;
uniform mat4 uLightSpace; // face projection * face view (90 deg FOV)

out vec3 vWorldPos;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPos = world.xyz;
    gl_Position = uLightSpace * world;
}
