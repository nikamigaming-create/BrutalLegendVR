#include "opening_stage.h"
#include "opening_shader.h"
#include "film_reel.h"
#include "roadie_room.h"
#include <windows.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace blvr_xr_host {
using namespace DirectX;
using Microsoft::WRL::ComPtr;
namespace {
void need(HRESULT result,const char* what) {
    if(FAILED(result))throw std::runtime_error(std::string("Opening: ")+what+" failed ("+std::to_string(result)+")");
}
template<class T> T take(std::ifstream& stream) {
    T value{};if(!stream.read(reinterpret_cast<char*>(&value),sizeof(value)))throw std::runtime_error("Opening data is truncated");return value;
}
void takeBytes(std::ifstream& stream,void* data,size_t size) {
    if(!stream.read(static_cast<char*>(data),static_cast<std::streamsize>(size)))throw std::runtime_error("Opening data is truncated");
}
struct Constants {
    XMFLOAT4X4 vp,world,shadowVp,toTable;
    XMFLOAT4 color,mode,eye,power,peel,film,shade,lift,extra;
};
enum Kind {Solid,Beam,Glow,Frame,Menu,Medallion,Rig,Fire,Film,Ember,Sky,Floor,Pedal,Shaft};
}
struct OpeningStage::Impl {
    struct Surface {ComPtr<ID3D11Buffer> vb,ib;unsigned count=0,kind=0;int diffuse=-1,normal=-1;XMFLOAT4 color{};};
    struct Instance {unsigned first=0,count=0;XMFLOAT4X4 world{};};
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11VertexShader> vsMain,vsShadow,vsFilm,vsSprite,vsShaft;ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> samplers[3];ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depthWrite,depthRead;ComPtr<ID3D11BlendState> additive,over;
    ComPtr<ID3D11Texture2D> color,depth,shadow;ComPtr<ID3D11RenderTargetView> colorView;ComPtr<ID3D11DepthStencilView> depthView,shadowTarget;
    ComPtr<ID3D11ShaderResourceView> shadowView,white,stone,medallion,held,table,skin,wood;
    std::vector<ComPtr<ID3D11ShaderResourceView>> textures;std::vector<Surface> surfaces;std::vector<Instance> instances;
    Surface frame,floor,sky,quad;
    FilmReel films[4];bool filmReady=false,loaded=false,started=false;
    ID3D11ShaderResourceView* current=nullptr;
    unsigned width=0,height=0,shadowFrame=~0u;DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;unsigned samples=1;
    XMFLOAT4X4 shadowMatrix{};Constants c{};

    ~Impl(){for(auto& f:films)f=FilmReel{};if(started)MFShutdown();}
    ComPtr<ID3D11ShaderResourceView> image(unsigned w,unsigned h,const void* pixels,bool srgb=true) {
        D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.ArraySize=1;desc.SampleDesc.Count=1;
        desc.Format=srgb?DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        ComPtr<ID3D11Texture2D> texture;need(device->CreateTexture2D(&desc,nullptr,&texture),"texture");
        context->UpdateSubresource(texture.Get(),0,nullptr,pixels,w*4,0);
        ComPtr<ID3D11ShaderResourceView> view;need(device->CreateShaderResourceView(texture.Get(),nullptr,&view),"texture view");
        context->GenerateMips(view.Get());return view;
    }
    ComPtr<ID3D11ShaderResourceView> raw(const std::filesystem::path& path) {
        std::ifstream stream(path,std::ios::binary);const auto w=take<unsigned>(stream),h=take<unsigned>(stream);
        if(!w||!h||w>4096||h>4096)throw std::runtime_error("Opening picture has an invalid size");
        std::vector<char> pixels(static_cast<size_t>(w)*h*4);takeBytes(stream,pixels.data(),pixels.size());return image(w,h,pixels.data());
    }
    ComPtr<ID3D11ShaderResourceView> art(const std::filesystem::path& path) {
        const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        struct Leave{HRESULT status;~Leave(){if(SUCCEEDED(status))CoUninitialize();}} leave{com};
        ComPtr<IWICImagingFactory> factory;ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> page;ComPtr<IWICFormatConverter> converter;
        need(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"image factory");
        need(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder),"room artwork");
        need(decoder->GetFrame(0,&page),"room artwork frame");UINT w=0,h=0;need(page->GetSize(&w,&h),"room artwork size");
        if(!w||!h||w>4096||h>4096)throw std::runtime_error("Room artwork has an invalid size");
        need(factory->CreateFormatConverter(&converter),"image converter");
        need(converter->Initialize(page.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),"image format");
        std::vector<BYTE> pixels(static_cast<size_t>(w)*h*4);need(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(pixels.size()),pixels.data()),"image pixels");
        return image(w,h,pixels.data());
    }
    ComPtr<ID3D11Buffer> buffer(unsigned flags,const void* data,size_t size) {
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=static_cast<UINT>(size);desc.BindFlags=flags;D3D11_SUBRESOURCE_DATA initial{};initial.pSysMem=data;
        ComPtr<ID3D11Buffer> result;need(device->CreateBuffer(&desc,data?&initial:nullptr,&result),"buffer");return result;
    }
    Surface surface(const std::vector<RoomVertex>& vertices,const std::vector<uint32_t>& indices) {
        Surface s;s.vb=buffer(D3D11_BIND_VERTEX_BUFFER,vertices.data(),vertices.size()*sizeof(RoomVertex));
        s.ib=buffer(D3D11_BIND_INDEX_BUFFER,indices.data(),indices.size()*4);s.count=static_cast<unsigned>(indices.size());return s;
    }
    ComPtr<ID3DBlob> compile(const char* entry,const char* profile) {
        const std::string source=std::string(OpeningShaderA)+OpeningShaderB;ComPtr<ID3DBlob> code,errors;
        const HRESULT result=D3DCompile(source.data(),source.size(),"opening_stage",nullptr,nullptr,entry,profile,D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
        if(FAILED(result))throw std::runtime_error(errors?static_cast<const char*>(errors->GetBufferPointer()):"Opening shader failed");
        return code;
    }
    void shaders() {
        auto code=compile("vsMain","vs_5_0");need(device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&vsMain),"vertex shader");
        const D3D11_INPUT_ELEMENT_DESC elements[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},{"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},{"BLENDWEIGHT",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,32,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDINDICES",0,DXGI_FORMAT_R32G32B32A32_UINT,0,48,D3D11_INPUT_PER_VERTEX_DATA,0}};
        need(device->CreateInputLayout(elements,5,code->GetBufferPointer(),code->GetBufferSize(),&layout),"layout");
        for(auto [entry,target]:{std::pair{"vsShadow",std::addressof(vsShadow)},std::pair{"vsFilm",std::addressof(vsFilm)},std::pair{"vsSprite",std::addressof(vsSprite)},std::pair{"vsShaft",std::addressof(vsShaft)}}) {
            code=compile(entry,"vs_5_0");need(device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,target->ReleaseAndGetAddressOf()),entry);
        }
        code=compile("psMain","ps_5_0");need(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&ps),"pixel shader");
    }
    void states() {
        constants=buffer(D3D11_BIND_CONSTANT_BUFFER,nullptr,sizeof(Constants));
        D3D11_RASTERIZER_DESC r{};r.FillMode=D3D11_FILL_SOLID;r.CullMode=D3D11_CULL_NONE;r.DepthClipEnable=TRUE;r.MultisampleEnable=TRUE;
        need(device->CreateRasterizerState(&r,&raster),"rasterizer");
        D3D11_DEPTH_STENCIL_DESC d{};d.DepthEnable=TRUE;d.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;d.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
        need(device->CreateDepthStencilState(&d,&depthWrite),"depth");d.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;need(device->CreateDepthStencilState(&d,&depthRead),"depth read");
        D3D11_BLEND_DESC b{};auto& t=b.RenderTarget[0];t.BlendEnable=TRUE;t.SrcBlend=D3D11_BLEND_ONE;t.DestBlend=D3D11_BLEND_ONE;t.BlendOp=D3D11_BLEND_OP_ADD;
        t.SrcBlendAlpha=D3D11_BLEND_ZERO;t.DestBlendAlpha=D3D11_BLEND_ONE;t.BlendOpAlpha=D3D11_BLEND_OP_ADD;t.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        need(device->CreateBlendState(&b,&additive),"additive");t.SrcBlend=D3D11_BLEND_SRC_ALPHA;t.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;need(device->CreateBlendState(&b,&over),"blend");
        D3D11_SAMPLER_DESC s{};s.Filter=D3D11_FILTER_ANISOTROPIC;s.MaxAnisotropy=8;s.MaxLOD=D3D11_FLOAT32_MAX;
        s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;need(device->CreateSamplerState(&s,&samplers[0]),"sampler");
        s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_MIRROR;need(device->CreateSamplerState(&s,&samplers[1]),"mirror sampler");
        s={};s.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;s.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;
        need(device->CreateSamplerState(&s,&samplers[2]),"shadow sampler");
        D3D11_TEXTURE2D_DESC m{};m.Width=m.Height=2048;m.MipLevels=m.ArraySize=1;m.Format=DXGI_FORMAT_R32_TYPELESS;m.SampleDesc.Count=1;m.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
        need(device->CreateTexture2D(&m,nullptr,&shadow),"shadow map");
        D3D11_DEPTH_STENCIL_VIEW_DESC dv{};dv.Format=DXGI_FORMAT_D32_FLOAT;dv.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;need(device->CreateDepthStencilView(shadow.Get(),&dv,&shadowTarget),"shadow target");
        D3D11_SHADER_RESOURCE_VIEW_DESC sv{};sv.Format=DXGI_FORMAT_R32_FLOAT;sv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sv.Texture2D.MipLevels=1;need(device->CreateShaderResourceView(shadow.Get(),&sv,&shadowView),"shadow view");
        const unsigned one=~0u;white=image(1,1,&one);
    }
    void scenery(const std::filesystem::path& path) {
        std::ifstream stream(path,std::ios::binary);char magic[8];takeBytes(stream,magic,8);
        if(std::memcmp(magic,"BLVSTG01",8))throw std::runtime_error("Opening stage version mismatch");
        const auto textureCount=take<unsigned>(stream),surfaceCount=take<unsigned>(stream),instanceCount=take<unsigned>(stream);
        if(textureCount>256||surfaceCount>512||instanceCount>256)throw std::runtime_error("Opening stage is oversized");
        std::vector<std::pair<XMUINT2,std::vector<char>>> pictures(textureCount);
        for(auto& [size,pixels]:pictures) {
            size=take<XMUINT2>(stream);if(!size.x||!size.y||size.x>2048||size.y>2048)throw std::runtime_error("Opening stage texture size");
            pixels.resize(static_cast<size_t>(size.x)*size.y*4);takeBytes(stream,pixels.data(),pixels.size());
        }
        std::vector<bool> normal(textureCount,false);
        for(unsigned i=0;i<surfaceCount;++i) {
            Surface s;s.diffuse=take<int>(stream);s.normal=take<int>(stream);s.kind=take<unsigned>(stream);s.color=take<XMFLOAT4>(stream);
            const auto vertices=take<unsigned>(stream);s.count=take<unsigned>(stream);
            if(!vertices||vertices>100000||!s.count||s.count>600000||s.count%3||s.kind>2||s.diffuse>=static_cast<int>(textureCount)||s.normal>=static_cast<int>(textureCount))
                throw std::runtime_error("Opening stage surface is invalid");
            std::vector<RoomVertex> v(vertices);std::vector<uint32_t> index(s.count);
            takeBytes(stream,v.data(),v.size()*sizeof(RoomVertex));takeBytes(stream,index.data(),index.size()*4);
            for(auto at:index)if(at>=vertices)throw std::runtime_error("Opening stage triangle is invalid");
            if(s.normal>=0)normal[s.normal]=true;
            s.vb=buffer(D3D11_BIND_VERTEX_BUFFER,v.data(),v.size()*sizeof(RoomVertex));s.ib=buffer(D3D11_BIND_INDEX_BUFFER,index.data(),index.size()*4);surfaces.push_back(s);
        }
        for(unsigned i=0;i<instanceCount;++i) {
            Instance in;in.first=take<unsigned>(stream);in.count=take<unsigned>(stream);in.world=take<XMFLOAT4X4>(stream);
            if(in.first>surfaceCount||in.count>surfaceCount-in.first)throw std::runtime_error("Opening stage placement is invalid");instances.push_back(in);
        }
        for(unsigned i=0;i<textureCount;++i)textures.push_back(image(pictures[i].first.x,pictures[i].first.y,pictures[i].second.data(),!normal[i]));
    }
    void fixtures() {
        const RoadieRoom mount(true);frame=surface(mount.vertices,mount.indices);
        RoadieRoom ground(true);ground.vertices.clear();ground.indices.clear();
        ground.face({-60,0,60},{60,0,60},{60,0,-60},{-60,0,-60},{1,1,1},0);floor=surface(ground.vertices,ground.indices);
        ground.vertices.clear();ground.indices.clear();
        const auto at=[](int x,int y){const float a=6.2831853f*static_cast<float>(x)/40,b=3.14159265f*static_cast<float>(y)/20;
            return XMFLOAT3{700*std::sin(b)*std::sin(a),700*std::cos(b),700*std::sin(b)*std::cos(a)};};
        for(int y=0;y<20;++y)for(int x=0;x<40;++x){if(y)ground.triangle(at(x,y),at(x+1,y),at(x+1,y+1),{1,1,1},0);if(y<19)ground.triangle(at(x,y),at(x+1,y+1),at(x,y+1),{1,1,1},0);}
        sky=surface(ground.vertices,ground.indices);
        const std::vector<RoomVertex> q={{{-.5f,-.5f,0},{0,0,1},{0,1},{},{}},{{-.5f,.5f,0},{0,0,1},{0,0},{},{}},{{.5f,.5f,0},{0,0,1},{1,0},{},{}},{{.5f,-.5f,0},{0,0,1},{1,1},{},{}}};
        quad=surface(q,{0,1,2,0,2,3});
    }
    void push(){context->UpdateSubresource(constants.Get(),0,nullptr,&c,0,0);}
    void draw(const StageMesh& m,Kind kind,ID3D11ShaderResourceView* bump=nullptr) {
        c.world=m.world;c.color=m.color;c.mode.x=static_cast<float>(kind);c.mode.y=m.skinned?1.f:0.f;c.mode.w=bump?1.f:0.f;push();
        const UINT stride=sizeof(RoomVertex),offset=0;context->IASetVertexBuffers(0,1,&m.vertices,&stride,&offset);context->IASetIndexBuffer(m.indices,DXGI_FORMAT_R32_UINT,0);
        ID3D11ShaderResourceView* views[]{m.texture?m.texture:white.Get(),bump?bump:white.Get()};context->PSSetShaderResources(0,2,views);context->DrawIndexed(m.count,0,0);
    }
    static StageMesh mesh(const Surface& s,ID3D11ShaderResourceView* texture,XMMATRIX world,XMFLOAT4 tint) {
        StageMesh m;m.vertices=s.vb.Get();m.indices=s.ib.Get();m.count=s.count;m.texture=texture;m.color=tint;XMStoreFloat4x4(&m.world,world);return m;
    }
    void sprites(ID3D11VertexShader* shader,Kind kind,XMFLOAT4 tint,unsigned vertices,unsigned count=1) {
        c.color=tint;c.mode.x=static_cast<float>(kind);c.mode.y=c.mode.w=0;push();
        context->VSSetShader(shader,nullptr,0);context->IASetInputLayout(nullptr);context->DrawInstanced(vertices,count,0,0);
        context->IASetInputLayout(layout.Get());context->VSSetShader(vsMain.Get(),nullptr,0);
    }
    void rig(const StageView& view) {for(const auto& m:*view.rig)draw(m,Rig);}
    void world(const StageView& view) {
        context->OMSetBlendState(nullptr,nullptr,~0u);context->OMSetDepthStencilState(depthWrite.Get(),0);
        rig(view); // nearest first: hands hide much of the stage
        for(const auto& in:instances)for(unsigned i=in.first;i<in.first+in.count;++i) {
            const auto& s=surfaces[i];if(s.kind==1)continue;
            draw(mesh(s,s.diffuse<0?nullptr:textures[s.diffuse].Get(),XMLoadFloat4x4(&in.world),s.color),s.kind==2?Glow:Solid,s.normal<0?nullptr:textures[s.normal].Get());
        }
        draw(mesh(frame,nullptr,XMMatrixIdentity(),{1,1,1,1}),Frame);
        // Between a film and the next picture its screen goes dark, not away.
        if(view.menu||view.screen)draw(mesh(quad,view.menu?view.menu:white.Get(),view.screen?XMLoadFloat4x4(view.screen):XMMatrixScaling(3.1f,1.74375f,1)*XMMatrixTranslation(0,2.10f,-3.1f),view.menu?XMFLOAT4{1,1,1,view.filmCrop}:XMFLOAT4{0,0,0,1}),Menu);
        draw(mesh(quad,nullptr,XMMatrixScaling(.92f,.32f,1)*XMMatrixTranslation(0,1.04f,view.pressed?-2.97f:-2.94f),view.pressed?XMFLOAT4{4,4,4,1}:XMFLOAT4{1,1,1,1}),Pedal);
        // Last, so only the sky that shows is worked out.
        draw(mesh(sky,nullptr,XMMatrixTranslation(view.eye.x,0,view.eye.z),{1,1,1,1}),Sky);
    }
    void lights(const StageView& view,bool mirrored=false) {
        context->OMSetBlendState(additive.Get(),nullptr,~0u);context->OMSetDepthStencilState(depthRead.Get(),0);
        for(const auto& in:instances)for(unsigned i=in.first;i<in.first+in.count;++i) {
            const auto& s=surfaces[i];if(s.kind==1)draw(mesh(s,s.diffuse<0?nullptr:textures[s.diffuse].Get(),XMLoadFloat4x4(&in.world),s.color),Beam);
        }
        // Pots burn steadily; each beat of the arrival throws a column of fire.
        const float t=view.show->phase==AlbumOpening::Arrive?view.show->time:100.f;
        const float burst=t<AlbumOpening::Beats[1]?0.f:std::exp(-(t-AlbumOpening::Beats[1])*1.5f);
        const float last=t<AlbumOpening::Beats[2]?0.f:std::exp(-(t-AlbumOpening::Beats[2])*1.3f);
        for(float side:{-1.f,1.f}) {
            sprites(vsSprite.Get(),Fire,{side*3.3f,3.05f,-4.25f,1.35f+4.6f*(std::max)(burst,last)},6);
            sprites(vsSprite.Get(),Fire,{side*6.2f,1.45f,3.6f,1.15f+2.8f*last},6);
        }
        if(!mirrored)sprites(vsShaft.Get(),Shaft,{1,1,1,1},32*6,6);
        sprites(vsSprite.Get(),Ember,{0,0,0,1},6,170);
    }
    void shadows(const StageView& view) {
        const XMMATRIX look=XMMatrixLookAtRH(XMVectorSet(-3,9,5.2f,1),XMVectorSet(0,.6f,-1,1),XMVectorSet(0,1,0,0));
        XMStoreFloat4x4(&shadowMatrix,look*XMMatrixPerspectiveFovRH(1.55f,1,2,30));c.shadowVp=shadowMatrix;
        if(shadowFrame==view.frame)return;
        shadowFrame=view.frame;
        ID3D11ShaderResourceView* none=nullptr;context->PSSetShaderResources(6,1,&none);
        context->ClearDepthStencilView(shadowTarget.Get(),D3D11_CLEAR_DEPTH,1,0);context->OMSetRenderTargets(0,nullptr,shadowTarget.Get());
        const D3D11_VIEWPORT port{0,0,2048,2048,0,1};context->RSSetViewports(1,&port);context->OMSetDepthStencilState(depthWrite.Get(),0);
        context->VSSetShader(vsShadow.Get(),nullptr,0);context->PSSetShader(nullptr,nullptr,0);
        for(const auto& in:instances)if(std::fabs(in.world._41)<10&&std::fabs(in.world._43)<10)for(unsigned i=in.first;i<in.first+in.count;++i)
            if(surfaces[i].kind==0)draw(mesh(surfaces[i],nullptr,XMLoadFloat4x4(&in.world),{}),Solid);
        draw(mesh(frame,nullptr,XMMatrixIdentity(),{}),Frame);
        rig(view);
    }
    void targets(ID3D11RenderTargetView* output,unsigned w,unsigned h) {
        D3D11_RENDER_TARGET_VIEW_DESC view{};output->GetDesc(&view);
        if(w==width&&h==height&&view.Format==format)return;
        color.Reset();colorView.Reset();depth.Reset();depthView.Reset();width=w;height=h;format=view.Format;
        UINT quality=0;samples=SUCCEEDED(device->CheckMultisampleQualityLevels(format,4,&quality))&&quality?4:1;
        D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=1;desc.Format=format;desc.SampleDesc.Count=samples;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
        need(device->CreateTexture2D(&desc,nullptr,&color),"stage colour");need(device->CreateRenderTargetView(color.Get(),nullptr,&colorView),"stage colour view");
        desc.Format=DXGI_FORMAT_D32_FLOAT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;need(device->CreateTexture2D(&desc,nullptr,&depth),"stage depth");
        need(device->CreateDepthStencilView(depth.Get(),nullptr,&depthView),"stage depth view");
    }
    void render(ID3D11RenderTargetView* output,unsigned w,unsigned h,const StageView& view) {
        targets(output,w,h);const auto& show=*view.show;const bool onTable=show.onTable();
        c={};c.mode.z=view.time;c.eye={view.eye.x,view.eye.y,view.eye.z,1};c.power={show.power(0),show.power(1),show.power(2),show.phase==AlbumOpening::Lay?AlbumOpening::smooth(show.time/.7f):1.f};
        c.peel={show.hands[0].swell,show.hands[1].swell,show.hands[0].skin,show.hands[1].skin};
        const float own=!onTable&&view.eddie<1?1.f:0.f;if(own>0)c.peel={1,1,view.eddie,view.eddie};
        const XMMATRIX tableWorld=XMLoadFloat4x4(&view.table);XMStoreFloat4x4(&c.toTable,XMMatrixInverse(nullptr,tableWorld));
        ID3D11Buffer* buffers[]{constants.Get(),view.palette,view.contactPalette};context->VSSetConstantBuffers(0,3,buffers);context->PSSetConstantBuffers(0,1,buffers);
        ID3D11SamplerState* sampler[]{samplers[0].Get(),samplers[1].Get(),samplers[2].Get()};context->PSSetSamplers(0,3,sampler);
        context->RSSetState(raster.Get());context->IASetInputLayout(layout.Get());context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->OMSetBlendState(nullptr,nullptr,~0u);
        if(!onTable)shadows(view);
        c.vp=view.viewProjection;
        const float background[]{0,0,0,1};context->ClearRenderTargetView(colorView.Get(),background);context->ClearDepthStencilView(depthView.Get(),D3D11_CLEAR_DEPTH,1,0);
        auto* target=colorView.Get();context->OMSetRenderTargets(1,&target,depthView.Get());context->OMSetDepthStencilState(depthWrite.Get(),0);
        const D3D11_VIEWPORT port{0,0,static_cast<float>(w),static_cast<float>(h),0,1};context->RSSetViewports(1,&port);
        context->VSSetShader(vsMain.Get(),nullptr,0);context->PSSetShader(ps.Get(),nullptr,0);
        ID3D11ShaderResourceView* shared[]{onTable?wood.Get():stone.Get(),held.Get(),table.Get(),skin.Get(),shadowView.Get()};context->PSSetShaderResources(2,5,shared);
        if(onTable) {
            const bool photograph=show.filmHeld()||show.phase==AlbumOpening::Cover;
            const float zoom=show.phase==AlbumOpening::Zoom?std::clamp(show.time/AlbumOpening::ZoomTime,0.f,1.f):0.f;
            c.film={show.rise(),AlbumOpening::smooth(zoom),photograph?1.f:0.f,show.phase==AlbumOpening::Cover?AlbumOpening::smooth(show.time/.7f):0.f};
            c.shade={view.shadow[0].x,view.shadow[0].y,view.shadow[1].x,view.shadow[1].y};
            c.lift={view.lift[0],view.lift[1],show.phase==AlbumOpening::Cover?AlbumOpening::smooth(show.time/1.2f):0.f,0};
            c.extra={0,1,show.phase==AlbumOpening::Invite?AlbumOpening::smooth(show.time/1.2f):0.f,
                show.phase==AlbumOpening::Zoom?AlbumOpening::smooth((show.time-AlbumOpening::ZoomTime+.32f)/.32f)*1.2f:0.f};
            c.color={1,1,1,1};c.mode.x=Film;XMStoreFloat4x4(&c.world,tableWorld);push();
            auto* picture=current?current:held.Get();context->PSSetShaderResources(0,1,&picture);
            context->VSSetShader(vsFilm.Get(),nullptr,0);context->IASetInputLayout(nullptr);context->Draw(64*36*6,0);
            context->IASetInputLayout(layout.Get());context->VSSetShader(vsMain.Get(),nullptr,0);
            if(show.phase>=AlbumOpening::Lifting)rig(view);
        } else {
            const float flash=show.phase==AlbumOpening::Arrive?1.2f*std::exp(-show.time*11):view.flash;
            // Mirror first, then lay a translucent wet floor over it.
            c.extra={1,0,own,flash};world(view);lights(view,true);
            context->ClearDepthStencilView(depthView.Get(),D3D11_CLEAR_DEPTH,1,0);
            c.extra={0,0,own,flash};context->OMSetBlendState(over.Get(),nullptr,~0u);context->OMSetDepthStencilState(depthWrite.Get(),0);
            draw(mesh(floor,nullptr,XMMatrixIdentity(),{1,1,1,1}),Floor);
            draw(mesh(quad,medallion.Get(),XMMatrixScaling(4.12f,4.12f,1)*XMMatrixRotationX(-XM_PIDIV2)*XMMatrixTranslation(0,.004f,0),{1,1,1,1}),Medallion);
            aboveFloor(view);lights(view);
        }
        ID3D11ShaderResourceView* none[7]{};context->PSSetShaderResources(0,7,none);context->OMSetRenderTargets(0,nullptr,nullptr);
        context->OMSetBlendState(nullptr,nullptr,~0u);context->OMSetDepthStencilState(nullptr,0);
        ComPtr<ID3D11Resource> destination;output->GetResource(&destination);
        if(samples>1)context->ResolveSubresource(destination.Get(),0,color.Get(),0,format);else context->CopySubresourceRegion(destination.Get(),0,0,0,0,color.Get(),0,nullptr);
    }
    void aboveFloor(const StageView& view) {world(view);}
};
OpeningStage::OpeningStage():impl_(std::make_unique<Impl>()) {}
OpeningStage::~OpeningStage()=default;
bool OpeningStage::ready() const {return impl_->loaded;}
bool OpeningStage::filmsReady() const {return impl_->loaded&&impl_->filmReady;}
bool OpeningStage::load(ID3D11Device* device,ID3D11DeviceContext* context,const std::filesystem::path& data,const std::filesystem::path& art,std::string& failure) {
    try {
        auto& p=*impl_;p.device=device;p.context=context;
        if(!std::filesystem::is_regular_file(data/"stage.cache"))throw std::runtime_error("not prepared; run scripts/import_opening.py");
        p.shaders();p.states();p.scenery(data/"stage.cache");p.fixtures();
        p.stone=p.art(art/"basalt.png");p.medallion=p.art(art/"iron-medallion.png");
        p.held=p.raw(data/"held.rgba");p.table=p.raw(data/"table.rgba");p.skin=p.raw(data/"skin.rgba");p.wood=p.raw(data/"wood.rgba");
        p.loaded=true;
        p.started=SUCCEEDED(MFStartup(MF_VERSION,MFSTARTUP_LITE));p.filmReady=p.started;
        const char* names[]{"lay.mp4","idle.mp4","open.mp4","zoom.mp4"};
        for(int i=0;i<4&&p.filmReady;++i)p.filmReady=p.films[i].open(device,data/names[i]);
        failure=p.filmReady?"":"films could not be opened; the stage is still available";return true;
    } catch(const std::exception& error) {failure=error.what();return false;}
}
void OpeningStage::restart() {for(auto& film:impl_->films)film.rewind();impl_->current=nullptr;}
void OpeningStage::play(const AlbumOpening& show) {
    auto& p=*impl_;if(!filmsReady())return;
    const auto at=[&](int film,float time){if(auto* view=p.films[film].at(p.context.Get(),time))p.current=view;};
    if(show.phase==AlbumOpening::Lay)at(0,show.time);
    else if(show.phase==AlbumOpening::Idle)at(1,show.time);
    else if(show.phase==AlbumOpening::Opening)at(2,show.time);
    else if(show.phase==AlbumOpening::Zoom)at(3,show.time);
}
void OpeningStage::render(ID3D11RenderTargetView* target,unsigned width,unsigned height,const StageView& view) {if(ready())impl_->render(target,width,height,view);}
}
