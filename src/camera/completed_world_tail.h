#pragma once
#include <cstdint>
namespace BLVR {
struct CompletedWorldTail {
    uintptr_t renderer=0,scene=0;
    uint64_t source=0;
    void clear() {*this={};}
    void published(uintptr_t r,uintptr_t s,uint64_t frame) {renderer=r;scene=s;source=frame;}
    bool consume(uintptr_t r,uintptr_t s,uint64_t frame) {
        const bool matched=r&&s&&frame&&renderer==r&&scene==s&&source==frame;
        clear();return matched;
    }
};
}
