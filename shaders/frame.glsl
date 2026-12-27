struct Material {
    vec4 factors;
    ivec4 maps;
};
layout(set=0,binding=1,std140) uniform Frame {
    mat4 lightMatrix, inverseViewProjection;
    vec4 eye, sun, ambient, key, cartoon, settings;
    vec4 lamps[12];
    Material materials[16];
} frame;

const uint SKIN=1u, COAT=2u, CLOTH=3u, LEAF=4u, OAK=5u, METAL=6u, CERAMIC=7u,
           BULB=8u, PLASTER=9u, FLOOR=10u, LAWN=11u, GRASS=12u, BARK=13u, GLASS=14u, HAIR=15u;
