# Vulkan SDK (Vulkan, shaderc): located by find_package.
find_package(Vulkan REQUIRED COMPONENTS shaderc_combined)

set(NAME raygene3d)

set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/core)
set(CORE_SOURCE
  ${CORE_DIR}/batch.h
  ${CORE_DIR}/batch.cpp
  ${CORE_DIR}/config.h
  ${CORE_DIR}/config.cpp
  ${CORE_DIR}/device.h
  ${CORE_DIR}/device.cpp
  ${CORE_DIR}/factory.h
  ${CORE_DIR}/factory.cpp
  ${CORE_DIR}/pass.h
  ${CORE_DIR}/pass.cpp
  ${CORE_DIR}/resource.h
  ${CORE_DIR}/resource.cpp
  ${CORE_DIR}/view.h
  ${CORE_DIR}/view.cpp
)
set(CORE_D11_DIR ${CORE_DIR}/d11)
set(CORE_D11_SOURCE
  ${CORE_D11_DIR}/d11_batch.h
  ${CORE_D11_DIR}/d11_batch.cpp
  ${CORE_D11_DIR}/d11_config.h
  ${CORE_D11_DIR}/d11_config.cpp
  ${CORE_D11_DIR}/d11_device.h
  ${CORE_D11_DIR}/d11_device.cpp
  ${CORE_D11_DIR}/d11_factory.h
  ${CORE_D11_DIR}/d11_factory.cpp
  ${CORE_D11_DIR}/d11_pass.h
  ${CORE_D11_DIR}/d11_pass.cpp
  ${CORE_D11_DIR}/d11_resource.h
  ${CORE_D11_DIR}/d11_resource.cpp
  ${CORE_D11_DIR}/d11_view.h
  ${CORE_D11_DIR}/d11_view.cpp
)
set(CORE_D12_DIR ${CORE_DIR}/d12)
set(CORE_D12_SOURCE
  ${CORE_D12_DIR}/d12_batch.h
  ${CORE_D12_DIR}/d12_batch.cpp
  ${CORE_D12_DIR}/d12_config.h
  ${CORE_D12_DIR}/d12_config.cpp
  ${CORE_D12_DIR}/d12_device.h
  ${CORE_D12_DIR}/d12_device.cpp
  ${CORE_D12_DIR}/d12_factory.h
  ${CORE_D12_DIR}/d12_factory.cpp
  ${CORE_D12_DIR}/d12_pass.h
  ${CORE_D12_DIR}/d12_pass.cpp
  ${CORE_D12_DIR}/d12_resource.h
  ${CORE_D12_DIR}/d12_resource.cpp
  ${CORE_D12_DIR}/d12_view.h
  ${CORE_D12_DIR}/d12_view.cpp
)
set(CORE_MTL_DIR ${CORE_DIR}/mtl)
set(CORE_MTL_SOURCE
  ${CORE_MTL_DIR}/mtl_batch.h
  ${CORE_MTL_DIR}/mtl_batch.mm
  ${CORE_MTL_DIR}/mtl_config.h
  ${CORE_MTL_DIR}/mtl_config.mm
  ${CORE_MTL_DIR}/mtl_device.h
  ${CORE_MTL_DIR}/mtl_device.mm
  ${CORE_MTL_DIR}/mtl_factory.h
  ${CORE_MTL_DIR}/mtl_factory.mm
  ${CORE_MTL_DIR}/mtl_dxil.h
  ${CORE_MTL_DIR}/mtl_dxil.mm
  ${CORE_MTL_DIR}/mtl_pass.h
  ${CORE_MTL_DIR}/mtl_pass.mm
  ${CORE_MTL_DIR}/mtl_resource.h
  ${CORE_MTL_DIR}/mtl_resource.mm
  ${CORE_MTL_DIR}/mtl_view.h
  ${CORE_MTL_DIR}/mtl_view.mm
)
set(CORE_VLK_DIR ${CORE_DIR}/vlk)
set(CORE_VLK_SOURCE
  ${CORE_VLK_DIR}/vlk_batch.h
  ${CORE_VLK_DIR}/vlk_batch.cpp
  ${CORE_VLK_DIR}/vlk_config.h
  ${CORE_VLK_DIR}/vlk_config.cpp
  ${CORE_VLK_DIR}/vlk_device.h
  ${CORE_VLK_DIR}/vlk_device.cpp
  ${CORE_VLK_DIR}/vlk_factory.h
  ${CORE_VLK_DIR}/vlk_factory.cpp
  ${CORE_VLK_DIR}/vlk_pass.h
  ${CORE_VLK_DIR}/vlk_pass.cpp
  ${CORE_VLK_DIR}/vlk_resource.h
  ${CORE_VLK_DIR}/vlk_resource.cpp
  ${CORE_VLK_DIR}/vlk_view.h
  ${CORE_VLK_DIR}/vlk_view.cpp
)

IF(WIN32)
set(SOURCE core.h core.cpp
	${CORE_SOURCE}
	${CORE_D11_SOURCE}
	${CORE_D12_SOURCE}
	${CORE_VLK_SOURCE}
)
ELSEIF(APPLE)
set(SOURCE core.h core.cpp
	${CORE_SOURCE}
	${CORE_MTL_SOURCE}
	${CORE_VLK_SOURCE}
)
ELSE(WIN32)
set(SOURCE core.h core.cpp
	${CORE_SOURCE}
	${CORE_VLK_SOURCE}
)
ENDIF(WIN32)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCE})

add_library(${NAME}-core STATIC ${SOURCE})

target_include_directories(${NAME}-core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/../3rdparty
)

target_link_libraries(${NAME}-core PUBLIC
  Vulkan::Vulkan
)


# Metal backend (Apple only): Objective-C++ (.mm) sources and SPIRV-Cross MSL translation.
if(APPLE)
  # spirv_cross/... and dxc/... headers come from the Vulkan SDK include directory.
  target_include_directories(${NAME}-core PRIVATE
    ${Vulkan_INCLUDE_DIR}
  )
  # SPIRV-Cross archives are linked directly from /usr/local/lib (not found via find_package); DXC comes from the Vulkan SDK.
  # Order matters for static libraries: msl -> glsl -> core, hlsl and cpp -> glsl.
  target_link_libraries(${NAME}-core PRIVATE
    /usr/local/lib/libspirv-cross-msl.a
    /usr/local/lib/libspirv-cross-glsl.a
    /usr/local/lib/libspirv-cross-hlsl.a
    /usr/local/lib/libspirv-cross-cpp.a
    /usr/local/lib/libspirv-cross-core.a
    $ENV{VULKAN_SDK}/lib/libdxcompiler.dylib
    "$<LINK_LIBRARY:FRAMEWORK,Metal>"
    "$<LINK_LIBRARY:FRAMEWORK,QuartzCore>"
    "$<LINK_LIBRARY:FRAMEWORK,Foundation>"
  )
endif()

# Linux: vlk_config.cpp calls DxcCreateInstance (dxcompiler), which is shipped in the Vulkan SDK.
if(NOT WIN32 AND NOT APPLE)
  target_include_directories(${NAME}-core PRIVATE
    ${Vulkan_INCLUDE_DIR}
  )
  target_link_libraries(${NAME}-core PRIVATE
    $ENV{VULKAN_SDK}/lib/libdxcompiler.so
  )
endif()