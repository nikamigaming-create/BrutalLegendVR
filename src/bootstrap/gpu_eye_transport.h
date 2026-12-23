#pragma once
#include <d3d9.h>
#include <memory>
#include "blvr_frame_bridge.h"

namespace BLVR {
// Optional DXVK -> native D3D11 transport. No CPU pixels, cross-device waits,
// or host-release waits are placed on the retail rendering queue.
class GpuEyeTransport {
public:
    GpuEyeTransport();
    ~GpuEyeTransport();
    GpuEyeTransport(const GpuEyeTransport&)=delete;
    GpuEyeTransport& operator=(const GpuEyeTransport&)=delete;
    bool prepare(IDirect3DDevice9* device,UINT width,UINT height);
    bool begin(uint64_t transaction,uint32_t& slot);
    bool capture(IDirect3DSurface9* source,unsigned eye);
    bool describe(BlvrFrameTransport::FrameBridge& descriptor) const;
    void reset();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
