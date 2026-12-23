#pragma once
#include <cstdint>
namespace BLVR { namespace xr_render_wait {
inline thread_local uint64_t pacedWorldAt=0;
inline thread_local bool hostPacedFrame=false;
inline bool IsNewPose(uint64_t epoch,uint64_t frame,uint64_t oldEpoch,uint64_t oldFrame,bool valid) {
    return valid&&epoch&&frame&&(epoch!=oldEpoch||frame>oldFrame);
}
inline bool ShouldPoll(uintptr_t callerRva,unsigned requested,uint64_t now,uint64_t pacedAt,bool enabled) {
    return enabled&&callerRva==0x2d6b07&&requested==10&&pacedAt&&now>=pacedAt&&now-pacedAt<50;
}
}}
