#include "gpu_eye_transport.h"
#include "dxvk_interop.h"
#include "../diagnostics/log.h"
#include "../diagnostics/frame_profiler.h"
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <array>
#include <cstring>
#include <limits>

namespace BLVR {
using Microsoft::WRL::ComPtr;
struct GpuEyeTransport::Impl {
    ComPtr<IDirect3DDevice9> owner;
    ComPtr<BlvrDxvkDevice> interop;
    ComPtr<ID3D11Device5> native;
    ComPtr<ID3D11Fence> ready,release;
    HANDLE readyHandle=nullptr,releaseHandle=nullptr;
    HMODULE loader=nullptr;
    VkInstance instance=nullptr;VkPhysicalDevice physical=nullptr;VkDevice device=nullptr;VkQueue queue=nullptr;
    uint32_t family=0,width=0,height=0,current=3,published=3;
    uint64_t luid=0,generation=0,transaction=0;
    unsigned captured=0;bool usable=false,failed=false;
    VkSemaphore semaphore=VK_NULL_HANDLE;
    VkCommandPool pool=VK_NULL_HANDLE;
#define BLVR_VK_FUNCTIONS(X) \
    X(CreateImage) X(DestroyImage) X(GetImageMemoryRequirements) X(GetMemoryWin32HandlePropertiesKHR) \
    X(AllocateMemory) X(FreeMemory) X(BindImageMemory) X(CreateSemaphore) X(DestroySemaphore) \
    X(ImportSemaphoreWin32HandleKHR) X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) \
    X(ResetCommandBuffer) X(BeginCommandBuffer) X(EndCommandBuffer) X(CmdPipelineBarrier) X(CmdCopyImage) \
    X(CreateFence) X(DestroyFence) X(GetFenceStatus) X(ResetFences) X(QueueSubmit) X(QueueWaitIdle)
#define DECLARE(name) PFN_vk##name name=nullptr;
    BLVR_VK_FUNCTIONS(DECLARE)
#undef DECLARE
    struct Eye {
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<IDirect3DSurface9> source;
        HANDLE handle=nullptr;
        VkImage image=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;
        VkCommandBuffer command=nullptr;VkFence fence=VK_NULL_HANDLE;
        bool submitted=false,initialized=false;
    };
    struct Slot {std::array<Eye,2> eyes;uint64_t transaction=0;};
    std::array<Slot,3> slots;
    ~Impl() {
        // Only commands we submitted can be outstanding: never queue a wait
        // for the host. Reset/shutdown cannot deadlock on a stopped consumer.
        if(device&&interop&&QueueWaitIdle&&pool) {
            interop->LockSubmissionQueue();QueueWaitIdle(queue);interop->ReleaseSubmissionQueue();
        }
        for(auto& slot:slots)for(auto& eye:slot.eyes) {
            if(eye.fence)DestroyFence(device,eye.fence,nullptr);
            if(eye.image)DestroyImage(device,eye.image,nullptr);
            if(eye.memory)FreeMemory(device,eye.memory,nullptr);
            if(eye.handle)CloseHandle(eye.handle);
        }
        if(pool)DestroyCommandPool(device,pool,nullptr);
        if(semaphore)DestroySemaphore(device,semaphore,nullptr);
        if(readyHandle)CloseHandle(readyHandle);
        if(releaseHandle)CloseHandle(releaseHandle);
        if(loader)FreeLibrary(loader);
    }
    bool initialize(IDirect3DDevice9* d9,UINT w,UINT h) {
        owner=d9;width=w;height=h;
        if(FAILED(d9->QueryInterface(IID_PPV_ARGS(&interop))))return false;
        interop->GetVulkanHandles(&instance,&physical,&device);
        interop->GetSubmissionQueue(&queue,nullptr,&family);
        loader=LoadLibraryExW(L"vulkan-1.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!loader||!device||!physical||!queue)return false;
        auto instanceProc=reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader,"vkGetInstanceProcAddr"));
        if(!instanceProc)return false;
        auto deviceProc=reinterpret_cast<PFN_vkGetDeviceProcAddr>(instanceProc(instance,"vkGetDeviceProcAddr"));
        if(!deviceProc)return false;
#define LOAD(name) name=reinterpret_cast<PFN_vk##name>(deviceProc(device,"vk" #name));if(!name)return false;
        BLVR_VK_FUNCTIONS(LOAD)
#undef LOAD
        auto properties=reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(instanceProc(instance,"vkGetPhysicalDeviceProperties2"));
        auto imageProperties=reinterpret_cast<PFN_vkGetPhysicalDeviceImageFormatProperties2>(instanceProc(instance,"vkGetPhysicalDeviceImageFormatProperties2"));
        auto semaphoreProperties=reinterpret_cast<PFN_vkGetPhysicalDeviceExternalSemaphoreProperties>(instanceProc(instance,"vkGetPhysicalDeviceExternalSemaphoreProperties"));
        if(!properties||!imageProperties||!semaphoreProperties)return false;
        VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
        VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&id};properties(physical,&props);
        if(!id.deviceLUIDValid)return false;
        std::memcpy(&luid,id.deviceLUID,8);
        VkPhysicalDeviceExternalImageFormatInfo external{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
        external.handleType=VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
        VkPhysicalDeviceImageFormatInfo2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2,&external};
        query.format=VK_FORMAT_B8G8R8A8_UNORM;query.type=VK_IMAGE_TYPE_2D;query.tiling=VK_IMAGE_TILING_OPTIMAL;
        query.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        VkExternalImageFormatProperties externalResult{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
        VkImageFormatProperties2 formatResult{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2,&externalResult};
        if(imageProperties(physical,&query,&formatResult)!=VK_SUCCESS||
           !(externalResult.externalMemoryProperties.externalMemoryFeatures&VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT))return false;
        VkSemaphoreTypeCreateInfo timelineType{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};timelineType.semaphoreType=VK_SEMAPHORE_TYPE_TIMELINE;
        VkPhysicalDeviceExternalSemaphoreInfo semQuery{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO,&timelineType};
        semQuery.handleType=VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT;
        VkExternalSemaphoreProperties semResult{VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES};semaphoreProperties(physical,&semQuery,&semResult);
        if(!(semResult.externalSemaphoreFeatures&VK_EXTERNAL_SEMAPHORE_FEATURE_IMPORTABLE_BIT))return false;
        ComPtr<IDXGIFactory1> factory;ComPtr<IDXGIAdapter1> adapter;
        if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))return false;
        for(UINT i=0;;++i) {
            ComPtr<IDXGIAdapter1> candidate;if(factory->EnumAdapters1(i,&candidate)==DXGI_ERROR_NOT_FOUND)break;
            DXGI_ADAPTER_DESC1 desc{};if(!candidate||FAILED(candidate->GetDesc1(&desc)))continue;
            uint64_t candidateLuid=0;std::memcpy(&candidateLuid,&desc.AdapterLuid,8);
            if(candidateLuid==luid){adapter=candidate;break;}
        }
        if(!adapter)return false;
        ComPtr<ID3D11Device> base;D3D_FEATURE_LEVEL feature=D3D_FEATURE_LEVEL_11_0;
        if(FAILED(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            &feature,1,D3D11_SDK_VERSION,&base,nullptr,nullptr))||FAILED(base.As(&native)))return false;
        if(FAILED(native->CreateFence(0,D3D11_FENCE_FLAG_SHARED,IID_PPV_ARGS(&ready)))||
           FAILED(native->CreateFence(0,D3D11_FENCE_FLAG_SHARED,IID_PPV_ARGS(&release)))||
           FAILED(ready->CreateSharedHandle(nullptr,GENERIC_ALL,nullptr,&readyHandle))||
           FAILED(release->CreateSharedHandle(nullptr,GENERIC_ALL,nullptr,&releaseHandle)))return false;
        VkSemaphoreCreateInfo semInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,&timelineType};
        if(CreateSemaphore(device,&semInfo,nullptr,&semaphore)!=VK_SUCCESS)return false;
        VkImportSemaphoreWin32HandleInfoKHR importSem{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR};
        importSem.semaphore=semaphore;importSem.handleType=VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT;importSem.handle=readyHandle;
        if(ImportSemaphoreWin32HandleKHR(device,&importSem)!=VK_SUCCESS)return false;
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;poolInfo.queueFamilyIndex=family;
        if(CreateCommandPool(device,&poolInfo,nullptr,&pool)!=VK_SUCCESS)return false;
        for(auto& slot:slots)for(auto& eye:slot.eyes) {
            D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=1;desc.ArraySize=1;
            desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;
            desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;desc.MiscFlags=D3D11_RESOURCE_MISC_SHARED_NTHANDLE|D3D11_RESOURCE_MISC_SHARED;
            if(FAILED(native->CreateTexture2D(&desc,nullptr,&eye.texture)))return false;
            ComPtr<IDXGIResource1> resource;
            if(FAILED(eye.texture.As(&resource))||FAILED(resource->CreateSharedHandle(nullptr,DXGI_SHARED_RESOURCE_READ|DXGI_SHARED_RESOURCE_WRITE,nullptr,&eye.handle)))return false;
            VkExternalMemoryImageCreateInfo externalImage{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};externalImage.handleTypes=external.handleType;
            VkImageCreateInfo imageInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,&externalImage};
            imageInfo.imageType=VK_IMAGE_TYPE_2D;imageInfo.format=query.format;imageInfo.extent={w,h,1};imageInfo.mipLevels=1;imageInfo.arrayLayers=1;
            imageInfo.samples=VK_SAMPLE_COUNT_1_BIT;imageInfo.tiling=VK_IMAGE_TILING_OPTIMAL;imageInfo.usage=query.usage;
            imageInfo.sharingMode=VK_SHARING_MODE_EXCLUSIVE;imageInfo.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
            VkResult result=CreateImage(device,&imageInfo,nullptr,&eye.image);
            if(result!=VK_SUCCESS){Log("GpuEyes: image creation failed %d",result);return false;}
            VkMemoryRequirements requirements{};GetImageMemoryRequirements(device,eye.image,&requirements);
            VkMemoryWin32HandlePropertiesKHR handleProps{VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR};
            result=GetMemoryWin32HandlePropertiesKHR(device,external.handleType,eye.handle,&handleProps);
            if(result!=VK_SUCCESS){Log("GpuEyes: handle properties failed %d",result);return false;}
            const uint32_t bits=requirements.memoryTypeBits&handleProps.memoryTypeBits;if(!bits)return false;
            uint32_t memoryType=0;while(!(bits&(1u<<memoryType)))++memoryType;
            VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};dedicated.image=eye.image;
            VkImportMemoryWin32HandleInfoKHR importMemory{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR,&dedicated};
            importMemory.handleType=external.handleType;importMemory.handle=eye.handle;
            VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,&importMemory};allocation.allocationSize=requirements.size;allocation.memoryTypeIndex=memoryType;
            result=AllocateMemory(device,&allocation,nullptr,&eye.memory);
            if(result!=VK_SUCCESS){Log("GpuEyes: texture import failed %d",result);return false;}
            if(BindImageMemory(device,eye.image,eye.memory,0)!=VK_SUCCESS)return false;
            VkCommandBufferAllocateInfo commandInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};commandInfo.commandPool=pool;commandInfo.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;commandInfo.commandBufferCount=1;
            if(AllocateCommandBuffers(device,&commandInfo,&eye.command)!=VK_SUCCESS)return false;
            VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};fenceInfo.flags=VK_FENCE_CREATE_SIGNALED_BIT;
            if(CreateFence(device,&fenceInfo,nullptr,&eye.fence)!=VK_SUCCESS)return false;
        }
        // D3D11 can defer zero-initialization of newly allocated textures.
        // Complete that work once before Vulkan becomes the first writer.
        ComPtr<ID3D11DeviceContext> initialContext;native->GetImmediateContext(&initialContext);
        ComPtr<ID3D11DeviceContext4> initialContext4;ComPtr<ID3D11Fence> initialized;
        if(FAILED(initialContext.As(&initialContext4))||FAILED(native->CreateFence(0,D3D11_FENCE_FLAG_NONE,IID_PPV_ARGS(&initialized))))return false;
        HANDLE initializedEvent=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!initializedEvent)return false;
        bool initialReady=SUCCEEDED(initialContext4->Signal(initialized.Get(),1))&&SUCCEEDED(initialized->SetEventOnCompletion(1,initializedEvent));
        initialContext->Flush();initialReady=initialReady&&WaitForSingleObject(initializedEvent,5000)==WAIT_OBJECT_0;CloseHandle(initializedEvent);
        if(!initialReady)return false;
        static uint64_t nextGeneration=0;generation=++nextGeneration;usable=true;
        Log("GpuEyes: direct DXVK -> D3D11 transport ready %ux%u LUID=%llx generation=%llu",w,h,luid,generation);
        return true;
    }
};

GpuEyeTransport::GpuEyeTransport()=default;
GpuEyeTransport::~GpuEyeTransport()=default;
void GpuEyeTransport::reset(){impl.reset();}
bool GpuEyeTransport::prepare(IDirect3DDevice9* device,UINT width,UINT height) {
    if(!device||!width||!height)return false;
    if(impl&&impl->owner.Get()==device&&impl->width==width&&impl->height==height)return impl->usable&&!impl->failed;
    impl.reset(new Impl);
    if(!impl->initialize(device,width,height)) {
        // Remember the unsupported configuration without retaining partially
        // allocated GPU resources or retrying their creation every frame.
        impl.reset(new Impl);impl->owner=device;impl->width=width;impl->height=height;impl->failed=true;
        Log("GpuEyes: interop unavailable; preserving CPU transport");return false;
    }
    return true;
}
bool GpuEyeTransport::begin(uint64_t transaction,uint32_t& slot) {
    if(!impl||!impl->usable||impl->failed||!transaction)return false;
    auto& p=*impl;p.current=3;p.captured=0;
    const uint64_t released=p.release->GetCompletedValue();
    if(released==UINT64_MAX){p.failed=true;return false;}
    for(unsigned index=0;index<3;++index) {
        auto& candidate=p.slots[index];if(index==p.published||(candidate.transaction&&released<candidate.transaction))continue;
        bool complete=true;for(auto& eye:candidate.eyes)complete&=p.GetFenceStatus(p.device,eye.fence)==VK_SUCCESS;
        if(!complete)continue;
        p.current=index;p.transaction=transaction;slot=index;return true;
    }
    return false;
}
bool GpuEyeTransport::capture(IDirect3DSurface9* source,unsigned eyeIndex) {
    if(!impl||!impl->usable||impl->failed||impl->current>=3||eyeIndex>=2||!source)return false;
    auto& p=*impl;if(p.captured!=(eyeIndex?1u:0u))return false;
    ComPtr<BlvrDxvkTexture> texture;if(FAILED(source->QueryInterface(IID_PPV_ARGS(&texture))))return false;
    VkImage image=VK_NULL_HANDLE;VkImageLayout layout{};VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    if(FAILED(texture->GetVulkanImageInfo(&image,&layout,&info))||!image||info.format!=VK_FORMAT_B8G8R8A8_UNORM||
       info.extent.width!=p.width||info.extent.height!=p.height||info.samples!=VK_SAMPLE_COUNT_1_BIT||
       !(info.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT))return false;
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    // DXVK may retain lazy clears until the resource is acquired. Its public
    // transition drains those operations; a raw queue barrier alone does not.
    p.interop->TransitionTextureLayout(texture.Get(),&range,layout,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    struct RestoreLayout {
        BlvrDxvkDevice* device;BlvrDxvkTexture* texture;VkImageSubresourceRange range;VkImageLayout layout;
        ~RestoreLayout(){device->TransitionTextureLayout(texture,&range,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,layout);}
    } restore{p.interop.Get(),texture.Get(),range,layout};
    {blvr_perf::Scope cost(blvr_perf::GpuFlush);p.interop->FlushRenderingCommands();}
    // DXVK can allocate/relocate backing storage while processing the pending
    // command stream. Query the image after that stream has been drained.
    if(FAILED(texture->GetVulkanImageInfo(&image,nullptr,nullptr))||!image)return false;
    auto& eye=p.slots[p.current].eyes[eyeIndex];
    if(p.ResetCommandBuffer(eye.command,0)!=VK_SUCCESS)return false;
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if(p.BeginCommandBuffer(eye.command,&begin)!=VK_SUCCESS)return false;
    VkImageMemoryBarrier barriers[2]{};
    for(auto& b:barriers){b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;b.subresourceRange=range;}
    barriers[0].image=image;barriers[0].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barriers[0].newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barriers[0].srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;barriers[0].dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    barriers[0].srcQueueFamilyIndex=barriers[0].dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barriers[1].image=eye.image;barriers[1].oldLayout=eye.initialized?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED;
    barriers[1].newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;barriers[1].dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    barriers[1].srcQueueFamilyIndex=VK_QUEUE_FAMILY_EXTERNAL;barriers[1].dstQueueFamilyIndex=p.family;
    p.CmdPipelineBarrier(eye.command,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,2,barriers);
    VkImageCopy copy{};copy.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.dstSubresource=copy.srcSubresource;copy.extent={p.width,p.height,1};
    p.CmdCopyImage(eye.command,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,eye.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
    barriers[0].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barriers[0].newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barriers[0].srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;barriers[0].dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
    barriers[1].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;barriers[1].newLayout=VK_IMAGE_LAYOUT_GENERAL;
    barriers[1].srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barriers[1].dstAccessMask=0;
    barriers[1].srcQueueFamilyIndex=p.family;barriers[1].dstQueueFamilyIndex=VK_QUEUE_FAMILY_EXTERNAL;
    p.CmdPipelineBarrier(eye.command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,2,barriers);
    if(p.EndCommandBuffer(eye.command)!=VK_SUCCESS)return false;
    VkTimelineSemaphoreSubmitInfo timeline{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
    timeline.signalSemaphoreValueCount=1;timeline.pSignalSemaphoreValues=&p.transaction;
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&eye.command;
    if(eyeIndex==1){submit.pNext=&timeline;submit.signalSemaphoreCount=1;submit.pSignalSemaphores=&p.semaphore;}
    if(p.ResetFences(p.device,1,&eye.fence)!=VK_SUCCESS)return false;
    {blvr_perf::Scope cost(blvr_perf::GpuQueueLock);p.interop->LockSubmissionQueue();}
    VkResult result;
    {blvr_perf::Scope cost(blvr_perf::GpuSubmit);result=p.QueueSubmit(p.queue,1,&submit,eye.fence);}
    p.interop->ReleaseSubmissionQueue();
    if(result!=VK_SUCCESS){p.failed=true;Log("GpuEyes: submission failed %d",result);return false;}
    eye.source=source;eye.submitted=true;eye.initialized=true;p.captured|=1u<<eyeIndex;
    return true;
}
bool GpuEyeTransport::describe(BlvrFrameTransport::FrameBridge& descriptor) const {
    if(!impl||impl->failed||impl->current>=3||impl->captured!=3)return false;
    auto& p=*impl;auto& slot=p.slots[p.current];slot.transaction=p.transaction;p.published=p.current;
    descriptor.resourceSetId=0x4750550000000000ull|p.generation;descriptor.resourceGeneration=uint32_t(p.generation);
    descriptor.adapterLuid=p.luid;descriptor.readyFenceHandle=reinterpret_cast<uintptr_t>(p.readyHandle);
    descriptor.releaseFenceHandle=reinterpret_cast<uintptr_t>(p.releaseHandle);
    for(unsigned s=0;s<3;++s){descriptor.slots[s].transactionId=p.slots[s].transaction;
        for(unsigned e=0;e<2;++e)descriptor.slots[s].eyes[e].textureHandle=reinterpret_cast<uintptr_t>(p.slots[s].eyes[e].handle);}
    return true;
}
}
