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
#include "d12_resource.h"
#include "d12_pass.h"

#include <dxgi1_5.h>
#include <d3d12.h>
#include "dxgidebug.h"

#include <wrl/client.h>

namespace RayGene3D
{
  class D12Device : public Device
  {
  public:
    enum Heap
    {
      HEAP_SAMPLER = 0,
      HEAP_GENERAL = 1,
      HEAP_RTV = 2,
      HEAP_DSV = 3,
    };

    union Handle
    {
      D3D12_CPU_DESCRIPTOR_HANDLE cpu;
      D3D12_GPU_DESCRIPTOR_HANDLE gpu;
    };

  protected:
    static constexpr size_t sampler_limit{ 4 * 1024 };
    static constexpr size_t general_limit{ 16 * 1024 };
    static constexpr size_t rt_limit{ 128 * 1024 };
    static constexpr size_t ds_limit{ 128 * 1024 };


  protected:
    Microsoft::WRL::ComPtr<ID3D12Debug> d3d12_debug;
    Microsoft::WRL::ComPtr<ID3D12Device9> device;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> command_queue;
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> command_allocator;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList7> command_list;

    Microsoft::WRL::ComPtr<IDXGIFactory> factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    bool allow_tearing{ false };
    Microsoft::WRL::ComPtr<IDXGISwapChain3> swapchain;
    std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> back_buffers;

    Microsoft::WRL::ComPtr<ID3D12Resource> staging_buffer;
    Microsoft::WRL::ComPtr<ID3D12Resource> scratch_buffer;



  protected:
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> sampler_heap;
    std::shared_ptr<std::vector<bool>> sampler_slots = std::make_shared<std::vector<bool>>(sampler_limit);

    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> general_heap;
    std::shared_ptr<std::vector<bool>> general_slots = std::make_shared<std::vector<bool>>(general_limit);

    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rt_heap;
    std::shared_ptr<std::vector<bool>> rt_slots = std::make_shared<std::vector<bool>>(rt_limit);

    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> ds_heap;
    std::shared_ptr<std::vector<bool>> ds_slots = std::make_shared<std::vector<bool>>(ds_limit);

  protected:
    size_t fence_value{ 0 };
    Microsoft::WRL::ComPtr<ID3D12Fence> fence;
    struct CloseEvent
    {
      void operator()(HANDLE event) const noexcept { CloseHandle(event); }
    };
    std::unique_ptr<void, CloseEvent> fence_event;

  //protected:
  //  ID3D12Device5* ray_tracing_device{ nullptr };
  //  ID3D12GraphicsCommandList4* ray_tracing_command_list{ nullptr };

  protected:
    uint32_t sampler_size{ 0 };
    uint32_t general_size{ 0 };
    uint32_t rt_size{ 0 };
    uint32_t ds_size{ 0 };

  protected:
    size_t staging_size{ 64 * 1024 * 1024 };
    size_t scratch_size{ 64 * 1024 * 1024 };

  protected:
    bool ray_tracing_supported{ false };
    bool mesh_shader_supported{ false };

  public:
    Resource& CreateResource(const std::string& name,
      const Resource::BufferDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<D12Resource>(name, *this, desc, hint, interop));
    }
    Resource& CreateResource(const std::string& name,
      const Resource::Tex1DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<D12Resource>(name, *this, desc, hint, interop));
    }
    Resource& CreateResource(const std::string& name,
      const Resource::Tex2DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<D12Resource>(name, *this, desc, hint, interop));
    }
    Resource& CreateResource(const std::string& name,
      const Resource::Tex3DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<D12Resource>(name, *this, desc, hint, interop));
    }

    Pass& CreatePass(const std::string& name,
      Pass::Type type,
      uint32_t size_x,
      uint32_t size_y,
      size_t layers,
      const std::pair<const Pass::RTAttachment*, size_t>& rt_attachments,
      const std::pair<const Pass::DSAttachment*, size_t>& ds_attachments) override
    {
      return *passes.emplace_back(std::make_unique<D12Pass>(name, *this, type,
        size_x, size_y, layers, rt_attachments, ds_attachments));
    }

  public:
    ID3D12Device9* GetDevice() const { return device.Get(); }
    ID3D12CommandQueue* GetCommandQueue() const { return command_queue.Get(); }
    ID3D12CommandAllocator* GetCommandAllocator() const { return command_allocator.Get(); }
    ID3D12GraphicsCommandList7* GetCommandList() const { return command_list.Get(); }

  public:
    size_t GetStagingSize() const { return staging_size; }
    ID3D12Resource* GetStagingBuffer() const { return staging_buffer.Get(); }

  public:
    size_t GetScratchSize() const { return scratch_size; }
    ID3D12Resource* GetScratchBuffer() const { return scratch_buffer.Get(); }

  public:
    bool GetRayTracingSupported() const override { return ray_tracing_supported; }
    bool GetMeshShaderSupported() const override { return mesh_shader_supported; }

  //public:
  //  ID3D12Device5* GetRayTracingDevice() const { return ray_tracing_device; }
  //  ID3D12GraphicsCommandList4* GetRayTracingCommandList() const { return ray_tracing_command_list; }

  //public:
  //  ID3D12Device5* GetMeshShaderDevice() const { return ray_tracing_device; }
  //  ID3D12GraphicsCommandList6* GetMeshShaderCommandList() const { return mesh_shader_command_list; }

  public:
    ID3D12DescriptorHeap* GetSamplerHeap() const { return sampler_heap.Get(); }
    ID3D12DescriptorHeap* GetGeneralHeap() const { return general_heap.Get(); }
    ID3D12DescriptorHeap* GetRTHeap() const { return rt_heap.Get(); }
    ID3D12DescriptorHeap* GetDSHeap() const { return ds_heap.Get(); }

    Handle GetSamplerHandle(uint32_t slot, bool gpu = false) const { return { slot * sampler_size + 
      (gpu ? sampler_heap->GetGPUDescriptorHandleForHeapStart().ptr : sampler_heap->GetCPUDescriptorHandleForHeapStart().ptr) };
    }
    Handle GetGeneralHandle(uint32_t slot, bool gpu = false) const { return { slot * general_size + 
      (gpu ? general_heap->GetGPUDescriptorHandleForHeapStart().ptr : general_heap->GetCPUDescriptorHandleForHeapStart().ptr) };
    }
    Handle GetRTHandle(uint32_t slot, bool gpu = false) const { return { slot * rt_size + 
      (gpu ? rt_heap->GetGPUDescriptorHandleForHeapStart().ptr : rt_heap->GetCPUDescriptorHandleForHeapStart().ptr) };
    }
    Handle GetDSHandle(uint32_t slot, bool gpu = false) const { return { slot * ds_size + 
      (gpu ? ds_heap->GetGPUDescriptorHandleForHeapStart().ptr : ds_heap->GetCPUDescriptorHandleForHeapStart().ptr) };
    }

    void ObtainSamplerSlot(D12DescriptorSlot& slot) { slot.Acquire(sampler_slots); }
    void ObtainGeneralSlot(D12DescriptorSlot& slot) { slot.Acquire(general_slots); }
    void ObtainRTSlot(D12DescriptorSlot& slot) { slot.Acquire(rt_slots); }
    void ObtainDSSlot(D12DescriptorSlot& slot) { slot.Acquire(ds_slots); }

  public:
    void SubmitAndWait(ID3D12CommandList* commands);
    bool WaitForIdle();
    bool PrepareFrame(uint32_t width, uint32_t height) override;
    void Use() override;

  public:
    static std::unique_ptr<Device> Create(const std::string& name, const DeviceDesc& desc);

  private:
    D12Device(const std::string& name, const DeviceDesc& desc);
    void Open();

  public:
    virtual ~D12Device();
  };
}