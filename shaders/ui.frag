#version 450

layout(constant_id = 0) const bool srgbAttachment = false;
layout(set = 0, binding = 0) uniform sampler2D images[13];
layout(location = 0) in vec3 worldNormal;
layout(location = 1) in vec4 tint;
layout(location = 2) in vec2 texCoord;
layout(location = 3) flat in int slot;
layout(location = 0) out vec4 outColor;

// Minified text needs coverage over a screen pixel. Keep samples within the atlas's
// three-texel gutter so nearby letters never leak in through coarse mip levels.
vec4 glyph() {
    vec2 texel = 1.0 / vec2(textureSize(images[1], 0));
    vec2 footprint = min(fwidth(texCoord), 6.0 * texel);
    if (all(lessThanEqual(footprint, 1.25 * texel))) return textureLod(images[1], texCoord, 0.0);
    float coverage = 0.0;
    for (int y = -3; y <= 3; y += 2)
        for (int x = -3; x <= 3; x += 2)
            coverage += textureLod(images[1], texCoord + vec2(x, y) * footprint / 8.0, 0.0).a;
    return vec4(1.0, 1.0, 1.0, coverage / 16.0);
}

// Constant sampler indices keep the pipeline usable on Vulkan 1.0 devices.
vec4 material() {
    switch (slot) {
        case 1: return glyph();
        case 2: return texture(images[2], texCoord);
        case 3: return texture(images[3], texCoord);
        case 4: return texture(images[4], texCoord);
        case 5: return texture(images[5], texCoord);
        case 6: return texture(images[6], texCoord);
        case 7: return texture(images[7], texCoord, -0.35);
        case 8: return texture(images[8], texCoord, -0.45);
        case 9: return texture(images[9], texCoord, -0.45);
        case 10: return texture(images[10], texCoord, -0.45);
        case 12: return texture(images[12], texCoord, -0.45);
        case 11: return texture(images[11], texCoord, -0.45);
        default: return vec4(1.0);
    }
}

void main() {
    vec4 color = tint * material();
    if (color.a < 0.002) discard;
    if (srgbAttachment) {
        color.rgb = mix(pow((color.rgb + 0.055) / 1.055, vec3(2.4)),
                        color.rgb / 12.92, lessThanEqual(color.rgb, vec3(0.04045)));
    }
    outColor = color;
}
