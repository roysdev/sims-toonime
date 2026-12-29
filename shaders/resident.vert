#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "resident.glsl"

// Matches ResidentPose in renderer.hpp.
struct Pose {
    mat4 world;
    float sole, scale, headSize, torso;
    int face, hairStyle, outfitStyle, model;
    int member, unused0, unused1, unused2;
    mat4 joints[192];
};
layout(set=0, binding=6, std430) readonly buffer Poses {
    Pose poses[];
};
layout(push_constant) uniform Projection {
    mat4 transform;
    uint overlay;
} camera;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
layout(location = 3) in vec3 head;
layout(location = 4) in vec3 masks;
layout(location = 5) in uvec4 joints;
layout(location = 6) in vec4 weights;
layout(location = 7) in uint materialId;

layout(location = 0) out vec3 worldNormal;
layout(location = 1) out vec4 tint;
layout(location = 2) out vec2 texCoord;
layout(location = 3) flat out int slot;
layout(location = 4) out vec3 world;
layout(location = 5) flat out uint surface;
layout(location = 6) flat out int residentIndex;

// ResidentModels::append repeats these steps for portraits. Change both together.
void main() {
    int i = gl_InstanceIndex;
    mat4 skin = poses[i].joints[joints.x]*weights.x + poses[i].joints[joints.y]*weights.y
              + poses[i].joints[joints.z]*weights.z + poses[i].joints[joints.w]*weights.w;
    vec3 shaped = position + residentShape(head, poses[i].face, poses[i].hairStyle)*poses[i].headSize;
    vec3 body = ((skin*vec4(shaped, 1.)).xyz - vec3(0., poses[i].sole, 0.))*poses[i].scale;
    float width = residentWidth(head, poses[i].torso);
    vec3 n = mat3(skin)*normal;
    world = (poses[i].world*vec4(body*vec3(width, 1., 1.), 1.)).xyz;
    worldNormal = normalize(mat3(poses[i].world)*(n/vec3(width, 1., 1.)));
    gl_Position = camera.transform*vec4(world, 1.);
    tint = vec4(residentMasks(masks, position, poses[i].model == 0, poses[i].outfitStyle), 1.);
    texCoord = uv;
    slot = 5 + poses[i].model;
    surface = materialId;
    residentIndex = poses[i].member;
}
