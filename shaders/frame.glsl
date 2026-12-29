struct Material {
    vec4 factors, detail;
    ivec4 maps;
};
struct ResidentColors {
    vec4 skin, hair, jacket;
};
layout(set=0,binding=1,std140) uniform Frame {
    mat4 lightMatrix, inverseViewProjection;
    vec4 eye, sun, ambient, key, cartoon, settings;
    vec4 lamps[12];
    Material materials[28];
    vec4 actors[5];
    vec4 focus, features;
    ResidentColors residents[5];
} frame;

const uint SKIN=1u, COAT=2u, CLOTH=3u, LEAF=4u, OAK=5u, METAL=6u, CERAMIC=7u,
           BULB=8u, PLASTER=9u, FLOOR=10u, LAWN=11u, GRASS=12u, BARK=13u, GLASS=14u, HAIR=15u,
           PAINTED=16u, TERRAZZO=17u, TILE=18u, ROOF=19u, BRICK=20u, PAVING=21u, ASPHALT=22u,
           SAND=23u, TURF=24u, HEDGE=25u, TERRACOTTA=26u, WATER=27u;

float gust(vec2 p) {
    float t=frame.settings.z;
    return sin(dot(p,vec2(.83,.42))-t*1.8+.38*sin(p.y*.9+t*.6))*.56+
           sin(dot(p,vec2(1.73,-.71))-t*2.5)*.21;
}
vec3 meadowAlbedo(vec2 p,vec3 base) {
    float swath=sin(dot(p,vec2(.33,.17))+.7*sin(.66*p.y))
              +.65*cos(dot(p,vec2(.19,-.54)))+.14*sin(p.x*3.+p.y*4.);
    return base*mix(vec3(.62,.83,1.18),vec3(1.29,1.16,.78),smoothstep(-1.7,1.7,swath));
}
bool canopyCutout(vec2 xy) {
    vec2 p=2.*xy;
    float a=atan(p.y,p.x);
    float edge=.83+.085*cos(7.*a)+.066*sin(13.*a)+.032*cos(21.*a);
    return dot(p,p)>edge*edge;
}
