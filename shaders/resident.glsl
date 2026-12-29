// Shared with C++ through GLM. resident.cpp poses portraits with the shape functions
// and portraits.cpp colors them.

// Offset for the face and hair controls. Positions are relative to the head joint, in units of
// joint-to-crown height. Vertices at a UV seam must move together, so every falloff depends on
// position alone.
vec3 residentShape(vec3 q, int face, int hairStyle) {
    vec3 offset = vec3(0.f);
    if (face != 0) {
        float jaw = smoothstep(-.04f, .13f, q.y) * (1.f - smoothstep(.18f, .41f, q.y)) *
            smoothstep(.09f, .29f, q.z);
        offset.x = q.x * jaw * (face == 1 ? -.14f : .15f);
        offset.y = jaw * (face == 1 ? -.025f : .018f);
    }
    float crown = smoothstep(.46f, .98f, q.y);
    if (hairStyle == 1) offset.x += .16f * crown;
    if (hairStyle == 2) {
        float sides = smoothstep(.21f, .40f, abs(q.x)) * smoothstep(0.f, .5f, q.y);
        offset.x += .20f * sides * q.x;
        offset.z += .10f * crown * q.z;
    }
    if (hairStyle == 3) {
        offset.y += .15f * crown;
        offset.z -= .11f * crown;
    }
    return offset;
}
// The build setting widens the torso and fades out at the neck.
float residentWidth(vec3 q, float torso) {
    return mix(torso, 1.f, smoothstep(-.4f, 0.f, q.y));
}
// Hair, jacket and cheek regions. A negative jacket marks the sport outfit's pale stripes.
vec3 residentMasks(vec3 masks, vec3 bind, bool flor, int outfitStyle) {
    float band = flor ? 1.21f : 1.32f;
    if (outfitStyle == 2 && (abs(bind.x) > .25f || abs(bind.y - band) < .055f)) masks.g = -masks.g;
    return masks;
}

// Work in the painted atlas's sRGB space before the lighting pass converts it to linear.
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
