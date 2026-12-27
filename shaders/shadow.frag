#version 450
layout(location=1) in vec4 tint;
layout(location=5) flat in uint surface;
void main() {
    if (tint.a < .99 || surface == 14u) discard;
}
