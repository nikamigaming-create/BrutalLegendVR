#pragma once
#include <windows.h>
#include <cstdio>
#include <cmath>
namespace blvr_visibility_probe {
struct Settings { bool active=false;float nearPlane=.02f,detail=2.f,lod=3.f,cullWidth=1.f;bool reuseTail=true;unsigned mode=0; };
// Diagnostic file: near distance, detail scale, LOD scale, cull width, tail reuse.
// Optional sixth field: 0 reproduces legacy collection, 32 uses the fix.
// 34 is retained for comparison with the original diagnostic captures.
// No diagnostic file means corrected collection in ordinary gameplay.
// Disabled by default. Compare only settled frames after a control change.
inline Settings Read() {
    static char path[MAX_PATH]{};
    static const bool enabled=[](){const DWORD n=GetEnvironmentVariableA("BLVR_DIAGNOSTIC_VISIBILITY_FILE",path,MAX_PATH);return n>0&&n<MAX_PATH;}();
    if(!enabled)return {};
    static SRWLOCK lock=SRWLOCK_INIT;
    static DWORD last=0;static Settings settings{};
    AcquireSRWLockExclusive(&lock);
    const DWORD now=GetTickCount();
    if(now-last>=200) {
        last=now;FILE* file=nullptr;
        if(!fopen_s(&file,path,"r")&&file) {
            Settings next{};int tail=1;unsigned mode=0;
            const int count=fscanf_s(file,"%f %f %f %f %d %u",&next.nearPlane,&next.detail,&next.lod,&next.cullWidth,&tail,&mode);
            fclose(file);
            if((count==5||count==6)&&(mode==0||mode==32||mode==34)&&std::isfinite(next.nearPlane)&&next.nearPlane>=.02f&&next.nearPlane<=.5f&&
               std::isfinite(next.detail)&&next.detail>=.25f&&next.detail<=32.f&&
               std::isfinite(next.lod)&&next.lod>=.25f&&next.lod<=32.f&&
               std::isfinite(next.cullWidth)&&next.cullWidth>=1.f&&next.cullWidth<=8.f&&(tail==0||tail==1)) {
                next.mode=mode;next.active=true;next.reuseTail=tail!=0;settings=next;
            }
        }
    }
    const Settings result=settings;ReleaseSRWLockExclusive(&lock);return result;
}
}
