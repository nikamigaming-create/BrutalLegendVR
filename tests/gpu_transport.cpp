#include "../src/bootstrap/gpu_eye_transport.h"
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using Microsoft::WRL::ComPtr;
static void check(bool ok,const char* message){if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
int wmain(int argc,wchar_t** argv) {
    check(argc==2,"pass the absolute DXVK D3D9 library path");
    HWND window=CreateWindowExW(0,L"STATIC",L"BLVR transport test",WS_OVERLAPPED,0,0,64,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    HMODULE library=LoadLibraryW(argv[1]);check(library!=nullptr,"DXVK library");
    auto create=reinterpret_cast<IDirect3D9*(WINAPI*)(UINT)>(GetProcAddress(library,"Direct3DCreate9"));check(create!=nullptr,"D3D9 entry");
    ComPtr<IDirect3D9> api;api.Attach(create(D3D_SDK_VERSION));check(bool(api),"D3D9 API");
    D3DPRESENT_PARAMETERS present{};present.Windowed=TRUE;present.SwapEffect=D3DSWAPEFFECT_DISCARD;present.hDeviceWindow=window;
    present.BackBufferWidth=64;present.BackBufferHeight=64;present.BackBufferFormat=D3DFMT_X8R8G8B8;
    ComPtr<IDirect3DDevice9> device;
    check(SUCCEEDED(api->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_HARDWARE_VERTEXPROCESSING,&present,&device)),"D3D9 device");
    BLVR::GpuEyeTransport transport;
    uint64_t transaction=0,lastGeneration=0;
    for(UINT size:{64u,1536u,128u}) {
        check(transport.prepare(device.Get(),size,size),"GPU transport initialization");
        ComPtr<IDirect3DSurface9> source[2];
        for(auto& s:source)check(SUCCEEDED(device->CreateRenderTarget(size,size,D3DFMT_X8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&s,nullptr)),"source eye");
        ComPtr<ID3D11Device5> consumer;ComPtr<ID3D11DeviceContext4> context;
        ComPtr<ID3D11Fence> ready,release;ComPtr<ID3D11Texture2D> staging;
        for(unsigned round=0;round<12;++round) {
            uint32_t slot=99;check(transport.begin(++transaction,slot),"reusable slot");
            BLVR::BlvrFrameTransport::FrameBridge incomplete{};
            check(!transport.describe(incomplete),"empty transaction cannot publish");
            check(!transport.capture(source[1].Get(),1),"right eye cannot precede left");
            const DWORD colours[2]{D3DCOLOR_XRGB(17+round,89,201),D3DCOLOR_XRGB(211,33+round,72)};
            for(unsigned eye=0;eye<2;++eye) {
                check(SUCCEEDED(device->ColorFill(source[eye].Get(),nullptr,colours[eye])),"source colour");
                check(transport.capture(source[eye].Get(),eye),"eye GPU copy");
                if(eye==0)check(!transport.describe(incomplete),"partial stereo pair cannot publish");
            }
            BLVR::BlvrFrameTransport::FrameBridge descriptor{};check(transport.describe(descriptor),"complete pair descriptor");
            check(!transport.capture(source[1].Get(),1),"duplicate right eye cannot replace the published pair");
            if(round==0) {
                check(descriptor.resourceSetId!=lastGeneration,"resize advances resource generation");lastGeneration=descriptor.resourceSetId;
                ComPtr<IDXGIFactory1> factory;check(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))),"DXGI factory");
                ComPtr<IDXGIAdapter1> adapter;
                for(UINT i=0;;++i){ComPtr<IDXGIAdapter1> a;if(factory->EnumAdapters1(i,&a)==DXGI_ERROR_NOT_FOUND)break;
                    DXGI_ADAPTER_DESC1 d{};a->GetDesc1(&d);uint64_t luid;std::memcpy(&luid,&d.AdapterLuid,8);if(luid==descriptor.adapterLuid){adapter=a;break;}}
                check(bool(adapter),"same physical adapter");
                ComPtr<ID3D11Device> base;ComPtr<ID3D11DeviceContext> baseContext;
                check(SUCCEEDED(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&base,nullptr,&baseContext)),"independent D3D11 consumer");
                check(SUCCEEDED(base.As(&consumer))&&SUCCEEDED(baseContext.As(&context)),"D3D11 fences supported");
                check(SUCCEEDED(consumer->OpenSharedFence(reinterpret_cast<HANDLE>(uintptr_t(descriptor.readyFenceHandle)),IID_PPV_ARGS(&ready))),"open ready fence");
                check(SUCCEEDED(consumer->OpenSharedFence(reinterpret_cast<HANDLE>(uintptr_t(descriptor.releaseFenceHandle)),IID_PPV_ARGS(&release))),"open release fence");
                D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=size;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.SampleDesc.Count=1;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
                check(SUCCEEDED(consumer->CreateTexture2D(&d,nullptr,&staging)),"validation readback");
            }
            HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);check(event!=nullptr,"fence event");
            check(SUCCEEDED(ready->SetEventOnCompletion(transaction,event)),"ready completion event");
            check(WaitForSingleObject(event,5000)==WAIT_OBJECT_0,"GPU signals ready fence without CPU wait");CloseHandle(event);
            for(unsigned eye=0;eye<2;++eye) {
                ComPtr<ID3D11Texture2D> shared;
                check(SUCCEEDED(consumer->OpenSharedResource1(reinterpret_cast<HANDLE>(uintptr_t(descriptor.slots[slot].eyes[eye].textureHandle)),IID_PPV_ARGS(&shared))),"open eye NT handle");
                context->CopyResource(staging.Get(),shared.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
                check(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)),"consumer validation map");
                for(UINT y=0;y<size;++y)for(UINT x=0;x<size;++x){const auto pixel=reinterpret_cast<const DWORD*>(static_cast<const char*>(mapped.pData)+size_t(y)*mapped.RowPitch)[x];if((pixel&0xffffff)!=(colours[eye]&0xffffff))std::fprintf(stderr,"size=%u round=%u eye=%u x=%u y=%u actual=%08lx expected=%08lx\n",size,round,eye,x,y,pixel,colours[eye]);check((pixel&0xffffff)==(colours[eye]&0xffffff),"every RGB pixel matches the correct source eye");}
                context->Unmap(staging.Get(),0);
            }
            check(SUCCEEDED(context->Signal(release.Get(),transaction)),"consumer releases slot");context->Flush();
            for(unsigned i=0;release->GetCompletedValue()<transaction&&i<5000;++i)Sleep(1);
            check(release->GetCompletedValue()>=transaction,"bounded consumer release");
        }
        // Stop consumer releases. Filling the ring must return busy promptly,
        // without a host-dependent GPU wait or overwriting the published eye.
        for(unsigned i=0;i<3;++i){uint32_t slot;check(transport.begin(++transaction,slot),"free slot before ring fills");
            check(transport.capture(source[0].Get(),0)&&transport.capture(source[1].Get(),1),"unconsumed pair");BLVR::BlvrFrameTransport::FrameBridge d{};check(transport.describe(d),"publish unconsumed pair");}
        uint32_t slot;check(!transport.begin(++transaction,slot),"stopped consumer cannot overwrite unacknowledged slot");
        transport.reset(); // Must not wait for a host release that never arrives.
    }
    device.Reset();api.Reset();FreeLibrary(library);DestroyWindow(window);
    std::puts("PASS: direct GPU L/R pixels, independent native D3D11 consumer, ready/release fences, ring exhaustion, resize and shutdown");
}
