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
#ifndef __OBJC__
#error "mtl_device.h must be included only from Objective-C++ (.mm) files"
#endif
#include "../device.h"
#import <Metal/Metal.h>
#include "mtl_resource.h"
#include "mtl_pass.h"

namespace RayGene3D
{
  class MTLDevice : public Device
  {
  protected:
    bool mesh_shader_supported{ false };
    id<MTLDevice> device{ nil };                // owned
    id<MTLCommandQueue> queue{ nil };           // owned
    id<MTLCommandBuffer> command_buffer{ nil }; // current frame, retained until the end of Use()
    void* layer{ nullptr };                     // CAMetalLayer* taken from window handle (borrowed)

  public:
    bool GetMeshShaderSupported() const override { return mesh_shader_supported; }
    id<MTLDevice> GetDevice() const { return device; }
    id<MTLCommandQueue> GetQueue() const { return queue; }
    id<MTLCommandBuffer> GetCommandBuffer() const { return command_buffer; }
    void* GetLayer() const { return layer; }

  public:
    Resource& CreateResource(const std::string& name,
      const Resource::BufferDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<MTLResource>(name, *this, desc, hint, interop));
    }
    Resource& CreateResource(const std::string& name,
      const Resource::Tex1DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<MTLResource>(name, *this, desc, hint, interop));
    }
    Resource& CreateResource(const std::string& name,
      const Resource::Tex2DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<MTLResource>(name, *this, desc, hint, interop));
    }
    Resource& CreateResource(const std::string& name,
      const Resource::Tex3DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) override
    {
      return *resources.emplace_back(std::make_unique<MTLResource>(name, *this, desc, hint, interop));
    }

    Pass& CreatePass(const std::string& name,
      Pass::Type type,
      uint32_t size_x,
      uint32_t size_y,
      size_t layers,
      const std::pair<const Pass::RTAttachment*, size_t>& rt_attachments,
      const std::pair<const Pass::DSAttachment*, size_t>& ds_attachments) override
    {
      return *passes.emplace_back(std::make_unique<MTLPass>(name, *this, type,
        size_x, size_y, layers, rt_attachments, ds_attachments));
    }

  public:
    bool PrepareFrame(uint32_t width, uint32_t height) override;
    void Use() override;

  public:
    static std::unique_ptr<Device> Create(const std::string& name, const DeviceDesc& desc);

  private:
    MTLDevice(const std::string& name, const DeviceDesc& desc);
    void Open();
    void RenderFrame();

  public:
    virtual ~MTLDevice();
    MTLDevice(const MTLDevice&) = delete;
    MTLDevice& operator=(const MTLDevice&) = delete;
  };
}
