#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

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
layout(location = 6) flat out int residentIndex;
layout(location = 0) out vec3 worldNormal;
layout(location = 1) out vec4 tint;
layout(location = 2) out vec2 texCoord;
layout(location = 3) flat out int slot;

void main() {
    surface = materialId;
    world = position;
    float dist=distance(position,frame.eye.xyz);
    if (surface==LEAF && camera.overlay==0u) {
        float tier=floor(-textureSlot/8.);
        float diameter=mod(-textureSlot,8.);
        float fade=1.-smoothstep(19.+tier*16.,28.+tier*16.,dist);
        if(tier>1.) fade=1.;
        vec3 line=frame.focus.xyz-frame.eye.xyz;
        float t=clamp(dot(position-frame.eye.xyz,line)/max(dot(line,line),.01),0.,1.);
        if(t<.985) fade*=smoothstep(.44,1.35,distance(position,frame.eye.xyz+t*line));
        vec3 right=vec3(cos(frame.focus.w),0,-sin(frame.focus.w));
        vec3 up=normalize(cross(normalize(-line),right));
        world+=diameter*fade*(right*uv.x+up*uv.y);
        world.xz+=vec2(.104,.047)*gust(position.xz);
    }
    if(surface==GRASS && camera.overlay==0u) {
        float seed=-textureSlot;
        float fade=1.-smoothstep(6.+seed*5.,10.+seed*6.,dist);
        vec2 axis=vec2(cos(seed*37.),sin(seed*37.));
        vec2 bend=vec2(.82,.34)*(.33+gust(position.xz))+axis*.24;
        for(int i=0;i<5;i++) {
            vec2 delta=position.xz-frame.actors[i].xz;
            if(frame.actors[i].w>0.) bend+=delta/max(.03,length(delta))*
                (1.-smoothstep(.08,frame.actors[i].w,length(delta)));
        }
        world.xz+=axis*uv.x*.034*(1.+.6*smoothstep(6.,17.,dist))*fade;
        world+=vec3(bend.x,1.-min(.48,dot(bend,bend)*.22),bend.y)*uv.y*normal.x*fade;
    }
    gl_Position = camera.transform * vec4(world,1.);
    if (camera.overlay != 0u) gl_Position.z = 0.0;
    worldNormal = camera.overlay != 0u ? vec3(0.0) : normal;
    tint = color;
    texCoord = uv;
    slot = max(0,int(textureSlot + 0.5));
    residentIndex = -1;
    if (camera.overlay==0u && (slot==5 || slot==6)) {
        residentIndex = int(color.r);
        tint = vec4(color.gba,1.);
    }
}
