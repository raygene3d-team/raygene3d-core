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


#include "vlk_device.h"
#include <stdexcept>
#include "vlk_fault.h"

namespace RayGene3D
{
  namespace
  {
    void CheckVulkan(VkResult result, const char* operation)
    {
      if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed (VkResult " + std::to_string(result) + ")");
    }

    template<class T, class Query>
    std::vector<T> EnumerateVulkan(const char* operation, Query query)
    {
      for (;;)
      {
        uint32_t count = 0;
        CheckVulkan(query(&count, nullptr), operation);
        if (!count) return {};
        std::vector<T> items(count);
        const auto result = query(&count, items.data());
        if (result == VK_INCOMPLETE) continue;
        CheckVulkan(result, operation);
        items.resize(count);
        return items;
      }
    }

    bool HasExtension(const std::vector<VkExtensionProperties>& extensions, const char* name)
    {
      return std::any_of(extensions.begin(), extensions.end(),
        [name](const auto& ext) { return std::strcmp(ext.extensionName, name) == 0; });
    }
  }

  void VLKDevice::CreateInstance()
  {
    uint32_t version = VK_API_VERSION_1_0;
    auto getVersion = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(
      vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceVersion"));
    if (getVersion) CheckVulkan(getVersion(&version), "vkEnumerateInstanceVersion");
    if (version < VK_API_VERSION_1_2)
      throw std::runtime_error("RayGene3D requires a Vulkan 1.2 or newer loader");

    const auto available = EnumerateVulkan<VkExtensionProperties>("vkEnumerateInstanceExtensionProperties",
      [](uint32_t* count, VkExtensionProperties* data) {
        return vkEnumerateInstanceExtensionProperties(nullptr, count, data);
      });
    std::vector<const char*> extensions = {
      VK_KHR_SURFACE_EXTENSION_NAME,
#ifdef __linux__
      VK_KHR_XLIB_SURFACE_EXTENSION_NAME,
#elif defined(_WIN32)
      VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
#elif defined(__APPLE__)
      VK_EXT_METAL_SURFACE_EXTENSION_NAME,
#endif
    };
    for (const auto* required : extensions)
      if (!HasExtension(available, required))
        throw std::runtime_error(std::string("Missing Vulkan instance extension: ") + required);

    const bool portability = HasExtension(available, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
    if (portability) extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);

    std::vector<const char*> layers;
    debug_utils_enabled = debug && HasExtension(available, VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (debug)
    {
      const auto available_layers = EnumerateVulkan<VkLayerProperties>(
        "vkEnumerateInstanceLayerProperties", vkEnumerateInstanceLayerProperties);
      if (std::any_of(available_layers.begin(), available_layers.end(), [](const auto& layer) {
        return std::strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0;
      }))
        layers.push_back("VK_LAYER_KHRONOS_validation");
      else
        BLAST_WARN("Vulkan validation layer unavailable, continuing without validation");

      if (debug_utils_enabled) extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
      else BLAST_WARN("VK_EXT_debug_utils unavailable, continuing without debug messages or labels");
    }

    VkApplicationInfo application{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
    application.pApplicationName = "RayGene Demo";
    application.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    application.pEngineName = "RayGene3D Framework";
    application.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    application.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo info{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    info.pApplicationInfo = &application;
    if (portability) info.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    info.enabledExtensionCount = uint32_t(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    info.enabledLayerCount = uint32_t(layers.size());
    info.ppEnabledLayerNames = layers.data();
    CheckVulkan(vkCreateInstance(&info, nullptr, &instance), "vkCreateInstance");
    BLAST_LOG("Vulkan instance: API 1.2, validation %s, debug utils %s, portability enumeration %s",
      layers.empty() ? "off" : "on", debug_utils_enabled ? "on" : "off", portability ? "on" : "off");
  }

  void VLKDevice::DestroyInstance()
  {
    if (instance)
    {
      vkDestroyInstance(instance, nullptr);
      instance = nullptr;
    }
  }

  void VLKDevice::CreatePool()
  {
    VkCommandPoolCreateInfo pool_info = {};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.queueFamilyIndex = family;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    BLAST_ASSERT(VK_SUCCESS == vkCreateCommandPool(device, &pool_info, nullptr, &command_pool));

    {
      VkCommandBufferAllocateInfo allocate_info = {};
      allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
      allocate_info.commandPool = command_pool;
      allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
      allocate_info.commandBufferCount = 1;
      BLAST_ASSERT(VK_SUCCESS == vkAllocateCommandBuffers(device, &allocate_info, &command_buffer));
    }

    {
      VkCommandBufferAllocateInfo allocate_info = {};
      allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
      allocate_info.commandPool = command_pool;
      allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
      allocate_info.commandBufferCount = 1;
      BLAST_ASSERT(VK_SUCCESS == vkAllocateCommandBuffers(device, &allocate_info, &present_command_buffer));
    }
  }

  void VLKDevice::DestroyPool()
  {
    if (device && command_pool)
    {
      vkDestroyCommandPool(device, command_pool, nullptr);
      command_pool = nullptr;
    }
  }

  void VLKDevice::CreateMessenger()
  {
    if (!debug_utils_enabled) return;

    const auto debug_fn = [](VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity, VkDebugUtilsMessageTypeFlagsEXT messageType,
      const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData) -> VkBool32 //VKAPI_ATTR VkBool32 VKAPI_CALL
    {
      const auto level = messageSeverity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ? Logger::Level::Error :
        messageSeverity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT ? Logger::Level::Warning : Logger::Level::Info;
      BLAST_LOG_LEVEL(level, "%s", pCallbackData->pMessage);

      return VK_FALSE;
    };

    VkDebugUtilsMessengerCreateInfoEXT createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    createInfo.pfnUserCallback = debug_fn;
    createInfo.pUserData = nullptr;

    auto vkCreateDebugUtilsMessengerEXT = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");
    if (!vkCreateDebugUtilsMessengerEXT ||
        vkCreateDebugUtilsMessengerEXT(instance, &createInfo, nullptr, &messenger) != VK_SUCCESS)
    {
      messenger = nullptr;
      BLAST_WARN("Vulkan debug messenger unavailable");
    }

    vkSetDebugUtilsObjectNameEXT = (PFN_vkSetDebugUtilsObjectNameEXT)vkGetInstanceProcAddr(instance, "vkSetDebugUtilsObjectNameEXT");
  }


  void VLKDevice::DestroyMessenger()
  {
    vkSetDebugUtilsObjectNameEXT = nullptr;
    if (!instance || !messenger) return;
    auto vkDestroyDebugUtilsMessengerEXT = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");
    if (vkDestroyDebugUtilsMessengerEXT)
      vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
    messenger = nullptr;
  }

  void VLKDevice::CreateSurface()
  {
#ifdef __linux__
    auto create_info = VkXlibSurfaceCreateInfoKHR{};
    create_info.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
    create_info.dpy = reinterpret_cast<Display*>(display);
    create_info.window = reinterpret_cast<Window>(window);
    create_info.flags = 0;
    CheckVulkan(vkCreateXlibSurfaceKHR(instance, &create_info, nullptr, &surface), "vkCreateXlibSurfaceKHR");
#elif _WIN32
    auto create_info = VkWin32SurfaceCreateInfoKHR{};
    create_info.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    create_info.hwnd = reinterpret_cast<HWND>(window);
    create_info.hinstance = reinterpret_cast<HINSTANCE>(display);
    create_info.flags = 0;
    CheckVulkan(vkCreateWin32SurfaceKHR(instance, &create_info, nullptr, &surface), "vkCreateWin32SurfaceKHR");
#elif __APPLE__
    auto create_info = VkMetalSurfaceCreateInfoEXT{};
    create_info.sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT;
    create_info.pLayer = reinterpret_cast<CAMetalLayer*>(window);
    CheckVulkan(vkCreateMetalSurfaceEXT(instance, &create_info, nullptr, &surface), "vkCreateMetalSurfaceEXT");
#endif
  }


  void VLKDevice::DestroySurface()
  {
    if (instance && surface)
    {
      vkDestroySurfaceKHR(instance, surface, nullptr);
      surface = nullptr;
    }
  }

  void VLKDevice::CreateDevice()
  {
    const auto adapters = EnumerateVulkan<VkPhysicalDevice>("vkEnumeratePhysicalDevices",
      [&](uint32_t* count, VkPhysicalDevice* data) {
        return vkEnumeratePhysicalDevices(instance, count, data);
      });
    if (adapters.empty()) throw std::runtime_error("Vulkan found no physical devices");
    if (ordinal >= adapters.size())
      throw std::out_of_range("Invalid Vulkan device_ordinal " + std::to_string(ordinal) +
        ". Valid range: 0.." + std::to_string(adapters.size() - 1));
    adapter = adapters[ordinal];

    VkPhysicalDeviceDriverProperties driver{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
    VkPhysicalDeviceProperties2 gpu{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
    vkGetPhysicalDeviceProperties(adapter, &properties);
    if (properties.apiVersion < VK_API_VERSION_1_2)
      throw std::runtime_error(std::string(properties.deviceName) + " does not support Vulkan 1.2");
    vkGetPhysicalDeviceMemoryProperties(adapter, &memory);

    const auto available = EnumerateVulkan<VkExtensionProperties>("vkEnumerateDeviceExtensionProperties",
      [&](uint32_t* count, VkExtensionProperties* data) {
        return vkEnumerateDeviceExtensionProperties(adapter, nullptr, count, data);
      });
    if (!HasExtension(available, VK_KHR_SWAPCHAIN_EXTENSION_NAME))
      throw std::runtime_error("Selected Vulkan device lacks VK_KHR_swapchain");
    std::vector<const char*> extensions{ VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    const bool subset = HasExtension(available, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);
    if (subset) extensions.push_back(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);

    // The renderer submits graphics, compute, transfers and presentation on one queue.
    // Graphics and compute queues implicitly support transfer operations.
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(adapter, &count, nullptr);
    std::vector<VkQueueFamilyProperties> queues(count);
    if (count) vkGetPhysicalDeviceQueueFamilyProperties(adapter, &count, queues.data());
    constexpr VkQueueFlags required = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    family = VK_QUEUE_FAMILY_IGNORED;
    for (uint32_t i = 0; i < count; ++i)
    {
      if (!queues[i].queueCount || (queues[i].queueFlags & required) != required) continue;
      VkBool32 present = VK_FALSE;
      CheckVulkan(vkGetPhysicalDeviceSurfaceSupportKHR(adapter, i, surface, &present),
        "vkGetPhysicalDeviceSurfaceSupportKHR");
      if (present)
      {
        family = i;
        break;
      }
    }
    if (family == VK_QUEUE_FAMILY_IGNORED)
      throw std::runtime_error(std::string(properties.deviceName) +
        " has no single queue family supporting graphics, compute and presentation to this window");

    // Query only advertised extension structures. Enable only features the renderer uses.
    const bool has_rt = allow_ray_tracing && HasExtension(available, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME) &&
      HasExtension(available, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
      HasExtension(available, VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME) &&
      HasExtension(available, VK_KHR_RAY_QUERY_EXTENSION_NAME);
    const bool has_mesh = allow_mesh_shaders && HasExtension(available, VK_EXT_MESH_SHADER_EXTENSION_NAME);
    VkPhysicalDeviceAccelerationStructureFeaturesKHR acceleration{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR };
    VkPhysicalDeviceRayQueryFeaturesKHR query{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
    VkPhysicalDeviceRayTracingPipelineFeaturesKHR tracing{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR };
    VkPhysicalDeviceMeshShaderFeaturesEXT mesh{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT };
    VkPhysicalDeviceVulkan12Features vk12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    VkPhysicalDeviceFeatures2 supported{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    supported.pNext = &vk12;
    if (has_rt)
    {
      vk12.pNext = &tracing;
      tracing.pNext = &query;
      query.pNext = &acceleration;
    }
    if (has_mesh)
    {
      mesh.pNext = vk12.pNext;
      vk12.pNext = &mesh;
    }
    vkGetPhysicalDeviceFeatures2(adapter, &supported);
    features = supported.features;
    if (!features.samplerAnisotropy || !features.robustBufferAccess || !features.imageCubeArray)
      throw std::runtime_error("Vulkan requires samplerAnisotropy, robustBufferAccess and imageCubeArray");

    // The current DXC tracing path also uses RayQueryKHR.
    ray_tracing_supported = has_rt && vk12.bufferDeviceAddress && acceleration.accelerationStructure &&
      tracing.rayTracingPipeline && query.rayQuery;
    ray_query_supported = ray_tracing_supported;
    mesh_shader_supported = has_mesh && mesh.meshShader && mesh.taskShader && vk12.storageBuffer8BitAccess;

    VkPhysicalDeviceFeatures2 enabled{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    enabled.features.samplerAnisotropy = VK_TRUE;
    enabled.features.robustBufferAccess = VK_TRUE;
    enabled.features.imageCubeArray = VK_TRUE;
    vk12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    enabled.pNext = &vk12;
    gpu.pNext = &driver;
    if (ray_tracing_supported)
    {
      extensions.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
      extensions.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
      extensions.push_back(VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME);
      extensions.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
      vk12.bufferDeviceAddress = VK_TRUE;
      acceleration = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR };
      acceleration.accelerationStructure = VK_TRUE;
      query.pNext = &acceleration;
      tracing = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR };
      tracing.rayTracingPipeline = VK_TRUE;
      tracing.pNext = &query;
      vk12.pNext = &tracing;
      ray_tracing_properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR;
      driver.pNext = &ray_tracing_properties;
    }
    if (mesh_shader_supported)
    {
      extensions.push_back(VK_EXT_MESH_SHADER_EXTENSION_NAME);
      vk12.storageBuffer8BitAccess = VK_TRUE;
      mesh = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT };
      mesh.meshShader = mesh.taskShader = VK_TRUE;
      mesh.pNext = vk12.pNext;
      vk12.pNext = &mesh;
      mesh_shader_properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_PROPERTIES_EXT;
      mesh_shader_properties.pNext = driver.pNext;
      driver.pNext = &mesh_shader_properties;
    }
    vkGetPhysicalDeviceProperties2(adapter, &gpu);
    mesh_shader_properties.pNext = nullptr;

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    queue_info.queueFamilyIndex = family;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = &priority;
    VkDeviceCreateInfo info{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    info.pNext = &enabled;
    info.pQueueCreateInfos = &queue_info;
    info.queueCreateInfoCount = 1;
    info.enabledExtensionCount = uint32_t(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    CheckVulkan(vkCreateDevice(adapter, &info, nullptr, &device), "vkCreateDevice");
    vkGetDeviceQueue(device, family, 0, &queue);

    name = std::string(properties.deviceName) + " (Vulkan API)";
    BLAST_LOG("Vulkan GPU [%u] %s (detected: %zu), device API %u.%u.%u", ordinal, properties.deviceName,
      adapters.size(), VK_API_VERSION_MAJOR(properties.apiVersion), VK_API_VERSION_MINOR(properties.apiVersion),
      VK_API_VERSION_PATCH(properties.apiVersion));
    BLAST_LOG("Driver: %s %s (version 0x%08x)", driver.driverName, driver.driverInfo, properties.driverVersion);
    for (uint32_t i = 0; i < memory.memoryHeapCount; ++i)
    {
      const auto& heap = memory.memoryHeaps[i];
      if (heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
        BLAST_LOG("Device-local heap %u: %llu MiB", i, static_cast<unsigned long long>(heap.size >> 20));
    }
    BLAST_LOG("Queue family %u: graphics, compute, transfer, presentation", family);
    BLAST_LOG("Enabled: ray tracing %s, ray queries %s, mesh/task shaders %s, portability subset %s",
      ray_tracing_supported ? "on" : "off", ray_query_supported ? "on" : "off",
      mesh_shader_supported ? "on" : "off", subset ? "on" : "off");
  }



  void VLKDevice::DestroyDevice()
  {
    if (device)
    {
      vkDestroyDevice(device, nullptr);
      device = nullptr;

      queue = nullptr;
      family = -1;
    }
  }

  bool VLKDevice::CreateSwapchain()
  {
    VkSurfaceCapabilitiesKHR caps{};
    CheckVulkan(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(adapter, surface, &caps),
      "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
      throw std::runtime_error("The Vulkan surface cannot receive backbuffer copies");

    const auto formats = EnumerateVulkan<VkSurfaceFormatKHR>("vkGetPhysicalDeviceSurfaceFormatsKHR",
      [&](uint32_t* count, VkSurfaceFormatKHR* data) {
        return vkGetPhysicalDeviceSurfaceFormatsKHR(adapter, surface, count, data);
      });
    const auto modes = EnumerateVulkan<VkPresentModeKHR>("vkGetPhysicalDeviceSurfacePresentModesKHR",
      [&](uint32_t* count, VkPresentModeKHR* data) {
        return vkGetPhysicalDeviceSurfacePresentModesKHR(adapter, surface, count, data);
      });

    VkSwapchainCreateInfoKHR info{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    info.surface = surface;
    info.minImageCount = std::max(3u, caps.minImageCount);
    if (caps.maxImageCount) info.minImageCount = std::min(info.minImageCount, caps.maxImageCount);
    // The renderer copies BGRA bytes directly, without a color conversion pass.
    for (auto preferred : { VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB })
    {
      if (std::any_of(formats.begin(), formats.end(), [preferred](const auto& f) {
        return f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
          (f.format == preferred || f.format == VK_FORMAT_UNDEFINED);
      }))
      {
        info.imageFormat = preferred;
        break;
      }
    }
    if (info.imageFormat == VK_FORMAT_UNDEFINED)
      throw std::runtime_error("Vulkan surface lacks a compatible BGRA8 format with sRGB color space");
    info.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    info.imageExtent = caps.currentExtent;
    if (info.imageExtent.width == UINT32_MAX)
    {
      info.imageExtent.width = std::clamp(extent_x, caps.minImageExtent.width, caps.maxImageExtent.width);
      info.imageExtent.height = std::clamp(extent_y, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (!info.imageExtent.width || !info.imageExtent.height)
      return false;
    extent_x = info.imageExtent.width;
    extent_y = info.imageExtent.height;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform = caps.currentTransform;
    for (auto alpha : { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
      VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR })
    {
      if (caps.supportedCompositeAlpha & alpha)
      {
        info.compositeAlpha = alpha;
        break;
      }
    }
    info.presentMode = std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_IMMEDIATE_KHR) != modes.end()
      ? VK_PRESENT_MODE_IMMEDIATE_KHR : VK_PRESENT_MODE_FIFO_KHR;
    info.clipped = VK_TRUE;
    info.oldSwapchain = swapchain;
    VkSwapchainKHR replacement{};
    const auto result = vkCreateSwapchainKHR(device, &info, nullptr, &replacement);
    if (result == VK_ERROR_DEVICE_LOST) DeviceLost("vkCreateSwapchainKHR");
    CheckVulkan(result, "vkCreateSwapchainKHR");
    DestroySwapchain();
    swapchain = replacement;
    images = EnumerateVulkan<VkImage>("vkGetSwapchainImagesKHR", [&](uint32_t* count, VkImage* data) {
      return vkGetSwapchainImagesKHR(device, swapchain, count, data);
    });
    if (images.empty()) throw std::runtime_error("Vulkan swapchain returned no images");
    BLAST_LOG("Swapchain: %ux%u, %zu images, BGRA8 %s, %s", extent_x, extent_y, images.size(),
      info.imageFormat == VK_FORMAT_B8G8R8A8_UNORM ? "UNORM" : "sRGB",
      info.presentMode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "immediate" : "FIFO");
    return true;
  }

  void VLKDevice::DeviceLost(const char* operation) const
  {
    device_lost = true;
    throw std::runtime_error(std::string(operation) + " failed (VK_ERROR_DEVICE_LOST, VkResult -4). Restart the application.");
  }

  bool VLKDevice::PrepareFrame(uint32_t width, uint32_t height)
  {
    if (device_lost) throw std::runtime_error("Cannot render after VK_ERROR_DEVICE_LOST");
    if (!width || !height) return false;
    if (!recreate_swapchain && width == extent_x && height == extent_y) return true;

    auto idle = vkDeviceWaitIdle(device);
#ifdef RAYGENE_VULKAN_FAULT_TESTS
    SimulateDeviceLoss(idle, device, presented_frames, "vkDeviceWaitIdle-resize");
#endif
    if (idle == VK_ERROR_DEVICE_LOST) DeviceLost("vkDeviceWaitIdle-resize");
    BLAST_ASSERT(idle == VK_SUCCESS);
    recreate_swapchain = true;
    extent_x = width;
    extent_y = height;
    if (!CreateSwapchain()) return false;
    // A failed present may leave the previous synchronization objects signaled.
    DestroyFence();
    CreateFence();
    recreate_swapchain = false;
    return true;
  }

  void VLKDevice::DestroySwapchain()
  {
    if (device && swapchain)
    {
      vkDestroySwapchainKHR(device, swapchain, nullptr);
      swapchain = nullptr;
    }
  }


  void VLKDevice::Initialize()
  {
    CreateInstance();
    CreateMessenger();
    CreateSurface();
    CreateDevice();
    if (!CreateSwapchain()) throw std::runtime_error("Vulkan surface has zero drawable extent");
    CreatePool();
    CreateFence();
    CreateStaging();
    CreateScratch();
  }

  void VLKDevice::Use()
  {
    if (device_lost) throw std::runtime_error("Cannot render after VK_ERROR_DEVICE_LOST");
    auto src_image = reinterpret_cast<VLKResource*>(screen.get())->GetImage();
    {
      {
        auto begin_info = VkCommandBufferBeginInfo{};
        begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin_info.flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
        begin_info.pInheritanceInfo = nullptr;
        BLAST_ASSERT(VK_SUCCESS == vkBeginCommandBuffer(command_buffer, &begin_info));

        // Initialize newly allocated storage images once, before any pass can bind them.
        if (!initial_storage_layouts.empty())
        {
          vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr,
            uint32_t(initial_storage_layouts.size()), initial_storage_layouts.data());
          initial_storage_layouts.clear();
        }

        for (auto& pass : passes)
        {
          pass->Use();
        }

        BLAST_ASSERT(VK_SUCCESS == vkEndCommandBuffer(command_buffer));
      }

      {
        BLAST_ASSERT(VK_SUCCESS == vkResetFences(device, 1, &fence));

        std::vector<VkSemaphore> waits;
        std::vector<VkPipelineStageFlags> stages;
        std::vector<VkSemaphore> signals;

        VkSubmitInfo submit_info = {};
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit_info.waitSemaphoreCount = uint32_t(waits.size());
        submit_info.pWaitSemaphores = waits.data();
        submit_info.pWaitDstStageMask = stages.data();
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &command_buffer;
        submit_info.signalSemaphoreCount = uint32_t(signals.size());
        submit_info.pSignalSemaphores = signals.data();
        auto submitted = vkQueueSubmit(queue, 1, &submit_info, fence);
#ifdef RAYGENE_VULKAN_FAULT_TESTS
        SimulateDeviceLoss(submitted, device, presented_frames, "vkQueueSubmit-render");
#endif
        if (submitted == VK_ERROR_DEVICE_LOST) DeviceLost("vkQueueSubmit-render");
        BLAST_ASSERT(submitted == VK_SUCCESS);

        auto waited = vkWaitForFences(device, 1, &fence, true, UINT64_MAX);
#ifdef RAYGENE_VULKAN_FAULT_TESTS
        SimulateDeviceLoss(waited, device, presented_frames, "vkWaitForFences-render");
#endif
        if (waited == VK_ERROR_DEVICE_LOST) DeviceLost("vkWaitForFences-render");
        BLAST_ASSERT(waited == VK_SUCCESS);
      }
    }


    {
      uint32_t image_index = 0;
      auto acquired = vkAcquireNextImageKHR(device, swapchain, UINT64_MAX,
        imageAvailableSemaphore, VK_NULL_HANDLE, &image_index);
#ifdef RAYGENE_VULKAN_FAULT_TESTS
      SimulateDeviceLoss(acquired, device, presented_frames, "vkAcquireNextImageKHR");
#endif
      if (acquired == VK_ERROR_DEVICE_LOST) DeviceLost("vkAcquireNextImageKHR");
      if (acquired == VK_ERROR_OUT_OF_DATE_KHR)
      {
        recreate_swapchain = true;
        return;
      }
      if (acquired == VK_SUBOPTIMAL_KHR) recreate_swapchain = true;
      else CheckVulkan(acquired, "vkAcquireNextImageKHR");

      auto dst_image = images.at(image_index);

      VkCommandBufferBeginInfo begin_info = {};
      begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
      begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
      begin_info.pInheritanceInfo = nullptr;
      BLAST_ASSERT(VK_SUCCESS == vkBeginCommandBuffer(present_command_buffer, &begin_info));

      {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = dst_image;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(present_command_buffer,
          VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0,
          0, nullptr,
          0, nullptr,
          1, &barrier);
      }

      {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = src_image;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(present_command_buffer,
          VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0,
          0, nullptr,
          0, nullptr,
          1, &barrier);
      }

      VkImageCopy copy = {};
      copy.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
      copy.srcOffset = { 0, 0, 0 };
      copy.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
      copy.dstOffset = { 0, 0, 0 };
      copy.extent = { extent_x, extent_y, 1 };
      vkCmdCopyImage(present_command_buffer,
        src_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        dst_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1, &copy);

      {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = 0;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = dst_image;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(present_command_buffer,
          VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0,
          0, nullptr,
          0, nullptr,
          1, &barrier);
      }

      {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.dstAccessMask = 0;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = src_image;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(present_command_buffer,
          VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0,
          0, nullptr,
          0, nullptr,
          1, &barrier);
      }

      BLAST_ASSERT(VK_SUCCESS == vkEndCommandBuffer(present_command_buffer));


      VkSubmitInfo submitInfo = {};
      submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
      VkSemaphore waitSemaphores[] = { imageAvailableSemaphore };
      VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_TRANSFER_BIT };
      submitInfo.waitSemaphoreCount = 1;
      submitInfo.pWaitSemaphores = waitSemaphores;
      submitInfo.pWaitDstStageMask = waitStages;
      submitInfo.commandBufferCount = 1;
      submitInfo.pCommandBuffers = &present_command_buffer;
      VkSemaphore signalSemaphores[] = { renderFinishedSemaphore };
      submitInfo.signalSemaphoreCount = 1;
      submitInfo.pSignalSemaphores = signalSemaphores;
      auto submitted = vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
#ifdef RAYGENE_VULKAN_FAULT_TESTS
      SimulateDeviceLoss(submitted, device, presented_frames, "vkQueueSubmit-present");
#endif
      if (submitted == VK_ERROR_DEVICE_LOST) DeviceLost("vkQueueSubmit-present");
      BLAST_ASSERT(submitted == VK_SUCCESS);

      VkPresentInfoKHR presentInfo = {};
      presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
      presentInfo.waitSemaphoreCount = 1;
      presentInfo.pWaitSemaphores = signalSemaphores;
      VkSwapchainKHR swapchains[] = { swapchain };
      presentInfo.swapchainCount = 1;
      presentInfo.pSwapchains = swapchains;
      presentInfo.pImageIndices = &image_index;
      presentInfo.pResults = nullptr;
      auto presented = vkQueuePresentKHR(queue, &presentInfo);
#ifdef RAYGENE_VULKAN_FAULT_TESTS
      SimulateDeviceLoss(presented, device, presented_frames, "vkQueuePresentKHR");
#endif
      if (presented == VK_ERROR_DEVICE_LOST) DeviceLost("vkQueuePresentKHR");
      if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR)
        recreate_swapchain = true;
      else
        CheckVulkan(presented, "vkQueuePresentKHR");
      if (presented != VK_ERROR_OUT_OF_DATE_KHR) ++presented_frames;
    }
  }

  void VLKDevice::CreateFence()
  {
    VkSemaphoreCreateInfo semaphoreInfo = {};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    BLAST_ASSERT(VK_SUCCESS == vkCreateSemaphore(device, &semaphoreInfo, nullptr, &imageAvailableSemaphore));
    BLAST_ASSERT(VK_SUCCESS == vkCreateSemaphore(device, &semaphoreInfo, nullptr, &renderFinishedSemaphore));

    VkFenceCreateInfo create_info = {};
    create_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    create_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    BLAST_ASSERT(VK_SUCCESS == vkCreateFence(device, &create_info, nullptr, &fence));
  }


  void VLKDevice::DestroyFence()
  {
    if (device && imageAvailableSemaphore)
    { 
      vkDestroySemaphore(device, imageAvailableSemaphore, nullptr); 
      imageAvailableSemaphore = nullptr;
    }

    if (device && renderFinishedSemaphore)
    {
      vkDestroySemaphore(device, renderFinishedSemaphore, nullptr);
      renderFinishedSemaphore = nullptr;
    }

    if (fence)
    {
      vkDestroyFence(device, fence, nullptr);
      fence = nullptr;
    }
  }


  void VLKDevice::CreateStaging()
  {
    const auto size = staging_size;
    const auto usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    staging_buffer = CreateBuffer("device_staging_buffer", size, usage);
    const auto requirements = GetRequirements(staging_buffer);
    const auto property = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const auto index = GetMemoryIndex(property, requirements.memoryTypeBits);
    staging_memory = AllocateMemory(requirements.size, index, false);

    BLAST_ASSERT(VK_SUCCESS == vkBindBufferMemory(device, staging_buffer, staging_memory, 0));
  }


  void VLKDevice::DestroyStaging()
  {
    if (staging_buffer)
    {
      vkDestroyBuffer(device, staging_buffer, nullptr);
      staging_buffer = nullptr;
    }

    if (staging_memory)
    {
      vkFreeMemory(device, staging_memory, nullptr);
      staging_memory = nullptr;
    }
  }


  void VLKDevice::CreateScratch()
  {
    if (!ray_tracing_supported) return;

    const auto size = scratch_size;
    const auto usage = VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    scratch_buffer = CreateBuffer("device_scratch_buffer", size, usage);
    const auto requirements = GetRequirements(scratch_buffer);
    const auto property = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    const auto index = GetMemoryIndex(property, requirements.memoryTypeBits);
    scratch_memory = AllocateMemory(requirements.size, index, true);

    BLAST_ASSERT(VK_SUCCESS == vkBindBufferMemory(device, scratch_buffer, scratch_memory, 0));

    scratch_address = GetAddress(scratch_buffer);
  }



  void VLKDevice::DestroyScratch()
  {
    if (!ray_tracing_supported) return;

    if (scratch_buffer)
    {
      vkDestroyBuffer(device, scratch_buffer, nullptr);
      scratch_buffer = nullptr;
    }

    if (scratch_memory)
    {
      vkFreeMemory(device, scratch_memory, nullptr);
      scratch_memory = nullptr;
    }
  }

  uint32_t VLKDevice::GetMemoryIndex(VkMemoryPropertyFlags flags, uint32_t bits) const
  {
    for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
    {
      if (((bits >> i) & 1) == 1 && (memory.memoryTypes[i].propertyFlags & flags) == flags) return i;
    }
    return memory.memoryTypeCount;
  }

  VkDeviceAddress VLKDevice::GetAddress(VkBuffer buffer) const
  {
    if (!buffer) return 0ULL;

    VkBufferDeviceAddressInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    info.buffer = buffer;
    return vkGetBufferDeviceAddress(device, &info);
  };

  VkBuffer VLKDevice::CreateBuffer(const char* name, VkDeviceSize size, VkBufferUsageFlags usage, VkBufferCreateFlags flags) const
  {
    VkBuffer buffer{ nullptr };

    VkBufferCreateInfo info{};
    info.sType                  = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size                   = size;
    info.usage                  = usage;
    info.flags                  = flags;
    info.sharingMode            = VK_SHARING_MODE_EXCLUSIVE;
    info.queueFamilyIndexCount  = 0;
    info.pQueueFamilyIndices    = nullptr;

    BLAST_ASSERT(VK_SUCCESS == vkCreateBuffer(device, &info, nullptr, &buffer));

    VkDebugUtilsObjectNameInfoEXT name_info{};
    name_info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
    name_info.objectType = VK_OBJECT_TYPE_BUFFER; // or VK_OBJECT_TYPE_IMAGE, VK_OBJECT_TYPE_IMAGE_VIEW, etc.
    name_info.objectHandle = reinterpret_cast<uint64_t>(buffer);
    name_info.pObjectName = name;

    if (vkSetDebugUtilsObjectNameEXT) vkSetDebugUtilsObjectNameEXT(device, &name_info);

    return buffer;
  };

  VkImage VLKDevice::CreateImage(const char* name, VkImageType type, VkFormat format, VkExtent3D extent,
    uint32_t mipmaps, uint32_t layers, VkImageUsageFlags usage, VkImageCreateFlags flags) const
  {
    VkImage image{ nullptr };

    VkImageCreateInfo info{};
    info.sType                  = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.flags                  = flags;
    info.imageType              = type;
    info.format                 = format;
    info.extent                 = extent;
    info.mipLevels              = mipmaps;
    info.arrayLayers            = layers;
    info.samples                = VK_SAMPLE_COUNT_1_BIT;
    info.tiling                 = VK_IMAGE_TILING_OPTIMAL;
    info.usage                  = usage;
    info.sharingMode            = VK_SHARING_MODE_EXCLUSIVE;
    info.queueFamilyIndexCount  = 0;
    info.pQueueFamilyIndices    = nullptr;
    info.initialLayout          = VK_IMAGE_LAYOUT_UNDEFINED; //properties.empty() ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_PREINITIALIZED;
    BLAST_ASSERT(VK_SUCCESS == vkCreateImage(device, &info, nullptr, &image));

    VkDebugUtilsObjectNameInfoEXT name_info{};
    name_info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
    name_info.objectType = VK_OBJECT_TYPE_IMAGE; //VK_OBJECT_TYPE_BUFFER, VK_OBJECT_TYPE_IMAGE_VIEW, etc.
    name_info.objectHandle = reinterpret_cast<uint64_t>(image);
    name_info.pObjectName = name;

    if (vkSetDebugUtilsObjectNameEXT) vkSetDebugUtilsObjectNameEXT(device, &name_info);

    return image;
  };

  VkMemoryRequirements VLKDevice::GetRequirements(VkBuffer buffer) const
  {
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device, buffer, &requirements);

    return requirements;
  };

  VkMemoryRequirements VLKDevice::GetRequirements(VkImage image) const
  {
    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device, image, &requirements);

    return requirements;
  };

  VkDeviceMemory VLKDevice::AllocateMemory(VkDeviceSize size, uint32_t index, bool addressable, const char* owner) const
  {
    VkDeviceMemory memory{ nullptr };

    VkMemoryAllocateFlagsInfo flags_info{};
    flags_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
    flags_info.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;

    VkMemoryAllocateInfo info{};
    info.sType             = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    info.pNext             = addressable ? &flags_info : nullptr;
    info.allocationSize    = size;
    info.memoryTypeIndex   = index;
    const auto result = VulkanCreationResult(owner, [&] {
      return vkAllocateMemory(device, &info, nullptr, &memory);
    });
    if (result == VK_ERROR_DEVICE_LOST) DeviceLost("vkAllocateMemory");
    if (result != VK_SUCCESS)
      throw std::runtime_error(std::string("vkAllocateMemory failed for ") + (owner ? owner : "internal buffer") +
        " (VkResult " + std::to_string(result) +
        ", bytes " + std::to_string(size) + ", memory type " + std::to_string(index) + ")");

    return memory;
  };

  //void* VLKDevice::MapMemory(VkDeviceMemory memory) const
  //{
  //  void* mapped{ nullptr };

  //  BLAST_ASSERT(VK_SUCCESS == vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, &mapped));
  //  
  //  return mapped;
  //}

  //void VLKDevice::UnmapMemory(VkDeviceMemory memory) const
  //{
  //  vkUnmapMemory(device, memory);
  //}

  void VLKDevice::Discard()
  {
    if (device)
    {
      if (device_lost)
      {
        BLAST_WARN("Skipping vkDeviceWaitIdle after device loss");
      }
      else
      {
        const auto result = vkDeviceWaitIdle(device);
        if (result != VK_SUCCESS)
          BLAST_ERROR("vkDeviceWaitIdle during shutdown failed (%sVkResult %d)",
            result == VK_ERROR_DEVICE_LOST ? "VK_ERROR_DEVICE_LOST, " : "", int(result));
      }
    }

    // The base Device lists otherwise outlive VkDevice. Explicitly discard
    // children as other owners may retain shared pointers during unwinding.
    for (const auto& pass : passes) pass->Discard();
    passes.clear();
    if (screen) screen->Discard();
    screen.reset();
    for (const auto& resource : resources) resource->Discard();
    resources.clear();

    DestroyScratch();
    DestroyStaging();
    DestroyFence();
    DestroyPool();
    DestroySwapchain();
    DestroySurface();
    DestroyDevice();
    DestroyMessenger();
    DestroyInstance();
  }

  VLKDevice::VLKDevice(const std::string& name) 
    : Device(name)
  {
  }

  VLKDevice::~VLKDevice()
  {
    Discard();
  }
}
