#pragma once

#include <cstdlib>
#include <string>
#include <string_view>

namespace RayGene3D
{
#ifdef RAYGENE_VULKAN_FAULT_TESTS
  inline void SimulateDeviceLoss(VkResult& result, VkDevice device, uint64_t presented_frames, const char* operation)
  {
    // Exercise frame failures only after presentation is working. Uploads can
    // also fail during startup. Retire real work before simulating a lost GPU.
    static const std::string fault = [] {
      const auto* value = std::getenv("RAYGENE_VULKAN_FAIL_AT");
      return std::string(value ? value : "");
    }();
    if (result == VK_SUCCESS && fault.starts_with("loss-") &&
        std::string_view(fault).substr(5) == operation &&
        (presented_frames >= 2 || std::string_view(operation) == "vkQueueWaitIdle-upload"))
    {
      result = vkDeviceWaitIdle(device);
      if (result == VK_SUCCESS)
      {
        BLAST_LOG("Simulating VK_ERROR_DEVICE_LOST at %s", operation);
        result = VK_ERROR_DEVICE_LOST;
      }
    }
  }
#endif

  // Only test builds can substitute an error for a driver call. The caller
  // still checks the result and unwinds via the normal production path.
  template<class Create>
  VkResult VulkanCreationResult(const char* name, Create create)
  {
#ifdef RAYGENE_VULKAN_FAULT_TESTS
    const auto* target = std::getenv("RAYGENE_VULKAN_FAIL_AT");
    if (target && name && std::string_view(target) == name)
    {
      BLAST_LOG("Simulating VK_ERROR_OUT_OF_DEVICE_MEMORY at %s", name);
      return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
#endif
    return create();
  }
}
