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
#include "view.h"

namespace RayGene3D
{
  class Device;

  class Resource : public Usable
  {
  protected:
    Device& device;

  public:
    enum Type
    {
      TYPE_UNKNOWN = 0,
      TYPE_BUFFER = 1,
      TYPE_TEX1D = 2,
      TYPE_TEX2D = 3,
      TYPE_TEX3D = 4,
    };

    enum Hint
    {
      HINT_UNKNOWN = 0,
      HINT_CUBEMAP_IMAGE = 0x1,
      HINT_LAYERED_IMAGE = 0x2,
      HINT_DYNAMIC_BUFFER = 0x10,
      HINT_ADDRESS_BUFFER = 0x20,
      HINT_FORCE_UINT = 0xffffffff
    };

  protected:
    Usage usage{ USAGE_UNKNOWN };

  protected:
    size_t levels_or_length{ 0 };
    size_t layers_or_stride{ 0 };

  protected:
    Format format{ FORMAT_UNKNOWN };
    uint32_t size_x{ 1 };
    uint32_t size_y{ 1 };
    uint32_t size_z{ 1 };

  protected:
    Type type{ TYPE_UNKNOWN };
    Hint hint{ HINT_UNKNOWN };

  protected:
    std::list<std::unique_ptr<View>> views;

  protected:
    std::pair<const uint8_t*, size_t> interop;

  public:
    struct BufferDesc
    {
      Usage usage{ USAGE_UNKNOWN };
      size_t stride{ 0 };
      size_t length{ 0 };
    };

    template<typename T>
    struct BufferTypedDesc
    {
      Usage usage{ USAGE_UNKNOWN };
      size_t length{ 0 };
    };

    struct BufferBytesDesc
    {
      Usage usage{ USAGE_UNKNOWN };
      size_t length{ 0 };
    };

    struct Tex1DDesc
    {
      Usage usage{ USAGE_UNKNOWN };
      size_t levels{ 0 };
      size_t layers{ 0 };
      Format format{ FORMAT_UNKNOWN };
      uint32_t size_x{ 0 };
    };

    struct Tex2DDesc
    {
      Usage usage{ USAGE_UNKNOWN };
      size_t levels{ 0 };
      size_t layers{ 0 };
      Format format{ FORMAT_UNKNOWN };
      uint32_t size_x{ 0 };
      uint32_t size_y{ 0 };
    };

    struct Tex3DDesc
    {
      Usage usage{ USAGE_UNKNOWN };
      size_t levels{ 0 };
      size_t layers{ 0 };
      Format format{ FORMAT_UNKNOWN };
      uint32_t size_x{ 0 };
      uint32_t size_y{ 0 };
      uint32_t size_z{ 0 };
    };

  public:
    Device& GetDevice() { return device; }
    const Device& GetDevice() const { return device; }

  public:
    Usage GetUsage() const { return usage; }

  public:
    uint32_t GetLevelsOrLength() const { return levels_or_length; }
    uint32_t GetLayersOrStride() const { return layers_or_stride; }

  public:
    Format GetFormat() const { return format; }
    uint32_t GetSizeX() const { return size_x; }
    uint32_t GetSizeY() const { return size_y; }
    uint32_t GetSizeZ() const { return size_z; }

  public:
    Type GetType() const { return type; }
    Hint GetHint() const { return hint; }

  public:
    virtual void Commit() = 0;
    //virtual void Commit(Range layers_or_stride, Range levels_or_length = { 0u, size_t(-1) }, 
    // uint32_t offset_x, uint32_t offset_y, uint32_t offset_z, uint32_t count_x, uint32_t count_y, uint32_t count_z) = 0;
    virtual void Retrieve() = 0;
    //virtual void Retrieve(Range layers_or_stride, Range levels_or_length = { 0u, size_t(-1) },
    // uint32_t offset_x, uint32_t offset_y, uint32_t offset_z, uint32_t count_x, uint32_t count_y, uint32_t count_z) = 0;
    virtual void Blit(Resource& resource) = 0;
    //virtual void Blit(const std::shared_ptr<Resource>& resource, Range layers_or_stride, Range levels_or_length = { 0u, size_t(-1) }, 
    // uint32_t offset_x, uint32_t offset_y, uint32_t offset_z, uint32_t count_x, uint32_t count_y, uint32_t count_z) = 0;

    // Keep the guard within the device lifetime. Only one mapping may be active.
    class Mapping
    {
      Resource* resource;
      void* address;

    public:
      explicit Mapping(Resource& owner);
      void Reset() noexcept;

      Mapping(const Mapping&) = delete;
      Mapping& operator=(const Mapping&) = delete;
      Mapping(Mapping&& other) noexcept;
      Mapping& operator=(Mapping&& other) noexcept;
      ~Mapping() { Reset(); }

      template<typename T = void>
      T* data() const & noexcept { return static_cast<T*>(address); }
      template<typename T = void>
      T* data() const && = delete;
    };

    [[nodiscard]] Mapping Map();
    bool InUse() const noexcept;
    bool ValidateRelease(std::source_location caller = std::source_location::current()) const noexcept;

  protected:
    void EndMapping() noexcept;
    template<class NativeView>
    View& GetOrCreateView(const std::string& name, Usage usage, Range levels, Range layers, View::Bind bind)
    {
      for (const auto& view : views)
      {
        if (view->GetName() == name && view->GetUsage() == usage && view->GetBind() == bind &&
            view->GetLevelsOrLength().offset == levels.offset && view->GetLevelsOrLength().length == levels.length &&
            view->GetLayersOrStride().offset == layers.offset && view->GetLayersOrStride().length == layers.length)
          return *view;
      }
      return *views.emplace_back(std::make_unique<NativeView>(name, *this, usage, levels, layers, bind));
    }

  private:
    // Queries stay silent. Release requests supply a caller for the first blocker.
    bool CheckInUse(const std::source_location* caller) const noexcept;
    Mapping* mapping{};
    virtual void* MapNative() = 0;
    virtual void UnmapNative() noexcept = 0;

  //public:
  //  std::list<std::unique_ptr<View>>& AccessViews() { return views; }

  public:
    virtual View& CreateView(const std::string& name,
      Usage usage, 
      const Range& levels_or_length = Range{ 0, size_t(-1) },
      const Range& layers_or_stride = Range{ 0, size_t(-1) },
      View::Bind bind = View::BIND_UNKNOWN
    ) = 0;
    View& ObtainView(const std::string& name) const;
    bool DestroyView(View& view,
      std::source_location caller = std::source_location::current()) noexcept;

  //public:
  //  void SetInterop(std::pair<const uint8_t*, size_t> interop) { this->interop = interop; }
  //  std::pair<const uint8_t*, size_t> GetInterop() const { return interop; }

  public:
    void Use() override = 0;

  public:
    //template<typename T> Resource(const std::string& name,
    //  Device& device, const Resource::BufferTypedDesc<T>& desc,
    //  Resource::Hint hint = Resource::HINT_UNKNOWN,
    //  std::pair<const uint8_t*, size_t> interop = {});
    //Resource(const std::string& name,
    //  Device& device, const Resource::BufferBytesDesc& desc,
    //  Resource::Hint hint = Resource::HINT_UNKNOWN,
    //  std::pair<const uint8_t*, size_t> interop = {});
    Resource(const std::string& name,
      Device& device, const Resource::BufferDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {});
    Resource(const std::string& name,
      Device& device, const Resource::Tex1DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {});
    Resource(const std::string& name,
      Device& device, const Resource::Tex2DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {});
    Resource(const std::string& name,
      Device& device, const Resource::Tex3DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {});
    virtual ~Resource();
  };

}
