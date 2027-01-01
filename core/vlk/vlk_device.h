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

#include "vlk_common.h"

namespace RayGene3D
{
  class VLKDevice : public Device
  {
  protected:
    VLKInstanceHandle instance;
    VLKDebugMessengerHandle messenger;
    VLKSurfaceHandle surface;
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


    VLKDeviceHandle device;
    uint32_t family{ uint32_t(-1) };
    VkQueue queue{ nullptr };

    VLKCommandPoolHandle command_pool;
    VkCommandBuffer command_buffer{ nullptr };
    std::vector<VkImageMemoryBarrier> initial_storage_layouts;

    VLKSwapchainHandle swapchain;
    std::vector<VkImage> images;
    VkCommandBuffer present_command_buffer{ nullptr };

    VLKSemaphoreHandle imageAvailableSemaphore;
    std::vector<VLKSemaphoreHandle> renderFinishedSemaphores;
    VLKFenceHandle fence;

    bool debug_utils_enabled{ false };
    PFN_vkSetDebugUtilsObjectNameEXT vkSetDebugUtilsObjectNameEXT{ nullptr };

    VLKMemoryHandle staging_memory;
    VLKBufferHandle staging_buffer;
    VkDeviceSize staging_size{ 64 * 1024 * 1024 };

    VkDeviceAddress scratch_address{ 0 };
    VLKMemoryHandle scratch_memory;
    VLKBufferHandle scratch_buffer;
    VkDeviceSize scratch_size{ 64 * 1024 * 1024 };

  public:
    VkBuffer GetStagingBuffer() const { return staging_buffer.get(); }
    VkDeviceMemory GetStagingMemory() const { return staging_memory.get(); }
    VkDeviceSize GetStagingSize() const { return staging_size; }

  public:
    VkDeviceAddress GetScratchAddress() const { return scratch_address; };
    VkBuffer GetScratchBuffer() const { return scratch_buffer.get(); }
    VkDeviceMemory GetScratchMemory() const { return scratch_memory.get(); }
    VkDeviceSize GetScratchSize() const { return scratch_size; }


  public:
    Resource& CreateResource(const std::string& name,
      const Resource::BufferDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<VLKResource>(name, *this, desc, hint, interop));
    }
    Resource& CreateResource(const std::string& name,
      const Resource::Tex1DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<VLKResource>(name, *this, desc, hint, interop));
    }
    Resource& CreateResource(const std::string& name,
      const Resource::Tex2DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<VLKResource>(name, *this, desc, hint, interop));
    }
    Resource& CreateResource(const std::string& name,
      const Resource::Tex3DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<VLKResource>(name, *this, desc, hint, interop));
    }

    Pass& CreatePass(const std::string& name,
      Pass::Type type,
      uint32_t size_x,
      uint32_t size_y,
      size_t layers,
      const std::pair<const Pass::RTAttachment*, size_t>& rt_attachments,
      const std::pair<const Pass::DSAttachment*, size_t>& ds_attachments) override
    {
      return *passes.emplace_back(std::make_unique<VLKPass>(name, *this, type,
       size_x, size_y, layers, rt_attachments, ds_attachments));
    }

  public:
    const VkPhysicalDeviceProperties& GetProperties() const { return properties; }
    const VkPhysicalDeviceFeatures& GetFeatures() const { return features; }
    //const VkPhysicalDeviceMemoryProperties& GetMemory()  const { return memory; }

  public:
    VLKCommandBufferHandle AllocateCommandBuffer() const;
    VkCommandBuffer GetCommadBuffer() const { return command_buffer; }


  //public:
  //  void AllocateMemory(VkDeviceMemory& memory, VkBuffer buffer, VkMemoryPropertyFlags flags);
  //  void AllocateMemory(VkDeviceMemory& memory, VkImage image, VkMemoryPropertyFlags flags);
  //  void ReleaseMemory(VkDeviceMemory& memory);


  public:
    uint32_t GetMemoryIndex(VkMemoryPropertyFlags flags, uint32_t bits) const;
    VkDeviceAddress GetAddress(VkBuffer buffer) const;
    VLKBufferHandle CreateBuffer(const char* name, VkDeviceSize size, VkBufferUsageFlags usage,
      VkBufferCreateFlags flags = 0) const;
    VLKImageHandle CreateImage(const char* name, VkImageType type, VkFormat format, VkExtent3D extent,
      uint32_t mipmaps, uint32_t layers, VkImageUsageFlags usage, VkImageCreateFlags flags = 0) const;
    VkMemoryRequirements GetRequirements(VkBuffer buffer) const;
    VkMemoryRequirements GetRequirements(VkImage image) const;
    VLKMemoryHandle AllocateMemory(VkDeviceSize size, uint32_t index,
      bool addressable = false, const char* owner = nullptr) const;

  //public:
  //  void* MapMemory(VkDeviceMemory memory) const;
  //  void UnmapMemory(VkDeviceMemory memory) const;

    //const VkCommandBuffer& CreateCommand() const;
    //void DestroyCommand(const VkCommandBuffer& command);

  public:
    VkDevice GetDevice() const { return device.get(); }
    uint32_t GetFamily() const { return family; }
    VkQueue GetQueue() const { return queue; }

  public:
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
    void Use() override;

  public:
    static std::unique_ptr<Device> Create(const std::string& name, const DeviceDesc& desc);

  private:
    VLKDevice(const std::string& name, const DeviceDesc& desc);
    void Open();

  public:
    virtual ~VLKDevice();
  };
}
