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
#include "../resource.h"
#include "d11_view.h"

#include <dxgi.h>
#include <d3d11_1.h>

#include <wrl/client.h>

namespace RayGene3D
{
  class D11Resource : public Resource
  {
  protected:
    Microsoft::WRL::ComPtr<ID3D11Resource> resource;

    union Info
    {
      D3D11_BUFFER_DESC buffer_desc;
      D3D11_TEXTURE1D_DESC tex1d_desc;
      D3D11_TEXTURE2D_DESC tex2d_desc;
      D3D11_TEXTURE3D_DESC tex3d_desc;
    } info;

  public:
    void Commit() override;
    void Retrieve() override;
    void Blit(Resource& resource) override;

  private:
    void* MapNative() override;
    void UnmapNative() noexcept override;

  public:
    void SetResource(ID3D11Resource* resource) { this->resource = resource; }
    ID3D11Resource* GetResource() { return resource.Get(); }
    ID3D11Buffer* GetBuffer() const { return reinterpret_cast<ID3D11Buffer*>(resource.Get()); }
    ID3D11Texture1D* GetTexture1D() const { return reinterpret_cast<ID3D11Texture1D*>(resource.Get()); }
    ID3D11Texture2D* GetTexture2D() const { return reinterpret_cast<ID3D11Texture2D*>(resource.Get()); }
    ID3D11Texture3D* GetTexture3D() const { return reinterpret_cast<ID3D11Texture3D*>(resource.Get()); }

  public:
    View& CreateView(const std::string& name,
      Usage usage, 
      const Range& levels_or_length = Range{ 0u, size_t(-1) },
      const Range& layers_or_stride = Range{ 0u, size_t(-1) },
      View::Bind bind = View::BIND_UNKNOWN) override
    {
      return GetOrCreateView<D11View>(name, usage, levels_or_length, layers_or_stride, bind);
    }

  private:
    void CreateStorage();

  public:
    void Use() override;

  public:
    D11Resource(const std::string& name,
      Device& device,
      const Resource::BufferDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {});
    D11Resource(const std::string& name,
      Device& device,
      const Resource::Tex1DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {});
    D11Resource(const std::string& name,
      Device& device,
      const Resource::Tex2DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {});
    D11Resource(const std::string& name,
      Device& device,
      const Resource::Tex3DDesc& desc,
      Resource::Hint hint = Resource::HINT_UNKNOWN,
      std::pair<const uint8_t*, size_t> interop = {});
    virtual ~D11Resource();
  };
}
