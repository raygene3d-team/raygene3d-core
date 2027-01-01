#pragma once

#include "../../../raygene3d-wrap/handle.h"
#include "../../../raygene3d-wrap/log.h"

#ifdef __linux__
#define VK_USE_PLATFORM_XLIB_KHR
#elif _WIN32
#define VK_USE_PLATFORM_WIN32_KHR
#elif __APPLE__
#define VK_USE_PLATFORM_METAL_EXT
#endif
#define VK_ENABLE_BETA_EXTENSIONS
#include <vulkan/vulkan.h>

#include <cstdlib>
#include <string>
#include <string_view>

namespace RayGene3D
{
  // The parent is borrowed. Release children before destroying their parent.
  template<typename T, auto CreateFn, auto DestroyFn, typename Parent = VkDevice>
  struct VLKHandleTraits
  {
    using Context = Parent;

    template<typename Info>
    static VkResult Create(Context parent, const Info& info, T* out)
    {
      return CreateFn(parent, &info, nullptr, out);
    }

    static void Destroy(Context parent, T handle) noexcept
    {
      DestroyFn(parent, handle, nullptr);
    }

    static constexpr bool Succeeded(VkResult result) noexcept { return result == VK_SUCCESS; }
  };

  template<typename T, auto CreateFn, auto DestroyFn, typename Parent = VkDevice>
  using VLKUniqueHandle = UniqueHandleWithTraits<T, VLKHandleTraits<T, CreateFn, DestroyFn, Parent>>;

  using VLKBufferHandle = VLKUniqueHandle<VkBuffer, vkCreateBuffer, vkDestroyBuffer>;
  using VLKImageHandle = VLKUniqueHandle<VkImage, vkCreateImage, vkDestroyImage>;
  using VLKImageViewHandle = VLKUniqueHandle<VkImageView, vkCreateImageView, vkDestroyImageView>;
  using VLKBufferViewHandle = VLKUniqueHandle<VkBufferView, vkCreateBufferView, vkDestroyBufferView>;
  using VLKSamplerHandle = VLKUniqueHandle<VkSampler, vkCreateSampler, vkDestroySampler>;
  using VLKShaderModuleHandle = VLKUniqueHandle<VkShaderModule, vkCreateShaderModule, vkDestroyShaderModule>;
  using VLKFenceHandle = VLKUniqueHandle<VkFence, vkCreateFence, vkDestroyFence>;
  using VLKSemaphoreHandle = VLKUniqueHandle<VkSemaphore, vkCreateSemaphore, vkDestroySemaphore>;
  using VLKCommandPoolHandle = VLKUniqueHandle<VkCommandPool, vkCreateCommandPool, vkDestroyCommandPool>;
  using VLKRenderPassHandle = VLKUniqueHandle<VkRenderPass, vkCreateRenderPass, vkDestroyRenderPass>;
  using VLKFramebufferHandle = VLKUniqueHandle<VkFramebuffer, vkCreateFramebuffer, vkDestroyFramebuffer>;
  using VLKDescriptorPoolHandle = VLKUniqueHandle<VkDescriptorPool, vkCreateDescriptorPool, vkDestroyDescriptorPool>;
  using VLKDescriptorSetLayoutHandle = VLKUniqueHandle<VkDescriptorSetLayout, vkCreateDescriptorSetLayout, vkDestroyDescriptorSetLayout>;
  using VLKPipelineLayoutHandle = VLKUniqueHandle<VkPipelineLayout, vkCreatePipelineLayout, vkDestroyPipelineLayout>;
  using VLKSwapchainHandle = VLKUniqueHandle<VkSwapchainKHR, vkCreateSwapchainKHR, vkDestroySwapchainKHR>;
  using VLKMemoryHandle = VLKUniqueHandle<VkDeviceMemory, vkAllocateMemory, vkFreeMemory>;
#ifdef __linux__
  using VLKSurfaceHandle = VLKUniqueHandle<VkSurfaceKHR, vkCreateXlibSurfaceKHR, vkDestroySurfaceKHR, VkInstance>;
#elif _WIN32
  using VLKSurfaceHandle = VLKUniqueHandle<VkSurfaceKHR, vkCreateWin32SurfaceKHR, vkDestroySurfaceKHR, VkInstance>;
#elif __APPLE__
  using VLKSurfaceHandle = VLKUniqueHandle<VkSurfaceKHR, vkCreateMetalSurfaceEXT, vkDestroySurfaceKHR, VkInstance>;
#endif

  template<typename T, typename Traits, typename Info>
  [[nodiscard]] VkResult VLKCreateHandle(typename Traits::Context parent, const Info& info,
    UniqueHandleWithTraits<T, Traits>& owner)
  {
    return CreateHandle(owner, parent, info);
  }

  template<typename T, typename Deleter>
  void VLKDestroyHandle(std::unique_ptr<T, Deleter>& owner) noexcept
  {
    owner.reset();
  }

  // Short-lived upload and acceleration build commands borrow the device pool.
  struct VLKCommandBufferDestroy
  {
    VkDevice device{};
    VkCommandPool pool{};

    void operator()(VkCommandBuffer command) const noexcept
    {
      vkFreeCommandBuffers(device, pool, 1, &command);
    }
  };

  using VLKCommandBufferHandle = std::unique_ptr<std::remove_pointer_t<VkCommandBuffer>, VLKCommandBufferDestroy>;

  // Instance and logical device destruction take no parent.
  template<auto DestroyFn>
  struct VLKRootDestroy
  {
    template<typename T>
    void operator()(T handle) const noexcept { DestroyFn(handle, nullptr); }
  };

  using VLKInstanceHandle = UniqueHandle<VkInstance, VLKRootDestroy<vkDestroyInstance>{}>;
  using VLKDeviceHandle = UniqueHandle<VkDevice, VLKRootDestroy<vkDestroyDevice>{}>;

  // Extension entry points are resolved at runtime for the owning instance/device.
  template<typename Parent, typename DestroyFn>
  struct VLKExtensionDestroy
  {
    Parent parent{};
    DestroyFn destroy{};

    template<typename T>
    void operator()(T handle) const noexcept { destroy(parent, handle, nullptr); }
  };

  using VLKDebugMessengerHandle = std::unique_ptr<std::remove_pointer_t<VkDebugUtilsMessengerEXT>,
    VLKExtensionDestroy<VkInstance, PFN_vkDestroyDebugUtilsMessengerEXT>>;
  using VLKAccelerationStructureHandle = std::unique_ptr<std::remove_pointer_t<VkAccelerationStructureKHR>,
    VLKExtensionDestroy<VkDevice, PFN_vkDestroyAccelerationStructureKHR>>;

  template<typename T, typename Parent, typename Info, typename CreateFn, typename DestroyFn>
  [[nodiscard]] VkResult VLKCreateHandle(Parent parent, const Info& info,
    std::unique_ptr<T, VLKExtensionDestroy<Parent, DestroyFn>>& owner, CreateFn create, DestroyFn destroy)
  {
    if (!create || !destroy) return VK_ERROR_EXTENSION_NOT_PRESENT;
    T* handle{};
    const auto result = create(parent, &info, nullptr, &handle);
    if (result == VK_SUCCESS)
      owner = std::unique_ptr<T, VLKExtensionDestroy<Parent, DestroyFn>>(handle, { parent, destroy });
    return result;
  }

  struct VLKPipelineTraits
  {
    using Context = VkDevice;
    static void Destroy(VkDevice device, VkPipeline pipeline) noexcept
    {
      vkDestroyPipeline(device, pipeline, nullptr);
    }
  };
  using VLKPipelineHandle = UniqueHandleWithTraits<VkPipeline, VLKPipelineTraits>;

#ifdef RAYGENE_VULKAN_FAULT_TESTS
  inline void SimulateDeviceLoss(VkResult& result, VkDevice device, uint64_t presented_frames, const char* operation)
  {
    // Exercise frame failures only after presentation is working. Uploads can
    // also fail during startup. Retire real work before simulating a lost GPU.
    static const std::string fault = [] {
      const auto* value = std::getenv("RAYGENE_VULKAN_FAIL_AT");
      return std::string(value ? value : "");
    }();
    if (result == VK_SUCCESS && fault.starts_with("loss-") &&
        std::string_view(fault).substr(5) == operation &&
        (presented_frames >= 2 || std::string_view(operation) == "vkQueueWaitIdle-upload"))
    {
      result = vkDeviceWaitIdle(device);
      if (result == VK_SUCCESS)
      {
        BLAST_LOG("Simulating VK_ERROR_DEVICE_LOST at %s", operation);
        result = VK_ERROR_DEVICE_LOST;
      }
    }
  }
#endif

  // Only test builds can substitute an error for a driver call. The caller
  // still checks the result and unwinds via the normal production path.
  template<class Create>
  VkResult VulkanCreationResult(const char* name, Create create)
  {
#ifdef RAYGENE_VULKAN_FAULT_TESTS
    const auto* target = std::getenv("RAYGENE_VULKAN_FAIL_AT");
    if (target && name && std::string_view(target) == name)
    {
      BLAST_LOG("Simulating VK_ERROR_OUT_OF_DEVICE_MEMORY at %s", name);
      return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
#endif
    return create();
  }
}
