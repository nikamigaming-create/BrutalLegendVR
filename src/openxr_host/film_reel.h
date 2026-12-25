#pragma once
#include <d3d11.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

namespace blvr_xr_host {
// Plays one short, silent, locally prepared film into a texture. A worker
// decodes a few frames ahead and then sleeps, so the headset's frame never
// waits for a codec and an idle film costs nothing.
class FilmReel {
    template<class T> using ComPtr=Microsoft::WRL::ComPtr<T>;
    static constexpr size_t Ahead=4;
    struct Frame {LONGLONG start=0;std::vector<BYTE> pixels;};
    ComPtr<IMFSourceReader> reader_; // the worker's alone once it runs
    ComPtr<ID3D11Texture2D> image_;ComPtr<ID3D11ShaderResourceView> view_;
    UINT width_=0,height_=0,pitch_=0;bool upsideDown_=false;LONGLONG length_=0;
    std::thread worker_;std::mutex door_;std::condition_variable work_,ready_;
    // Guarded by door_.
    std::deque<Frame> frames_;std::vector<std::vector<BYTE>> spare_;
    bool stop_=false,rewind_=false,ended_=false;
    // The render thread's alone.
    LONGLONG shownAt_=-1;

    static constexpr DWORD Video=static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    bool decode(Frame& frame) {
        for(;;) {
            DWORD flags=0;ComPtr<IMFSample> sample;
            if(FAILED(reader_->ReadSample(Video,0,nullptr,&flags,&frame.start,&sample))||(flags&MF_SOURCE_READERF_ENDOFSTREAM))return false;
            ComPtr<IMFMediaBuffer> buffer;BYTE* data=nullptr;DWORD size=0;
            if(!sample||FAILED(sample->ConvertToContiguousBuffer(&buffer))||FAILED(buffer->Lock(&data,nullptr,&size)))continue;
            const size_t whole=static_cast<size_t>(pitch_)*height_;const bool complete=size>=whole;
            if(complete) {
                frame.pixels.resize(whole);
                if(!upsideDown_)std::memcpy(frame.pixels.data(),data,whole);
                else for(UINT row=0;row<height_;++row)std::memcpy(frame.pixels.data()+static_cast<size_t>(row)*pitch_,data+static_cast<size_t>(height_-1-row)*pitch_,pitch_);
            }
            buffer->Unlock();
            if(complete)return true;
        }
    }
    void run() {
        std::unique_lock<std::mutex> lock(door_);
        for(;;) {
            work_.wait(lock,[&]{return stop_||rewind_||(!ended_&&frames_.size()<Ahead);});
            if(stop_)return;
            const bool rewound=rewind_;rewind_=false;
            Frame frame;if(!spare_.empty()){frame.pixels=std::move(spare_.back());spare_.pop_back();}
            lock.unlock();
            if(rewound){PROPVARIANT start{};start.vt=VT_I8;reader_->SetCurrentPosition(GUID_NULL,start);}
            const bool decoded=decode(frame);
            lock.lock();
            if(rewind_)continue; // decoded for a showing that is over
            if(decoded)frames_.push_back(std::move(frame));else ended_=true;
            ready_.notify_all();
        }
    }
public:
    FilmReel()=default;
    FilmReel(const FilmReel&)=delete;FilmReel& operator=(const FilmReel&)=delete;
    ~FilmReel(){close();}
    void close() {
        {std::lock_guard<std::mutex> lock(door_);stop_=true;}
        work_.notify_all();if(worker_.joinable())worker_.join();
        reader_.Reset();
    }
    bool open(ID3D11Device* device,const std::filesystem::path& path) {
        ComPtr<IMFAttributes> options;ComPtr<IMFMediaType> type,actual;
        if(FAILED(MFCreateAttributes(&options,1))||FAILED(options->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE))||
           FAILED(MFCreateSourceReaderFromURL(path.c_str(),options.Get(),&reader_))||FAILED(MFCreateMediaType(&type))||
           FAILED(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video))||FAILED(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32)))return false;
        if(FAILED(reader_->SetCurrentMediaType(Video,nullptr,type.Get()))||FAILED(reader_->GetCurrentMediaType(Video,&actual))||
           FAILED(MFGetAttributeSize(actual.Get(),MF_MT_FRAME_SIZE,&width_,&height_))||!width_||!height_||width_>4096||height_>4096)return false;
        UINT32 stride=0;
        const LONG rows=SUCCEEDED(actual->GetUINT32(MF_MT_DEFAULT_STRIDE,&stride))?static_cast<LONG>(stride):static_cast<LONG>(width_*4);
        upsideDown_=rows<0;pitch_=static_cast<UINT>(upsideDown_?-rows:rows);
        if(pitch_<width_*4)return false;
        PROPVARIANT duration{};
        if(SUCCEEDED(reader_->GetPresentationAttribute(static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE),MF_PD_DURATION,&duration))&&duration.vt==VT_UI8)
            length_=static_cast<LONGLONG>(duration.uhVal.QuadPart);
        D3D11_TEXTURE2D_DESC desc{};desc.Width=width_;desc.Height=height_;desc.MipLevels=desc.ArraySize=1;
        desc.Format=DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,&image_))||FAILED(device->CreateShaderResourceView(image_.Get(),nullptr,&view_)))return false;
        worker_=std::thread([this]{run();});
        return true;
    }
    float length() const {return static_cast<float>(length_)*1e-7f;}
    void rewind() {
        std::lock_guard<std::mutex> lock(door_);
        for(auto& frame:frames_)spare_.push_back(std::move(frame.pixels));
        frames_.clear();rewind_=true;ended_=false;shownAt_=-1;work_.notify_one();
    }
    // Show the frame for this moment; the last frame stays when the film ends.
    // Going back in time starts the film again. A live caller never waits.
    ID3D11ShaderResourceView* at(ID3D11DeviceContext* context,float seconds,bool live) {
        const LONGLONG due=static_cast<LONGLONG>(seconds*1e7f);
        if(shownAt_>due+5000000)rewind();
        std::unique_lock<std::mutex> lock(door_);
        for(;;) {
            while(frames_.size()>1&&frames_[1].start<=due){spare_.push_back(std::move(frames_.front().pixels));frames_.pop_front();work_.notify_one();}
            if(live||ended_||!worker_.joinable()||(frames_.size()>1&&frames_[1].start>due))break;
            ready_.wait(lock);
        }
        if(frames_.empty())return shownAt_>=0?view_.Get():nullptr;
        // The front frame stays queued until the next is due, so it is only sent once.
        if(const auto& front=frames_.front();front.start!=shownAt_&&(front.start<=due||shownAt_<0)) {
            context->UpdateSubresource(image_.Get(),0,nullptr,front.pixels.data(),pitch_,0);shownAt_=front.start;
        }
        return view_.Get();
    }
};
}
