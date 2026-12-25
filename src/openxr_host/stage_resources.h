#pragma once
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace blvr_xr_host {
// Small helpers shared by everything that draws the first room.
inline void need(HRESULT result,const char* what) {
    if(FAILED(result))throw std::runtime_error(std::string("Opening: ")+what+" failed ("+std::to_string(result)+")");
}
template<class T> T take(std::ifstream& stream) {
    T value{};if(!stream.read(reinterpret_cast<char*>(&value),sizeof(value)))throw std::runtime_error("Opening data is truncated");return value;
}
inline void takeBytes(std::ifstream& stream,void* data,size_t size) {
    if(!stream.read(static_cast<char*>(data),static_cast<std::streamsize>(size)))throw std::runtime_error("Opening data is truncated");
}
inline Microsoft::WRL::ComPtr<ID3D11Buffer> makeBuffer(ID3D11Device* device,unsigned flags,const void* data,size_t size) {
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=static_cast<UINT>(size);desc.BindFlags=flags;D3D11_SUBRESOURCE_DATA initial{};initial.pSysMem=data;
    Microsoft::WRL::ComPtr<ID3D11Buffer> result;need(device->CreateBuffer(&desc,data?&initial:nullptr,&result),"buffer");return result;
}
inline Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> makeImage(ID3D11Device* device,ID3D11DeviceContext* context,unsigned w,unsigned h,const void* pixels,bool srgb=true) {
    D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.ArraySize=1;desc.SampleDesc.Count=1;
    desc.Format=srgb?DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;need(device->CreateTexture2D(&desc,nullptr,&texture),"texture");
    context->UpdateSubresource(texture.Get(),0,nullptr,pixels,w*4,0);
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;need(device->CreateShaderResourceView(texture.Get(),nullptr,&view),"texture view");
    context->GenerateMips(view.Get());return view;
}
// A packed picture: width, height, RGBA rows.
struct Picture {unsigned width=0,height=0;std::vector<char> pixels;};
inline Picture takePicture(std::ifstream& stream) {
    Picture p;p.width=take<unsigned>(stream);p.height=take<unsigned>(stream);
    if(!p.width||!p.height||p.width>4096||p.height>4096)throw std::runtime_error("Opening picture has an invalid size");
    p.pixels.resize(static_cast<size_t>(p.width)*p.height*4);takeBytes(stream,p.pixels.data(),p.pixels.size());return p;
}
inline Microsoft::WRL::ComPtr<ID3DBlob> compileShader(const std::string& source,const char* name,const char* entry,const char* profile) {
    Microsoft::WRL::ComPtr<ID3DBlob> code,errors;
    const HRESULT result=D3DCompile(source.data(),source.size(),name,nullptr,nullptr,entry,profile,D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
    if(FAILED(result))throw std::runtime_error(errors?static_cast<const char*>(errors->GetBufferPointer()):"Opening shader failed");
    return code;
}
}
