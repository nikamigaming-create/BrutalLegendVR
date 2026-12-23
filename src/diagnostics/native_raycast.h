#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstring>

// Opt-in retail diagnostic. This is a line query, not a vehicle clearance
// certificate. Executed on the native chase-camera callback, never remotely
// on an arbitrary thread. No actor transforms or collision flags are changed.
namespace blvr_ray {
struct Hit {
    float fraction, position[3], normal[3], segment[3];
    uint32_t material, actor, reserved;
};
static_assert(sizeof(Hit)==0x34);
struct Ray { float start[3], end[3]; };

inline bool Supported(uintptr_t base) {
    // Verified retail x86 entry and hit-conversion/release layout anchors.
    const uint8_t cast[]={0x55,0x8b,0xec,0x83,0xe4,0xf0,0x8b,0x4d,0x08,0x81,0xec,0x44,0x04,0,0};
    const uint8_t release[]={0x55,0x8b,0xec,0x51,0x57,0x8b,0x39,0x89,0x4d,0xfc,0x83,0xff,0xff};
    __try {
        return !memcmp(reinterpret_cast<void*>(base+0x186b00),cast,sizeof(cast))&&
            !memcmp(reinterpret_cast<void*>(base+0xa23d0),release,sizeof(release));
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
inline int Cast(uintptr_t base,const Ray& ray,Hit& out) {
    out={};out.fraction=1.f;out.actor=UINT32_MAX;
    for(unsigned i=0;i<3;++i)
        if(!std::isfinite(ray.start[i])||!std::isfinite(ray.end[i])||
           fabsf(ray.start[i])>100000.f||fabsf(ray.end[i])>100000.f)return -2;
    __try {
        auto game=*reinterpret_cast<uintptr_t*>(base+0xc09cd4);
        if(!game)return -3;
        auto worldOwner=*reinterpret_cast<uintptr_t*>(game+0x10);
        if(!worldOwner)return -3;
        auto world=*reinterpret_cast<uintptr_t*>(worldOwner);
        if(!world)return -3;
        auto physics=*reinterpret_cast<void**>(world+0xa28);
        if(!physics||!*reinterpret_cast<void**>(physics))return -3;
        using Query=int(__stdcall*)(void*,const float*,const float*,Hit*,unsigned,unsigned,void*);
        // The native script CastRay defaults: one closest hit, filter 0x15,
        // no ignored actor. Keep that filter explicit in the evidence.
        int count=reinterpret_cast<Query>(base+0x186b00)(physics,ray.start,ray.end,&out,1,0x15,nullptr);
        // Native hit records retain an entity handle. Balance its reference
        // even when terrain has no entity; preserve the number for reporting.
        uint32_t retained=out.actor;
        reinterpret_cast<void(__thiscall*)(void*)>(base+0xa23d0)(&out.actor);
        out.actor=retained;
        return count;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return -4; }
}
inline void Poll(uintptr_t base) {
    static char path[MAX_PATH]{};
    static const bool enabled=[](){
        DWORD n=GetEnvironmentVariableA("BLVR_DIAGNOSTIC_RAYS",path,MAX_PATH);
        return n>0&&n<MAX_PATH-16;
    }();
    if(!enabled)return;
    static DWORD last=0;const DWORD now=GetTickCount();
    if(now-last<200)return;last=now;
    static volatile LONG running=0;
    if(InterlockedCompareExchange(&running,1,0))return;
    FILE* input=nullptr;
    if(fopen_s(&input,path,"r")||!input){InterlockedExchange(&running,0);return;}
    unsigned long long id=0;unsigned count=0;
    Ray rays[64]{};bool valid=fscanf_s(input,"%llu %u",&id,&count)==2&&count>0&&count<=64;
    for(unsigned i=0;valid&&i<count;++i)
        valid=fscanf_s(input,"%f %f %f %f %f %f",&rays[i].start[0],&rays[i].start[1],&rays[i].start[2],
            &rays[i].end[0],&rays[i].end[1],&rays[i].end[2])==6;
    fclose(input);DeleteFileA(path);
    static bool supported=Supported(base);
    char result[MAX_PATH]{},temporary[MAX_PATH]{};
    sprintf_s(result,"%s.result",path);sprintf_s(temporary,"%s.tmp",path);
    FILE* output=nullptr;
    if(!fopen_s(&output,temporary,"w")&&output) {
        fprintf(output,"%llu %u %u %u %d\n",id,GetCurrentProcessId(),GetCurrentThreadId(),count,valid&&supported);
        if(valid&&supported)for(unsigned i=0;i<count;++i) {
            Hit hit{};int status=Cast(base,rays[i],hit);
            fprintf(output,"%u %d %.9g %.9g %.9g %.9g %.9g %.9g %.9g %u %u\n",i,status,
                hit.fraction,hit.position[0],hit.position[1],hit.position[2],
                hit.normal[0],hit.normal[1],hit.normal[2],hit.material,hit.actor);
            if(status==-4){supported=false;break;}
        }
        fclose(output);MoveFileExA(temporary,result,MOVEFILE_REPLACE_EXISTING);
    }
    InterlockedExchange(&running,0);
}
}
