#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "resident.glsl"
layout(binding=0) uniform sampler2D images[13];
layout(binding=2) uniform sampler2D shadowMap;
layout(binding=5) uniform sampler2DArray surfaceMaps;
layout(location=0) in vec3 worldNormal;
layout(location=1) in vec4 tint;
layout(location=2) in vec2 texCoord;
layout(location=3) flat in int slot;
layout(location=4) in vec3 world;
layout(location=5) flat in uint surface;
layout(location=6) flat in int residentIndex;
layout(location=0) out vec4 outColor;
const float PI=3.14159265;

vec4 sampleMap(int index) {
    switch(index) {
        case 1: return texture(images[1],texCoord);
        case 2: return texture(images[2],texCoord);
        case 3: return texture(images[3],texCoord);
        case 4: return texture(images[4],texCoord);
        case 5: return texture(images[5],texCoord);
        case 6: return texture(images[6],texCoord);
        case 7: return texture(images[7],texCoord);
        case 8: return texture(images[8],texCoord);
        case 9: return texture(images[9],texCoord);
        case 10: return texture(images[10],texCoord);
        case 12: return texture(images[12],texCoord);
        case 11: return texture(images[11],texCoord);
        default: return vec4(1);
    }
}

vec3 linearColor(vec3 c) {
    return mix(pow(max((c+.055)/1.055,vec3(0)),vec3(2.4)),c/12.92,lessThan(c,vec3(.04045)));
}

float visibility(vec3 n) {
    if(frame.features.x<.5) return 1.;
    vec3 q=(frame.lightMatrix*vec4(world+n*.009,1)).xyz;
    vec2 uv=q.xy*.5+.5;
    vec2 texel=1./vec2(textureSize(shadowMap,0));
    if (max(abs(q.x),abs(q.y))>.997 || q.z<0. || q.z>1.) return 1.;
    float total=0.;
    for (int y=-1;y<=1;y++) for (int x=-1;x<=1;x++)
        total+=step(q.z-.00007,texture(shadowMap,uv+vec2(x,y)*texel).r);
    return total/9.;
}

// Each texture set has two layers. One holds albedo and occlusion, the next normal XY,
// roughness and metalness.
struct Pbr {
    vec3 base, normal;
    float occlusion, rough, metal;
};

vec2 slopeOf(vec4 detail) {
    vec2 xy=detail.xy*2.-1.;
    return xy/sqrt(max(1.-dot(xy,xy),.05));
}

// Staggered boards of the oak set. Every board starts elsewhere in the grain, so a floor never repeats.
const vec2 PLANK=vec2(1.83,.217);
void plank(vec2 p,out vec2 start,out vec2 slope,out float gap,out float shade) {
    p.x+=floor(p.y/PLANK.y)*.731;
    vec2 board=floor(p/PLANK);
    vec3 r=fract(sin(vec3(dot(board,vec2(35.51,14.29)),dot(board,vec2(12.98,78.23)),dot(board,vec2(63.72,10.87))))*2345.3);
    vec2 edge=(.5-abs(fract(p/PLANK)-.5))*PLANK;
    float blur=.6*max(fwidth(p.y),.0006);
    // Rounded boards with one clean painted line between them.
    const float corner=.026;
    float inside=min(min(edge.x,edge.y),corner-length(max(corner-edge,vec2(0))));
    gap=mix(1.,smoothstep(.0032-blur,.0032+blur,inside),clamp(.0045/blur,.3,1.));
    vec2 bevel=1.-smoothstep(vec2(.004),vec2(.014),edge);
    slope=sign(fract(p/PLANK)-.5)*bevel*.22*clamp(.008/blur,0.,1.);
    start=r.xy;
    shade=.94+.05*floor(r.z*3.);
}

// Interpolate two independent currents. The smaller one bends around broad swells.
vec2 waterHash(vec2 cell) {
    vec3 h=fract(cell.xyx*vec3(.1031,.1030,.0973));
    h+=dot(h,h.yzx+33.33);
    return 2.*fract((h.xx+h.yz)*h.zy)-1.;
}

vec2 waterFlow(vec2 p) {
    vec2 cell=floor(p), f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(waterHash(cell),waterHash(cell+vec2(1,0)),f.x),
               mix(waterHash(cell+vec2(0,1)),waterHash(cell+1.),f.x),f.y);
}

vec3 waterPaint(Material mat,vec3 deep,vec3 g) {
    // A negative distance means there is no bank on that side. Pools have neither.
    bool pool=texCoord.x<-.5, river=texCoord.y>-.5;
    float t=frame.settings.z;
    vec2 flow=river ? vec2(0.,.28) : pool ? vec2(.04,.03) : vec2(.16,.04);
    vec2 p=world.xz-flow*t;
    vec2 swell=waterFlow(p*vec2(.49,.35)+.12*sin(p.yx+.32*t));
    vec2 drift=waterFlow(p*vec2(3.5,2.8)+swell+vec2(.22,.17)*t);
    vec2 ripple=waterFlow(mat2(1.24,.68,-.68,1.24)*p+.66*swell+.23*drift+vec2(.13,-.12)*t);
    vec2 slope=.64*swell+.36*ripple;
    // The 8x8 mip contributes only broad variations in tint, never individual strokes.
    float layer=float(mat.maps.x*2-2);
    float paint=textureLod(surfaceMaps,vec3(p*mat.detail.xy+.18*slope,layer),6.).r
               -textureLod(surfaceMaps,vec3(.5,.5,layer),16.).r;
    float wave=slope.x+.48*slope.y+paint*5.;
    float light=.6*smoothstep(-.68,.65,wave)+.4*smoothstep(.03,.29,wave);
    vec3 color=deep*mix(.85,1.10,light);
    if(!pool) {
        float bank=river ? min(texCoord.x,texCoord.y) : texCoord.x;
        float depth=bank/(river ? 2.7 : 5.6);
        depth+=.15*wave*smoothstep(0.,.34,depth);
        // Soft cel steps like NPR GE's shallows, with a continuous transition at the sand.
        float tone=.65*smoothstep(.02,1.15,depth)+.18*smoothstep(.17,.41,depth)
                   +.17*smoothstep(.55,.81,depth);
        vec3 shallow=mix(vec3(.33,.82,.69),vec3(.014,.46,.49),smoothstep(0.,.48,depth));
        shallow*=mix(.95,1.05,light);
        color=mix(shallow,color,tone);
    }

    // Ripple slopes break up the reflected sky. At grazing angles the horizon dominates.
    vec3 v=normalize(frame.eye.xyz-world);
    vec3 n=normalize(g+vec3(slope.x,0,slope.y)*(pool ? .12 : .24));
    float horizon=1.-clamp(dot(n,v),0.,1.);
    float sunset=smoothstep(.67,1.,frame.ambient.w)*frame.sun.w;
    vec3 sky=mix(vec3(.12,.59,.74),vec3(1.,.46,.34),sunset);
    float cloud=smoothstep(.08,.64,ripple.x+.72*swell.y);
    float reflection=(.026+.72*horizon*horizon)*(.5+.8*cloud);
    return mix(color,sky,reflection);
}

Pbr surfaceAt(Material mat,vec3 g,vec3 base) {
    Pbr s=Pbr(base,g,1.,mat.factors.x,mat.factors.y);
    if(mat.maps.x==0 || slot!=0) return s;
    if(surface==WATER) {
        s.base=waterPaint(mat,base,g);
        return s;
    }
    vec2 p=surface==FLOOR ? world.xz : texCoord;
    vec2 uv=p*mat.detail.xy, a=dFdx(uv), b=dFdy(uv);
    vec3 dx=dFdx(world), dy=dFdy(world);
    float layer=float(mat.maps.x*2-2);
    vec2 slope=vec2(0);
    float gap=1.;
    if(surface==FLOOR) {
        vec2 start; float shade;
        plank(p,start,slope,gap,shade);
        uv+=start;
        s.base*=shade;
    }
    vec4 color=textureGrad(surfaceMaps,vec3(uv,layer),a,b);
    vec4 detail=textureGrad(surfaceMaps,vec3(uv,layer+1.),a,b);
    vec2 bump=slopeOf(detail);
    // The last level is the set's average color. Dividing by it leaves the paint color in charge.
    vec3 average=linearColor(textureLod(surfaceMaps,vec3(.5,.5,layer),16.).rgb);
    s.base*=mix(vec3(1),linearColor(color.rgb)/max(average,vec3(.02)),mat.detail.w)*mix(vec3(.72,.60,.52),vec3(1),gap);
    s.occlusion=mix(1.,color.a,mat.factors.z)*mix(.85,1.,gap);
    s.rough=clamp(mat.factors.x*detail.b+.15*(1.-gap),.045,1.);
    s.metal=mat.factors.y*detail.a;

    // Solve for the directions of increasing U and V. Green points up the image, against V.
    float det=a.x*b.y-b.x*a.y;
    if(abs(det)<1e-14) return s;
    vec3 tangent=(dx*b.y-dy*a.y)/det, bitangent=(dy*a.x-dx*b.x)/det;
    tangent-=g*dot(tangent,g);
    bitangent-=g*dot(bitangent,g);
    if(min(dot(tangent,tangent),dot(bitangent,bitangent))<1e-12) return s;
    bump=bump*mat.detail.z*vec2(1,-1)+slope;
    s.normal=normalize(g+normalize(tangent)*bump.x+normalize(bitangent)*bump.y);
    return s;
}

// Karis' fit of the split-sum environment BRDF.
vec3 environmentBrdf(vec3 f0,float rough,float nv) {
    vec4 r=rough*vec4(-1.,-.0275,-.572,.022)+vec4(1.,.0425,1.04,-.04);
    float a=min(r.x*r.x,exp2(-9.28*nv))*r.x+r.y;
    vec2 ab=vec2(-1.04,1.04)*a+r.zw;
    return f0*ab.x+ab.y;
}

// Ground, horizon and zenith in the reflected direction. Rough surfaces see a wider blend.
vec3 environment(vec3 r,float rough) {
    float spread=mix(.07,1.,rough);
    vec3 horizon=mix(vec3(.80,.90,1.),vec3(1.12,.86,.68),frame.ambient.w);
    vec3 above=mix(horizon,vec3(.45,.68,1.),smoothstep(0.,1.,r.y)*(1.-.5*rough));
    return mix(vec3(.25,.2,.18),above,smoothstep(-spread,spread,r.y))*mix(.34,1.,frame.sun.w);
}

// Cartoon Open World's diffuse ramp, GGX lobe, glint compression and lit rim.
// The band follows the smooth surface g. The normal map adds relief inside it and shapes the highlight.
vec3 direct(vec3 l,vec3 g,vec3 n,vec3 v,vec3 base,float metal,float rough) {
    float gl=max(dot(g,l),0.), nl=max(dot(n,l),0.), nv=max(dot(n,v),.001);
    vec3 h=normalize(l+v);
    float nh=max(dot(n,h),0.);
    float a2=pow(rough,4.);
    float k=(rough+1.)*(rough+1.)/8.;
    float D=a2/(PI*pow(nh*nh*(a2-1.)+1.,2.));
    float G=nl*nv/((nl*(1.-k)+k)*(nv*(1.-k)+k));
    vec3 f0=mix(vec3(surface==COAT?.07:.04),base,metal);
    vec3 F=f0+(1.-f0)*pow(1.-clamp(dot(h,v),0.,1.),5.);
    vec3 spec=D*G*F/max(4.*nv,.0001);
    float cel=frame.cartoon.x,width=frame.cartoon.y;
    float band=.055*smoothstep(0.,.1,gl)+.78*smoothstep(.32-width,.32+width,gl);
    band*=clamp(1.+1.5*(nl-gl),.5,1.5);
    vec3 diffuse=(1.-F)*(1.-metal)*base/PI*mix(nl,band,cel);
    float rim=(1.-smoothstep(.09,.22,nv))*smoothstep(.08,.35,nl)*(1.-smoothstep(.65,.93,abs(n.y)));
    vec3 edge=vec3(1.,.86,.6)*rim*cel*frame.cartoon.w*(1.-metal)/PI;
    float peak=max(spec.x,max(spec.y,spec.z));
    float matte=.9*cel*(1.-metal)*smoothstep(.18,.38,rough);
    if(surface==COAT) matte*=.1;
    spec=mix(spec,spec*(.14*smoothstep(.045,.065,peak)/max(peak,.001)),matte);
    if(surface==CLOTH) spec+=.12*sqrt(base)*pow(1.-nv,4.)*nl;
    if(surface==SKIN) diffuse+=vec3(.09,.028,.016)*base*max(-dot(n,l),0.);
    return diffuse+spec+edge;
}

void main() {
    if (surface==LEAF && canopyCutout(texCoord)) discard;
    Material mat=frame.materials[surface];
    vec4 tex=sampleMap(slot);
    float alpha=tint.a*tex.a;
    if(alpha<max(.002,float(mat.maps.w)*.001)) discard;
    bool resident=residentIndex>=0;
    vec3 base=resident ? linearColor(residentAlbedo(tex.rgb,slot==5,tint.rgb,frame.residents[residentIndex]))
                       : linearColor(tint.rgb)*linearColor(tex.rgb);
    vec3 g=dot(worldNormal,worldNormal)>.00001?normalize(worldNormal):vec3(0,1,0);
    Pbr s=surfaceAt(mat,g,base);
    base=s.base;
    vec3 n=s.normal;
    float rough=max(s.rough,.045), metal=s.metal;
    if(resident && surface==HAIR) rough=.56;
    vec3 v=normalize(frame.eye.xyz-world);
    if(surface==TURF) base=mix(base,meadowAlbedo(world.xz*.7,base),.55);
    if(surface==LAWN || surface==GRASS) {
        if(surface==GRASS) n=g=vec3(0,1,0);
        base=meadowAlbedo(world.xz,base);
        if(surface==GRASS) base=base*mix(vec3(.73,.79,.8),vec3(1.54,1.23,.87),texCoord.y)+vec3(.034,.038,.004)*texCoord.y;
    }
    float shade=visibility(g);
    float cool=frame.cartoon.x*frame.cartoon.z*frame.sun.w;
    vec3 fill=frame.ambient.rgb*mix(vec3(1),vec3(1.85,1.3,2.65),cool*(1.-.75*shade));
    vec3 f0=mix(vec3(surface==COAT?.07:.04),base,metal);
    vec3 around=environment(reflect(-v,n),rough);
    // Metal has no pigment of its own. Warm its reflection so brass stays gold under a blue sky.
    around=mix(around,dot(around,vec3(.213,.715,.072))*vec3(1.5,1.3,1.06),.75*metal);
    vec3 mirror=around*environmentBrdf(f0,rough,max(abs(dot(n,v)),.001));
    // Relief facing up catches more of the sky, which keeps texture readable in shade.
    vec3 light=(base*(1.-metal)*fill*(.86+.14*g.y+.3*(n.y-g.y))+mirror)*s.occlusion;
    light+=direct(frame.sun.xyz,g,n,v,base,metal,rough)*frame.key.rgb*shade;
    if(surface==LEAF) {
        float nl=max(dot(n,frame.sun.xyz),0.);
        float lit=smoothstep(.26,.40,nl);
        float through=pow(max(0.,dot(v,-frame.sun.xyz)),4.);
        vec3 pigment=base*mix(.92,1.11,texCoord.y+.5);
        vec3 diffuse=pigment*mix(vec3(.74,.87,.96),vec3(1.09,1.03,.89),lit);
        light=pigment*fill+frame.key.rgb*mix(.12,1.,shade)*
            (diffuse*(.12*nl+lit*(.28+.16*nl))+pigment*vec3(1.65,1.05,.40)*through*.37);
    }
    for(int i=0;i<int(frame.settings.w);++i) {
        vec3 d=frame.lamps[i].xyz-world;
        float attenuation=frame.lamps[i].w/(.35+dot(d,d));
        light+=direct(normalize(d),g,n,v,base,metal,rough)*vec3(2.4,1.45,.68)*attenuation;
    }
    light+=mat.factors.w*base*linearColor(sampleMap(mat.maps.z).rgb);
    if(surface==GRASS || surface==LAWN) alpha=min(alpha,.985);
    // Already white after tone mapping. More would spill a star through the four-tap bloom.
    outColor=vec4(clamp(light,vec3(0),vec3(3.5)),alpha);
}
