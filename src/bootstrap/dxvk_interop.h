#pragma once
#include <d3d9.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include <vulkan/vulkan_win32.h>

// Public DXVK v3.0.2 COM ABI (first six device methods only).
// https://github.com/doitsujin/dxvk/blob/v3.0.2/src/d3d9/d3d9_interfaces.h
// No private object offsets or game executable data are used here.
MIDL_INTERFACE("d56344f5-8d35-46fd-806d-94c351b472c1")
BlvrDxvkTexture : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetVulkanImageInfo(VkImage*,VkImageLayout*,VkImageCreateInfo*)=0;
};
MIDL_INTERFACE("2eaa4b89-0107-4bdb-87f7-0f541c493ce0")
BlvrDxvkDevice : public IUnknown {
    virtual void STDMETHODCALLTYPE GetVulkanHandles(VkInstance*,VkPhysicalDevice*,VkDevice*)=0;
    virtual void STDMETHODCALLTYPE GetSubmissionQueue(VkQueue*,uint32_t*,uint32_t*)=0;
    virtual void STDMETHODCALLTYPE TransitionTextureLayout(BlvrDxvkTexture*,const VkImageSubresourceRange*,VkImageLayout,VkImageLayout)=0;
    virtual void STDMETHODCALLTYPE FlushRenderingCommands()=0;
    virtual void STDMETHODCALLTYPE LockSubmissionQueue()=0;
    virtual void STDMETHODCALLTYPE ReleaseSubmissionQueue()=0;
};
