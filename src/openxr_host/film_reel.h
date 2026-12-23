#pragma once
#include <d3d11.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <filesystem>
#include <vector>

namespace blvr_xr_host {
// Plays one short, silent, locally prepared film into a texture. Frames are
// decoded only when due, so an idle film costs nothing.
class FilmReel {
    Microsoft::WRL::ComPtr<IMFSourceReader> reader_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> image_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view_;
    UINT width_=0,height_=0;LONG stride_=0;
    LONGLONG next_=0;bool ended_=false,shown_=false;
public:
    bool open(ID3D11Device* device,const std::filesystem::path& path) {
        using Microsoft::WRL::ComPtr;
        ComPtr<IMFAttributes> options;ComPtr<IMFMediaType> type,actual;
        if(FAILED(MFCreateAttributes(&options,1))||FAILED(options->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE))||
           FAILED(MFCreateSourceReaderFromURL(path.c_str(),options.Get(),&reader_))||FAILED(MFCreateMediaType(&type))||
           FAILED(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video))||FAILED(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32)))return false;
        const DWORD stream=static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
        if(FAILED(reader_->SetCurrentMediaType(stream,nullptr,type.Get()))||FAILED(reader_->GetCurrentMediaType(stream,&actual))||
           FAILED(MFGetAttributeSize(actual.Get(),MF_MT_FRAME_SIZE,&width_,&height_))||!width_||!height_||width_>4096||height_>4096)return false;
        UINT32 stride=0;
        stride_=SUCCEEDED(actual->GetUINT32(MF_MT_DEFAULT_STRIDE,&stride))?static_cast<LONG>(stride):static_cast<LONG>(width_*4);
        D3D11_TEXTURE2D_DESC desc{};desc.Width=width_;desc.Height=height_;desc.MipLevels=desc.ArraySize=1;
        desc.Format=DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,&image_))||FAILED(device->CreateShaderResourceView(image_.Get(),nullptr,&view_)))return false;
        return true;
    }
    void rewind() {
        PROPVARIANT start{};start.vt=VT_I8;
        if(reader_)reader_->SetCurrentPosition(GUID_NULL,start);
        next_=0;ended_=shown_=false;
    }
    // Show the frame for this moment; the last frame stays when the film ends.
    ID3D11ShaderResourceView* at(ID3D11DeviceContext* context,float seconds) {
        const LONGLONG due=static_cast<LONGLONG>(seconds*1e7f);
        for(int guard=0;reader_&&!ended_&&(!shown_||next_<=due)&&guard<8;++guard) {
            DWORD flags=0;LONGLONG stamp=0;Microsoft::WRL::ComPtr<IMFSample> sample;
            if(FAILED(reader_->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),0,nullptr,&flags,&stamp,&sample))||
               (flags&MF_SOURCE_READERF_ENDOFSTREAM)){ended_=true;break;}
            if(!sample)continue;
            LONGLONG length=333667;if(FAILED(sample->GetSampleDuration(&length))||length<=0)length=333667;
            next_=stamp+length;
            if(next_<=due&&guard<7)continue; // late: decode on, show only the current one
            Microsoft::WRL::ComPtr<IMFMediaBuffer> buffer;BYTE* data=nullptr;DWORD size=0;
            if(FAILED(sample->ConvertToContiguousBuffer(&buffer))||FAILED(buffer->Lock(&data,nullptr,&size)))continue;
            const UINT pitch=static_cast<UINT>(stride_<0?-stride_:stride_);
            if(size>=pitch*height_) {
                if(stride_>=0)context->UpdateSubresource(image_.Get(),0,nullptr,data,pitch,0);
                else {
                    std::vector<BYTE> upright(static_cast<size_t>(pitch)*height_);
                    for(UINT row=0;row<height_;++row)memcpy(upright.data()+static_cast<size_t>(row)*pitch,data+static_cast<size_t>(height_-1-row)*pitch,pitch);
                    context->UpdateSubresource(image_.Get(),0,nullptr,upright.data(),pitch,0);
                }
                shown_=true;
            }
            buffer->Unlock();
        }
        return shown_?view_.Get():nullptr;
    }
};
}
