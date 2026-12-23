#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <array>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace blvr_xr_host {
class SayingsBank {
    std::array<std::vector<char>,8> clips_;
    std::array<std::wstring,8> labels_;
    std::array<uint64_t,8> duration_{};
    HANDLE wake_=nullptr;
    std::thread worker_;
    std::atomic<int> pending_{-1};
    std::atomic<bool> stop_{false};
    bool loaded_=false;
    uint64_t playingUntil_=0;
public:
    bool load(const std::filesystem::path& root) {
        if(loaded_)return true;
        std::ifstream manifest(root/"sayings.tsv");std::string line;
        if(!std::getline(manifest,line)||line!="BLVR_SAYINGS_V1")return false;
        for(unsigned i=0;i<8;++i) {
            if(!std::getline(manifest,line))return false;
            const auto first=line.find('\t'),last=line.rfind('\t');
            if(first==std::string::npos||first==last)return false;
            const auto file=line.substr(last+1),label=line.substr(first+1,last-first-1);
            if(file.find_first_of("/\\:")!=std::string::npos||file.find("..")!=std::string::npos||
               file.size()<5||file.substr(file.size()-4)!=".wav"||label.empty()||label.size()>160)return false;
            std::ifstream audio(root/file,std::ios::binary|std::ios::ate);
            if(!audio)return false;
            const auto length=audio.tellg();if(length<44||length>2*1024*1024)return false;
            clips_[i].resize(static_cast<size_t>(length));audio.seekg(0);
            if(!audio.read(clips_[i].data(),length))return false;
            const auto& b=clips_[i];
            if(std::memcmp(b.data(),"RIFF",4)||std::memcmp(b.data()+8,"WAVE",4))return false;
            uint32_t rate=0,dataSize=0;
            for(size_t p=12;p+8<=b.size();) {
                uint32_t n=0;std::memcpy(&n,b.data()+p+4,4);
                if(n>b.size()-p-8)return false;
                if(!std::memcmp(b.data()+p,"fmt ",4)) {
                    if(n<16)return false;
                    uint16_t format=0,bits=0;std::memcpy(&format,b.data()+p+8,2);std::memcpy(&bits,b.data()+p+22,2);
                    if(format!=1||bits!=16)return false;
                    std::memcpy(&rate,b.data()+p+16,4);
                }
                if(!std::memcmp(b.data()+p,"data",4))dataSize=n;
                p+=8+static_cast<size_t>(n)+(n&1u);
            }
            if(!rate||!dataSize||dataSize>rate*12ull)return false;
            duration_[i]=1000ull*dataSize/rate;
            const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,label.data(),static_cast<int>(label.size()),nullptr,0);
            if(!count)return false;
            labels_[i].resize(count);
            MultiByteToWideChar(CP_UTF8,0,label.data(),static_cast<int>(label.size()),labels_[i].data(),count);
        }
        if(std::getline(manifest,line)&&!line.empty())return false;
        wake_=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!wake_)return false;
        try {worker_=std::thread([this] {
            for(;;) {
                WaitForSingleObject(wake_,INFINITE);
                if(stop_.load())break;
                const int index=pending_.exchange(-1);
                if(index>=0&&index<8)PlaySoundW(reinterpret_cast<LPCWSTR>(clips_[index].data()),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
                else if(index==-2)PlaySoundW(nullptr,nullptr,0);
            }
            PlaySoundW(nullptr,nullptr,0);
        });}catch(...){CloseHandle(wake_);wake_=nullptr;return false;}
        loaded_=true;return true;
    }
    ~SayingsBank(){stop_.store(true);if(wake_)SetEvent(wake_);if(worker_.joinable())worker_.join();if(wake_)CloseHandle(wake_);}
    bool ready()const{return loaded_;}
    const auto& labels()const{return labels_;}
    bool play(unsigned index,uint64_t now) {
        if(!loaded_||index>=8||now<playingUntil_)return false;
        playingUntil_=now+duration_[index]+150;pending_.store(static_cast<int>(index));SetEvent(wake_);return true;
    }
    void silence(){if(!playingUntil_&&pending_.load()<0)return;playingUntil_=0;if(loaded_){pending_.store(-2);SetEvent(wake_);}}
};
}
