#include "../src/bootstrap/eye_tonemap.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstdint>
using Microsoft::WRL::ComPtr;
static void Check(bool okay,const char* why) {if(!okay){std::fprintf(stderr,"FAIL: %s\n",why);std::exit(1);}}
static unsigned Display(unsigned bits) {
    const unsigned exponent=(bits>>10)&31,mantissa=bits&1023;
    float value=exponent==0?std::ldexp(float(mantissa),-24):std::ldexp(1.f+float(mantissa)/1024,int(exponent)-15);
    if((bits&0x8000)||exponent==31)value=0;
    value=value/(1+value);
    return unsigned(std::clamp((value<=.0031308f?value*12.92f:1.055f*std::pow(value,1.f/2.4f)-.055f)*255,0.f,255.f));
}
int main() {
    HWND window=CreateWindowExW(0,L"STATIC",L"BLVR GPU conversion test",WS_OVERLAPPED,0,0,64,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    Check(window!=nullptr,"hidden device window");
    // The hook DLL is beside this test executable. Load Windows' D3D9
    // explicitly so testing conversion never injects the retail-game hook.
    HMODULE runtime=LoadLibraryExW(L"d3d9.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    Check(runtime!=nullptr,"system D3D9 runtime");
    const auto create=reinterpret_cast<IDirect3D9*(WINAPI*)(UINT)>(GetProcAddress(runtime,"Direct3DCreate9"));
    Check(create!=nullptr,"system D3D9 entry point");
    ComPtr<IDirect3D9> api;api.Attach(create(D3D_SDK_VERSION));Check(bool(api),"D3D9");
    D3DPRESENT_PARAMETERS present{};present.Windowed=TRUE;present.SwapEffect=D3DSWAPEFFECT_DISCARD;
    present.hDeviceWindow=window;present.BackBufferWidth=64;present.BackBufferHeight=64;present.BackBufferFormat=D3DFMT_X8R8G8B8;
    ComPtr<IDirect3DDevice9> device;
    Check(SUCCEEDED(api->CreateDevice(D3DADAPTER_DEFAULT,D3DDEVTYPE_HAL,window,D3DCREATE_HARDWARE_VERTEXPROCESSING,&present,&device)),"GPU device");
    ComPtr<IDirect3DSurface9> upload,source,original;
    Check(SUCCEEDED(device->CreateOffscreenPlainSurface(256,256,D3DFMT_A16B16G16R16F,D3DPOOL_SYSTEMMEM,&upload,nullptr)),"half-float input");
    Check(SUCCEEDED(device->CreateRenderTarget(256,256,D3DFMT_A16B16G16R16F,D3DMULTISAMPLE_NONE,0,FALSE,&source,nullptr)),"HDR eye");
    D3DLOCKED_RECT lock{};Check(SUCCEEDED(upload->LockRect(&lock,nullptr,0)),"input lock");
    for(unsigned y=0;y<256;++y)for(unsigned x=0;x<256;++x) {
        auto* p=reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(lock.pBits)+y*lock.Pitch)+x*4;
        const unsigned v=y*256+x;p[0]=uint16_t(v);p[1]=uint16_t(v^0x3c00);p[2]=uint16_t(65535-v);p[3]=0x3c00;
    }
    upload->UnlockRect();Check(SUCCEEDED(device->UpdateSurface(upload.Get(),nullptr,source.Get(),nullptr)),"upload HDR fixture");
    device->GetRenderTarget(0,&original);
    D3DVIEWPORT9 viewport{2,3,31,17,.1f,.9f};device->SetViewport(&viewport);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
    BLVR::EyeTonemap mapper;
    Check(SUCCEEDED(device->BeginScene()),"begin scene");
    auto* mapped=mapper.convert(device.Get(),source.Get(),256,256);
    device->EndScene();Check(mapped!=nullptr,"GPU HDR conversion");
    D3DVIEWPORT9 after{};device->GetViewport(&after);DWORD blend=0;device->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend);
    ComPtr<IDirect3DSurface9> restored;device->GetRenderTarget(0,&restored);
    Check(std::memcmp(&viewport,&after,sizeof(viewport))==0&&blend==TRUE&&restored.Get()==original.Get(),"native render state restored");
    Check(SUCCEEDED(device->GetRenderTargetData(mapped,mapper.readback())),"converted eye readback");
    Check(SUCCEEDED(mapper.readback()->LockRect(&lock,nullptr,D3DLOCK_READONLY)),"output lock");
    unsigned worst=0;
    for(unsigned y=0;y<256;++y)for(unsigned x=0;x<256;++x) {
        const auto* p=static_cast<uint8_t*>(lock.pBits)+y*lock.Pitch+x*4;const unsigned v=y*256+x;
        const unsigned expected[]{Display(65535-v),Display(v^0x3c00),Display(v)};
        for(unsigned c=0;c<3;++c)worst=(std::max)(worst,unsigned(std::abs(int(p[c])-int(expected[c]))));
        Check(p[3]==255,"eye alpha remains opaque");
    }
    mapper.readback()->UnlockRect();Check(worst<=1,"GPU transfer matches every half-float input within one byte");
    mapper.reset();restored.Reset();original.Reset();source.Reset();upload.Reset();device.Reset();api.Reset();FreeLibrary(runtime);DestroyWindow(window);
    std::printf("PASS: 65,536 half-float inputs, RGB channel order, opaque alpha, exact native state restoration; max error %u byte\n",worst);
}
