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
#include "../../raygene3d-wrap/base.h"

namespace RayGene3D
{
  class Resource;

  class View : public Usable
  {
  public:
    enum Bind
    {
      BIND_UNKNOWN = 0x0L,
      BIND_DEPTH_ONLY = 0x1L,
      BIND_STENCIL_ONLY = 0x2L,
      BIND_CUBEMAP_LAYER = 0x4L,
      BIND_CUBEMAP_ARRAY = 0x8L,
      BIND_FORCE_UINT = 0xffffffff
    };
   
  protected:
    Resource& resource;

  private:
    size_t bindings{ 0 };

  protected:
    Usage usage{ USAGE_UNKNOWN };

  protected:
    Bind bind{ BIND_UNKNOWN };

  protected:
    Range levels_or_length;
    Range layers_or_stride;

  public:
    Resource& GetResource() { return resource; }
    const Resource& GetResource() const { return resource; }
    
  public:
    void AddBinding() noexcept { ++bindings; }
    void RemoveBinding() noexcept
    {
      BLAST_ASSERT(bindings > 0);
      --bindings;
    }
    size_t GetBindingCount() const noexcept { return bindings; }

  public:
    Usage GetUsage() const { return usage; }
    Bind GetBind() const { return bind; }

  public:
    const Range& GetLevelsOrLength() const { return levels_or_length; }
    const Range& GetLayersOrStride() const { return layers_or_stride; }

  public:
    void Use() override = 0;

    View(const std::string& name,
      Resource& resource,
      Usage usage,
      const Range& levels_or_length = Range{ 0u, size_t(-1) },
      const Range& layers_or_stride = Range{ 0u, size_t(-1) },
      View::Bind bind = View::BIND_UNKNOWN);
    virtual ~View();
  };


  // Nullable input for optional draw arguments and unused shader slots.
  // The resource owns the view. Pass and Batch track installed bindings.
  class ViewBinding
  {
    View* view{};
  public:
    ViewBinding() = default;
    ViewBinding(std::nullptr_t) noexcept {}
    ViewBinding(View& value) noexcept : view(&value) {}
    explicit operator bool() const noexcept { return view != nullptr; }
    View* operator->() const noexcept { return view; }
    View* get() const noexcept { return view; }
  };
}
