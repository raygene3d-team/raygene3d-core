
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
#include <source_location>
#include "resource.h"
#include "pass.h"

namespace RayGene3D
{
  // The native window and display are borrowed for the lifetime of the device.
  struct DeviceDesc
  {
    void* window{};
    void* display{};
    std::string path;
    uint32_t extent_x{};
    uint32_t extent_y{};
    uint32_t ordinal{};
    bool debug{};
    bool allow_ray_tracing{ true };
    bool allow_mesh_shaders{ true };
  };

  class Device : public Usable
  {
  protected:
    void* display{ nullptr };
    void* window{ nullptr };
    std::string name;

  protected:
    uint32_t ordinal{ 0 };
    bool debug{ false };
    uint64_t presented_frames{ 0 };

  protected:
    std::string path;
    uint32_t extent_x{ 0 };
    uint32_t extent_y{ 0 };
    Resource* screen{};

  protected:
    std::list<std::unique_ptr<Resource>> resources;


    std::list<std::unique_ptr<Pass>> passes;

  public:
    //const void* GetHandle() const { return handle; }
    const std::string& GetName() const { return name; }

  public:
    uint32_t GetOrdinal() const { return ordinal; }
    uint64_t GetPresentedFrames() const { return presented_frames; }
    bool GetDebug() const { return debug; }

    // Report executable rendering paths, including backend implementation support.
    virtual bool GetRayTracingSupported() const { return false; }
    virtual bool GetMeshShaderSupported() const { return false; }

  public:
    const std::string& GetPath() const { return path; }
    uint32_t GetExtentX() const { return extent_x; }
    uint32_t GetExtentY() const { return extent_y; }
    // Backends with a resizable surface update their drawable extent before rendering.
    virtual bool PrepareFrame(uint32_t, uint32_t) { return true; }
    void SetScreen(Resource& resource);
    Resource& GetScreen() const;

  public:
    // For synchronous broker setup that only appends to the two registries.
    // If construction throws, its destructor cannot unregister earlier creations.
    class RegistrationGuard
    {
      Device& device;
      Resource* const previous_screen;
      const size_t pass_count;
      const size_t resource_count;
      const int exceptions;

    public:
      explicit RegistrationGuard(Device& device) noexcept;
      RegistrationGuard(const RegistrationGuard&) = delete;
      ~RegistrationGuard() noexcept;
    };

    virtual Resource& CreateResource(const std::string& name,
      const Resource::BufferDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) = 0;
    virtual Resource& CreateResource(const std::string& name,
      const Resource::Tex1DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) = 0;
    virtual Resource& CreateResource(const std::string& name,
      const Resource::Tex2DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) = 0;
    virtual Resource& CreateResource(const std::string& name,
      const Resource::Tex3DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {}) = 0;
    void VisitResource(std::function<bool(Resource&)> visitor) const
    {
      for (const auto& resource : resources) if (visitor(*resource)) return;
    }
    Resource& ObtainResource(const std::string& name) const;
    bool DestroyResource(Resource& resource,
      std::source_location caller = std::source_location::current()) noexcept;

    virtual Pass& CreatePass(const std::string& name,
      Pass::Type type,
      uint32_t size_x,
      uint32_t size_y,
      size_t layers,
      const std::pair<const Pass::RTAttachment*, size_t>& rt_attachments,
      const std::pair<const Pass::DSAttachment*, size_t>& ds_attachments) = 0;
    void VisitPass(std::function<bool(Pass&)> visitor) const
    {
      for (const auto& pass : passes) if (visitor(*pass)) return;
    }
    Pass& ObtainPass(const std::string& name) const;
    void DestroyPass(Pass& pass)
    {
      std::erase_if(passes, [target = &pass](const auto& item) { return item.get() == target; });
    }

  public:
    void Use() override = 0;

  public:
    Device(const std::string& name, const DeviceDesc& desc);
    virtual ~Device();
  };

}
