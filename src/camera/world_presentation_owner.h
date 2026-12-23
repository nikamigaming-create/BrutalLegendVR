#pragma once
#include <atomic>
#include <cstdint>

namespace BLVR {
class WorldPresentationOwner {
    std::atomic<uint32_t> thread{0};
    std::atomic<uint64_t> tick{0};
public:
    bool owns(uint32_t caller,uint64_t now) const {
        const uint64_t stamp=tick.load(std::memory_order_acquire);
        return stamp&&now>=stamp&&now-stamp<250&&thread.load(std::memory_order_relaxed)==caller;
    }
    void published(uint32_t owner,uint64_t now) {
        thread.store(owner,std::memory_order_relaxed);
        tick.store(now,std::memory_order_release);
    }
    bool auxiliary(uint32_t caller,uint64_t now,bool active,bool cinematic) const {
        const uint64_t stamp=tick.load(std::memory_order_acquire);
        return active&&!cinematic&&stamp&&now>=stamp&&now-stamp<250&&
            thread.load(std::memory_order_relaxed)!=caller;
    }
};
}
