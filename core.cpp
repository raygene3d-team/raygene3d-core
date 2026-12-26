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

#include "core.h"

#include "core/factory.h"
#include <stdexcept>

namespace RayGene3D
{
  void Core::Initialize()
  {
    device->Initialize();
  }

  void Core::Use()
  {
    device->Use();
  }

  void Core::Discard()
  {
    device->Discard();
  }

  namespace
  {
    struct Backend
    {
      const char* api;
      Core::DeviceType type;
      const char* name;
      std::unique_ptr<Device> (*create)(const std::string&);
    };

    // The first compiled backend is the platform default.
    constexpr Backend backends[] = {
#ifdef RAYGENE_ENABLE_METAL
      { "metal", Core::DEVICE_MTL, "mtl_device", CreateMTLDevice },
#endif
#ifdef RAYGENE_ENABLE_VULKAN
      { "vulkan", Core::DEVICE_VLK, "vlk_device", CreateVLKDevice },
#endif
#ifdef RAYGENE_ENABLE_DX12
      { "dx12", Core::DEVICE_D12, "d12_device", CreateD12Device },
#endif
#ifdef RAYGENE_ENABLE_DX11
      { "dx11", Core::DEVICE_D11, "d11_device", CreateD11Device },
#endif
    };
  }

  Core::DeviceType Core::ResolveDeviceType(const std::string& api)
  {
    if (api == "auto") return backends[0].type;

    std::string available;
    for (const auto& backend : backends)
    {
      if (api == backend.api) return backend.type;
      available += " ";
      available += backend.api;
    }
    throw std::invalid_argument("Unavailable device_api '" + api + "'. Built backends:" + available);
  }

  Core::Core(DeviceType type)
    : Usable("raygene3d-core")
    , type(type)
  {
    for (const auto& backend : backends)
    {
      if (backend.type == type)
      {
        device = backend.create(backend.name);
        return;
      }
    }
    throw std::invalid_argument("Graphics backend unavailable in this build");
  }

  Core::~Core()
  {
    device.reset();
  };
}
