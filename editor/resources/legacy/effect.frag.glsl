#version 330 core
in vec3 vWorld;
in vec4 vColor;
in vec2 vUV;
uniform bool uClipField, uUseAtlas;
uniform mat4 uView;
uniform sampler2D uAtlas;
layout(location=0) out vec4 outColor;

vec3 glassHash(vec3 cell) {
    cell=fract(cell*vec3(.1031,.1030,.0973));
    cell+=dot(cell,cell.yxz+33.33);
    return fract((cell.xxy+cell.yxx)*cell.zyx);
}

float glassNoise(vec3 p) {
    vec3 cell=floor(p),f=fract(p);
    f=f*f*(3.0-2.0*f);
    float a=mix(glassHash(cell).x,glassHash(cell+vec3(1,0,0)).x,f.x);
    float b=mix(glassHash(cell+vec3(0,1,0)).x,glassHash(cell+vec3(1,1,0)).x,f.x);
    float c=mix(glassHash(cell+vec3(0,0,1)).x,glassHash(cell+vec3(1,0,1)).x,f.x);
    float d=mix(glassHash(cell+vec3(0,1,1)).x,glassHash(cell+vec3(1,1,1)).x,f.x);
    return mix(mix(a,b,f.y),mix(c,d,f.y),f.z);
}

vec2 glassCells(vec3 p) {
    vec3 cell=floor(p),f=fract(p);
    float closest=8.0,next=8.0;
    for(int z=-1;z<=1;++z) for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x) {
        vec3 offset=vec3(x,y,z);
        vec3 delta=offset+.15+.7*glassHash(cell+offset)-f;
        float distance2=dot(delta,delta);
        if(distance2<closest){next=closest;closest=distance2;}
        else next=min(next,distance2);
    }
    return vec2(sqrt(closest),sqrt(next)-sqrt(closest));
}

vec4 glassCorrosion() {
    float phi=(1.0-vUV.y)*3.14159265,theta=(vUV.x+2.0)*6.28318530;
    vec3 dir=vec3(sin(phi)*cos(theta),cos(phi),sin(phi)*sin(theta));
    float progress=vColor.a;
    vec2 macro=glassCells(dir*2.6);
    float granulation=.7*glassNoise(dir*2.5+vec3(2.1,4.7,1.3))+.3*glassNoise(dir*5.1+vec3(7.0,1.9,3.8));
    float field=.68*granulation+.32*(1.0-macro.x);
    float cutoff=mix(.82,.48,progress);
    float islands=smoothstep(cutoff-.022,cutoff+.018,field);
    vec2 fine=glassCells(dir*3.8);
    float pixelWidth=clamp(fwidth(fine.y)*.65,.009,.055);
    float cracks=1.0-smoothstep(.029,.045+pixelWidth,fine.y);
    float groove=1.0-smoothstep(.06,.105+pixelWidth,fine.y);
    float cut=1.0-smoothstep(.012,.055,abs(field-cutoff));
    float edge=max(cracks,cut*.9);
    float fresnel=pow(max(0.0,1.0-abs(normalize(mat3(uView)*dir).z)),2.8);
    vec3 frost=vColor.rgb*(.27+.42*fresnel);
    vec3 glass=mix(frost,frost*.14,groove);
    vec3 highlight=mix(vColor.rgb,vec3(1.0),.62);
    vec3 color=mix(glass,highlight,edge);
    return vec4(color,min(.98,islands*(.55+.28*groove+.35*edge)+cut*.24));
}

void main(){
    if(uClipField&&(abs(vWorld.x)>4.32||abs(vWorld.z)>2.52))discard;
    vec4 color=vColor;
    if(uUseAtlas)color.a*=texture(uAtlas,vUV).a;
    else if(vUV.x<=-1.0)color=glassCorrosion();
    else if(vUV.x>=2.0){
        float frame=floor(vUV.x)-2.0;
        float y=vUV.y;
        float x=fract(vUV.x)-0.5;
        float bend=0.20*sin(4.6*y+frame*1.5)*y;
        float width=max(0.035,0.42*pow(1.0-y,0.60));
        float plume=1.0-smoothstep(width*0.21,width,abs(x-bend));
        color.a*=plume*smoothstep(0.0,0.12,y)*(1.0-smoothstep(0.44,1.0,y));
    }
    if(color.a<0.008)discard;
    outColor=color;
}
