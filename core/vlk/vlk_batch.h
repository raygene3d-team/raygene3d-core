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
#include "../batch.h"
//#include "vlk_mesh.h"

#include "vlk_common.h"

namespace RayGene3D
{
  class VLKBatch : public Batch
  {
  protected:
    VLKDescriptorPoolHandle pool;
    VLKPipelineLayoutHandle layout;

  protected:
    VLKPipelineHandle pipeline;

  protected:
    VLKMemoryHandle table_memory;
    VLKBufferHandle table_buffer;
    VkStridedDeviceAddressRegionKHR rgen_region{};
    VkStridedDeviceAddressRegionKHR miss_region{};
    VkStridedDeviceAddressRegionKHR xhit_region{};
    VkStridedDeviceAddressRegionKHR call_region{};

  protected:
    std::vector<VLKSamplerHandle> sampler_states;

  protected:
    std::array<VkDescriptorSet, 1> sets;

  protected:
    std::vector<VkAccelerationStructureKHR> as_items;

  protected:
    std::vector<VkPushConstantRange> constants; //TODO: ???
    VLKDescriptorSetLayoutHandle table;

  protected:
    //struct RTXItem
//{
//  VkDeviceMemory memory{ nullptr };
//  VkBuffer buffer{ nullptr };
//  VkAccelerationStructureKHR{ nullptr };
//};
//std::vector<RTXItem> blas_items;
//std::vector<RTXItem> tlas_items;

    std::vector<VLKMemoryHandle> blas_memories;
    std::vector<VLKBufferHandle> blas_buffers;
    std::vector<VLKAccelerationStructureHandle> blas_items;

    VLKMemoryHandle tlas_memory;
    VLKBufferHandle tlas_buffer;
    VLKAccelerationStructureHandle tlas_item;

    VLKMemoryHandle instances_memory;
    VLKBufferHandle instances_buffer;

  protected:
    PFN_vkCreateRayTracingPipelinesKHR vkCreateRayTracingPipelinesKHR{ nullptr };
    PFN_vkGetRayTracingShaderGroupHandlesKHR vkGetRayTracingShaderGroupHandlesKHR{ nullptr };
    PFN_vkCmdTraceRaysKHR vkCmdTraceRaysKHR{ nullptr };
    PFN_vkCmdTraceRaysIndirectKHR vkCmdTraceRaysIndirectKHR{ nullptr };

  protected:
    PFN_vkCmdDrawMeshTasksEXT vkCmdDrawMeshTasksEXT{ nullptr };
    PFN_vkCmdDrawMeshTasksIndirectEXT vkCmdDrawMeshTasksIndirectEXT{ nullptr };
    //PFN_vkCmdDrawMeshTasksIndirectCountEXT vkCmdDrawMeshTasksIndirectCountEXT{ nullptr };

  protected:
    PFN_vkCreateAccelerationStructureKHR vkCreateAccelerationStructureKHR{ nullptr };
    PFN_vkGetAccelerationStructureDeviceAddressKHR vkGetAccelerationStructureDeviceAddressKHR{ nullptr };
    PFN_vkGetAccelerationStructureBuildSizesKHR vkGetAccelerationStructureBuildSizesKHR{ nullptr };
    PFN_vkCmdBuildAccelerationStructuresKHR vkCmdBuildAccelerationStructuresKHR{ nullptr };
    PFN_vkDestroyAccelerationStructureKHR vkDestroyAccelerationStructureKHR{ nullptr };

  private:
    void PrepareBindings();

  public:
    void Use() override;

  //public:
  //  Mesh& CreateMesh(const std::string& name,
  //    const std::pair<const Mesh::Subset*, uint32_t>& subsets,
  //    const std::pair<const ViewBinding*, uint32_t>& vtx_views = {},
  //    const std::pair<const ViewBinding*, uint32_t>& idx_views = {}
  //  ) override
  //  {
  //    return meshes.emplace_back(std::make_shared<VLKMesh>(name, *this, subsets, vtx_views, idx_views));
  //  }

  public:
    VLKBatch(const std::string& name,
      Config& config,
      const std::pair<const Entity*, size_t>& entities,
      const std::pair<const Sampler*, size_t>& samplers = {},
      const std::pair<const ViewBinding*, size_t>& ub_views = {},
      const std::pair<const ViewBinding*, size_t>& sb_views = {},
      const std::pair<const ViewBinding*, size_t>& ri_views = {},
      const std::pair<const ViewBinding*, size_t>& wi_views = {},
      const std::pair<const ViewBinding*, size_t>& rb_views = {},
      const std::pair<const ViewBinding*, size_t>& wb_views = {}
    );
    virtual ~VLKBatch();
  };
}