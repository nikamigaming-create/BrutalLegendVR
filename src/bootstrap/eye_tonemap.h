#pragma once
#include <d3d9.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstring>

namespace BLVR {
// Convert the existing HDR eye on the GPU before readback. The CPU fallback
// remains available if this device cannot create the conversion resources.
class EyeTonemap {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    IDirect3DDevice9* owner_=nullptr;
    unsigned width_=0,height_=0;
    bool failed_=false;
    Ptr<IDirect3DTexture9> input_,output_;
    Ptr<IDirect3DSurface9> inputSurface_,outputSurface_,readback_;
    Ptr<IDirect3DPixelShader9> shader_;
    Ptr<IDirect3DStateBlock9> state_;
public:
    void reset() {
        inputSurface_.Reset();outputSurface_.Reset();readback_.Reset();
        input_.Reset();output_.Reset();shader_.Reset();state_.Reset();
        owner_=nullptr;width_=height_=0;failed_=false;
    }
    IDirect3DSurface9* readback() const {return readback_.Get();}
    IDirect3DSurface9* convert(IDirect3DDevice9* device,IDirect3DSurface9* source,unsigned w,unsigned h) {
        if(owner_!=device||width_!=w||height_!=h) {
            reset();owner_=device;width_=w;height_=h;
        }
        if(failed_)return nullptr;
        if(!shader_) {
            // Same Reinhard + sRGB transfer as HalfToDisplayTable. Exclude
            // negative and nonfinite half-float channels before tone mapping.
            constexpr char code[]=R"(
sampler2D eye : register(s0);
float channel(float c) {
    c=(c>=0 && c<=65504)?c:0;
    c=c/(1+c);
    return c<=0.0031308?c*12.92:1.055*pow(c,1.0/2.4)-0.055;
}
float4 main(float2 uv:TEXCOORD0):COLOR0 {
    float3 c=tex2D(eye,uv).rgb;
    // Preserve the old byte truncation rather than introducing brighter
    // rounded pixels when writing the UNORM render target.
    return float4(floor(saturate(float3(channel(c.r),channel(c.g),channel(c.b)))*255)/255,1);
})";
            Ptr<ID3DBlob> bytecode,error;
            HRESULT result=D3DCompile(code,std::strlen(code),"BLVR eye tonemap",nullptr,nullptr,
                "main","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&bytecode,&error);
            if(SUCCEEDED(result))result=device->CreatePixelShader(static_cast<const DWORD*>(bytecode->GetBufferPointer()),&shader_);
            if(SUCCEEDED(result))result=device->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,D3DFMT_A16B16G16R16F,D3DPOOL_DEFAULT,&input_,nullptr);
            if(SUCCEEDED(result))result=input_->GetSurfaceLevel(0,&inputSurface_);
            if(SUCCEEDED(result))result=device->CreateTexture(w,h,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&output_,nullptr);
            if(SUCCEEDED(result))result=output_->GetSurfaceLevel(0,&outputSurface_);
            if(SUCCEEDED(result))result=device->CreateOffscreenPlainSurface(w,h,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&readback_,nullptr);
            if(SUCCEEDED(result))result=device->CreateStateBlock(D3DSBT_ALL,&state_);
            if(FAILED(result)){failed_=true;return nullptr;}
        }
        if(FAILED(device->StretchRect(source,nullptr,inputSurface_.Get(),nullptr,D3DTEXF_NONE))||
           FAILED(state_->Capture()))return nullptr;
        Ptr<IDirect3DSurface9> targets[4],depth;
        for(unsigned i=0;i<4;++i)device->GetRenderTarget(i,&targets[i]);
        device->GetDepthStencilSurface(&depth);
        if(!targets[0])return nullptr;
        for(unsigned i=1;i<4;++i)device->SetRenderTarget(i,nullptr);
        device->SetDepthStencilSurface(nullptr);
        HRESULT result=device->SetRenderTarget(0,outputSurface_.Get());
        D3DVIEWPORT9 viewport{0,0,w,h,0,1};device->SetViewport(&viewport);
        device->SetVertexShader(nullptr);device->SetPixelShader(shader_.Get());
        device->SetStreamSourceFreq(0,1);
        device->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1);device->SetTexture(0,input_.Get());
        device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_POINT);
        device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_POINT);
        device->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
        device->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
        device->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
        device->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE);
        device->SetRenderState(D3DRS_ZENABLE,FALSE);device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
        device->SetRenderState(D3DRS_STENCILENABLE,FALSE);device->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);device->SetRenderState(D3DRS_FOGENABLE,FALSE);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);device->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE);
        device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);device->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
        device->SetRenderState(D3DRS_COLORWRITEENABLE,15);device->SetRenderState(D3DRS_CLIPPLANEENABLE,0);
        struct Vertex {float x,y,z,rhw,u,v;};
        const float right=float(w)-.5f,bottom=float(h)-.5f;
        const Vertex quad[]{{-.5f,-.5f,0,1,0,0},{right,-.5f,0,1,1,0},
                            {-.5f,bottom,0,1,0,1},{right,bottom,0,1,1,1}};
        if(SUCCEEDED(result))result=device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex));
        device->SetTexture(0,nullptr);
        for(unsigned i=0;i<4;++i)device->SetRenderTarget(i,targets[i].Get());
        device->SetDepthStencilSurface(depth.Get());
        const HRESULT restored=state_->Apply();
        return SUCCEEDED(result)&&SUCCEEDED(restored)?outputSurface_.Get():nullptr;
    }
};
}
