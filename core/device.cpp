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


#include "device.h"
#include <algorithm>
#include <exception>
#include <stdexcept>

namespace RayGene3D
{
  Resource& Device::ObtainResource(const std::string& name) const
  {
    for (const auto& item : resources) if (item->GetName() == name) return *item;
    throw std::out_of_range("Unknown resource: " + name);
  }

  Pass& Device::ObtainPass(const std::string& name) const
  {
    for (const auto& item : passes) if (item->GetName() == name) return *item;
    throw std::out_of_range("Unknown pass: " + name);
  }

  Resource& Device::GetScreen() const
  {
    if (!screen) throw std::logic_error("Device has no screen");
    return *screen;
  }

  void Device::SetScreen(Resource& resource)
  {
    if (&resource.GetDevice() != this) throw std::invalid_argument("Screen belongs to another device");
    screen = &resource;
  }

  bool Device::DestroyResource(Resource& resource, std::source_location caller) noexcept
  {
    const auto* file = caller.file_name();
    const int line = static_cast<int>(caller.line());
    const auto* resource_name = resource.GetName().c_str();
    if (&resource.GetDevice() != this)
    {
      Logger::Write(Logger::Level::Error, file, line,
        "Cannot destroy resource '%s' on device '%s'. It belongs to another device '%s'.",
        resource_name, Usable::GetName().c_str(), resource.GetDevice().Usable::GetName().c_str());
      return false;
    }
    if (screen == &resource)
    {
      Logger::Write(Logger::Level::Error, file, line,
        "Cannot destroy resource '%s'. It is the active screen.", resource_name);
      return false;
    }
    const auto it = std::find_if(resources.begin(), resources.end(),
      [&](const auto& item) { return item.get() == &resource; });
    if (it == resources.end())
    {
      Logger::Write(Logger::Level::Error, file, line,
        "Cannot destroy resource '%s'. It is not registered on device '%s'.",
        resource_name, Usable::GetName().c_str());
      return false;
    }
    if (!resource.ValidateRelease(caller)) return false;
    resources.erase(it);
    return true;
  }

  Device::RegistrationGuard::RegistrationGuard(Device& device) noexcept
    : device(device)
    , previous_screen(device.screen)
    , pass_count(device.passes.size())
    , resource_count(device.resources.size())
    , exceptions(std::uncaught_exceptions())
  {
  }

  Device::RegistrationGuard::~RegistrationGuard() noexcept
  {
    if (std::uncaught_exceptions() <= exceptions) return;
    device.screen = previous_screen;
    while (device.passes.size() > pass_count) device.passes.pop_back();
    while (device.resources.size() > resource_count) device.resources.pop_back();
  }

  Device::Device(const std::string& name, const DeviceDesc& desc)
    : Usable(name)
    , display(desc.display)
    , window(desc.window)
    , ordinal(desc.ordinal)
    , debug(desc.debug)
    , path(desc.path)
    , extent_x(desc.extent_x)
    , extent_y(desc.extent_y)
  {
  }

  Device::~Device()
  {
  };
}
