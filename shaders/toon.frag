#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(binding=0) uniform sampler2D images[13];
layout(binding=2) uniform sampler2D shadowMap;
layout(location=0) in vec3 worldNormal;
layout(location=1) in vec4 tint;
layout(location=2) in vec2 texCoord;
layout(location=3) flat in int slot;
layout(location=4) in vec3 world;
layout(location=5) flat in uint surface;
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

vec3 mappedNormal(vec3 n,int index) {
    if(index==0) return n;
    vec3 dx=dFdx(world), dy=dFdy(world);
    vec2 a=dFdx(texCoord), b=dFdy(texCoord);
    float det=a.x*b.y-b.x*a.y;
    if(abs(det)<1e-10) return n;
    vec3 tangent=(dx*b.y-dy*a.y)/det;
    tangent-=n*dot(tangent,n);
    if(dot(tangent,tangent)<1e-9) return n;
    tangent=normalize(tangent);
    vec3 bitangent=cross(n,tangent)*sign(dot(cross(dx,dy),n)*det);
    vec2 slope=(sampleMap(index).xy*2.-1.)*mix(1.,.15,frame.cartoon.x);
    return normalize(n+tangent*slope.x+bitangent*slope.y);
}

// Cartoon Open World's diffuse ramp, GGX lobe, glint compression and lit rim.
vec3 direct(vec3 l,vec3 n,vec3 v,vec3 base,float metal,float rough) {
    float nl=max(dot(n,l),0.), nv=max(dot(n,v),.001);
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
    float band=.055*smoothstep(0.,.1,nl)+.78*smoothstep(.32-width,.32+width,nl);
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

// Mirror each hand-painted swatch inside its own gutter. Derivatives stay continuous
// at the folds so the atlas never selects a low mip containing neighboring swatches.
vec3 swatch(vec2 p,vec2 tile) {
    vec2 uv=1.-abs(mod(p,2.)-1.);
    return textureGrad(images[12],tile*.5+.023+.454*uv,.454*dFdx(p),.454*dFdy(p)).rgb;
}
vec3 painted(vec3 base) {
    if (surface==OAK || surface==FLOOR) {
        vec2 p=texCoord;
        if(surface==FLOOR) {
            float row=floor(world.z/.217);
            p=vec2(world.x+row*.731,world.z);
            vec2 plank=p/vec2(1.83,.217);
            vec2 d=abs(fract(plank+.5)-.5)*vec2(1.83,.217);
            float seam=smoothstep(.0,.006+fwidth(world.z)*.4,min(d.x,d.y));
            float variation=fract(sin(dot(floor(plank),vec2(35.51,14.29)))*2345.3);
            base*=mix(.89,1.04,variation)*mix(.71,1.,seam);
        }
        vec3 grain=swatch(p*vec2(.77,1.8),vec2(0));
        return base*mix(vec3(1),grain/vec3(.87,.68,.46),.78);
    }
    if(surface==CLOTH && slot==0) return base*swatch(texCoord*3.,vec2(1,0))/vec3(.91,.83,.73);
    if(surface==PLASTER) {
        vec2 p=vec2(world.x+world.z,world.y);
        return base*swatch(p*.92,vec2(0,1))/vec3(.99,.92,.80);
    }
    if(surface==CERAMIC) return base*swatch(texCoord,vec2(1))/.87;
    return base;
}

void main() {
    if (surface==LEAF && canopyCutout(texCoord)) discard;
    Material mat=frame.materials[surface];
    vec4 tex=sampleMap(slot);
    float alpha=tint.a*tex.a;
    if(alpha<max(.002,float(mat.maps.w)*.001)) discard;
    vec3 base=painted(linearColor(tint.rgb)*linearColor(tex.rgb));
    vec3 n=dot(worldNormal,worldNormal)>.00001?normalize(worldNormal):vec3(0,1,0);
    n=mappedNormal(n,mat.maps.x);
    // Mask by pigment per fragment. The teal atlas has almost zero red in
    // the vest, so recover the painted value before applying a new color.
    if ((slot==5 || slot==6) && any(lessThan(tint.rgb,vec3(.998)))) {
        bool jacket = slot==5 ? tex.r>1.65*tex.g && tex.g<.53 :
            tex.g>.18 && tex.g>tex.b*.64 && tex.b>tex.r*1.25;
        float brightness = jacket ? (slot==5 ? tex.r/.72 : tex.g/.35) :
            (surface==SKIN ? tex.r/(slot==5?.84:.68) : 0.);
        base=brightness>0. ? linearColor(tint.rgb*clamp(brightness,.46,1.38)) : linearColor(tex.rgb);
    }
    vec3 orm=sampleMap(mat.maps.y).rgb;
    float rough=clamp(mat.factors.x*orm.g,.09,1.);
    float metal=mat.factors.y*orm.b;
    vec3 v=normalize(frame.eye.xyz-world);
    if(surface==LAWN || surface==GRASS) {
        n=vec3(0,1,0);
        base=meadowAlbedo(world.xz,base);
        if(surface==GRASS) base=base*mix(vec3(.73,.79,.8),vec3(1.54,1.23,.87),texCoord.y)+vec3(.034,.038,.004)*texCoord.y;
    }
    float shade=visibility(n);
    float cool=frame.cartoon.x*frame.cartoon.z*frame.sun.w;
    vec3 fill=frame.ambient.rgb*mix(vec3(1),vec3(1.85,1.3,2.65),cool*(1.-.75*shade));
    vec3 sky=mix(vec3(.25,.2,.18),vec3(.66,.81,1.),.5+.5*reflect(-v,n).y);
    vec3 light=(base*(1.-metal)*fill*(.86+.14*n.y)+sky*mix(vec3(.04),base,metal)*(1.-.55*rough))*
               mix(1.,orm.r,mat.factors.z);
    light+=direct(frame.sun.xyz,n,v,base,metal,rough)*frame.key.rgb*shade;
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
        light+=direct(normalize(d),n,v,base,metal,rough)*vec3(2.4,1.45,.68)*attenuation;
    }
    light+=mat.factors.w*base*linearColor(sampleMap(mat.maps.z).rgb);
    if(surface==GRASS || surface==LAWN) alpha=min(alpha,.985);
    outColor=vec4(max(light,vec3(0)),alpha);
}
