set(NAME raygene3d)
set(available VULKAN)
if(WIN32)
  list(APPEND available DX11 DX12)
elseif(APPLE)
  list(APPEND available METAL)
endif()

set(RAYGENE_BACKENDS "${available}" CACHE STRING "Graphics backends, separated by semicolons")
if(NOT RAYGENE_BACKENDS)
  message(FATAL_ERROR "Select at least one backend from ${available}")
endif()
foreach(api IN LISTS RAYGENE_BACKENDS)
  if(NOT api IN_LIST available)
    message(FATAL_ERROR "Unsupported backend '${api}' for ${CMAKE_SYSTEM_NAME}. Choose from ${available}")
  endif()
endforeach()

add_library(${NAME}-core STATIC core.cpp core.h)
target_include_directories(${NAME}-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../3rdparty")

# Each backend implements the same seven core interfaces.
function(add_core_sources group prefix extension)
  foreach(part IN ITEMS batch config device factory pass resource view)
    set(file core/${prefix}${part})
    target_sources(${NAME}-core PRIVATE ${file}.h ${file}.${extension})
    if(extension STREQUAL "cpp")
      set_source_files_properties(${file}.cpp PROPERTIES UNITY_GROUP ${group})
    endif()
  endforeach()
endfunction()

add_core_sources(core "" cpp)
if(VULKAN IN_LIST RAYGENE_BACKENDS)
  add_core_sources(vlk vlk/vlk_ cpp)
  target_sources(${NAME}-core PRIVATE core/vlk/vlk_common.h core/vlk/vlk_common.cpp core/vlk/vlk_spirv.h)
endif()
if(DX11 IN_LIST RAYGENE_BACKENDS)
  add_core_sources(d11 d11/d11_ cpp)
endif()
if(DX12 IN_LIST RAYGENE_BACKENDS)
  add_core_sources(d12 d12/d12_ cpp)
  target_sources(${NAME}-core PRIVATE core/d12/d12_descriptor.h)
endif()
if(METAL IN_LIST RAYGENE_BACKENDS)
  add_core_sources(mtl mtl/mtl_ mm)
  target_compile_options(${NAME}-core PRIVATE
    $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>
    $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc-exceptions>)
  option(RAYGENE_MSL_LEGACY_SHADERC "Use shaderc instead of DXC for Metal shader translation" OFF)
  if(NOT RAYGENE_MSL_LEGACY_SHADERC)
    target_sources(${NAME}-core PRIVATE core/mtl/mtl_dxil.h core/mtl/mtl_dxil.mm)
  endif()
endif()

get_target_property(sources ${NAME}-core SOURCES)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${sources})

foreach(backend IN LISTS RAYGENE_BACKENDS)
  target_compile_definitions(${NAME}-core PRIVATE RAYGENE_ENABLE_${backend}=1)
endforeach()

if(VULKAN IN_LIST RAYGENE_BACKENDS)
  find_package(Vulkan REQUIRED COMPONENTS dxc GLOBAL)
  if(NOT TARGET Vulkan::dxc_lib)
    message(FATAL_ERROR "The Vulkan SDK must include the DXC library (dxcompiler).")
  endif()
  if(WIN32)
    set_property(TARGET Vulkan::dxc_lib PROPERTY MAP_IMPORTED_CONFIG_DEBUG Release)
    set(RAYGENE_DXC_LIBRARY "${Vulkan_dxc_LIBRARY}" PARENT_SCOPE)
  endif()
  target_link_libraries(${NAME}-core PRIVATE Vulkan::Vulkan Vulkan::dxc_lib)
elseif(DX12 IN_LIST RAYGENE_BACKENDS OR (METAL IN_LIST RAYGENE_BACKENDS AND NOT RAYGENE_MSL_LEGACY_SHADERC))
  # DXC can be installed separately from the Vulkan loader.
  find_path(RAYGENE_DXC_INCLUDE_DIR dxc/dxcapi.h HINTS "$ENV{VULKAN_SDK}/include" REQUIRED)
  find_library(RAYGENE_DXC_STANDALONE_LIBRARY dxcompiler HINTS "$ENV{VULKAN_SDK}/lib" REQUIRED)
  target_include_directories(${NAME}-core PRIVATE "${RAYGENE_DXC_INCLUDE_DIR}")
  target_link_libraries(${NAME}-core PRIVATE "${RAYGENE_DXC_STANDALONE_LIBRARY}")
  set(RAYGENE_DXC_LIBRARY "${RAYGENE_DXC_STANDALONE_LIBRARY}" PARENT_SCOPE)
endif()

if(METAL IN_LIST RAYGENE_BACKENDS)
  if(RAYGENE_MSL_LEGACY_SHADERC)
    target_compile_definitions(${NAME}-core PRIVATE RAYGENE_MSL_LEGACY_SHADERC=1)
    find_path(SHADERC_INCLUDE_DIR shaderc/shaderc.hpp HINTS "$ENV{VULKAN_SDK}/include" REQUIRED)
    find_library(SHADERC_LIBRARY shaderc_combined HINTS "$ENV{VULKAN_SDK}/lib" REQUIRED)
    target_include_directories(${NAME}-core PRIVATE "${SHADERC_INCLUDE_DIR}")
    target_link_libraries(${NAME}-core PRIVATE "${SHADERC_LIBRARY}")
  endif()

  # Some SDKs ship SPIRV-Cross archives without CMake package files.
  find_path(SPIRV_CROSS_INCLUDE_DIR spirv_cross/spirv_msl.hpp
    HINTS "$ENV{VULKAN_SDK}/include" REQUIRED)
  get_filename_component(spirv_cross_prefix "${SPIRV_CROSS_INCLUDE_DIR}" DIRECTORY)
  target_include_directories(${NAME}-core PRIVATE "${SPIRV_CROSS_INCLUDE_DIR}")
  # Static link order follows the MSL -> GLSL -> core dependencies.
  foreach(component IN ITEMS msl glsl core)
    find_library(SPIRV_CROSS_${component}_LIBRARY NAMES spirv-cross-${component}
      HINTS "${spirv_cross_prefix}/lib" REQUIRED)
    target_link_libraries(${NAME}-core PRIVATE "${SPIRV_CROSS_${component}_LIBRARY}")
  endforeach()

  target_link_libraries(${NAME}-core PRIVATE
    "$<LINK_LIBRARY:FRAMEWORK,Metal>"
    "$<LINK_LIBRARY:FRAMEWORK,QuartzCore>"
    "$<LINK_LIBRARY:FRAMEWORK,Foundation>"
  )
endif()
