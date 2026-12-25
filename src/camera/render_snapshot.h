#pragma once
#include <cstdint>

namespace BLVR {
template<class T> T Read(const void* object, unsigned offset) {
    return *reinterpret_cast<const T*>(static_cast<const uint8_t*>(object) + offset);
}
// The render packet that draws one entity in one scene, or null.
inline uint8_t* FindSnapshot(uint8_t* scene,const void* renderOwner,uintptr_t base) {
    // The native opaque, visible and secondary lists contain the same
    // DynamicMeshSnapshot. Ownership is the CoRenderMesh pointer at +e0.
    constexpr unsigned lists[]={0x10f4u,0x1100u,0x1148u,0x1154u};
    for (unsigned offset : lists) {
        const unsigned count=Read<unsigned>(scene,offset)>>6;
        auto* const* entries=Read<uint8_t**>(scene,offset+8);
        if (count>10000 || !entries) continue;
        for (unsigned i=0;i<count;++i) {
            auto* candidate=entries[i];
            if (candidate && Read<uintptr_t>(candidate,0)==base+0xab18b4 &&
                Read<void*>(candidate,0xe0)==renderOwner) return candidate;
        }
    }
    return nullptr;
}
}
