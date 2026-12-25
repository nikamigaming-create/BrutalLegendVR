#pragma once
namespace blvr_xr_host {
// What the stage's surfaces and the smoke above them must agree on: where the
// lamps hang, where they point and what they reveal. Colours are linear.
inline constexpr const char* StageLightShader=R"(
Texture2D<float> shadowMap:register(t6);SamplerComparisonState shadowS:register(s2);
static const float3 KeyLamp=float3(-3,9,5.2),KeyAim=float3(0,.6,-1);
static const float3 BlueLamp=float3(5.6,8.2,-7.2),AmberLamp=float3(-5.6,8.2,-7.2);
static const float3 Pots[4]={float3(-3.3,3.85,-3.9),float3(3.3,3.85,-3.9),float3(-6.2,2.4,3.6),float3(6.2,2.4,3.6)};
static const float3 FireTint=float3(1,.36,.075);
static const int Sweeps=6;
float hash(float2 p){return frac(sin(dot(p,float2(127.1,311.7)))*43758.5453);}
float noise(float2 p){float2 i=floor(p),f=frac(p);f=f*f*(3-2*f);
    return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),lerp(hash(i+float2(0,1)),hash(i+1),f.x),f.y);}
float fbm(float2 p){float s=0,a=.5;[unroll]for(int i=0;i<4;++i){s+=a*noise(p);p=p*2.07+17.3;a*=.5;}return s;}
float cone(float3 p,float3 at,float3 to,float inner,float outer){return smoothstep(outer,inner,dot(normalize(p-at),normalize(to-at)));}
float flicker(int pot,float time){return .8+.2*noise(float2(time*(6.3+.6*pot),1+3*pot));}
// Six moving heads on the truss. xyz points where they shine, w is brightness.
float3 sweepLamp(int i){return float3((i-2.5)*2.35,8.4,-6.6);}
float3 sweepAim(int i,float time){
    return normalize(float3(-(i-2.5)*.55+sin(time*.42+i*1.3)*1.7,-8.4,6.2+cos(time*.31+i*.9)*1.9));}
float3 sweepTint(int i){return i%3==0?float3(1,.36,.08):i%3==1?float3(.34,.27,1):float3(1,.62,.32);}
float sweepAt(float3 p,int i,float time){
    float3 to=p-sweepLamp(i);float d2=dot(to,to);
    return smoothstep(.9905,.9965,dot(to/sqrt(d2),sweepAim(i,time)))/(d2+3);}
float shadowAt(float3 p,row_major float4x4 view){
    float4 s=mul(float4(p,1),view);if(s.w<=0)return 1;s.xyz/=s.w;
    float2 uv=float2(s.x*.5+.5,.5-s.y*.5);if(any(uv<0)||any(uv>1)||s.z>1)return 1;
    return shadowMap.SampleCmpLevelZero(shadowS,uv,s.z-.0011);
}
// Lightning over the far range, now and then: x brightness, y its heading.
float2 lightning(float time){
    float k=floor(time/8),since=time-k*8-hash(float2(k,3))*6;
    float bright=since<0?0:exp(-since*5)*(.55+.45*step(.45,frac(since*11)));
    return float2(bright,(hash(float2(k,9))-.5)*4.4);
}
)";
}
