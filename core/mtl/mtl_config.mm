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


#include "mtl_config.h"
#include "mtl_pass.h"
#include "mtl_device.h"
#include "mtl_dxil.h"

#include <cstdio>
#include <cstdlib>

#if RAYGENE_MSL_LEGACY_SHADERC
#include <shaderc/shaderc.hpp>
#endif
#include <spirv_cross/spirv_msl.hpp>

#import <Metal/Metal.h>

namespace RayGene3D
{
  // Maps the engine vertex format onto the Metal vertex format used by the geometry pass inputs.
  static MTLVertexFormat get_vertex_format(Format format)
  {
    switch (format)
    {
    default: return MTLVertexFormatInvalid;
    case FORMAT_R32_FLOAT: return MTLVertexFormatFloat;
    case FORMAT_R32_UINT: return MTLVertexFormatUInt;
    case FORMAT_R32G32_FLOAT: return MTLVertexFormatFloat2;
    case FORMAT_R32G32B32_FLOAT: return MTLVertexFormatFloat3;
    case FORMAT_R32G32B32A32_FLOAT: return MTLVertexFormatFloat4;
    case FORMAT_R32G32B32A32_UINT: return MTLVertexFormatUInt4;
    case FORMAT_R8G8B8A8_UNORM: return MTLVertexFormatUChar4Normalized;
    }
  }

  // Maps the engine blend operand onto the Metal blend factor (same mapping as the Vulkan/D3D12 backends).
  static MTLBlendFactor get_blend_factor(Config::Operand operand)
  {
    switch (operand)
    {
    default: return MTLBlendFactorZero;
    case Config::OPERAND_ZERO: return MTLBlendFactorZero;
    case Config::OPERAND_ONE: return MTLBlendFactorOne;
    case Config::OPERAND_SRC_COLOR: return MTLBlendFactorSourceColor;
    case Config::OPERAND_INV_SRC_COLOR: return MTLBlendFactorOneMinusSourceColor;
    case Config::OPERAND_SRC_ALPHA: return MTLBlendFactorSourceAlpha;
    case Config::OPERAND_INV_SRC_ALPHA: return MTLBlendFactorOneMinusSourceAlpha;
    case Config::OPERAND_DEST_ALPHA: return MTLBlendFactorDestinationAlpha;
    case Config::OPERAND_INV_DEST_ALPHA: return MTLBlendFactorOneMinusDestinationAlpha;
    case Config::OPERAND_DEST_COLOR: return MTLBlendFactorDestinationColor;
    case Config::OPERAND_INV_DEST_COLOR: return MTLBlendFactorOneMinusDestinationColor;
    case Config::OPERAND_SRC_ALPHA_SAT: return MTLBlendFactorSourceAlphaSaturated;
    }
  }

  // Maps the engine blend operation onto the Metal blend operation.
  static MTLBlendOperation get_blend_operation(Config::Operation operation)
  {
    switch (operation)
    {
    default: return MTLBlendOperationAdd;
    case Config::OPERATION_ADD: return MTLBlendOperationAdd;
    case Config::OPERATION_SUBTRACT: return MTLBlendOperationSubtract;
    case Config::OPERATION_REV_SUBTRACT: return MTLBlendOperationReverseSubtract;
    case Config::OPERATION_MIN: return MTLBlendOperationMin;
    case Config::OPERATION_MAX: return MTLBlendOperationMax;
    }
  }

  // The engine write mask uses the same bit layout as D3D12 (R=1, G=2, B=4, A=8), which matches MTLColorWriteMask.
  static MTLColorWriteMask get_color_write_mask(uint8_t write_mask)
  {
    MTLColorWriteMask mask = MTLColorWriteMaskNone;
    if (write_mask & 0x1) mask |= MTLColorWriteMaskRed;
    if (write_mask & 0x2) mask |= MTLColorWriteMaskGreen;
    if (write_mask & 0x4) mask |= MTLColorWriteMaskBlue;
    if (write_mask & 0x8) mask |= MTLColorWriteMaskAlpha;
    return mask;
  }

  // Maps the engine depth comparison onto the Metal compare function (same set as the Vulkan/D3D12 backends).
  static MTLCompareFunction get_compare_function(Config::Comparison comparison)
  {
    switch (comparison)
    {
    default: return MTLCompareFunctionAlways;
    case Config::COMPARISON_NEVER: return MTLCompareFunctionNever;
    case Config::COMPARISON_LESS: return MTLCompareFunctionLess;
    case Config::COMPARISON_EQUAL: return MTLCompareFunctionEqual;
    case Config::COMPARISON_LESS_EQUAL: return MTLCompareFunctionLessEqual;
    case Config::COMPARISON_GREATER: return MTLCompareFunctionGreater;
    case Config::COMPARISON_NOT_EQUAL: return MTLCompareFunctionNotEqual;
    case Config::COMPARISON_GREATER_EQUAL: return MTLCompareFunctionGreaterEqual;
    case Config::COMPARISON_ALWAYS: return MTLCompareFunctionAlways;
    }
  }

  // Builds the Metal vertex descriptor from the same IAState the Vulkan backend uses,
  // so attribute i maps to [[attribute(i)]] (location = i) and slot maps to the buffer index.
  static MTLVertexDescriptor* build_vertex_descriptor(const Config::IAState& ia_state)
  {
    if (ia_state.attributes.empty()) return nil;

    MTLVertexDescriptor* vd = [MTLVertexDescriptor vertexDescriptor];
    for (uint32_t i = 0; i < uint32_t(ia_state.attributes.size()); ++i)
    {
      const auto& attribute = ia_state.attributes[i];
      vd.attributes[i].format = get_vertex_format(attribute.format);
      vd.attributes[i].offset = attribute.offset;
      vd.attributes[i].bufferIndex = MTL_VERTEX_BUFFER_BASE + attribute.slot;
    }

    for (const auto& attribute : ia_state.attributes)
    {
      vd.layouts[MTL_VERTEX_BUFFER_BASE + attribute.slot].stride = attribute.stride;
      vd.layouts[MTL_VERTEX_BUFFER_BASE + attribute.slot].stepFunction = attribute.instance
        ? MTLVertexStepFunctionPerInstance
        : MTLVertexStepFunctionPerVertex;
      vd.layouts[MTL_VERTEX_BUFFER_BASE + attribute.slot].stepRate = 1;
    }

    return vd;
  }

#if RAYGENE_MSL_LEGACY_SHADERC
  class MTLIncluder : public shaderc::CompileOptions::IncluderInterface
  {
    struct Includee
    {
      std::string name;
      std::string content;
    };

    shaderc_include_result* GetInclude(
      const char* requested_source,
      shaderc_include_type type,
      const char* requesting_source,
      size_t include_depth) override
    {
      const std::filesystem::path base_path = std::filesystem::path(requesting_source).parent_path();
      const std::filesystem::path full_path = (base_path / requested_source).lexically_normal();

      auto includee = new Includee;
      includee->name = full_path.string();

      std::fstream fs;
      fs.open(includee->name, std::fstream::in);
      std::stringstream ss;
      ss << fs.rdbuf();
      includee->content = std::move(ss.str());

      auto result = new shaderc_include_result;
      result->user_data = includee;
      result->source_name = includee->name.c_str();
      result->source_name_length = includee->name.size();
      result->content = includee->content.c_str();
      result->content_length = includee->content.size();

      return result;
    }

    void ReleaseInclude(shaderc_include_result* result) override
    {
      if (result)
      {
        auto includee = reinterpret_cast<Includee*>(result->user_data);
        if (includee) delete includee;
        result->user_data = nullptr;
      }
    }

  public:
    MTLIncluder() {}
    virtual ~MTLIncluder() {}
  };
#endif

  static std::string CompileMSL(const char* name, std::string& source, const std::string& path, const std::string& file,
    const char* target, const std::map<std::string, std::string>& defines, std::vector<uint32_t>& spirv_out)
  {
    if (source.empty())
    {
      std::fstream fs;
      fs.open(path + file, std::fstream::in);
      std::stringstream ss;
      ss << fs.rdbuf();
      fs.close();
      source = ss.str();
    }

    // "#version 460" is GLSL. Anything else is HLSL with per-stage entry points.
    const bool is_glsl = source.find("#version 460") != source.npos;

    // Per-stage entry point, DXC profile, and stage define. GLSL sources always use "main".
    const char* entry = "main";
    const char* profile = "";
    const char* stage_define = "";
    if (strcmp(target, "comp") == 0) { entry = is_glsl ? "main" : "cs_main"; profile = "cs_6_0"; stage_define = "COMP"; } else
    if (strcmp(target, "vert") == 0) { entry = is_glsl ? "main" : "vs_main"; profile = "vs_6_0"; stage_define = "VERT"; } else
    if (strcmp(target, "frag") == 0) { entry = is_glsl ? "main" : "ps_main"; profile = "ps_6_0"; stage_define = "FRAG"; } else
    if (strcmp(target, "mesh") == 0) { entry = is_glsl ? "main" : "mesh_main"; profile = "ms_6_5"; stage_define = "MESH"; }

#if RAYGENE_MSL_LEGACY_SHADERC
    // Previous approach: shaderc (glslang) compiles both HLSL and GLSL to SPIR-V.
    {
      shaderc::CompileOptions options;
      options.AddMacroDefinition("USE_SPIRV");
      options.AddMacroDefinition("USE_MSL");
      if (*stage_define) options.AddMacroDefinition(stage_define);
      options.SetOptimizationLevel(shaderc_optimization_level_performance);
      options.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_2);
      options.SetTargetSpirv(shaderc_spirv_version_1_3);
      options.SetIncluder(std::make_unique<MTLIncluder>());
      options.SetSourceLanguage(is_glsl ? shaderc_source_language_glsl : shaderc_source_language_hlsl);

      auto kind = shaderc_glsl_infer_from_source;
      if (strcmp(target, "comp") == 0) kind = shaderc_compute_shader;
      else if (strcmp(target, "vert") == 0) kind = shaderc_vertex_shader;
      else if (strcmp(target, "frag") == 0) kind = shaderc_fragment_shader;
      else if (strcmp(target, "mesh") == 0) kind = shaderc_mesh_shader;

      for (const auto& define : defines) options.AddMacroDefinition(define.first, define.second);

      shaderc::Compiler compiler;
      const auto module = compiler.CompileGlslToSpv(source, (shaderc_shader_kind)kind, file.empty() ? "unknown" : (path + file).c_str(), entry, options);

      if (module.GetCompilationStatus() != shaderc_compilation_status_success)
      {
        BLAST_LOG(module.GetErrorMessage().c_str());
        return std::string();
      }

      spirv_out.assign(module.cbegin(), module.cend());
    }
#else
    // Current approach: GLSL still uses shaderc; HLSL uses in-process DXC -spirv
    // (same settings as tools/msl/build_msl.sh: Vulkan 1.2 target, USE_SPIRV/USE_MSL defines).
    if (is_glsl)
    {
      BLAST_LOG("MSL: GLSL input requires RAYGENE_MSL_LEGACY_SHADERC (-DUSE_DXC_SPIRV_MSL=OFF)");
      return std::string();
    }

    // The stage define selects the per-stage branch in the shared shader headers.
    std::vector<std::pair<std::string, std::string>> dxc_defines(defines.begin(), defines.end());
    dxc_defines.emplace_back(stage_define, std::string());

    std::string error;
    spirv_out = MTLCompileHLSLToSPIRV(source, path, entry, profile, dxc_defines, error);
    if (spirv_out.empty())
    {
      BLAST_LOG("%s", error.c_str());
      return std::string();
    }
#endif

    // SPIR-V -> Metal Shading Language.
    // Binding model: descriptor set 0 binding N is mapped to Metal buffer/texture/sampler index N
    // (see enable_decoration_binding), so existing layout(set=0, binding=N) shaders keep working.
    spirv_cross::CompilerMSL msl(spirv_out.data(), spirv_out.size());

    // Normalize the stage entry point to "main0" so Metal lookups are deterministic
    // regardless of the HLSL (vs_main/ps_main/cs_main) or GLSL (main) source name.
    const auto model = strcmp(target, "comp") == 0 ? spv::ExecutionModelGLCompute
      : strcmp(target, "vert") == 0 ? spv::ExecutionModelVertex
      : strcmp(target, "mesh") == 0 ? spv::ExecutionModelMeshEXT
      : spv::ExecutionModelFragment;
    msl.rename_entry_point(entry, "main0", model);

    // Mesh shaders require Metal 3.0 (verified: spirv-cross --msl-version 30000 + metal -std=metal3.1).
    const bool is_mesh = strcmp(target, "mesh") == 0;
    spirv_cross::CompilerMSL::Options msl_options;
    msl_options.set_msl_version(is_mesh ? 3 : 2, is_mesh ? 0 : 3);
    msl_options.platform = spirv_cross::CompilerMSL::Options::Platform::macOS;
    msl_options.enable_decoration_binding = true;
    msl_options.pad_fragment_output_components = true;
    msl.set_msl_options(msl_options);

    return msl.compile();
  }

  void MTLConfig::Initialize()
  {
    auto pass = reinterpret_cast<MTLPass*>(&this->GetPass());
    auto device = reinterpret_cast<MTLDevice*>(&pass->GetDevice());
    id<MTLDevice> mtl_device = device->GetDevice();

    const auto& path = device->GetPath();

    // Metal has no tessellation, geometry, task, or ray tracing stages in this backend; those flags are ignored.
    // Mesh is supported as a mesh + fragment pipeline (HLSL -> SPIR-V -> MSL 3.0); ray tracing is not.
    const auto create_library = [&](const char* target, std::vector<uint32_t>& spirv) -> id<MTLLibrary>
    {
      const auto msl = CompileMSL(name.c_str(), source, path, file, target, defines, spirv);
      BLAST_ASSERT(!msl.empty());
      NSError* error = nil;
      id<MTLLibrary> lib = [mtl_device newLibraryWithSource:[NSString stringWithUTF8String:msl.c_str()]
                                                    options:nil
                                                      error:&error];
      if (lib == nil)
      {
        BLAST_LOG("%s", [[error localizedDescription] UTF8String]);
        BLAST_ASSERT(false);
      }
      return lib;
    };

    if (compilation & COMPILATION_COMP)
    {
      std::vector<uint32_t> spirv;
      // create_library returns +1; the member takes ownership and Discard() releases it.
      library = create_library("comp", spirv);

      // Threadgroup size must match the kernel's local_size (Vulkan workgroup size).
      spirv_cross::CompilerMSL reflect(spirv.data(), spirv.size());
      threads_per_group = {
        reflect.get_execution_mode_argument(spv::ExecutionModeLocalSize, 0),
        reflect.get_execution_mode_argument(spv::ExecutionModeLocalSize, 1),
        reflect.get_execution_mode_argument(spv::ExecutionModeLocalSize, 2) };

      // newFunctionWithName returns +1; the member takes ownership.
      kernel_function = [library newFunctionWithName:@"main0"];
      BLAST_ASSERT(kernel_function != nil);

      NSError* pipeline_error = nil;
      // newComputePipelineStateWithFunction returns +1; the member takes ownership.
      pipeline = [mtl_device newComputePipelineStateWithFunction:kernel_function error:&pipeline_error];
      BLAST_ASSERT(pipeline != nil);
    }

    // Vertex-only graphic configs (e.g. depth-only shadow maps) are valid; the fragment stage is optional.
    if ((compilation & COMPILATION_VERT) && pass->GetType() == Pass::TYPE_GRAPHIC)
    {
      std::vector<uint32_t> vert_spirv;
      std::vector<uint32_t> frag_spirv;
      // create_library returns +1; the members take ownership.
      library = create_library("vert", vert_spirv);
      // newFunctionWithName returns +1; the members take ownership.
      vertex_function = [library newFunctionWithName:@"main0"];
      BLAST_ASSERT(vertex_function != nil);

      if (compilation & COMPILATION_FRAG)
      {
        fragment_library = create_library("frag", frag_spirv);
        fragment_function = [fragment_library newFunctionWithName:@"main0"];
        BLAST_ASSERT(fragment_function != nil);
      }

      // alloc/init returns +1; released manually once the pipeline is created.
      MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
      desc.vertexFunction = vertex_function;
      desc.fragmentFunction = fragment_function;

      // Pipeline attachment formats must match the render pass framebuffer exactly (Metal validation),
      // so take them from the pass descriptor's real textures, as the Vulkan backend does from the pass.
      MTLRenderPassDescriptor* pass_descriptor = (MTLRenderPassDescriptor*)pass->GetRenderPassDescriptor();
      for (NSUInteger i = 0; i < 8; ++i)
      {
        id<MTLTexture> target = pass_descriptor.colorAttachments[i].texture;
        if (target == nil) break;
        desc.colorAttachments[i].pixelFormat = target.pixelFormat;
      }
      if (pass_descriptor.depthAttachment.texture != nil)
      {
        desc.depthAttachmentPixelFormat = pass_descriptor.depthAttachment.texture.pixelFormat;
      }

      // Blending is per color attachment on the pipeline, mirroring OMState.target_blends as in the D3D12 backend.
      // Metal has no blend-constant on the pipeline (it is set on the encoder), and Vulkan/D3D12 also leave it at zero.
      for (size_t i = 0; i < std::min(om_state.target_blends.size(), size_t(8u)); ++i)
      {
        const auto& blend = om_state.target_blends[i];
        MTLRenderPipelineColorAttachmentDescriptor* attachment = desc.colorAttachments[i];
        attachment.blendingEnabled = blend.blend_enabled ? YES : NO;
        attachment.sourceRGBBlendFactor = get_blend_factor(blend.src_color);
        attachment.destinationRGBBlendFactor = get_blend_factor(blend.dst_color);
        attachment.rgbBlendOperation = get_blend_operation(blend.blend_color);
        attachment.sourceAlphaBlendFactor = get_blend_factor(blend.src_alpha);
        attachment.destinationAlphaBlendFactor = get_blend_factor(blend.dst_alpha);
        attachment.alphaBlendOperation = get_blend_operation(blend.blend_alpha);
        attachment.writeMask = get_color_write_mask(blend.write_mask);
      }
      desc.alphaToCoverageEnabled = om_state.atc_enabled ? YES : NO;
      // Metal requires the primitive topology class on the pipeline; without it the class stays Unspecified.
      switch (ia_state.topology)
      {
      case Config::TOPOLOGY_POINTLIST:
        desc.inputPrimitiveTopology = MTLPrimitiveTopologyClassPoint;
        break;
      case Config::TOPOLOGY_LINELIST:
      case Config::TOPOLOGY_LINESTRIP:
        desc.inputPrimitiveTopology = MTLPrimitiveTopologyClassLine;
        break;
      case Config::TOPOLOGY_TRIANGLELIST:
      case Config::TOPOLOGY_TRIANGLESTRIP:
        desc.inputPrimitiveTopology = MTLPrimitiveTopologyClassTriangle;
        break;
      default:
        desc.inputPrimitiveTopology = MTLPrimitiveTopologyClassUnspecified;
        break;
      }

      desc.vertexDescriptor = build_vertex_descriptor(ia_state);

      // newRenderPipelineStateWithDescriptor returns +1; the member takes ownership.
      NSError* pipeline_error = nil;
      pipeline = [mtl_device newRenderPipelineStateWithDescriptor:desc error:&pipeline_error];
      if (pipeline == nil)
      {
        BLAST_LOG("MTL render pipeline failed (%s): %s", name.c_str(), [[pipeline_error localizedDescription] UTF8String]);
      }
      BLAST_ASSERT(pipeline != nil);
      [desc release];

      // Depth test and write come from DSState, as in the Vulkan/D3D12 backends. Without a depth-stencil
      // state Metal does no depth test, so the skybox (depth EQUAL at z=1) overwrites the geometry.
      MTLDepthStencilDescriptor* ds_desc = [[MTLDepthStencilDescriptor alloc] init];
      ds_desc.depthCompareFunction = ds_state.depth_enabled ? get_compare_function(ds_state.depth_comparison) : MTLCompareFunctionAlways;
      ds_desc.depthWriteEnabled = ds_state.depth_enabled && ds_state.depth_write;
      // newDepthStencilStateWithDescriptor returns +1; the member takes ownership.
      depth_stencil_state = [mtl_device newDepthStencilStateWithDescriptor:ds_desc];
      BLAST_ASSERT(depth_stencil_state != nil);
      [ds_desc release];
    }

    // Mesh stage: HLSL -> SPIR-V (DXC) -> MSL 3.0 (SPIRV-Cross) -> MTLLibrary, paired with the fragment stage in a mesh pipeline.
    if ((compilation & COMPILATION_MESH) && (compilation & COMPILATION_FRAG) && pass->GetType() == Pass::TYPE_GRAPHIC)
    {
      std::vector<uint32_t> mesh_spirv;
      std::vector<uint32_t> frag_spirv;
      // create_library returns +1; the members take ownership.
      library = create_library("mesh", mesh_spirv);
      fragment_library = create_library("frag", frag_spirv);

      // Threadgroup size of the mesh stage, from its [numthreads] (LocalSize), as the compute path does.
      spirv_cross::CompilerMSL reflect(mesh_spirv.data(), mesh_spirv.size());
      threads_per_group = {
        reflect.get_execution_mode_argument(spv::ExecutionModeLocalSize, 0),
        reflect.get_execution_mode_argument(spv::ExecutionModeLocalSize, 1),
        reflect.get_execution_mode_argument(spv::ExecutionModeLocalSize, 2) };

      // newFunctionWithName returns +1; the members take ownership.
      mesh_function = [library newFunctionWithName:@"main0"];
      fragment_function = [fragment_library newFunctionWithName:@"main0"];
      BLAST_ASSERT(mesh_function != nil && fragment_function != nil);

      // alloc/init returns +1; released manually once the pipeline is created.
      MTLMeshRenderPipelineDescriptor* desc = [[MTLMeshRenderPipelineDescriptor alloc] init];
      desc.meshFunction = mesh_function;
      desc.fragmentFunction = fragment_function;

      MTLRenderPassDescriptor* pass_descriptor = (MTLRenderPassDescriptor*)pass->GetRenderPassDescriptor();
      for (NSUInteger i = 0; i < 8; ++i)
      {
        id<MTLTexture> target = pass_descriptor.colorAttachments[i].texture;
        if (target == nil) break;
        desc.colorAttachments[i].pixelFormat = target.pixelFormat;
      }
      if (pass_descriptor.depthAttachment.texture != nil)
      {
        desc.depthAttachmentPixelFormat = pass_descriptor.depthAttachment.texture.pixelFormat;
      }

      for (size_t i = 0; i < std::min(om_state.target_blends.size(), size_t(8u)); ++i)
      {
        const auto& blend = om_state.target_blends[i];
        MTLRenderPipelineColorAttachmentDescriptor* attachment = desc.colorAttachments[i];
        attachment.blendingEnabled = blend.blend_enabled ? YES : NO;
        attachment.sourceRGBBlendFactor = get_blend_factor(blend.src_color);
        attachment.destinationRGBBlendFactor = get_blend_factor(blend.dst_color);
        attachment.rgbBlendOperation = get_blend_operation(blend.blend_color);
        attachment.sourceAlphaBlendFactor = get_blend_factor(blend.src_alpha);
        attachment.destinationAlphaBlendFactor = get_blend_factor(blend.dst_alpha);
        attachment.alphaBlendOperation = get_blend_operation(blend.blend_alpha);
        attachment.writeMask = get_color_write_mask(blend.write_mask);
      }
      desc.alphaToCoverageEnabled = om_state.atc_enabled ? YES : NO;

      // newRenderPipelineStateWithMeshDescriptor returns +1; the member takes ownership.
      NSError* pipeline_error = nil;
      pipeline = [mtl_device newRenderPipelineStateWithMeshDescriptor:desc options:MTLPipelineOptionNone reflection:nil error:&pipeline_error];
      if (pipeline == nil)
      {
        BLAST_LOG("MTL mesh pipeline failed (%s): %s", name.c_str(), [[pipeline_error localizedDescription] UTF8String]);
      }
      BLAST_ASSERT(pipeline != nil);
      [desc release];

      MTLDepthStencilDescriptor* ds_desc = [[MTLDepthStencilDescriptor alloc] init];
      ds_desc.depthCompareFunction = ds_state.depth_enabled ? get_compare_function(ds_state.depth_comparison) : MTLCompareFunctionAlways;
      ds_desc.depthWriteEnabled = ds_state.depth_enabled && ds_state.depth_write;
      depth_stencil_state = [mtl_device newDepthStencilStateWithDescriptor:ds_desc];
      BLAST_ASSERT(depth_stencil_state != nil);
      [ds_desc release];
    }
  }

  void MTLConfig::Use()
  {
    for (const auto& batch : batches)
    {
      batch->Use();
    }
  }

  void MTLConfig::Discard()
  {
    batches.clear();

    // Release order: pipeline and state objects first, then the functions and libraries they were built from.
    [depth_stencil_state release];
    depth_stencil_state = nil;
    [pipeline release];
    pipeline = nil;
    [kernel_function release];
    kernel_function = nil;
    [mesh_function release];
    mesh_function = nil;
    [fragment_function release];
    fragment_function = nil;
    [vertex_function release];
    vertex_function = nil;
    [fragment_library release];
    fragment_library = nil;
    [library release];
    library = nil;
  }

  MTLConfig::MTLConfig(const std::string& name,
    Pass& pass,
    const std::string& source,
    Config::Compilation compilation,
    const std::pair<const std::pair<std::string, std::string>*, size_t>& defines,
    const Config::IAState& ia_state,
    const Config::RCState& rc_state,
    const Config::DSState& ds_state,
    const Config::OMState& om_state)
    : Config(name, pass, source, compilation, defines, ia_state, rc_state, ds_state, om_state)
  {
    MTLConfig::Initialize();
  }

  MTLConfig::MTLConfig(const std::string& name,
    Pass& pass,
    const std::string& path,
    const std::string& file,
    Config::Compilation compilation,
    const std::pair<const std::pair<std::string, std::string>*, size_t>& defines,
    const Config::IAState& ia_state,
    const Config::RCState& rc_state,
    const Config::DSState& ds_state,
    const Config::OMState& om_state)
    : Config(name, pass, path, file, compilation, defines, ia_state, rc_state, ds_state, om_state)
  {
    MTLConfig::Initialize();
  }

  MTLConfig::~MTLConfig()
  {
    MTLConfig::Discard();
  }
}
