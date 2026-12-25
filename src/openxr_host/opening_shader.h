#pragma once
namespace blvr_xr_host {
// Everything is drawn in stage space: metres, floor at y=0, player at the
// origin facing -Z. Colours are linear light; StageLens makes the picture.
inline constexpr const char* OpeningShaderA=R"(
cbuffer Frame:register(b0){
    row_major float4x4 vp,world,shadowVp,toTable;
    float4 color,mode,eye,power,peel,film,shade,lift,extra,shine;
};
cbuffer Skeleton:register(b1){row_major float4x4 bones[256];};
cbuffer Contact:register(b2){row_major float4x4 contact[256];};
Texture2D diffuse:register(t0);Texture2D bump:register(t1);Texture2D stone:register(t2);
Texture2D heldFilm:register(t3);Texture2D tableFilm:register(t4);Texture2D skinFilm:register(t5);
Texture2D reelFilm:register(t7);Texture2D<float> darkness:register(t8);Texture2D glossMap:register(t9);
SamplerState wrapS:register(s0);SamplerState mirrorS:register(s1);
static const float2 FilmSize=float2(.672,.378);
struct Vertex{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;float4 weights:BLENDWEIGHT;uint4 joints:BLENDINDICES;};
struct Pixel{float4 p:SV_POSITION;float3 w:TEXCOORD0;float3 n:TEXCOORD1;float2 uv:TEXCOORD2;float3 tint:TEXCOORD3;
    float3 on:TEXCOORD4;nointerpolation uint surface:TEXCOORD5;};
// mode: x kind, y skinned, z time, w has normal map. extra: x mirrored pass,
// y on the album table, z invite glow. shine: specular colour, w has gloss map.
// How far this part of the player has left the photograph. Each arm goes with
// its own hand; the chest between them comes with whichever leaves first.
float risenAt(float x){return lerp(x<0?peel.x:peel.y,max(peel.x,peel.y),smoothstep(.24,.12,abs(x)));}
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
        float swell=risenAt(o.on.x);
        float h=mul(w,toTable).y;float3 up=normalize(float3(toTable._12,toTable._22,toTable._32));
        float squashed=max(h,0)*swell+.0012;
        w.xyz+=up*(lerp(squashed,h,smoothstep(.85,1,swell))-h);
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
// The album: a back board and a cover hinged on its left edge. Corners are the
// film's own pixels, so closed it lies exactly on the photograph and open it
// lies exactly on the first frame of the film that follows.
// color: x swing, y slide, z opacity, w part (0,1 shadows; 2 back; 3 cover).
static const float2 Closed[4]={float2(358,73),float2(927,71),float2(943,661),float2(310,644)};
static const float2 LeftStart[4]={float2(-211,75),float2(358,73),float2(310,644),float2(-323,627)};
static const float2 LeftOpen[4]={float2(349,95),float2(921,79),float2(942,669),float2(310,665)};
static const float2 RightOpen[4]={float2(923,79),float2(1494,66),float2(1582,672),float2(949,669)};
float3 onTable(float2 a[4],float2 b[4],float2 at){
    float2 q[4];[unroll]for(int i=0;i<4;++i)q[i]=lerp(a[i],b[i],color.y);
    float2 film=lerp(lerp(q[0],q[1],at.x),lerp(q[3],q[2],at.x),at.y)/float2(1280,720)-.5;
    return float3(film.x*FilmSize.x,0,film.y*FilmSize.y);
}
Pixel vsSleeve(uint id:SV_VertexID){
    static const float2 corner[6]={float2(0,0),float2(1,0),float2(0,1),float2(1,0),float2(1,1),float2(0,1)};
    uint cell=id/6;float2 uv=(float2(cell%16,cell/16)+corner[id%6])/16;
    int part=int(color.w+.5);if(part<2)uv=(uv-.5)*1.36+.5;
    float3 at=onTable(Closed,RightOpen,uv);float3 n=float3(0,1,0);float height=.0014;
    if(part==1||part==3){
        float3 over=onTable(LeftStart,LeftOpen,float2(1-uv.x,uv.y)),half2=(at-over)*.5;
        float turn=color.x*3.14159265;
        at=(at+over)*.5+half2*cos(turn);height=.0028+abs(half2.x)*sin(turn);n=float3(-sin(turn),cos(turn),0);
    }
    Pixel o=(Pixel)0;o.tint=height;
    at.y=part<2?.0007+.0003*part:height;
    o.w=mul(float4(at,1),world).xyz;o.p=mul(float4(o.w,1),vp);o.n=mul(float4(n,0),world).xyz;o.uv=uv;return o;
}
Pixel vsCover(uint id:SV_VertexID){Pixel o=(Pixel)0;o.uv=float2((id<<1)&2,id&2);o.p=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);return o;}
// One pixel that remembers how long the game's picture has been black.
float4 psWatch(Pixel p):SV_TARGET{
    float brightest=0;
    [unroll]for(int y=0;y<9;++y)[unroll]for(int x=0;x<16;++x){
        float3 c=diffuse.SampleLevel(wrapS,(float2(x,y)+.5)/float2(16,9),0).rgb;brightest=max(brightest,max(c.r,max(c.g,c.b)));}
    return float4(1-smoothstep(.003,.012,brightest),0,0,color.x);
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
    float2 bolt=lightning(mode.z);float bearing=atan2(d.x,-d.z)-bolt.y;
    c+=float3(.42,.40,.85)*bolt.x*exp(-bearing*bearing*3.2)*(.25+.75*cloud)*smoothstep(.75,.02,up);
    return c*lerp(.22,1,saturate(power.z*.7+power.x*.3));
}
float softShadow(float3 p){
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
    return (albedo*(1-f)/3.14159+min(spec,3.5)*f)*nl*tint/d2;
}
float3 stageLight(float3 p,float3 n,float3 v,float3 albedo,float3 f0,float rough,float occlusion){
    float t=mode.z;float3 c=0;
    c+=light(p,n,v,albedo,f0,rough,KeyLamp,float3(1,.82,.62)*260*power.x*cone(p,KeyLamp,KeyAim,.93,.70))*softShadow(p);
    c+=light(p,n,v,albedo,f0,rough,BlueLamp,float3(.30,.24,1)*230*power.z*cone(p,BlueLamp,float3(-.6,.4,.6),.92,.66));
    c+=light(p,n,v,albedo,f0,rough,AmberLamp,float3(1,.30,.055)*320*power.z*cone(p,AmberLamp,float3(.6,.4,.6),.92,.66));
    [unroll]for(int pot=0;pot<4;++pot)c+=light(p,n,v,albedo,f0,rough,Pots[pot],FireTint*power.y*(pot<2?46:30)*(1+2*lift.w)*flicker(pot,t));
    [unroll]for(int s=0;s<Sweeps;++s){float beam=sweepAt(p,s,t);
        [branch]if(beam>0){float3 to=p-sweepLamp(s);c+=light(p,n,v,albedo,f0,rough,sweepLamp(s),sweepTint(s)*beam*(dot(to,to)+3)*75*power.z);}}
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
// Undo the lens for a finished picture, so the game's screen shows as made.
float3 beforeLens(float3 y){
    y=min(y,.95);float3 a=2.51-2.43*y,b=.03-.59*y;return (sqrt(b*b+.56*a*y)-b)/(2.24*a);
}
// Relief from a height that is only known where it is drawn.
float3 relief(float3 at,float3 n,float height){
    float3 dx=ddx(at),dy=ddy(at),a=cross(dy,n),b=cross(n,dx);float area=dot(dx,a);
    return normalize(abs(area)*n-sign(area)*(ddx(height)*a+ddy(height)*b)+n*1e-9);
}
float3 bumped(Pixel p,float3 n){
    if(mode.w<.5)return n;
    float2 xy=bump.Sample(wrapS,p.uv).ag*2-1;
    float3 dx=ddx(p.w),dy=ddy(p.w);float2 ux=ddx(p.uv),uy=ddy(p.uv);
    float3 a=cross(dy,n),b=cross(n,dx);float3 t=a*ux.x+b*uy.x,s=a*ux.y+b*uy.y;
    float scale=max(dot(t,t),dot(s,s));if(scale<1e-14)return n;scale=rsqrt(scale);
    return normalize((t*xy.x+s*xy.y)*scale+n*sqrt(saturate(1-dot(xy,xy))));
}
)";
inline constexpr const char* OpeningShaderC=R"(
// The sleeve's PRESS START sticker breathes until it is touched. at: from its middle, in film heights.
float3 pressStart(float2 at){return float3(1,.12,.04)*lift.z*(.45+.4*sin(mode.z*4.2))*smoothstep(.125,.066,length(at))*.55;}
float4 psMain(Pixel p,bool front:SV_IsFrontFace):SV_TARGET{
    float t=mode.z;int kind=int(mode.x+.5);
    if(extra.x>.5&&p.w.y>.001)discard;
    if(kind==8){
        float2 uv=p.uv;float2 inset=min(uv,1-uv);float risen=saturate(film.x*9);
        float edge=smoothstep(0,.05,min(inset.x*1.78,uv.y>.5?lerp(1,inset.y,risen):inset.y));float2 beyond=max(abs(uv-.5)-.5,0);float outside=length(beyond*FilmSize);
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
            c+=pressStart((uv-float2(.5765,.704))*float2(1.7778,1));
        }
        if(film.z<0)c=lerp(tableFilm.Sample(mirrorS,uv).rgb,c,film.w); // the sleeve itself is drawn on top
        // The desk runs on past the picture, without mirrored hands in it.
        float2 lamp=(uv-float2(.5,.46))*float2(1.0,.72);
        float3 wood=stone.Sample(mirrorS,uv*float2(.93,1.0)+float2(.11,0)).rgb*exp(-dot(lamp,lamp)*3.1);
        c=lerp(wood*(1-film.x),c,edge);
        // The desk ends just short of the player, until the picture lifts off it.
        if(uv.y>1.016&&risen<=0)discard;
        c*=lerp(lerp(1,.35,smoothstep(1.002,1.012,uv.y))*(uv.y<=1.016),1,risen);
        c*=exp(-outside*30*film.x)*power.w;
        c*=lerp(1.0,1.18,film.x);
        return float4(c,1);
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
        int part=int(color.w+.5);
        if(part<2){
            float2 beyond=abs(p.uv-.5)-.5;float apart=length(max(beyond,0))+min(max(beyond.x,beyond.y),0),spread=.03+p.tint.x*.9;
            return float4(0,0,0,color.z*.62*smoothstep(spread,-spread*.4,apart)/(1+p.tint.x*7));
        }
        float3 n=normalize(p.n);bool outside=dot(n,eye.xyz-p.w)>0;
        float2 at=clamp(p.uv,.002,.998);if(part==3&&!outside)at.x=1-at.x;
        float cell=part==2?2:outside?0:1;
        float3 c=diffuse.SampleGrad(mirrorS,float2((at.x+cell)/3,at.y),ddx(p.uv)*float2(.3333,1),ddy(p.uv)*float2(.3333,1)).rgb;
        if(part==3&&outside)c+=pressStart((p.uv-float2(.674,.75))*float2(.857,.806));
        if(!outside)n=-n;
        float3 up=normalize(float3(toTable._12,toTable._22,toTable._32)),lamp=normalize(float3(-.28,.9,.33));
        float3 v2=normalize(eye.xyz-p.w);
        c*=lerp(.30,1,saturate(dot(n,lamp)/dot(up,lamp))); // flat on the table it is exactly the photograph
        c+=float3(1,.85,.62)*.22*pow(saturate(dot(reflect(-v2,n),lamp)),26)*saturate(1-dot(n,up))*2;
        float2 e=min(p.uv,1-p.uv);c=lerp(c,float3(.42,.40,.38)*.5,(1-smoothstep(0,.004,min(e.x,e.y)))*.5);
        return float4(c,color.z);
    }
    float3 view=eye.xyz;if(extra.x>.5)view.y=-view.y;
    float3 world3=p.w;float3 v=normalize(view-world3);
    if(kind==10){float3 d=normalize(p.w-view);if(extra.x>.5)d.y=-d.y;return float4(skyColor(d,true),1);}
    if(extra.x>.5){world3.y=-world3.y;v.y=-v.y;}
    float3 n=normalize(p.n);if(dot(n,v)<0&&kind!=6)n=-n;
    if(kind==1){float4 c=diffuse.Sample(wrapS,p.uv);float soft=pow(abs(dot(n,v)),2.2)*exp(-max(0,world3.y-4)*.22);return float4(c.rgb*c.rgb*color.rgb*1.3*soft*power.z,1);}
    if(kind==2)return float4(diffuse.Sample(wrapS,p.uv).rgb*color.rgb*7*power.z+.01,1);
    if(kind==4){ // color: x brightness, y house reel (0 never, 1 once the game goes dark, 2 always), w trims a film's black bars
        float3 c=diffuse.Sample(wrapS,float2(p.uv.x,(p.uv.y-.5)*color.w+.5)).rgb*color.x;
        float house=color.y>1.5?1:color.y>.5?smoothstep(.6,.95,darkness.Load(int3(0,0,0))):0;
        if(house>0){ // a square loop in the middle, mirrored out to both wings
            float line2=.82+.18*sin(p.uv.y*940);
            float across=p.uv.x*1.7778-.3889,wing=smoothstep(0,.012,max(-across,across-1));
            float3 loop=reelFilm.Sample(mirrorS,float2(across,p.uv.y)).rgb;loop=loop*loop*2.4+loop*.35;
            loop=lerp(loop,dot(loop,float3(.3,.6,.1))*float3(1.1,.34,.07),wing); // the wings glow like valves
            c=lerp(c,loop*line2,house);
        }
        float2 e=smoothstep(0,.006,p.uv)*smoothstep(0,.006,1-p.uv);
        return float4(beforeLens(c*e.x*e.y*lerp(.12,1,saturate(power.x))),lerp(.10,.5,house));} // alpha: how much it may glow
    float3 albedo=color.rgb,f0=.04;float rough=.7,occlusion=1;
    if(kind==0){
        float4 c=diffuse.Sample(wrapS,p.uv);if(c.a<.35)discard;
        n=bumped(p,n);albedo=c.rgb*lerp(1,color.rgb*1.8,.65);
        float value=dot(c.rgb,float3(.3,.6,.1)),gloss=shine.w>.5?dot(glossMap.Sample(wrapS,p.uv).rgb,.3333):saturate(value*1.6);
        if(color.w>.5){f0=lerp(float3(.62,.60,.57),float3(.8,.72,.6),saturate(value))*(.55+.45*shine.rgb);albedo*=.25;rough=lerp(.60,.27,gloss);}
        else{f0=.03+.13*shine.rgb*gloss;rough=lerp(.85,.45,gloss*saturate(.35+dot(shine.rgb,.4)));}
        occlusion=.45+.55*saturate(world3.y*.7+.25);
    }else if(kind==3){
        float3 b=abs(n);b/=b.x+b.y+b.z;
        float3 rock=stone.Sample(wrapS,p.w.zy*.5).rgb*b.x+stone.Sample(wrapS,p.w.xz*.5).rgb*b.y+stone.Sample(wrapS,p.w.xy*.5).rgb*b.z;
        float grain=dot(rock,.333);
        if(p.surface==3){f0=float3(.86,.53,.22)*(.55+grain*1.6);albedo=.03;rough=.30+.35*grain;}
        else if(p.surface==2){f0=.36+grain*.5;albedo=.02+rock*.05;rough=.34+.4*grain;}
        else{albedo=rock*p.tint*4;rough=.86-.5*grain;}
        n=relief(p.w,n,grain*(p.surface==0?.030:.010));occlusion=.55+.45*saturate(grain*4);
    }else if(kind==11||kind==5){
        float2 at=p.w.xz;float3 rock=stone.Sample(wrapS,at*.23).rgb;float broad=fbm(at*.55);
        float2 cell=abs(frac(at/2.4)-.5);float groove=smoothstep(.492,.4965,max(cell.x,cell.y));
        albedo=rock*(.30+.45*broad)*(1-groove*.75);float wet=smoothstep(.36,.62,broad+.12*rock.g);
        if(kind==5){float2 r=p.uv-.5;if(length(r)>.49)discard;float3 metal=diffuse.Sample(wrapS,p.uv).rgb;
            albedo=metal*.35;f0=metal*.8;wet=.35;rough=.34;}
        else{rough=lerp(.62,.16,wet);f0=.04;}
        float2 g=float2(noise(at*23)-noise(at*23+.7),noise(at*21+5)-noise(at*21+5.7))*.035*(1-wet*.8);
        n=normalize(relief(p.w,float3(0,1,0),(dot(rock,.333)*.055-groove*.02)*(1-wet*.85))+float3(g.x,0,g.y));
        float contact=1-.7*exp(-dot(at-float2(0,-3.3),at-float2(0,-3.3))*.8);
        float3 c=stageLight(world3,n,v,albedo,f0,rough,contact);
        float fresnel=.04+.96*pow(1-saturate(dot(n,v)),5);
        float mirror=saturate(fresnel*2.4+wet*.16+(kind==5?.12:0))*exp(-max(0,length(at)-7)*.10);
        return float4(fogged(c,world3),1-mirror);
    }else if(kind==12){
        float2 q=abs(p.uv-.5);float rim=saturate(smoothstep(.42,.455,q.x)+smoothstep(.34,.40,q.y));
        float2 symbol=(p.uv-.5)*float2(2.875,1);float play=step(-.12,symbol.x)*step(symbol.x,.17)*step(abs(symbol.y),(.17-symbol.x)*.70);
        f0=lerp(.3,float3(.86,.53,.22),rim);albedo=.03;rough=.34;
        float3 glow=float3(1.5,.35,.05)*play*(.55+.45*sin(t*3.2))*color.r;
        return float4(stageLight(world3,n,v,albedo,f0,rough,1)+glow*power.x,1);
    }else if(kind==6){
        float4 c=diffuse.Sample(wrapS,p.uv);if(c.a<.18)discard;
        albedo=c.rgb*color.rgb;f0=.045;rough=.52;
        if(dot(n,v)<0)n=-n;
        if(extra.y>.5){
            // on: this point's place on the photograph (metres), before it rose.
            float2 uv=p.on.xz/FilmSize+.5;bool left=p.on.x<0;
            float swell=risenAt(p.on.x),change=left?peel.z:peel.w;
            if(uv.y>2.1||swell<=0)discard;
            // Only bare skin can come out of the photograph. Sleeves and studs
            // burn into being behind the wrist as the hand lifts.
            bool flesh=c.r>.055&&c.r>c.b*1.18&&uv.y<1.04;if(!flesh)change=max(change,swell*swell); // slow to catch, so the cuff is seen to burn
            float matte=skinFilm.SampleLevel(mirrorS,saturate(uv),0).a;
            // It begins as exactly the filmed outline and fills out from there.
            if(flesh&&matte<.5&&noise(p.on.xz*420)>swell*2.4)discard;
            float grain=fbm(p.on.xz*62)+.35*noise(p.on.xz*210);
            float along=uv.y<1?saturate((1.02-uv.y)/.66):(uv.y-1)*.75;
            float front=change*1.55-along-grain*.34;
            if((!flesh||uv.y>1.25)&&front<0)discard; // the arm beyond the picture burns into being
            float3 photo=skinFilm.Sample(mirrorS,clamp(uv,float2(.002,.002),float2(.998,.992))).rgb;
            float3 lamp=normalize(float3(-.35,.9,.25));float shape=saturate(dot(n,lamp));
            photo*=lerp(1,.52+.72*shape,saturate(swell*1.2-.2));
            float3 eddie=albedo*(.30+1.25*shape*float3(1,.86,.66))+pow(saturate(dot(reflect(-v,n),lamp)),22)*.10;
            float3 result=lerp(photo,eddie,smoothstep(-.015,.03,front));
            // Fire belongs to the hands and wrists. The jacket beyond them just
            // gathers out of the dark.
            float2 fromPalm=float2(abs(p.on.x)-.272,p.on.z-.078);
            float burning=(change>0&&change<1?1:0)*smoothstep(.21,.12,length(fromPalm));
            if(!flesh)result*=smoothstep(0,.22,front);
            result+=float3(3.4,.92,.12)*exp(-abs(front)*34)*burning*(flesh?1:.55)+float3(.9,.16,.02)*exp(-abs(front)*9)*.35*burning;
            return float4(result,1);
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
            return float4(stageLight(world3,n,v,albedo,f0,rough,1)+albedo*rimLight*.10+fire,1);
        }
        float3 lit=stageLight(world3,n,v,albedo,f0,rough,1)+albedo*rimLight*.10;
        return float4(lit,1);
    }else if(kind==14){ // the Guardian: near-black robes that live by their relief and rim
        float4 c=diffuse.Sample(wrapS,p.uv);if(c.a<.4)discard;
        n=bumped(p,n);if(dot(n,v)<-.2)n=-n;albedo=c.rgb*color.rgb;
        float gloss=shine.w>.5?dot(glossMap.Sample(wrapS,p.uv).rgb,.3333):.45;
        if(color.w>.5){f0=lerp(.35,.95,albedo);albedo*=.12;rough=lerp(.42,.18,gloss);}
        else{f0=.035+.10*shine.rgb*gloss;rough=lerp(.72,.42,gloss);}
        float edge=pow(1-saturate(dot(n,v)),3);
        float3 rim=(float3(1,.42,.12)*saturate(.5+n.x*.5)+float3(.32,.26,1)*saturate(.5-n.x*.5))*edge*.42*power.z;
        return float4(stageLight(world3,n,v,albedo,f0,rough,1)+rim*(albedo+.20),1);
    }
    return float4(fogged(stageLight(world3,n,v,albedo,f0,rough,occlusion),world3),1);
}
)";
}
