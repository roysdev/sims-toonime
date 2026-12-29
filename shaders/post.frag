#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(constant_id=0) const bool srgbAttachment=false;
layout(binding=3) uniform sampler2D hdr;
layout(binding=4) uniform sampler2D depthMap;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outputColor;

vec3 unproject(vec2 coord,float depth) {
    vec4 point=frame.inverseViewProjection*vec4(coord*2.-1.,depth,1);
    return point.xyz/point.w;
}
float distanceAt(vec2 coord) {
    return distance(frame.eye.xyz,unproject(coord,texture(depthMap,coord).r));
}

vec3 sky(vec3 ray) {
    vec3 horizon=mix(vec3(.19,.20,.51),mix(vec3(1.16,1.47,1.58),vec3(1.98,1.09,.69),frame.ambient.w),frame.sun.w);
    vec3 zenith=mix(vec3(.052,.068,.22),vec3(.17,.64,1.45),frame.sun.w);
    float facing=max(0.,dot(ray,frame.sun.xyz));
    return mix(horizon,zenith,smoothstep(0.,.7,ray.y))+frame.key.rgb*(pow(facing,36.)*.14+smoothstep(.998,.999,facing));
}

void main() {
    float d=texture(depthMap,uv).r;
    vec2 pixel=1./vec2(textureSize(hdr,0));
    vec3 world=unproject(uv,d), ray=normalize(world-frame.eye.xyz);
    vec3 rgb=texture(hdr,uv).rgb;
    float z=distance(world,frame.eye.xyz);
    if (frame.eye.w==0.) {
        vec3 air=sky(ray);
        // Keep the lot clear even when the build camera pulls far above it.
        float fromLotCenter=distance(world.xz,vec2(frame.features.y));
        float haze=smoothstep(18.,54.,min(z,fromLotCenter))*.8;
        rgb=mix(rgb,air,d>=1.?1.:haze);
    }
    float edge=0.;
    if (d<1. && texture(hdr,uv).a>.99) {
        // Second depth differences ignore flat slopes and mark the near side of a silhouette.
        float dx=distanceAt(uv+vec2(pixel.x,0))+distanceAt(uv-vec2(pixel.x,0));
        float dy=distanceAt(uv+vec2(0,pixel.y))+distanceAt(uv-vec2(0,pixel.y));
        edge=smoothstep(.003,.019,(max(dx,dy)-2.*z)/max(z,1.))*(1.-smoothstep(12.,38.,z));
    }
    vec3 halo=vec3(0.);
    for(int i=0;i<4;i++) {
        vec2 stepUV=pixel*vec2((i&1)==0?1:-1,(i&2)==0?1:-1);
        vec3 neighbor=texture(hdr,uv+stepUV).rgb;
        rgb=mix(rgb,neighbor,.048*edge);
        halo+=max(texture(hdr,uv+stepUV*4.).rgb-1.12,vec3(0.));
    }
    rgb=(rgb+halo*.022)*frame.settings.y;
    // Compress highlights together so painted pigments keep their hue.
    float peak=max(rgb.r,max(rgb.g,rgb.b));
    if(peak>.68) rgb*=(1.-.32/(1.+(peak-.68)/.32))/peak;
    rgb=mix(vec3(dot(rgb,vec3(.213,.715,.072))),rgb,1.065);
    rgb=mix(rgb,min(rgb,vec3(.026,.016,.052)),frame.settings.x*edge);
    rgb=clamp(rgb,0.,1.);
    outputColor=vec4(srgbAttachment?rgb:mix(1.055*pow(rgb,vec3(1./2.4))-.055,12.92*rgb,lessThan(rgb,vec3(.0031308))),1.);
}
