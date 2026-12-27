#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(location=2) in vec2 texCoord;
layout(location=1) in vec4 tint;
layout(location=5) flat in uint surface;
void main() {
    if (tint.a < .99 || surface == GLASS || surface == GRASS || (surface==LEAF && canopyCutout(texCoord))) discard;
}
