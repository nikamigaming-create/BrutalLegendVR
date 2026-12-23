#pragma once
namespace blvr_xr_host {
// Everything is drawn in stage space: metres, floor at y=0, player at the
// origin facing -Z. Colours are linear; the target applies sRGB.
inline constexpr const char* OpeningShaderA=R"(
cbuffer Frame:register(b0){
    row_major float4x4 vp,world,shadowVp,toTable;
    float4 color,mode,eye,power,peel,film,shade,lift,extra;
};
cbuffer Skeleton:register(b1){row_major float4x4 bones[256];};
cbuffer Contact:register(b2){row_major float4x4 contact[256];};
Texture2D diffuse:register(t0);Texture2D bump:register(t1);Texture2D stone:register(t2);
Texture2D heldFilm:register(t3);Texture2D tableFilm:register(t4);Texture2D skinFilm:register(t5);
Texture2D<float> shadowMap:register(t6);
SamplerState wrapS:register(s0);SamplerState mirrorS:register(s1);SamplerComparisonState shadowS:register(s2);
static const float2 FilmSize=float2(.672,.378);
struct Vertex{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;float4 weights:BLENDWEIGHT;uint4 joints:BLENDINDICES;};
struct Pixel{float4 p:SV_POSITION;float3 w:TEXCOORD0;float3 n:TEXCOORD1;float2 uv:TEXCOORD2;float3 tint:TEXCOORD3;
    float3 on:TEXCOORD4;nointerpolation uint surface:TEXCOORD5;};
// mode: x kind, y skinned, z time, w has normal map. extra: x mirrored pass,
// y on the album table, z invite glow, w flash.
float hash(float2 p){return frac(sin(dot(p,float2(127.1,311.7)))*43758.5453);}
float noise(float2 p){float2 i=floor(p),f=frac(p);f=f*f*(3-2*f);
    return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),lerp(hash(i+float2(0,1)),hash(i+1),f.x),f.y);}
float fbm(float2 p){float s=0,a=.5;[unroll]for(int i=0;i<4;++i){s+=a*noise(p);p=p*2.07+17.3;a*=.5;}return s;}
Pixel vsMain(Vertex v){
    float4 p=float4(v.p,1);float3 n=v.n;Pixel o;o.on=0;
    if(mode.y>.5){
        row_major float4x4 skin=bones[v.joints.x]*v.weights.x+bones[v.joints.y]*v.weights.y+bones[v.joints.z]*v.weights.z+bones[v.joints.w]*v.weights.w;
        row_major float4x4 rest=contact[v.joints.x]*v.weights.x+contact[v.joints.y]*v.weights.y+contact[v.joints.z]*v.weights.z+contact[v.joints.w]*v.weights.w;
        o.on=mul(p,rest).xyz; // where this skin lay on the table when it was still a picture
        p=mul(p,skin);n=mul(float4(n,0),skin).xyz;
    }
    float4 w=mul(p,world);n=mul(float4(n,0),world).xyz;
    if(mode.y>.5&&extra.y>.5){
        // Rising out of the photograph: depth grows from nothing to solid.
        float swell=o.on.x<0?peel.x:peel.y;
        float h=mul(w,toTable).y;float3 up=normalize(float3(toTable._12,toTable._22,toTable._32));
        float squashed=max(h,0)*swell+.0012;
        w.xyz+=up*(lerp(squashed,max(h,.0012),smoothstep(.85,1,swell))-h)*(swell<1?1:0);
    }
    if(extra.x>.5)w.y=-w.y;
    o.w=w.xyz;o.p=mul(w,vp);o.n=n;o.uv=v.uv;o.tint=v.weights.rgb;o.surface=v.joints.x;return o;
}
float4 vsShadow(Vertex v):SV_POSITION{
    float4 p=float4(v.p,1);
    if(mode.y>.5)p=mul(p,bones[v.joints.x]*v.weights.x+bones[v.joints.y]*v.weights.y+bones[v.joints.z]*v.weights.z+bones[v.joints.w]*v.weights.w);
    return mul(mul(p,world),shadowVp);
}
// The film: flat on the table, or rising to wrap round the player.
Pixel vsFilm(uint id:SV_VertexID){
    static const float2 corner[6]={float2(0,0),float2(1,0),float2(0,1),float2(1,0),float2(1,1),float2(0,1)};
    uint cell=id/6;float2 at=(float2(cell%64,cell/64)+corner[id%6])/float2(64,36);
    float margin=lerp(1.25,.02,saturate(film.x*3));
    float2 uv=(at-.5)*(1+2*margin)+.5;
    float4 flat4=mul(float4((uv.x-.5)*FilmSize.x,0,(uv.y-.5)*FilmSize.y,1),world);
    float r=lerp(3.1,1.5,film.y),span=lerp(.9,3.7,film.x);
    float a=(uv.x-.5)*span,h=(.5-uv.y)*span*r*.5625;
    float3 wall=float3(eye.x*.0+r*sin(a),1.62+h,-r*cos(a));
    Pixel o=(Pixel)0;o.w=lerp(flat4.xyz,wall,film.x);o.p=mul(float4(o.w,1),vp);o.uv=uv;o.n=float3(0,1,0);return o;
}
// Flames, embers and light shafts need no mesh: color.xyz place, w size.
Pixel vsSprite(uint id:SV_VertexID,uint instance:SV_InstanceID){
    static const float2 corner[6]={float2(0,0),float2(1,0),float2(0,1),float2(1,0),float2(1,1),float2(0,1)};
    float2 uv=corner[id%6];Pixel o=(Pixel)0;float3 at=color.xyz;float3 side=normalize(cross(float3(0,1,0),eye.xyz-at));
    if(mode.x==9){
        float s=float(instance);float life=frac(mode.z*(.06+.09*hash(float2(s,3)))+hash(float2(s,7)));
        float turn=6.283*hash(float2(s,1)),radius=1.6+8*hash(float2(s,2));
        at=float3(sin(turn)*radius+.5*sin(mode.z*.7+s),life*6.5,-cos(turn)*radius-1.5+.5*cos(mode.z*.6+s*2));
        float size=(.004+.009*hash(float2(s,5)))*(1-life*.5);
        side=normalize(cross(float3(0,1,0),eye.xyz-at));
        float3 up=normalize(cross(eye.xyz-at,side));
        o.w=at+side*(uv.x-.5)*size*2+up*(uv.y-.5)*size*2;o.tint=float3(sin(life*3.14159),0,0)*power.y;
    }else o.w=at+side*(uv.x-.5)*color.w*.62+float3(0,1,0)*(uv.y-.04)*color.w;
    if(extra.x>.5)o.w.y=-o.w.y;
    o.uv=uv;o.p=mul(float4(o.w,1),vp);o.n=float3(0,0,1);return o;
}
Pixel vsShaft(uint id:SV_VertexID,uint instance:SV_InstanceID){
    // Open cones hung from the truss, sweeping slowly.
    static const float2 corner[6]={float2(0,0),float2(1,0),float2(0,1),float2(1,0),float2(1,1),float2(0,1)};
    float2 c=(float2(id/6,0)+corner[id%6])*float2(1/32.,1);float i=float(instance);
    float3 top=float3((i-2.5)*2.35,8.4,-6.6);
    float sway=sin(mode.z*.42+i*1.3),nod=cos(mode.z*.31+i*.9);
    float3 to=normalize(float3(-(i-2.5)*.55+sway*1.7,-8.4,6.2+nod*1.9));
    float3 x=normalize(cross(to,float3(0,0,1))),y=cross(to,x);float a=c.x*6.28318;
    float3 round=x*cos(a)+y*sin(a);
    Pixel o=(Pixel)0;o.w=top+to*c.y*10+round*(.10+c.y*1.25);if(extra.x>.5)o.w.y=-o.w.y;
    o.n=round;o.uv=c;o.surface=instance;o.p=mul(float4(o.w,1),vp);return o;
}
)";
inline constexpr const char* OpeningShaderB=R"(
float3 skyColor(float3 d,bool clouds=false){ // clouds only where the sky itself is seen
    // The gatefold's own sunset: ember horizon, bruised cloud, light behind the sword.
    float up=saturate(d.y),ahead=saturate(-d.z*.5+.5);
    float3 c=lerp(float3(.34,.115,.018)*(.35+1.1*ahead*ahead),float3(.030,.016,.040),smoothstep(0,.34,up));
    c=lerp(c,float3(.008,.007,.020),smoothstep(.25,.95,up));
    float2 q=d.xz/(up+.16);
    float cloud=.35,edge=.7;
    if(clouds){cloud=smoothstep(.40,.78,fbm(q*1.15+float2(mode.z*.006,0)));edge=smoothstep(.34,.5,fbm(q*1.15+float2(mode.z*.006,0)+.12));}
    c=lerp(c,float3(.052,.021,.028)*(1+2.2*ahead)+float3(.16,.055,.010)*edge*(1-cloud)*ahead*smoothstep(.7,.05,up),cloud*.85);
    float sun=saturate(dot(d,normalize(float3(0,.27,-1))));
    c+=float3(1.25,.72,.27)*pow(sun,46)*.85+float3(.5,.2,.05)*pow(sun,7)*.26;
    return c*lerp(.22,1,saturate(power.z*.7+power.x*.3));
}
float shadowAt(float3 p){
    float4 s=mul(float4(p,1),shadowVp);if(s.w<=0)return 1;s.xyz/=s.w;
    float2 uv=float2(s.x*.5+.5,.5-s.y*.5);if(any(uv<0)||any(uv>1)||s.z>1)return 1;
    float lit=0;[unroll]for(int y=-1;y<=1;++y)[unroll]for(int x=-1;x<=1;++x)lit+=shadowMap.SampleCmpLevelZero(shadowS,uv+float2(x,y)*1.3/2048,s.z-.0011);
    return lit/9;
}
float3 light(float3 p,float3 n,float3 v,float3 albedo,float3 f0,float rough,float3 at,float3 tint){
    float3 l=at-p;float d2=dot(l,l);l/=sqrt(d2);float nl=saturate(dot(n,l));if(nl<=0)return 0;
    float3 h=normalize(l+v);float nh=saturate(dot(n,h)),a=rough*rough;a*=a;
    float d=nh*nh*(a-1)+1,spec=a/(3.14159*d*d);float k=(rough+1)*(rough+1)/8,nv=saturate(dot(n,v))+.001;
    spec*=.25/((nv*(1-k)+k)*(nl*(1-k)+k));float3 f=f0+(1-f0)*pow(1-saturate(dot(h,v)),5);
    return (albedo*(1-f)/3.14159+min(spec,40)*f)*nl*tint/d2;
}
float cone(float3 p,float3 at,float3 to,float inner,float outer){return smoothstep(outer,inner,dot(normalize(p-at),normalize(to-at)));}
float3 stageLight(float3 p,float3 n,float3 v,float3 albedo,float3 f0,float rough,float occlusion){
    float t=mode.z;float3 c=0;
    float f1=.82+.18*noise(float2(t*7,1)),f2=.82+.18*noise(float2(t*7.7,9)),f3=.8+.2*noise(float2(t*6.3,4)),f4=.8+.2*noise(float2(t*8.1,6));
    float3 key=float3(-3,9,5.2);
    c+=light(p,n,v,albedo,f0,rough,key,float3(1,.82,.62)*330*power.x*cone(p,key,float3(0,.6,-1),.93,.70))*shadowAt(p);
    float3 r1=float3(5.6,8.2,-7.2),r2=float3(-5.6,8.2,-7.2);
    c+=light(p,n,v,albedo,f0,rough,r1,float3(.30,.24,1)*340*power.z*cone(p,r1,float3(-.6,.4,.6),.92,.66));
    c+=light(p,n,v,albedo,f0,rough,r2,float3(1,.30,.055)*320*power.z*cone(p,r2,float3(.6,.4,.6),.92,.66));
    float3 fire=float3(1,.36,.075)*power.y;
    c+=light(p,n,v,albedo,f0,rough,float3(-3.3,3.85,-3.9),fire*46*f1)+light(p,n,v,albedo,f0,rough,float3(3.3,3.85,-3.9),fire*46*f2);
    c+=light(p,n,v,albedo,f0,rough,float3(-6.2,2.4,3.6),fire*30*f3)+light(p,n,v,albedo,f0,rough,float3(6.2,2.4,3.6),fire*30*f4);
    c+=light(p,n,v,albedo,f0,rough,float3(0,3.3,-.9),float3(1,.72,.45)*2.2*power.x);
    float3 ambient=lerp(float3(.050,.022,.012),float3(.045,.036,.075),n.y*.5+.5)*lerp(.25,1,saturate(power.x));
    c+=ambient*albedo*occlusion;
    // Lava light under the far monuments.
    if(dot(p.xz,p.xz)>1600)c+=albedo*float3(2.6,.92,.22)*saturate(.62-n.y*.5+.25*dot(n,normalize(float3(-p.x,0,-p.z))))*exp(-max(p.y,0)*.035)*power.z;
    // Polished metal mirrors the burning sky and the rig above it.
    float3 r=reflect(-v,n);float fresnel=pow(1-saturate(dot(n,v)),5);float3 f=f0+(max(1-rough,f0)-f0)*fresnel;
    float bars=smoothstep(.93,.99,sin(r.x*13)*sin(r.z*9+1))*saturate(r.y*2);
    float3 environment=lerp(skyColor(r)*1.7,float3(.045,.03,.035),rough)+float3(1,.62,.32)*bars*1.6*power.x*(1-rough);
    if(r.y<0)environment=lerp(environment,float3(.03,.016,.012),saturate(-r.y*3));
    return c+environment*f*occlusion;
}
float3 fogged(float3 c,float3 p){
    float3 d=p-eye.xyz;float far=length(d);d/=far;
    float amount=1-exp(-max(0,far-9)*.0105);
    return lerp(c,skyColor(normalize(float3(d.x,max(d.y,.03),d.z)))*.85,amount*.82);
}
float3 finish(float3 c){
    c+=float3(1.0,.70,.36)*extra.w;c*=1.12;
    return saturate((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14));
}
float3 bumped(Pixel p,float3 n){
    if(mode.w<.5)return n;
    float2 xy=bump.Sample(wrapS,p.uv).ag*2-1;
    float3 dx=ddx(p.w),dy=ddy(p.w);float2 ux=ddx(p.uv),uy=ddy(p.uv);
    float3 a=cross(dy,n),b=cross(n,dx);float3 t=a*ux.x+b*uy.x,s=a*ux.y+b*uy.y;
    float scale=max(dot(t,t),dot(s,s));if(scale<1e-14)return n;scale=rsqrt(scale);
    return normalize((t*xy.x+s*xy.y)*scale+n*sqrt(saturate(1-dot(xy,xy))));
}
float4 psMain(Pixel p,bool front:SV_IsFrontFace):SV_TARGET{
    float t=mode.z;int kind=int(mode.x+.5);
    if(extra.x>.5&&p.w.y>.001)discard;
    if(kind==8){
        float2 uv=p.uv;float2 inset=min(uv,1-uv);float edge=smoothstep(0,.05,min(inset.x*1.78,film.x<.001&&uv.y>.5?1:inset.y));float2 beyond=max(abs(uv-.5)-.5,0);float outside=length(beyond*FilmSize);
        float3 c=diffuse.Sample(mirrorS,uv).rgb;
        if(film.z>.5){ // photograph with the hands, dissolving to bare wood beneath each one
            float4 hands=heldFilm.Sample(mirrorS,uv),bare=tableFilm.Sample(mirrorS,uv);
            bool inside=all(uv>0)&&all(uv<1);
            float swell=uv.x<.5?peel.x:peel.y,gone=smoothstep(0,.22,swell)*(inside?1:0);
            float wide=saturate(bare.a*1.9);
            c=lerp(hands.rgb,bare.rgb,max(gone*wide,film.w));
            if(inside&&extra.z>0){
                float ring=smoothstep(.10,.46,bare.a)*(1-smoothstep(.5,.86,bare.a));
                c+=float3(1,.46,.10)*ring*extra.z*(.34+.24*sin(t*3.4));
            }
            // Each freed hand throws a shadow that softens as it leaves.
            float2 left=uv-shade.xy/FilmSize,right=uv-shade.zw/FilmSize;
            float dark=(left.x<.42&&left.x>0?tableFilm.SampleLevel(mirrorS,left,0).a:0)*exp(-lift.x*5)*max(extra.z*.8,smoothstep(0,.2,peel.x));
            dark=max(dark,(right.x>.58&&right.x<1?tableFilm.SampleLevel(mirrorS,right,0).a:0)*exp(-lift.y*5)*max(extra.z*.8,smoothstep(0,.2,peel.y)));
            c*=1-.62*dark;
            if(film.w>.5){float d=length((uv-float2(.5765,.704))*float2(1.7778,1));
                c+=float3(1,.12,.04)*lift.z*(.45+.4*sin(t*4.2))*smoothstep(.125,.066,d)*.55;}
        }
        // The desk runs on past the picture, without mirrored hands in it.
        float2 lamp=(uv-float2(.5,.46))*float2(1.0,.72);
        float3 wood=stone.Sample(mirrorS,uv*float2(.93,1.0)+float2(.11,0)).rgb*exp(-dot(lamp,lamp)*3.1);
        c=lerp(wood*(1-film.x),c,edge);
        if(film.x<.001){ // the desk ends just short of the player
            if(uv.y>1.016)discard;
            c*=lerp(1,.35,smoothstep(1.002,1.012,uv.y));
        }
        c*=exp(-outside*30*film.x)*power.w;
        c*=lerp(1.0,1.18,film.x);
        return float4(c+float3(1,.70,.36)*extra.w,1);
    }
    if(kind==7){
        float2 q=float2(p.uv.x-.5,p.uv.y);float s=color.x*3.1+color.z;
        float n=fbm(float2(q.x*3.4+s,q.y*2.3-t*2.7))+.5*noise(float2(q.x*9+s,q.y*6-t*5.2));
        q.x+=(n-.62)*.34*q.y;
        float body=1-abs(q.x)/(.27*pow(saturate(1-q.y),.55)*(.55+.45*smoothstep(0,.16,q.y))+.004);
        float heat=saturate(body)*saturate(1.35-q.y*1.35+(n-.6)*1.1);heat*=smoothstep(0,.05,p.uv.y);
        float3 c=float3(1.9,.52,.07)*heat+float3(1.6,1.15,.42)*pow(heat,3)*1.7;
        return float4(c*power.y*color.w/color.w,1);
    }
    if(kind==9){float d=length(p.uv-.5)*2;return float4(float3(3.2,1.05,.18)*p.tint.x*saturate(1-d),1);}
    if(kind==13){
        float3 v=normalize(eye.xyz*float3(1,extra.x>.5?-1:1,1)-p.w);float rim=abs(dot(normalize(p.n),v));
        float dust=.55+.75*fbm(p.w.xy*.8+p.w.z*.6+t*.12);
        float3 tint=(p.surface%3==0)?float3(1,.36,.08):(p.surface%3==1)?float3(.34,.27,1):float3(1,.62,.32);
        return float4(tint*pow(rim,2.1)*pow(1-p.uv.y,1.5)*.125*dust*power.z,1);
    }
    float3 view=eye.xyz;if(extra.x>.5)view.y=-view.y;
    float3 world3=p.w;float3 v=normalize(view-world3);
    if(kind==10){float3 d=normalize(p.w-view);if(extra.x>.5)d.y=-d.y;return float4(finish(skyColor(d,true)),1);}
    if(extra.x>.5){world3.y=-world3.y;v.y=-v.y;}
    float3 n=normalize(p.n);if(dot(n,v)<0&&kind!=6)n=-n;
    if(kind==1){float4 c=diffuse.Sample(wrapS,p.uv);float soft=pow(abs(dot(n,v)),2.2)*exp(-max(0,world3.y-4)*.22);return float4(c.rgb*c.rgb*color.rgb*1.3*soft*power.z,1);}
    if(kind==2)return float4(finish(diffuse.Sample(wrapS,p.uv).rgb*color.rgb*7*power.z+.01),1);
    if(kind==4){float3 c=diffuse.Sample(wrapS,float2(p.uv.x,(p.uv.y-.5)*color.w+.5)).rgb*color.rgb; // color.w trims a film's black bars
        float2 e=smoothstep(0,.006,p.uv)*smoothstep(0,.006,1-p.uv);return float4(c*e.x*e.y*lerp(.12,1,saturate(power.x)),1);}
    float3 albedo=color.rgb,f0=.04;float rough=.7,occlusion=1;
    if(kind==0){
        float4 c=diffuse.Sample(wrapS,p.uv);if(c.a<.35)discard;
        n=bumped(p,n);albedo=c.rgb*lerp(1,color.rgb*1.8,.65);
        float value=dot(c.rgb,float3(.3,.6,.1));rough=lerp(.72,.42,saturate(value*2.2));
        if(color.w>.5){f0=lerp(float3(.62,.60,.57),float3(.8,.72,.6),saturate(value));albedo*=.25;f0*=.62;rough=.34;}
        else f0=.045+value*.06;
        occlusion=.45+.55*saturate(world3.y*.7+.25);
    }else if(kind==3){
        float3 b=abs(n);b/=b.x+b.y+b.z;
        float3 rock=stone.Sample(wrapS,p.w.zy*.5).rgb*b.x+stone.Sample(wrapS,p.w.xz*.5).rgb*b.y+stone.Sample(wrapS,p.w.xy*.5).rgb*b.z;
        float grain=dot(rock,.333);
        if(p.surface==3){f0=float3(.86,.53,.22)*(.55+grain*1.6);albedo=.03;rough=.30+.35*grain;}
        else if(p.surface==2){f0=.36+grain*.5;albedo=.02+rock*.05;rough=.34+.4*grain;}
        else{albedo=rock*p.tint*4;rough=.75;}
    }else if(kind==11||kind==5){
        float2 at=p.w.xz;float3 rock=stone.Sample(wrapS,at*.23).rgb;float broad=fbm(at*.55);
        float2 cell=abs(frac(at/2.4)-.5);float groove=smoothstep(.492,.4965,max(cell.x,cell.y));
        albedo=rock*(.30+.45*broad)*(1-groove*.75);float wet=smoothstep(.36,.62,broad+.12*rock.g);
        if(kind==5){float2 r=p.uv-.5;if(length(r)>.49)discard;float3 metal=diffuse.Sample(wrapS,p.uv).rgb;
            albedo=metal*.35;f0=metal*.8;wet=.35;rough=.34;}
        else{rough=lerp(.62,.16,wet);f0=.04;}
        float2 g=float2(noise(at*23)-noise(at*23+.7),noise(at*21+5)-noise(at*21+5.7))*.035*(1-wet*.8);
        n=normalize(float3(g.x,1,g.y));
        float contact=1-.7*exp(-dot(at-float2(0,-3.3),at-float2(0,-3.3))*.8);
        float3 c=stageLight(world3,n,v,albedo,f0,rough,contact);
        float fresnel=.04+.96*pow(1-saturate(dot(n,v)),5);
        float mirror=saturate(fresnel*2.4+wet*.16+(kind==5?.12:0))*exp(-max(0,length(at)-7)*.10);
        return float4(finish(fogged(c,world3)),1-mirror);
    }else if(kind==12){
        float2 q=abs(p.uv-.5);float rim=saturate(smoothstep(.42,.455,q.x)+smoothstep(.34,.40,q.y));
        float2 symbol=(p.uv-.5)*float2(2.875,1);float play=step(-.12,symbol.x)*step(symbol.x,.17)*step(abs(symbol.y),(.17-symbol.x)*.70);
        f0=lerp(.3,float3(.86,.53,.22),rim);albedo=.03;rough=.34;
        float3 glow=float3(1.5,.35,.05)*play*(.55+.45*sin(t*3.2))*color.r;
        return float4(finish(stageLight(world3,n,v,albedo,f0,rough,1)+glow*power.x),1);
    }else if(kind==6){
        float4 c=diffuse.Sample(wrapS,p.uv);if(c.a<.18)discard;
        albedo=c.rgb*color.rgb;f0=.045;rough=.52;
        if(dot(n,v)<0)n=-n;
        if(extra.y>.5){
            // on: this point's place on the photograph (metres), before it rose.
            float2 uv=p.on.xz/FilmSize+.5;bool left=p.on.x<0;
            float swell=left?peel.x:peel.y,change=left?peel.z:peel.w;
            if(uv.y>2.1||swell<=0)discard;
            // Only bare skin can come out of the photograph. Sleeves and studs
            // burn into being behind the wrist as the hand lifts.
            bool flesh=c.r>.055&&c.r>c.b*1.18;if(!flesh)change=max(change,saturate(swell*2.4));
            float matte=skinFilm.SampleLevel(mirrorS,saturate(uv),0).a;
            if(flesh&&matte<.5-swell*9)discard; // begins as exactly the filmed outline
            float grain=fbm(p.on.xz*62)+.35*noise(p.on.xz*210);
            float along=uv.y<1?saturate((1.02-uv.y)/.66):(uv.y-1)*.75;
            float front=change*1.55-along-grain*.34;
            if((!flesh||uv.y>1.25)&&front<0)discard; // the arm beyond the picture burns into being
            float3 photo=skinFilm.Sample(mirrorS,clamp(uv,float2(.002,.002),float2(.998,.992))).rgb;
            float3 lamp=normalize(float3(-.35,.9,.25));float shape=saturate(dot(n,lamp));
            photo*=lerp(1,.52+.72*shape,saturate(swell*1.2-.2));
            float3 eddie=albedo*(.30+1.25*shape*float3(1,.86,.66))+pow(saturate(dot(reflect(-v,n),lamp)),22)*.10;
            float3 result=lerp(photo,eddie,smoothstep(-.015,.03,front));
            float seam=exp(-abs(front)*34)*(change>0&&change<1?1:0)*(flesh?1:.55);
            result+=float3(3.4,.92,.12)*seam+float3(.9,.16,.02)*exp(-abs(front)*9)*(change>0&&change<1?.35:0);
            return float4(result+float3(1,.70,.36)*extra.w,1);
        }
        float rimLight=pow(1-saturate(dot(n,v)),3);
        albedo*=.72;rough=.55;
        if(extra.z>.5&&p.on.x!=0){
            // Watching a film the hands are the player's own: the filmed skin,
            // lit by this stage, in a plain dark sleeve. Eddie burns back in
            // from the fingertips.
            float2 uv=p.on.xz/FilmSize+.5;float change=p.on.x<0?peel.z:peel.w;
            bool flesh=c.r>.055&&c.r>c.b*1.18;
            float grain=fbm(p.on.xz*62)+.35*noise(p.on.xz*210);
            float along=uv.y<1?saturate((1.02-uv.y)/.66):(uv.y-1)*.75;
            float front=change*1.55-along-grain*.34;
            if(front<0){
                if(!flesh&&dot(c.rgb,float3(.3,.6,.1))>.30)discard; // Eddie's studs
                if(flesh&&uv.y<1.12){float3 photo=skinFilm.Sample(mirrorS,clamp(uv,float2(.002,.002),float2(.998,.94))).rgb;albedo=photo*1.15;rough=.6;}
                else{albedo=float3(.020,.021,.026)*(.8+.5*grain);f0=.02;rough=.95;}
            }
            float seam=exp(-abs(front)*34)*(change>0&&change<1?1:0);
            float3 fire=float3(3.4,.92,.12)*seam+float3(.9,.16,.02)*exp(-abs(front)*9)*(change>0&&change<1?.35:0);
            return float4(finish(stageLight(world3,n,v,albedo,f0,rough,1)+albedo*rimLight*.10)+fire,1);
        }
        float3 lit=stageLight(world3,n,v,albedo,f0,rough,1)+albedo*rimLight*.10;
        return float4(finish(lit),1);
    }
    return float4(finish(fogged(stageLight(world3,n,v,albedo,f0,rough,occlusion),world3)),1);
}
)";
}
