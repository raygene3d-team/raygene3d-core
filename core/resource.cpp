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


#include "resource.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace RayGene3D
{
  View& Resource::ObtainView(const std::string& name) const
  {
    for (const auto& item : views) if (item->GetName() == name) return *item;
    throw std::out_of_range("Unknown view: " + name);
  }

  bool Resource::DestroyView(View& view, std::source_location caller) noexcept
  {
    const auto* file = caller.file_name();
    const int line = static_cast<int>(caller.line());
    const auto* view_name = view.GetName().c_str();
    if (&view.GetResource() != this)
    {
      Logger::Write(Logger::Level::Error, file, line,
        "Cannot destroy view '%s' on resource '%s'. It belongs to resource '%s'.",
        view_name, GetName().c_str(), view.GetResource().GetName().c_str());
      return false;
    }
    const auto it = std::find_if(views.begin(), views.end(),
      [&](const auto& item) { return item.get() == &view; });
    if (it == views.end())
    {
      Logger::Write(Logger::Level::Error, file, line,
        "Cannot destroy view '%s'. It is not registered on resource '%s'.",
        view_name, GetName().c_str());
      return false;
    }
    const auto count = view.GetBindingCount();
    if (count)
    {
      Logger::Write(Logger::Level::Error, file, line,
        "Cannot destroy view '%s' on resource '%s'. It has %zu active binding%s.",
        view_name, GetName().c_str(), count, count == 1 ? "" : "s");
      return false;
    }
    views.erase(it);
    return true;
  }

  bool Resource::InUse() const noexcept
  {
    return CheckInUse(nullptr);
  }

  bool Resource::ValidateRelease(std::source_location caller) const noexcept
  {
    return !CheckInUse(&caller);
  }

  bool Resource::CheckInUse(const std::source_location* caller) const noexcept
  {
    if (mapping)
    {
      if (caller)
        Logger::Write(Logger::Level::Error, caller->file_name(), static_cast<int>(caller->line()),
          "Cannot destroy resource '%s'. It is mapped.", GetName().c_str());
      return true;
    }
    for (const auto& view : views)
    {
      const auto count = view->GetBindingCount();
      if (!count) continue;
      if (caller)
        Logger::Write(Logger::Level::Error, caller->file_name(), static_cast<int>(caller->line()),
          "Cannot destroy resource '%s'. View '%s' has %zu active binding%s.",
          GetName().c_str(), view->GetName().c_str(), count, count == 1 ? "" : "s");
      return true;
    }
    return false;
  }

  Resource::Mapping Resource::Map()
  {
    return Mapping(*this);
  }

  Resource::Mapping::Mapping(Resource& owner)
    : resource(&owner)
  {
    if (owner.mapping) throw std::logic_error("Resource already mapped: " + owner.GetName());
    address = owner.MapNative();
    if (!address) throw std::runtime_error("Cannot map resource: " + owner.GetName());
    owner.mapping = this;
  }

  Resource::Mapping::Mapping(Mapping&& other) noexcept : resource(nullptr), address(nullptr)
  {
    *this = std::move(other);
  }

  Resource::Mapping& Resource::Mapping::operator=(Mapping&& other) noexcept
  {
    if (this != &other)
    {
      Reset();
      resource = std::exchange(other.resource, nullptr);
      address = std::exchange(other.address, nullptr);
      if (resource) resource->mapping = this;
    }
    return *this;
  }

  void Resource::Mapping::Reset() noexcept
  {
    if (!resource) return;
    resource->UnmapNative();
    resource->mapping = nullptr;
    resource = nullptr;
    address = nullptr;
  }

  void Resource::EndMapping() noexcept
  {
    if (mapping) mapping->Reset();
  }

  Resource::Resource(const std::string& name,
    Device& device,
    const Resource::BufferDesc& desc,
    Resource::Hint hint, 
    std::pair<const uint8_t*, size_t> interop)
    : Usable(name)
    , device(device)
    , type(TYPE_BUFFER)
    , usage(desc.usage)
    , layers_or_stride(desc.stride)
    , levels_or_length(desc.length)
    , hint(hint)
    , interop(interop)
  {
  }

  Resource::Resource(const std::string& name, Device& device, const Resource::Tex1DDesc& desc,
    Resource::Hint hint, std::pair<const uint8_t*, size_t> interop)
    : Usable(name)
    , device(device)
    , type(TYPE_TEX1D)
    , usage(desc.usage)
    , levels_or_length(desc.levels)
    , layers_or_stride(desc.layers)
    , format(desc.format)
    , size_x(desc.size_x)
    , hint(hint)
    , interop(interop)
  {
  }

  Resource::Resource(const std::string& name, Device& device, const Resource::Tex2DDesc& desc,
    Resource::Hint hint, std::pair<const uint8_t*, size_t> interop)
    : Usable(name)
    , device(device)
    , type(TYPE_TEX2D)
    , usage(desc.usage)
    , levels_or_length(desc.levels)
    , layers_or_stride(desc.layers)
    , format(desc.format)
    , size_x(desc.size_x)
    , size_y(desc.size_y)
    , hint(hint)
    , interop(interop)
  {
  }

  Resource::Resource(const std::string& name, Device& device, const Resource::Tex3DDesc& desc,
    Resource::Hint hint, std::pair<const uint8_t*, size_t> interop)
    : Usable(name)
    , device(device)
    , type(TYPE_TEX3D)
    , usage(desc.usage)
    , levels_or_length(desc.levels)
    , layers_or_stride(desc.layers)
    , format(desc.format)
    , size_x(desc.size_x)
    , size_y(desc.size_y)
    , size_z(desc.size_z)
    , hint(hint)
    , interop(interop)
  {
  }

  Resource::~Resource()
  {
  }
}