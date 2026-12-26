/*================================================================================
RayGene3D Framework
--------------------------------------------------------------------------------
RayGene3D is licensed under MIT License
================================================================================
The MIT License
--------------------------------------------------------------------------------
Copyright (c) 2021

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
================================================================================*/


#pragma once
#include "../device.h"
#include "vlk_resource.h"
#include "vlk_pass.h"

#ifdef __linux__
#define VK_USE_PLATFORM_XLIB_KHR
#elif _WIN32
#define VK_USE_PLATFORM_WIN32_KHR
#elif __APPLE__
#define VK_USE_PLATFORM_METAL_EXT
#endif
#define VK_ENABLE_BETA_EXTENSIONS
#include <vulkan/vulkan.h>

namespace RayGene3D
{
  // A throwing constructor never runs its own destructor. Roll back while
  // the object and its parent references are still alive.
  template<class T>
  void InitializeVulkanObject(T& object)
  {
    try { object.Initialize(); }
    catch (...)
    {
      object.Discard();
      throw;
    }
  }

  class VLKDevice : public Device
  {
  protected:
    VkInstance instance{ nullptr };
    VkPhysicalDevice adapter{ nullptr };

    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceFeatures features{};
    VkPhysicalDeviceMemoryProperties memory{};
    
    bool allow_ray_tracing{ true };
    bool allow_mesh_shaders{ true };
    bool ray_tracing_supported{ false };
    bool ray_query_supported{ false };
    VkPhysicalDeviceRayTracingPipelinePropertiesKHR ray_tracing_properties{};

    bool mesh_shader_supported{ false };
    VkPhysicalDeviceMeshShaderPropertiesEXT mesh_shader_properties{};


    VkDevice device{ nullptr };
    uint32_t family{ uint32_t(-1) };
    VkQueue queue{ nullptr };

    VkCommandPool command_pool{ nullptr };
    VkCommandBuffer command_buffer{ nullptr };
    std::vector<VkImageMemoryBarrier> initial_storage_layouts;

    VkSurfaceKHR surface{ nullptr };
    VkSwapchainKHR swapchain{ nullptr };
    std::vector<VkImage> images;
    VkCommandBuffer present_command_buffer{ nullptr };

    VkSemaphore imageAvailableSemaphore{ nullptr };
    VkSemaphore renderFinishedSemaphore{ nullptr };
    VkFence fence{ nullptr };

    bool debug_utils_enabled{ false };
    VkDebugUtilsMessengerEXT messenger{ nullptr };
    PFN_vkSetDebugUtilsObjectNameEXT vkSetDebugUtilsObjectNameEXT{ nullptr };

    VkBuffer staging_buffer{ nullptr };
    VkDeviceMemory staging_memory{ nullptr };
    VkDeviceSize staging_size{ 64 * 1024 * 1024 };

    VkDeviceAddress scratch_address{ 0 };
    VkBuffer scratch_buffer{ nullptr };
    VkDeviceMemory scratch_memory{ nullptr };
    VkDeviceSize scratch_size{ 64 * 1024 * 1024 };

  public:
    VkBuffer GetStagingBuffer() const { return staging_buffer; }
    VkDeviceMemory GetStagingMemory() const { return staging_memory; }
    VkDeviceSize GetStagingSize() const { return staging_size; }

  public:
    VkDeviceAddress GetScratchAddress() const { return scratch_address; };
    VkBuffer GetScratchBuffer() const { return scratch_buffer; }
    VkDeviceMemory GetScratchMemory() const { return scratch_memory; }
    VkDeviceSize GetScratchSize() const { return scratch_size; }


  public:
    const std::shared_ptr<Resource>& CreateResource(const std::string& name,
      const Resource::BufferDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return resources.emplace_back(new VLKResource(name, *this, desc, hint, interop));
    }
    const std::shared_ptr<Resource>& CreateResource(const std::string& name,
      const Resource::Tex1DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return resources.emplace_back(new VLKResource(name, *this, desc, hint, interop));
    }
    const std::shared_ptr<Resource>& CreateResource(const std::string& name,
      const Resource::Tex2DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return resources.emplace_back(new VLKResource(name, *this, desc, hint, interop));
    }
    const std::shared_ptr<Resource>& CreateResource(const std::string& name,
      const Resource::Tex3DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return resources.emplace_back(new VLKResource(name, *this, desc, hint, interop));
    }

    const std::shared_ptr<Pass>& CreatePass(const std::string& name,
      Pass::Type type,
      uint32_t size_x,
      uint32_t size_y,
      size_t layers,
      const std::pair<const Pass::RTAttachment*, size_t>& rt_attachments,
      const std::pair<const Pass::DSAttachment*, size_t>& ds_attachments) override
    {
      return passes.emplace_back(new VLKPass(name, *this, type, 
       size_x, size_y, layers, rt_attachments, ds_attachments));
    }

  public:
    const VkPhysicalDeviceProperties& GetProperties() const { return properties; }
    const VkPhysicalDeviceFeatures& GetFeatures() const { return features; }
    //const VkPhysicalDeviceMemoryProperties& GetMemory()  const { return memory; }

  public:
    VkCommandPool GetCommandPool() const { return command_pool; } //TODO: Remove
    VkCommandBuffer GetCommadBuffer() const { return command_buffer; }


  //public:
  //  void AllocateMemory(VkDeviceMemory& memory, VkBuffer buffer, VkMemoryPropertyFlags flags);
  //  void AllocateMemory(VkDeviceMemory& memory, VkImage image, VkMemoryPropertyFlags flags);
  //  void ReleaseMemory(VkDeviceMemory& memory);


  public:
    uint32_t GetMemoryIndex(VkMemoryPropertyFlags flags, uint32_t bits) const;
    VkDeviceAddress GetAddress(VkBuffer buffer) const;
    VkBuffer CreateBuffer(const char* name, VkDeviceSize size, VkBufferUsageFlags usage, 
      VkBufferCreateFlags flags = 0) const;
    VkImage CreateImage(const char* name, VkImageType type, VkFormat format, VkExtent3D extent,
      uint32_t mipmaps, uint32_t layers, VkImageUsageFlags usage, VkImageCreateFlags flags = 0) const;
    VkMemoryRequirements GetRequirements(VkBuffer buffer) const;
    VkMemoryRequirements GetRequirements(VkImage image) const;
    VkDeviceMemory AllocateMemory(VkDeviceSize size, uint32_t index,
      bool addressable = false, const char* owner = nullptr) const;

  //public:
  //  void* MapMemory(VkDeviceMemory memory) const;
  //  void UnmapMemory(VkDeviceMemory memory) const;

    //const VkCommandBuffer& CreateCommand() const;
    //void DestroyCommand(const VkCommandBuffer& command);

  public:
    VkDevice GetDevice() const { return device; }
    uint32_t GetFamily() const { return family; }
    VkQueue GetQueue() const { return queue; }

  public:
    // Set before Initialize(). This can only restrict advertised capabilities.
    void SetOptionalFeatures(bool ray_tracing, bool mesh_shaders)
    {
      allow_ray_tracing = ray_tracing;
      allow_mesh_shaders = mesh_shaders;
    }
    bool GetRayTracingSupported() const override { return ray_tracing_supported; }
    const VkPhysicalDeviceRayTracingPipelinePropertiesKHR& GetTracingProperties() const { return  ray_tracing_properties; }

  public:
    bool GetMeshShaderSupported() const override { return mesh_shader_supported; }
    const VkPhysicalDeviceMeshShaderPropertiesEXT& GetMeshShaderProperties() const { return  mesh_shader_properties; }

  protected:
    void CreateInstance();
    void DestroyInstance();
    void CreateSurface();
    void DestroySurface();
    void CreateDevice();
    void DestroyDevice();
    mutable bool device_lost{ false };
    bool recreate_swapchain{ false };
    bool CreateSwapchain();
    void DestroySwapchain();
    void CreatePool();
    void DestroyPool();
    void CreateFence();
    void DestroyFence();
    void CreateMessenger();
    void DestroyMessenger();
    void CreateStaging();
    void DestroyStaging();
    void CreateScratch();
    void DestroyScratch();

  public:
    [[noreturn]] void DeviceLost(const char* operation) const;
    bool PrepareFrame(uint32_t width, uint32_t height) override;
    void Initialize() override;
    void Use() override;
    void Discard() override;

  public:
    VLKDevice(const std::string& name);
    virtual ~VLKDevice();
  };
}
