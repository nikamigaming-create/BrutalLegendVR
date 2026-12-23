#pragma once
#include "../input/control_bindings.h"
#include <d3d11.h>
#include <windows.h>
#include <wrl/client.h>
#include <vector>
#include <array>
#include <cstring>

namespace blvr_xr_host {
// Cached event cues are shown on the matched native palm mount, never a face HUD.
class PhysicalCueCard {
    std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>,16> views_{};
public:
    ID3D11ShaderResourceView* update(ID3D11Device* device,unsigned signature) {
        if(signature>=views_.size())return nullptr;
        if(views_[signature])return views_[signature].Get();
        constexpr unsigned width=1024,height=140;
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-static_cast<LONG>(height);
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        void* pixels=nullptr;HDC dc=CreateCompatibleDC(nullptr);
        HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        if(!dc||!bitmap||!pixels){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return nullptr;}
        const HGDIOBJ previous=SelectObject(dc,bitmap);
        std::memset(pixels,0,width*height*4);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,238,205));
        HFONT font=CreateFontW(-32,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        const HGDIOBJ oldFont=SelectObject(dc,font);
        const wchar_t* titles[]{L"",L"LEFT SHOULDER - GUITAR",L"RIGHT SHOULDER - AXE"};
        const wchar_t* instructions[]{L"",L"Squeeze this grip to grab",L"Hold grip and pull forward",
            L"Selected",L"Stowed - hands free"};
        const unsigned hand=signature/8, event=signature%8;
        RECT title{12,7,1012,46};
        DrawTextW(dc,titles[hand==0?1:2],-1,&title,DT_CENTER|DT_SINGLELINE);
        RECT line{12,64,1012,133};
        DrawTextW(dc,instructions[event<=4?event:0],-1,&line,DT_CENTER|DT_SINGLELINE);
        GdiFlush();auto* bytes=static_cast<unsigned char*>(pixels);
        for(unsigned i=0;i<width*height;++i)bytes[i*4+3]=235;
        D3D11_TEXTURE2D_DESC desc{};desc.Width=width;desc.Height=height;desc.MipLevels=desc.ArraySize=1;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{};data.pSysMem=pixels;data.SysMemPitch=width*4;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        const HRESULT created=device->CreateTexture2D(&desc,&data,&texture);
        SelectObject(dc,oldFont);DeleteObject(font);SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);
        if(FAILED(created))return nullptr;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> next;
        if(FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&next)))return nullptr;
        views_[signature]=next;return views_[signature].Get();
    }
};
}
