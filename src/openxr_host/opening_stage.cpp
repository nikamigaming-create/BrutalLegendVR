#include "opening_stage.h"
#include "opening_shader.h"
#include "film_reel.h"
#include "roadie_room.h"
#include "stage_lens.h"
#include "stage_light_shader.h"
#include "stage_resources.h"
#include <windows.h>
#include <wincodec.h>
#include <cstring>
#include <future>

namespace blvr_xr_host {
using namespace DirectX;
using Microsoft::WRL::ComPtr;
namespace {
struct Constants {
    XMFLOAT4X4 vp,world,shadowVp,toTable;
    XMFLOAT4 color,mode,eye,power,peel,film,shade,lift,extra,shine;
};
enum Kind {Solid,Beam,Glow,Frame,Menu,Medallion,Rig,Fire,Film,Ember,Sky,Floor,Pedal,Sleeve,Guest};
enum Footage {Lay,Idle,Zoom,House,Footages};
}
struct OpeningStage::Impl {
    struct Surface {ComPtr<ID3D11Buffer> vb,ib;unsigned count=0,kind=0;int diffuse=-1,normal=-1,gloss=-1;XMFLOAT4 color{};XMFLOAT3 shine{};};
    struct Instance {unsigned first=0,count=0;XMFLOAT4X4 world{};};
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11VertexShader> vsMain,vsShadow,vsFilm,vsSprite,vsSleeve,vsCover;ComPtr<ID3D11PixelShader> ps,psWatch;
    ComPtr<ID3D11InputLayout> layout;ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> samplers[3];ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depthWrite,depthRead;ComPtr<ID3D11BlendState> additive,over;
    ComPtr<ID3D11Texture2D> shadow;ComPtr<ID3D11DepthStencilView> shadowTarget;
    ComPtr<ID3D11RenderTargetView> darknessTarget;ComPtr<ID3D11ShaderResourceView> darkness;float watched=0;
    ComPtr<ID3D11ShaderResourceView> shadowView,white,stone,medallion,held,table,skin,wood,bare,sleeve;
    std::vector<ComPtr<ID3D11ShaderResourceView>> textures;std::vector<Surface> surfaces;std::vector<Instance> instances;
    Surface frame,floor,sky,quad;
    StageLens lens;FilmReel films[Footages];bool filmReady=false,loaded=false,started=false;
    ID3D11ShaderResourceView* current=nullptr;ID3D11ShaderResourceView* house=nullptr;
    unsigned shadowFrame=~0u;
    XMFLOAT4X4 shadowMatrix{};Constants c{};

    ~Impl(){for(auto& f:films)f.close();if(started)MFShutdown();}
    ComPtr<ID3D11ShaderResourceView> image(unsigned w,unsigned h,const void* pixels) {return makeImage(device.Get(),context.Get(),w,h,pixels);}
    ComPtr<ID3D11ShaderResourceView> raw(const std::filesystem::path& path) {
        std::ifstream stream(path,std::ios::binary);const auto p=takePicture(stream);return image(p.width,p.height,p.pixels.data());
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
    ComPtr<ID3D11Buffer> buffer(unsigned flags,const void* data,size_t size) {return makeBuffer(device.Get(),flags,data,size);}
    Surface surface(const std::vector<RoomVertex>& vertices,const std::vector<uint32_t>& indices) {
        Surface s;s.vb=buffer(D3D11_BIND_VERTEX_BUFFER,vertices.data(),vertices.size()*sizeof(RoomVertex));
        s.ib=buffer(D3D11_BIND_INDEX_BUFFER,indices.data(),indices.size()*4);s.count=static_cast<unsigned>(indices.size());return s;
    }
    void shaders() {
        // Compiling is most of the start-up time and needs no device: all at once.
        const std::string source=std::string(StageLightShader)+OpeningShaderA+OpeningShaderB+OpeningShaderC;
        const auto start=[&](const char* entry,const char* profile){return std::async(std::launch::async,[&source,entry,profile]{return compileShader(source,"opening_stage",entry,profile);});};
        struct Step {const char* entry;ComPtr<ID3D11VertexShader>* target;std::future<ComPtr<ID3DBlob>> code;};
        Step steps[]{{"vsMain",std::addressof(vsMain),{}},{"vsShadow",std::addressof(vsShadow),{}},{"vsFilm",std::addressof(vsFilm),{}},
                     {"vsSprite",std::addressof(vsSprite),{}},{"vsSleeve",std::addressof(vsSleeve),{}},{"vsCover",std::addressof(vsCover),{}}};
        auto paint=start("psMain","ps_5_0"),watch=start("psWatch","ps_5_0");
        for(auto& step:steps)step.code=start(step.entry,"vs_5_0");
        lens.create(device.Get());
        for(auto& step:steps) {
            const auto code=step.code.get();
            need(device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,step.target->ReleaseAndGetAddressOf()),step.entry);
            if(step.target!=std::addressof(vsMain))continue;
            const D3D11_INPUT_ELEMENT_DESC elements[]={
                {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},{"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},{"BLENDWEIGHT",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,32,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"BLENDINDICES",0,DXGI_FORMAT_R32G32B32A32_UINT,0,48,D3D11_INPUT_PER_VERTEX_DATA,0}};
            need(device->CreateInputLayout(elements,5,code->GetBufferPointer(),code->GetBufferSize(),&layout),"layout");
        }
        auto code=paint.get();need(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&ps),"pixel shader");
        code=watch.get();need(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&psWatch),"watch shader");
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
        m={};m.Width=m.Height=m.MipLevels=m.ArraySize=1;m.Format=DXGI_FORMAT_R16_FLOAT;m.SampleDesc.Count=1;m.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> pixel;need(device->CreateTexture2D(&m,nullptr,&pixel),"darkness");
        need(device->CreateRenderTargetView(pixel.Get(),nullptr,&darknessTarget),"darkness target");need(device->CreateShaderResourceView(pixel.Get(),nullptr,&darkness),"darkness view");
        const float dark[]{1,0,0,0};context->ClearRenderTargetView(darknessTarget.Get(),dark);
    }
    void scenery(const std::filesystem::path& path) {
        std::ifstream stream(path,std::ios::binary);char magic[8];takeBytes(stream,magic,8);
        if(std::memcmp(magic,"BLVSTG02",8))throw std::runtime_error("Opening stage version mismatch");
        const auto textureCount=take<unsigned>(stream),surfaceCount=take<unsigned>(stream),instanceCount=take<unsigned>(stream);
        if(textureCount>256||surfaceCount>512||instanceCount>256)throw std::runtime_error("Opening stage is oversized");
        std::vector<Picture> pictures;for(unsigned i=0;i<textureCount;++i)pictures.push_back(takePicture(stream));
        std::vector<bool> normal(textureCount,false);
        for(unsigned i=0;i<surfaceCount;++i) {
            Surface s;s.diffuse=take<int>(stream);s.normal=take<int>(stream);s.gloss=take<int>(stream);s.kind=take<unsigned>(stream);s.color=take<XMFLOAT4>(stream);s.shine=take<XMFLOAT3>(stream);
            const auto vertices=take<unsigned>(stream);s.count=take<unsigned>(stream);
            if(!vertices||vertices>100000||!s.count||s.count>600000||s.count%3||s.kind>2||s.diffuse>=static_cast<int>(textureCount)||s.normal>=static_cast<int>(textureCount)||s.gloss>=static_cast<int>(textureCount))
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
        for(unsigned i=0;i<textureCount;++i)textures.push_back(makeImage(device.Get(),context.Get(),pictures[i].width,pictures[i].height,pictures[i].pixels.data(),!normal[i]));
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
    void draw(const StageMesh& m,Kind kind) {
        c.world=m.world;c.color=m.color;c.shine={m.shine.x,m.shine.y,m.shine.z,m.gloss?1.f:0.f};
        c.mode.x=static_cast<float>(kind);c.mode.y=m.skinned?1.f:0.f;c.mode.w=m.bump?1.f:0.f;push();
        const UINT stride=sizeof(RoomVertex),offset=0;context->IASetVertexBuffers(0,1,&m.vertices,&stride,&offset);context->IASetIndexBuffer(m.indices,DXGI_FORMAT_R32_UINT,0);
        const auto view=[&](ID3D11ShaderResourceView* v){return v?v:white.Get();};
        ID3D11ShaderResourceView* views[]{view(m.texture),view(m.bump)};context->PSSetShaderResources(0,2,views);
        if(m.gloss)context->PSSetShaderResources(9,1,&m.gloss);
        context->DrawIndexed(m.count,0,0);
    }
    ID3D11ShaderResourceView* picture(int index) const {return index<0?nullptr:textures[static_cast<size_t>(index)].Get();}
    StageMesh prop(const Surface& s,const Instance& in) const {
        auto m=mesh(s,picture(s.diffuse),XMLoadFloat4x4(&in.world),s.color);m.bump=picture(s.normal);m.gloss=picture(s.gloss);m.shine=s.shine;return m;
    }
    static StageMesh mesh(const Surface& s,ID3D11ShaderResourceView* texture,XMMATRIX world,XMFLOAT4 tint) {
        StageMesh m;m.vertices=s.vb.Get();m.indices=s.ib.Get();m.count=s.count;m.texture=texture;m.color=tint;XMStoreFloat4x4(&m.world,world);return m;
    }
    void sprites(ID3D11VertexShader* shader,Kind kind,XMFLOAT4 tint,unsigned vertices,unsigned count=1) {
        c.color=tint;c.mode.x=static_cast<float>(kind);c.mode.y=c.mode.w=0;push();
        context->VSSetShader(shader,nullptr,0);context->IASetInputLayout(nullptr);context->DrawInstanced(vertices,count,0,0);
        context->IASetInputLayout(layout.Get());context->VSSetShader(vsMain.Get(),nullptr,0);
    }
    void people(const StageView& view) {
        for(const auto& m:*view.rig)draw(m,Rig);
        if(!view.guest)return;
        context->VSSetConstantBuffers(1,1,&view.guestPalette);
        for(const auto& m:*view.guest)draw(m,Guest);
        context->VSSetConstantBuffers(1,1,&view.palette);
    }
    void world(const StageView& view) {
        context->OMSetBlendState(nullptr,nullptr,~0u);context->OMSetDepthStencilState(depthWrite.Get(),0);
        people(view); // nearest first: hands hide much of the stage
        for(const auto& in:instances)for(unsigned i=in.first;i<in.first+in.count;++i) {
            const auto& s=surfaces[i];if(s.kind==1)continue;
            draw(prop(s,in),s.kind==2?Glow:Solid);
        }
        draw(mesh(frame,nullptr,XMMatrixIdentity(),{1,1,1,1}),Frame);
        // A story film's screen goes dark between pictures. Otherwise the house
        // reel runs whenever the game has nothing to show.
        const float shown=view.menu?1.f:0.f,reel=view.screen||!house?0.f:view.menu?1.f:2.f;
        const XMMATRIX hung=XMMatrixScaling(3.1f,1.74375f,1)*XMMatrixTranslation(0,2.10f,-3.1f);
        draw(mesh(quad,view.menu,view.screen?XMLoadFloat4x4(view.screen):hung,{shown,reel,0,view.menu?view.filmCrop:1.f}),Menu);
        draw(mesh(quad,nullptr,XMMatrixScaling(.92f,.32f,1)*XMMatrixTranslation(0,1.04f,view.pressed?-2.97f:-2.94f),view.pressed?XMFLOAT4{4,4,4,1}:XMFLOAT4{1,1,1,1}),Pedal);
        // Last, so only the sky that shows is worked out.
        draw(mesh(sky,nullptr,XMMatrixTranslation(view.eye.x,0,view.eye.z),{1,1,1,1}),Sky);
    }
    void lights(const StageView& view) {
        context->OMSetBlendState(additive.Get(),nullptr,~0u);context->OMSetDepthStencilState(depthRead.Get(),0);
        for(const auto& in:instances)for(unsigned i=in.first;i<in.first+in.count;++i) {
            const auto& s=surfaces[i];if(s.kind==1)draw(prop(s,in),Beam);
        }
        // Pots burn steadily; each beat of the arrival throws a column of fire.
        const float t=view.show->phase==AlbumOpening::Arrive?view.show->time:100.f;
        const float burst=t<AlbumOpening::Beats[1]?0.f:std::exp(-(t-AlbumOpening::Beats[1])*1.5f);
        const float last=t<AlbumOpening::Beats[2]?0.f:std::exp(-(t-AlbumOpening::Beats[2])*1.3f);
        for(float side:{-1.f,1.f}) {
            sprites(vsSprite.Get(),Fire,{side*3.3f,3.05f,-4.25f,1.35f+4.6f*(std::max)({burst,last,view.fury})},6);
            sprites(vsSprite.Get(),Fire,{side*6.2f,1.45f,3.6f,1.15f+2.8f*(std::max)(last,view.fury)},6);
        }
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
        people(view);
    }
    // Notice when the game's own picture has been black for a moment.
    void watch(const StageView& view) {
        const float dt=std::clamp(view.time-watched,0.f,.1f);watched=view.time;
        if(!view.menu||view.screen||!(dt>0))return;
        c.color={1-std::exp(-dt/.5f),0,0,0};push();
        const D3D11_VIEWPORT port{0,0,1,1,0,1};context->RSSetViewports(1,&port);context->OMSetRenderTargets(1,darknessTarget.GetAddressOf(),nullptr);
        context->OMSetBlendState(over.Get(),nullptr,~0u);context->PSSetShaderResources(0,1,&view.menu);
        context->VSSetShader(vsCover.Get(),nullptr,0);context->PSSetShader(psWatch.Get(),nullptr,0);context->IASetInputLayout(nullptr);context->Draw(3,0);
        context->IASetInputLayout(layout.Get());context->OMSetBlendState(nullptr,nullptr,~0u);context->OMSetRenderTargets(0,nullptr,nullptr);
    }
    // The album table: the film, the sleeve as it opens, then the player's hands.
    void album(const StageView& view,XMMATRIX tableWorld) {
        const auto& show=*view.show;const auto in=[](float t){return AlbumOpening::smooth(t);};
        const bool cover=show.phase==AlbumOpening::Cover,opened=show.phase==AlbumOpening::Opening||show.phase==AlbumOpening::Gatefold;
        const float bared=show.phase==AlbumOpening::Opening?in(show.time/.25f):1.f,solid=show.sleeve();
        const bool parting=show.phase==AlbumOpening::Zoom&&solid>0; // from the drawn table to the film's own
        const float zoom=show.phase==AlbumOpening::Zoom?std::clamp(show.time/AlbumOpening::ZoomTime,0.f,1.f):0.f;
        c.film={show.rise(),in(zoom),opened||parting?-1.f:show.filmHeld()||cover?1.f:0.f,opened?bared:parting?1-solid:cover?in(show.time/.7f):0.f};
        c.shade={view.shadow[0].x,view.shadow[0].y,view.shadow[1].x,view.shadow[1].y};
        c.lift={view.lift[0],view.lift[1],show.glow(),0};
        c.extra={0,1,show.invitation(),0};
        c.color={1,1,1,1};c.mode.x=Film;XMStoreFloat4x4(&c.world,tableWorld);push();
        auto* shown=opened?bare.Get():current?current:held.Get();context->PSSetShaderResources(0,1,&shown);
        if(parting)context->PSSetShaderResources(4,1,bare.GetAddressOf());
        context->IASetInputLayout(nullptr);context->VSSetShader(vsFilm.Get(),nullptr,0);context->Draw(64*36*6,0);
        if(solid>0) {
            shown=sleeve.Get();context->PSSetShaderResources(0,1,&shown);context->VSSetShader(vsSleeve.Get(),nullptr,0);context->OMSetBlendState(over.Get(),nullptr,~0u);
            for(int part=0;part<4;++part) {
                context->OMSetDepthStencilState(part<2?depthRead.Get():depthWrite.Get(),0);
                c.color={show.swing(),show.swing(),part<2?solid*bared:solid,static_cast<float>(part)};c.mode.x=Sleeve;push();context->Draw(16*16*6,0);
            }
            context->OMSetBlendState(nullptr,nullptr,~0u);context->OMSetDepthStencilState(depthWrite.Get(),0);
        }
        context->IASetInputLayout(layout.Get());context->VSSetShader(vsMain.Get(),nullptr,0);
        if(show.phase>=AlbumOpening::Lifting)people(view);
    }
    // Mirror first, then lay a translucent wet floor over it.
    void concert(const StageView& view,float own) {
        c.extra={1,0,own,0};world(view);lights(view);
        context->ClearDepthStencilView(lens.depth(),D3D11_CLEAR_DEPTH,1,0);
        c.extra.x=0;context->OMSetBlendState(over.Get(),nullptr,~0u);context->OMSetDepthStencilState(depthWrite.Get(),0);
        draw(mesh(floor,nullptr,XMMatrixIdentity(),{1,1,1,1}),Floor);
        draw(mesh(quad,medallion.Get(),XMMatrixScaling(4.12f,4.12f,1)*XMMatrixRotationX(-XM_PIDIV2)*XMMatrixTranslation(0,.004f,0),{1,1,1,1}),Medallion);
        world(view);lights(view);
    }
    void render(ID3D11RenderTargetView* output,unsigned w,unsigned h,const StageView& view) {
        const auto& show=*view.show;const bool onTable=show.onTable();
        c={};c.mode.z=view.time;c.eye={view.eye.x,view.eye.y,view.eye.z,1};c.power={show.power(0),show.power(1),show.power(2),show.phase==AlbumOpening::Lay?AlbumOpening::smooth(show.time/.7f):1.f};
        c.peel={show.hands[0].swell,show.hands[1].swell,show.hands[0].skin,show.hands[1].skin};c.lift.w=view.fury;
        const float own=!onTable&&view.eddie<1?1.f:0.f;if(own>0)c.peel={1,1,view.eddie,view.eddie};
        const XMMATRIX tableWorld=XMLoadFloat4x4(&view.table);XMStoreFloat4x4(&c.toTable,XMMatrixInverse(nullptr,tableWorld));
        ID3D11Buffer* buffers[]{constants.Get(),view.palette,view.contactPalette};context->VSSetConstantBuffers(0,3,buffers);context->PSSetConstantBuffers(0,1,buffers);
        ID3D11SamplerState* sampler[]{samplers[0].Get(),samplers[1].Get(),samplers[2].Get()};context->PSSetSamplers(0,3,sampler);
        context->RSSetState(raster.Get());context->IASetInputLayout(layout.Get());context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->OMSetBlendState(nullptr,nullptr,~0u);
        if(!onTable){watch(view);shadows(view);}
        c.vp=view.viewProjection;
        lens.open(context.Get(),w,h);context->OMSetDepthStencilState(depthWrite.Get(),0);
        context->VSSetShader(vsMain.Get(),nullptr,0);context->PSSetShader(ps.Get(),nullptr,0);
        ID3D11ShaderResourceView* shared[]{onTable?wood.Get():stone.Get(),held.Get(),table.Get(),skin.Get(),shadowView.Get(),house,darkness.Get()};context->PSSetShaderResources(2,7,shared);
        StageLens::Look look{};look.viewProjection=view.viewProjection;look.shadow=shadowMatrix;look.eye=view.eye;look.time=view.time;look.power=c.power;look.fury=view.fury;look.onStage=!onTable;
        if(onTable) {
            album(view,tableWorld);
            if(show.phase==AlbumOpening::Zoom)look.flash=AlbumOpening::smooth((show.time-AlbumOpening::ZoomTime+.32f)/.32f)*1.2f;
        } else {
            concert(view,own);
            look.flash=show.phase==AlbumOpening::Arrive?1.2f*std::exp(-show.time*11):view.flash;
        }
        ID3D11ShaderResourceView* none[10]{};context->PSSetShaderResources(0,10,none);
        lens.develop(context.Get(),output,shadowView.Get(),look);
    }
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
        p.bare=p.raw(data/"bare.rgba");p.sleeve=p.raw(data/"sleeve.rgba");
        p.loaded=true;
        p.started=SUCCEEDED(MFStartup(MF_VERSION,MFSTARTUP_LITE));p.filmReady=p.started;
        const char* names[Footages]{"lay.mp4","idle.mp4","zoom.mp4","reel.mp4"};
        for(int i=0;i<Footages&&p.started;++i)p.filmReady=p.films[i].open(device,data/names[i])&&p.filmReady;
        failure=p.filmReady?"":"films could not be opened; the stage is still available";return true;
    } catch(const std::exception& error) {failure=error.what();return false;}
}
void OpeningStage::restart() {auto& p=*impl_;for(int i=0;i<House;++i)p.films[i].rewind();p.current=nullptr;}
void OpeningStage::play(const AlbumOpening& show,float time,bool live) {
    auto& p=*impl_;if(!ready())return;
    if(!show.onTable()) {
        const float length=p.films[House].length();
        if(length>0)if(auto* view=p.films[House].at(p.context.Get(),std::fmod(time,length),live))p.house=view;
    } else if(filmsReady()) {
        const auto at=[&](Footage film){if(auto* view=p.films[film].at(p.context.Get(),show.time,live))p.current=view;};
        if(show.phase==AlbumOpening::Lay)at(Lay);
        else if(show.phase==AlbumOpening::Idle)at(Idle);
        else if(show.phase==AlbumOpening::Zoom)at(Zoom);
    }
}
void OpeningStage::render(ID3D11RenderTargetView* target,unsigned width,unsigned height,const StageView& view) {if(ready())impl_->render(target,width,height,view);}
}
