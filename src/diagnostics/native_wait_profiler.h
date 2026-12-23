#pragma once
#include <windows.h>
#include <intrin.h>
#include <cstring>
#include "log.h"
#include "xr_render_wait.h"
namespace BLVR { namespace native_wait_profile {
using SleepCall=void(WINAPI*)(DWORD);
using WaitCall=DWORD(WINAPI*)(HANDLE,DWORD);
inline SleepCall sleepOriginal=nullptr;
inline WaitCall waitOriginal=nullptr;
inline uintptr_t moduleBase=0;
inline LARGE_INTEGER frequency{};
inline bool profiling=false,pollRenderQueue=false;
inline SRWLOCK lock=SRWLOCK_INIT;
struct Sample {uintptr_t caller=0;DWORD thread=0,requested=0;bool wait=false;unsigned count=0;double total=0,max=0;};
inline Sample samples[96]{};
inline ULONGLONG nextLog=0;
inline void Record(uintptr_t caller,DWORD requested,bool wait,LARGE_INTEGER start) {
    if(!profiling)return;
    LARGE_INTEGER end;QueryPerformanceCounter(&end);
    const double ms=1000.*double(end.QuadPart-start.QuadPart)/double(frequency.QuadPart);
    const DWORD thread=GetCurrentThreadId();
    AcquireSRWLockExclusive(&lock);
    for(auto& sample:samples)if(!sample.caller||(sample.caller==caller&&sample.thread==thread&&sample.requested==requested&&sample.wait==wait)) {
        sample.caller=caller;sample.thread=thread;sample.requested=requested;sample.wait=wait;
        ++sample.count;sample.total+=ms;if(ms>sample.max)sample.max=ms;break;
    }
    const auto now=GetTickCount64();
    if(now>=nextLog) {
        nextLog=now+5000;
        for(auto& sample:samples)if(sample.count) {
            Log("Native wait: rva=%08X thread=%lu kind=%s requested=%lu count=%u totalMs=%.3f maxMs=%.3f",
                unsigned(sample.caller-moduleBase),sample.thread,sample.wait?"event":"sleep",sample.requested,sample.count,sample.total,sample.max);
            sample.count=0;sample.total=sample.max=0;
        }
    }
    ReleaseSRWLockExclusive(&lock);
}
inline void WINAPI Sleep(DWORD milliseconds) {
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());LARGE_INTEGER start;QueryPerformanceCounter(&start);
    sleepOriginal(milliseconds);Record(caller,milliseconds,false,start);
}
inline DWORD WINAPI Wait(HANDLE handle,DWORD milliseconds) {
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());LARGE_INTEGER start;QueryPerformanceCounter(&start);
    if(xr_render_wait::ShouldPoll(caller-moduleBase,milliseconds,GetTickCount64(),xr_render_wait::pacedWorldAt,pollRenderQueue))milliseconds=0;
    const DWORD result=waitOriginal(handle,milliseconds);Record(caller,milliseconds,true,start);return result;
}
inline void Initialize() {
    char enabled[8]{};GetEnvironmentVariableA("BLVR_NATIVE_WAIT_PROFILE",enabled,sizeof(enabled));
    profiling=std::strcmp(enabled,"1")==0;
    enabled[0]=0;GetEnvironmentVariableA("BLVR_XR_RENDER_WAIT",enabled,sizeof(enabled));pollRenderQueue=std::strcmp(enabled,"1")==0;
    if(!profiling&&!pollRenderQueue)return;
    moduleBase=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));QueryPerformanceFrequency(&frequency);
    const unsigned char site[]{0x6a,0x0a,0x50,0xff,0x15};
    if(std::memcmp(reinterpret_cast<void*>(moduleBase+0x2d6afe),site,sizeof(site)))pollRenderQueue=false;
    auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(moduleBase);
    auto* nt=reinterpret_cast<IMAGE_NT_HEADERS*>(moduleBase+dos->e_lfanew);
    auto* imports=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(moduleBase+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for(;imports->Name;++imports) {
        if(_stricmp(reinterpret_cast<const char*>(moduleBase+imports->Name),"kernel32.dll")||!imports->OriginalFirstThunk)continue;
        auto* names=reinterpret_cast<IMAGE_THUNK_DATA*>(moduleBase+imports->OriginalFirstThunk);
        auto* addresses=reinterpret_cast<IMAGE_THUNK_DATA*>(moduleBase+imports->FirstThunk);
        for(;names->u1.AddressOfData;++names,++addresses) {
            if(IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))continue;
            const auto* name=reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(moduleBase+names->u1.AddressOfData)->Name;
            void* replacement=nullptr;
            if(!std::strcmp(reinterpret_cast<const char*>(name),"Sleep")) {
                sleepOriginal=reinterpret_cast<SleepCall>(addresses->u1.Function);replacement=reinterpret_cast<void*>(&Sleep);
            } else if(!std::strcmp(reinterpret_cast<const char*>(name),"WaitForSingleObject")) {
                waitOriginal=reinterpret_cast<WaitCall>(addresses->u1.Function);replacement=reinterpret_cast<void*>(&Wait);
            }
            if(!replacement)continue;
            DWORD old=0;if(!VirtualProtect(&addresses->u1.Function,sizeof(void*),PAGE_READWRITE,&old))continue;
            InterlockedExchangePointer(reinterpret_cast<void* volatile*>(&addresses->u1.Function),replacement);
            DWORD unused;VirtualProtect(&addresses->u1.Function,sizeof(void*),old,&unused);
        }
    }
    Log("Native wait profile: game imports only; profiling=%d paced XR render-queue poll=%d",profiling,pollRenderQueue);
}
}}
