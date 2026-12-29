// Shared with the GLM portrait rasterizer in portraits.cpp. Work in the
// painted atlas's sRGB space before the lighting pass converts it to linear.
vec3 residentAlbedo(vec3 c, bool flor, vec3 masks, ResidentColors colors) {
    vec3 reference = flor ? vec3(.78f, .54f, .43f) : vec3(.73f, .50f, .36f);
    float fleck = smoothstep(.36f, .56f, c.b) * (1.f - smoothstep(.04f, .16f, c.r - c.g));
    c = mix(c, reference, masks.b * fleck);

    // Refine the bind-pose masks at the hairline and collar using the sampled pigment.
    float hair = flor ? 1.f - smoothstep(.34f, .56f, c.r) :
        (1.f - smoothstep(.14f, .27f, c.g)) * smoothstep(.015f, .075f, c.b - c.r);
    hair *= masks.r;
    float fabric = flor ? smoothstep(.09f, .21f, c.r - 1.45f * c.g) :
        smoothstep(.12f, .24f, c.g) * smoothstep(.13f, .25f, c.b - c.r);
    fabric *= abs(masks.g);
    float skin = smoothstep(.045f, .14f, c.r - c.g) * smoothstep(.08f, .23f, c.g) *
        (1.f - smoothstep(.01f, .12f, c.b - c.g)) * (1.f - hair) * (1.f - fabric);

    // Keep the original highlights, blush and painted shadows.
    vec3 result = c + (vec3(colors.skin) - reference) * (c.r / reference.r) * skin * colors.skin.a;
    float value = flor ? c.r / .27f : c.b / .16f;
    result = mix(result, vec3(colors.hair) * clamp(value, .38f, 1.65f), hair * colors.hair.a);
    vec3 jacket = masks.g < 0.f ? vec3(.97f, .95f, .89f) : vec3(colors.jacket);
    float brightness = clamp(flor ? c.r / .72f : c.g / .35f, .46f, 1.38f);
    return max(vec3(0.f), mix(result, jacket * brightness, fabric));
}
