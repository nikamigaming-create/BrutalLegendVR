#include "stage_lens.h"
#include "stage_light_shader.h"
#include "stage_resources.h"
#include <algorithm>

namespace blvr_xr_host {
using namespace DirectX;
namespace {
constexpr unsigned Samples=4;
constexpr DXGI_FORMAT Linear=DXGI_FORMAT_R16G16B16A16_FLOAT;
struct Constants {
    XMFLOAT4X4 fromScreen,shadow;
    XMFLOAT4 eye,power,size,moment; // moment: flash, fury, on stage
};
const char* const Shader=R"(
cbuffer Lens:register(b0){row_major float4x4 fromScreen,shadowVp;float4 eye,power,size,moment;};
Texture2DMS<float4,4> scene:register(t0);Texture2DMS<float,4> depths:register(t1);
Texture2D source:register(t2);Texture2D fog:register(t3);Texture2D glow:register(t4);
SamplerState smoothS:register(s0);
struct Pixel{float4 p:SV_POSITION;float2 uv:TEXCOORD0;};
Pixel cover(uint id:SV_VertexID){Pixel o;o.uv=float2((id<<1)&2,id&2);o.p=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);return o;}
// Alpha says how much a surface may glow: a lit screen should not wash out.
// Bright samples are weighed down so a hot edge still resolves smoothly.
float4 resolve(Pixel p):SV_TARGET{
    float4 sum=0;float weight=0;
    [unroll]for(int i=0;i<4;++i){float4 c=scene.Load(int2(p.p.xy),i);float w=1/(1+max(c.r,max(c.g,c.b)));sum+=c*w;weight+=w;}
    return sum/weight;
}
float smokeNoise(float3 p){
    float layer=floor(p.y),f=frac(p.y);f=f*f*(3-2*f);
    return lerp(noise(p.xz+layer*17.17),noise(p.xz+(layer+1)*17.17),f);
}
float4 smoke(Pixel p):SV_TARGET{
    static const int Steps=20;
    float time=eye.w;
    float d=depths.Load(int2(p.uv*size.xy),0);
    float4 far4=mul(float4(p.uv*float2(2,-2)+float2(-1,1),d,1),fromScreen);
    float3 ray=far4.xyz/far4.w-eye.xyz;float reach=length(ray);ray/=reach;reach=min(reach,24);
    float pace=reach/Steps,jitter=frac(52.9829189*frac(dot(floor(p.p.xy),float2(.06711056,.00583715))));
    float3 light=0;float clear=1;
    [loop]for(int i=0;i<Steps;++i){
        float3 at=eye.xyz+ray*pace*(i+jitter);
        if(at.y<0)break;
        float drift=smokeNoise(at*float3(.55,.9,.55)+float3(time*.10,-time*.13,time*.06));
        float curl=smokeNoise(at*float3(1.7,2.2,1.7)+float3(-time*.16,-time*.22,time*.1));
        float body=.003+.040*saturate(drift*1.7-.62)*(.5+curl)*smoothstep(.6,2.5,length(at.xz-eye.xz))+.050*exp(-at.y*3)*drift*smoothstep(1.6,4.5,length(at.xz));
        float3 seen=0;float3 toKey=KeyLamp-at;
        seen+=float3(1,.80,.58)*80*power.x/dot(toKey,toKey)*cone(at,KeyLamp,KeyAim,.93,.72)*shadowAt(at,shadowVp);
        [unroll]for(int s=0;s<Sweeps;++s)seen+=sweepTint(s)*sweepAt(at,s,time)*(520+700*moment.y)*power.z;
        [unroll]for(int f=0;f<4;++f){float3 to=Pots[f]-at;seen+=FireTint*(14+45*moment.y)*flicker(f,time)*power.y/(dot(to,to)+.5);}
        float lost=exp(-body*pace*.55);
        light+=clear*seen*body*pace*.16;clear*=lost;
    }
    return float4(light,clear);
}
float4 shrink(Pixel p):SV_TARGET{ // size.zw: one source pixel
    float3 c=0;
    [unroll]for(int y=-1;y<=1;y+=2)[unroll]for(int x=-1;x<=1;x+=2){float4 s=source.SampleLevel(smoothS,p.uv+float2(x,y)*size.zw,0);c+=s.rgb*s.a;}
    c*=.25;
    if(size.x>0){float peak=max(c.r,max(c.g,c.b));c*=saturate((peak-.85)/.8)*min(1,9/max(peak,.001));} // first step keeps only what glows
    return float4(c,1);
}
float4 spreadOut(Pixel p):SV_TARGET{
    float3 c=0;
    [unroll]for(int y=-1;y<=1;++y)[unroll]for(int x=-1;x<=1;++x)c+=source.SampleLevel(smoothS,p.uv+float2(x,y)*size.zw,0).rgb*((2-abs(x))*(2-abs(y)));
    return float4(c/16,1);
}
float3 display(float3 c){c*=1.12;return saturate((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14));}
float ink(int2 at){
    // Depth runs straight across any flat surface, so only real outlines and
    // creases bend it. That keeps grazing floors clean.
    int reach=max(1,int(size.y/750+.5));float line4=0;
    [unroll]for(int s=0;s<4;++s){
        float c=depths.Load(at,s),l=depths.Load(at-int2(reach,0),s),r=depths.Load(at+int2(reach,0),s);
        float u=depths.Load(at-int2(0,reach),s),b=depths.Load(at+int2(0,reach),s);
        float bend=max(abs(l+r-2*c),abs(u+b-2*c))/max(1-c,.0004);
        line4+=smoothstep(.035,.14,bend)*smoothstep(.0004,.0016,1-c);
    }
    return line4*.25;
}
float4 print(Pixel p):SV_TARGET{
    float4 picture=source.Load(int3(p.p.xy,0));float3 c=picture.rgb,halo=glow.SampleLevel(smoothS,p.uv,0).rgb;
    float3 flash=float3(1,.70,.36)*moment.x;
    if(moment.z<.5)return float4(saturate(c+halo*.45+flash),1);
    c*=1-.82*ink(int2(p.p.xy));
    // The smoke is drawn small. Borrow only from neighbours at this depth.
    float here=1-depths.Load(int2(p.p.xy),0);float4 air=0;float weight=0;
    [unroll]for(int y=-1;y<=1;++y)[unroll]for(int x=-1;x<=1;++x){
        float2 uv=p.uv+float2(x,y)*3/size.xy;
        float there=1-depths.Load(clamp(int2(uv*size.xy),0,int2(size.xy)-1),0);
        float w=1/(.02+abs(there-here)/max(here,.0001));air+=fog.SampleLevel(smoothS,uv,0)*w;weight+=w;
    }
    air/=weight;air=lerp(float4(0,0,0,1),air,saturate(picture.a+.05)); // nothing hangs in front of a film
    return float4(display(c*air.a+air.rgb+halo*.30+flash),1);
}
)";
}

StageLens::Plate StageLens::plate(unsigned width,unsigned height,unsigned samples) const {
    Plate p;p.width=width;p.height=height;ComPtr<ID3D11Texture2D> texture;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=width;desc.Height=height;desc.MipLevels=desc.ArraySize=1;desc.Format=Linear;desc.SampleDesc.Count=samples;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    need(device_->CreateTexture2D(&desc,nullptr,&texture),"stage picture");
    need(device_->CreateRenderTargetView(texture.Get(),nullptr,&p.target),"stage picture target");
    need(device_->CreateShaderResourceView(texture.Get(),nullptr,&p.view),"stage picture view");return p;
}
void StageLens::create(ID3D11Device* device) {
    device_=device;const std::string source=std::string(StageLightShader)+Shader;
    auto code=compileShader(source,"stage_lens","cover","vs_5_0");
    need(device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&cover_),"lens shader");
    for(auto [entry,target]:{std::pair{"resolve",std::addressof(resolve_)},std::pair{"smoke",std::addressof(smoke_)},std::pair{"shrink",std::addressof(shrink_)},
                             std::pair{"spreadOut",std::addressof(spread_)},std::pair{"print",std::addressof(print_)}}) {
        code=compileShader(source,"stage_lens",entry,"ps_5_0");
        need(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,target->ReleaseAndGetAddressOf()),entry);
    }
    constants_=makeBuffer(device,D3D11_BIND_CONSTANT_BUFFER,nullptr,sizeof(Constants));
    D3D11_SAMPLER_DESC s{};s.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    need(device->CreateSamplerState(&s,&smooth_),"lens sampler");
    s.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;s.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;
    need(device->CreateSamplerState(&s,&compare_),"lens shadow sampler");
    D3D11_BLEND_DESC b{};auto& t=b.RenderTarget[0];t.BlendEnable=TRUE;t.SrcBlend=t.DestBlend=t.SrcBlendAlpha=t.DestBlendAlpha=D3D11_BLEND_ONE;
    t.BlendOp=t.BlendOpAlpha=D3D11_BLEND_OP_ADD;t.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    need(device->CreateBlendState(&b,&add_),"lens glow");
}
void StageLens::open(ID3D11DeviceContext* context,unsigned width,unsigned height) {
    if(scene_.width!=width||scene_.height!=height) {
        scene_=plate(width,height,Samples);flat_=plate(width,height);fog_=plate((std::max)(1u,width/2),(std::max)(1u,height/2));
        for(unsigned i=0;i<Glows;++i)glow_[i]=plate((std::max)(1u,width>>(i+1)),(std::max)(1u,height>>(i+1)));
        ComPtr<ID3D11Texture2D> texture;
        D3D11_TEXTURE2D_DESC desc{};desc.Width=width;desc.Height=height;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R32_TYPELESS;
        desc.SampleDesc.Count=Samples;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
        need(device_->CreateTexture2D(&desc,nullptr,&texture),"stage depth");
        D3D11_DEPTH_STENCIL_VIEW_DESC target{};target.Format=DXGI_FORMAT_D32_FLOAT;target.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2DMS;
        need(device_->CreateDepthStencilView(texture.Get(),&target,depthView_.ReleaseAndGetAddressOf()),"stage depth view");
        D3D11_SHADER_RESOURCE_VIEW_DESC picture{};picture.Format=DXGI_FORMAT_R32_FLOAT;picture.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DMS;
        need(device_->CreateShaderResourceView(texture.Get(),&picture,depthPicture_.ReleaseAndGetAddressOf()),"stage depth picture");
    }
    const float black[]{0,0,0,1};context->ClearRenderTargetView(scene_.target.Get(),black);
    context->ClearDepthStencilView(depthView_.Get(),D3D11_CLEAR_DEPTH,1,0);
    context->OMSetRenderTargets(1,scene_.target.GetAddressOf(),depthView_.Get());
    const D3D11_VIEWPORT port{0,0,static_cast<float>(width),static_cast<float>(height),0,1};context->RSSetViewports(1,&port);
}
void StageLens::pass(ID3D11DeviceContext* context,ID3D11PixelShader* shader,ID3D11RenderTargetView* target,unsigned width,unsigned height,ID3D11ShaderResourceView* source,bool add) {
    context->OMSetRenderTargets(1,&target,nullptr);context->PSSetShaderResources(2,1,&source);
    context->OMSetBlendState(add?add_.Get():nullptr,nullptr,~0u);context->PSSetShader(shader,nullptr,0);
    const D3D11_VIEWPORT port{0,0,static_cast<float>(width),static_cast<float>(height),0,1};context->RSSetViewports(1,&port);
    context->Draw(3,0);
}
void StageLens::develop(ID3D11DeviceContext* context,ID3D11RenderTargetView* output,ID3D11ShaderResourceView* shadowMap,const Look& look) {
    Constants c{};XMStoreFloat4x4(&c.fromScreen,XMMatrixInverse(nullptr,XMLoadFloat4x4(&look.viewProjection)));c.shadow=look.shadow;
    c.eye={look.eye.x,look.eye.y,look.eye.z,look.time};c.power=look.power;c.moment={look.flash,look.fury,look.onStage?1.f:0.f,0};
    const auto measure=[&](float x,float y,const Plate& from) {
        c.size={x,y,1.f/static_cast<float>(from.width),1.f/static_cast<float>(from.height)};context->UpdateSubresource(constants_.Get(),0,nullptr,&c,0,0);
    };
    const float width=static_cast<float>(scene_.width),height=static_cast<float>(scene_.height);
    context->OMSetRenderTargets(0,nullptr,nullptr);context->OMSetDepthStencilState(nullptr,0);context->RSSetState(nullptr);
    context->IASetInputLayout(nullptr);context->VSSetShader(cover_.Get(),nullptr,0);
    context->PSSetConstantBuffers(0,1,constants_.GetAddressOf());
    ID3D11SamplerState* samplers[]{smooth_.Get(),nullptr,compare_.Get()};context->PSSetSamplers(0,3,samplers);
    ID3D11ShaderResourceView* inputs[]{scene_.view.Get(),depthPicture_.Get()};context->PSSetShaderResources(0,2,inputs);
    context->PSSetShaderResources(6,1,&shadowMap);
    measure(width,height,scene_);pass(context,resolve_.Get(),flat_.target.Get(),flat_.width,flat_.height,nullptr);
    if(look.onStage)pass(context,smoke_.Get(),fog_.target.Get(),fog_.width,fog_.height,nullptr);
    for(unsigned i=0;i<Glows;++i) {
        const auto& from=i?glow_[i-1]:flat_;measure(i?0.f:1.f,0,from);pass(context,shrink_.Get(),glow_[i].target.Get(),glow_[i].width,glow_[i].height,from.view.Get());
    }
    for(unsigned i=Glows-1;i;--i){measure(0,0,glow_[i]);pass(context,spread_.Get(),glow_[i-1].target.Get(),glow_[i-1].width,glow_[i-1].height,glow_[i].view.Get(),true);}
    measure(width,height,scene_);
    ID3D11ShaderResourceView* finished[]{fog_.view.Get(),glow_[0].view.Get()};
    context->OMSetRenderTargets(0,nullptr,nullptr);context->PSSetShaderResources(3,2,finished);
    pass(context,print_.Get(),output,scene_.width,scene_.height,flat_.view.Get());
    ID3D11ShaderResourceView* none[7]{};context->PSSetShaderResources(0,7,none);context->OMSetRenderTargets(0,nullptr,nullptr);
}
}
