#version 450

layout(push_constant) uniform Projection {
    mat4 transform;
    uint overlay;
} camera;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 color;
layout(location = 3) in vec2 uv;
layout(location = 4) in float textureSlot;

layout(location = 5) in uint materialId;
layout(location = 4) out vec3 world;
layout(location = 5) flat out uint surface;
layout(location = 0) out vec3 worldNormal;
layout(location = 1) out vec4 tint;
layout(location = 2) out vec2 texCoord;
layout(location = 3) flat out int slot;

void main() {
    surface = materialId;
    world = position;
    gl_Position = camera.transform * vec4(position, 1.0);
    if (camera.overlay != 0u) gl_Position.z = 0.0;
    worldNormal = camera.overlay != 0u ? vec3(0.0) : normal;
    tint = color;
    texCoord = uv;
    slot = int(textureSlot + 0.5);
}
