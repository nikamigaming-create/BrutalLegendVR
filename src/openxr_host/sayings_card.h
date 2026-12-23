#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include "../input/control_bindings.h"

namespace blvr_xr_host {
class SayingsCard {
    std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>,9> views_;
public:
    static constexpr unsigned Size=768;
    ID3D11ShaderResourceView* view(int selected) const {return views_[static_cast<unsigned>(selected+1)%9].Get();}
    bool initialize(ID3D11Device* device,const std::array<std::wstring,8>& labels,const BLVR::ControlBindings& bindings) {
        const std::string hintText=std::string("Select: ")+BLVR::StickLabel(bindings.radialStick)+"\nSpeak: "+
            BLVR::TouchLabel(bindings.actions[BLVR::RadialAccept].input)+"\nCancel: "+BLVR::TouchLabel(bindings.actions[BLVR::Cancel].input);
        const std::wstring hints(hintText.begin(),hintText.end());
        for(int selected=-1;selected<8;++selected) {
            BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=Size;
            info.bmiHeader.biHeight=-static_cast<LONG>(Size);info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
            void* pixels=nullptr;HDC dc=CreateCompatibleDC(nullptr);
            HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
            if(!dc||!bitmap||!pixels){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return false;}
            auto oldBitmap=SelectObject(dc,bitmap);std::memset(pixels,0,Size*Size*4);
            HFONT font=CreateFontW(-23,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
            auto oldFont=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);
            HPEN pen=CreatePen(PS_SOLID,2,RGB(95,73,45));auto oldPen=SelectObject(dc,pen);
            constexpr float pi=3.14159265359f;
            for(int wedge=0;wedge<8;++wedge) {
                HBRUSH brush=CreateSolidBrush(wedge==selected?RGB(160,74,16):RGB(25,23,23));auto oldBrush=SelectObject(dc,brush);
                POINT points[18]{};points[0]={384,320};
                for(int n=0;n<=16;++n){const float a=(static_cast<float>(wedge)-.5f+static_cast<float>(n)/16)*(pi/4);
                    points[n+1]={384+static_cast<LONG>(std::sin(a)*290),320-static_cast<LONG>(std::cos(a)*290)};}
                Polygon(dc,points,18);SelectObject(dc,oldBrush);DeleteObject(brush);
            }
            for(int wedge=0;wedge<8;++wedge) {
                const float a=static_cast<float>(wedge)*pi/4;
                const LONG x=384+static_cast<LONG>(std::sin(a)*210),y=320-static_cast<LONG>(std::cos(a)*210);
                std::wstring shortLabel=labels[wedge];
                if(shortLabel.size()>36) {auto end=shortLabel.rfind(L' ',32);shortLabel.resize(end==std::wstring::npos?32:end);shortLabel+=L"...";}
                RECT text{x-83,y-46,x+83,y+48};SetTextColor(dc,RGB(255,239,215));
                DrawTextW(dc,shortLabel.c_str(),-1,&text,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
            }
            HBRUSH center=CreateSolidBrush(RGB(12,12,14));auto oldBrush=SelectObject(dc,center);
            Ellipse(dc,274,210,494,430);
            Rectangle(dc,44,630,724,752);SelectObject(dc,oldBrush);DeleteObject(center);
            RECT heading{280,248,488,282};DrawTextW(dc,L"EDDIE",-1,&heading,DT_CENTER|DT_SINGLELINE);
            RECT hint{280,290,488,416};DrawTextW(dc,hints.c_str(),-1,&hint,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
            RECT caption{62,644,706,744};
            DrawTextW(dc,selected<0?L"Choose a saying":labels[selected].c_str(),-1,&caption,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
            GdiFlush();auto* bytes=static_cast<unsigned char*>(pixels);
            for(unsigned y=0;y<Size;++y)for(unsigned x=0;x<Size;++x) {
                const int dx=static_cast<int>(x)-384,dy=static_cast<int>(y)-320;
                bytes[(y*Size+x)*4+3]=(dx*dx+dy*dy<=291*291||(x>=44&&x<724&&y>=630&&y<752))?255:0;
            }
            D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=Size;desc.MipLevels=desc.ArraySize=1;
            desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA data{pixels,Size*4,0};Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
            const HRESULT result=device->CreateTexture2D(&desc,&data,&texture);
            SelectObject(dc,oldFont);SelectObject(dc,oldBitmap);SelectObject(dc,oldPen);
            DeleteObject(font);DeleteObject(bitmap);DeleteObject(pen);DeleteDC(dc);
            if(FAILED(result)||FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&views_[selected+1])))return false;
        }
        return true;
    }
};
}
