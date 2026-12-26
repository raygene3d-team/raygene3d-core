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


#include "vlk_config.h"
#include "vlk_device.h"
#include "vlk_fault.h"

#include <dxc/dxcapi.h>
#include <filesystem>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string_view>


namespace RayGene3D
{
  // Own the reference returned by DXC on all platforms, including error paths.
  struct DxcRelease
  {
    void operator()(IUnknown* object) const noexcept { object->Release(); }
  };

  template<class T>
  using DxcOwner = std::unique_ptr<T, DxcRelease>;

  // DXC resolves include paths using the shader root and source directory below.
  class VLKDxcIncludeHandler : public IDxcIncludeHandler
  {
    IDxcUtils* utils{ nullptr };
    std::string root;
    ULONG refs{ 1 };

  public:
    VLKDxcIncludeHandler(IDxcUtils* utils, const std::string& root) : utils(utils), root(root) { utils->AddRef(); }
    ~VLKDxcIncludeHandler() { utils->Release(); }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
    {
      if (!object) return E_POINTER;
      if (riid == __uuidof(IDxcIncludeHandler) || riid == __uuidof(IUnknown))
      {
        *object = static_cast<IDxcIncludeHandler*>(this);
        AddRef();
        return S_OK;
      }
      *object = nullptr;
      return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const auto r = --refs; if (r == 0) delete this; return r; }

    HRESULT STDMETHODCALLTYPE LoadSource(LPCWSTR file_name, IDxcBlob** included_source) override
    {
      if (!included_source) return E_POINTER;
      *included_source = nullptr;
      if (!file_name) return E_INVALIDARG;
      try
      {
        const std::filesystem::path requested(file_name);
        for (const auto& candidate : { std::filesystem::path(root) / requested, requested })
        {
          std::ifstream stream(candidate.lexically_normal(), std::ios::binary);
          if (!stream) continue;
          std::stringstream contents;
          contents << stream.rdbuf();
          const auto data = contents.str();
          if (stream.bad() || data.size() > UINT32_MAX) return E_FAIL;
          // CreateBlob copies the bytes and transfers its reference to DXC.
          IDxcBlobEncoding* blob = nullptr;
          const auto hr = utils->CreateBlob(data.data(), uint32_t(data.size()), DXC_CP_UTF8, &blob);
          if (FAILED(hr)) return hr;
          *included_source = blob;
          return S_OK;
        }
      }
      catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
      catch (...) { return E_FAIL; } // Never unwind through the COM callback.
      return E_FAIL;
    }
  };

  static void CompileVLK(const char* name, std::string& source, const std::string& path, const std::string& file,
    const char* target, const std::map<std::string, std::string>& defines, std::vector<char>& bytecode)
  {   
    // Stage table: DXC profile, entry point (nullptr = library target, entry resolved by SPIR-V name), stage define.
    // Vertex-like stages (VS/DS/GS/MS) get -fvk-invert-y to match the former shaderc SetInvertY behavior.
    // Mesh output is the last pre-rasterization stage, so it must be inverted too (observed Y-flip without it).
    struct StageDesc
    {
      const char* target;
      const char* profile;
      const char* entry;
      const char* define;
      bool invert_y;
    };

    static const StageDesc stage_descs[] =
    {
      { "comp", "cs_6_5", "cs_main", "COMP", false },
      { "vert", "vs_6_5", "vs_main", "VERT", true },
      { "tesc", "hs_6_5", "hs_main", "TESC", false },
      { "tese", "ds_6_5", "ds_main", "TESE", true },
      { "geom", "gs_6_5", "gs_main", "GEOM", true },
      { "frag", "ps_6_5", "ps_main", "FRAG", false },
      { "task", "as_6_5", "as_main", "TASK", false },
      { "mesh", "ms_6_5", "mesh_main", "MESH", true },
      { "rgen", "lib_6_3", nullptr, "RGEN", false },
      { "isec", "lib_6_3", nullptr, "ISEC", false },
      { "chit", "lib_6_3", nullptr, "CHIT", false },
      { "ahit", "lib_6_3", nullptr, "AHIT", false },
      { "miss", "lib_6_3", nullptr, "MISS", false },
      { "call", "lib_6_3", nullptr, "CALL", false },
    };

    const StageDesc* desc = nullptr;
    for (const auto& item : stage_descs)
    {
      if (strcmp(item.target, target) == 0) { desc = &item; break; }
    }
    if (!desc) throw std::invalid_argument(std::string("Unsupported Vulkan shader stage: ") + target);

    auto filename = file.empty() ? std::string("<inline>") : path + file;
#ifdef RAYGENE_VULKAN_FAULT_TESTS
    const auto* fault = std::getenv("RAYGENE_VULKAN_FAIL_AT");
    const std::string_view test = fault ? fault : "";
    if (test == "shader-file" && std::string_view(name) == "render_3d_present_config")
      filename = path + "raygene_missing_test_shader.hlsl";
#endif
    const auto context = std::string("DXC [") + name + "] " + filename + " stage " + target +
      " (" + desc->profile + ", " + (desc->entry ? desc->entry : "library") + ")";
    if (source.empty())
    {
      std::ifstream input(filename, std::ios::binary);
      if (!input) throw std::runtime_error(context + ": cannot open shader file");
      std::stringstream text;
      text << input.rdbuf();
      source = text.str();
      if (input.bad() || source.empty()) throw std::runtime_error(context + ": unreadable or empty shader");
    }

    const auto to_wide = [](const std::string& str) { return std::filesystem::path(str).wstring(); };

    std::vector<std::wstring> arguments;
    if (!file.empty()) arguments.push_back(to_wide(filename));
    arguments.push_back(L"-spirv");
    arguments.push_back(L"-fspv-target-env=vulkan1.2");
    arguments.push_back(L"-O3");
    arguments.push_back(L"-DUSE_SPIRV");
    arguments.push_back(L"-D" + to_wide(desc->define));
    // Include search: the shader root plus the directory of the file being compiled (matches the former
    // shaderc includer, which resolved includes relative to the requesting file's folder).
    arguments.push_back(L"-I");
    arguments.push_back(to_wide(path));
    arguments.push_back(L"-I");
    arguments.push_back(to_wide((std::filesystem::path(path + file).parent_path()).string()));
    arguments.push_back(L"-T");
    arguments.push_back(to_wide(desc->profile));
    if (desc->entry)
    {
      arguments.push_back(L"-E");
      arguments.push_back(to_wide(desc->entry));
    }
    if (desc->invert_y) arguments.push_back(L"-fvk-invert-y");
    for (const auto& define : defines) arguments.push_back(L"-D" + to_wide(define.first + "=" + define.second));

    std::vector<const wchar_t*> argument_ptrs;
    for (const auto& argument : arguments) argument_ptrs.push_back(argument.c_str());


    const auto check = [&](HRESULT hr, const char* operation) {
      if (FAILED(hr))
      {
        std::ostringstream message;
        message << context << ": " << operation << " failed (HRESULT 0x" << std::hex << uint32_t(hr) << ")";
        throw std::runtime_error(message.str());
      }
    };

    IDxcUtils* raw_utils = nullptr;
    check(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&raw_utils)), "DxcCreateInstance(utils)");
    DxcOwner<IDxcUtils> utils(raw_utils);
    IDxcCompiler3* raw_compiler = nullptr;
    check(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&raw_compiler)), "DxcCreateInstance(compiler)");
    DxcOwner<IDxcCompiler3> compiler(raw_compiler);
    DxcOwner<IDxcIncludeHandler> includes(new VLKDxcIncludeHandler(utils.get(), path));

    DxcBuffer buffer{ source.data(), source.size(), DXC_CP_UTF8 };
#ifdef RAYGENE_VULKAN_FAULT_TESTS
    // Feed DXC invalid HLSL without modifying the source shared by other stages.
    std::string invalid;
    if (test == "shader-syntax" && std::string_view(name) == "render_3d_geometry_config" &&
        std::string_view(target) == "frag")
      invalid = source + "\nfloat raygene_syntax_test = ;\n";
    if (test == "shader-include" && std::string_view(name) == "render_3d_present_config")
      invalid = "#include \"raygene_missing_test_include.hlsli\"\n" + source;
    if (!invalid.empty()) buffer = { invalid.data(), invalid.size(), DXC_CP_UTF8 };
#endif

    IDxcResult* raw_result = nullptr;
    check(compiler->Compile(&buffer, argument_ptrs.data(), uint32_t(argument_ptrs.size()),
      includes.get(), IID_PPV_ARGS(&raw_result)), "Compile");
    DxcOwner<IDxcResult> result(raw_result);
    if (!result) throw std::runtime_error(context + ": DXC returned no result");
    HRESULT status = E_FAIL;
    check(result->GetStatus(&status), "GetStatus");

    IDxcBlobUtf8* raw_errors = nullptr;
    const auto error_hr = result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&raw_errors), nullptr);
    DxcOwner<IDxcBlobUtf8> errors(raw_errors);
    if (SUCCEEDED(error_hr) && errors && errors->GetStringLength())
    {
      const auto diagnostic = context + ":\n" + errors->GetStringPointer();
      if (FAILED(status)) throw std::runtime_error(diagnostic);
      BLAST_LOG("%s", diagnostic.c_str());
    }
    check(status, "shader compilation");

    IDxcBlob* raw_object = nullptr;
    check(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&raw_object), nullptr), "GetOutput(SPIR-V)");
    DxcOwner<IDxcBlob> object(raw_object);
    if (!object || !object->GetBufferPointer() || !object->GetBufferSize() || object->GetBufferSize() % 4)
      throw std::runtime_error(context + ": empty or misaligned SPIR-V output");
    const auto data = static_cast<const char*>(object->GetBufferPointer());
    bytecode.assign(data, data + object->GetBufferSize());
  }

  void VLKConfig::Initialize()
  {
    auto pass = reinterpret_cast<VLKPass*>(&this->GetPass());
    auto device = reinterpret_cast<VLKDevice*>(&pass->GetDevice());

    const auto& path = device->GetPath();

    comp_bytecode.clear();
    vert_bytecode.clear();
    tesc_bytecode.clear();
    tese_bytecode.clear();
    geom_bytecode.clear();
    frag_bytecode.clear();
    task_bytecode.clear();
    mesh_bytecode.clear();
    rgen_bytecode.clear();
    isec_bytecode.clear();
    miss_bytecode.clear();
    chit_bytecode.clear();
    ahit_bytecode.clear();
    call_bytecode.clear();

    if (compilation & COMPILATION_COMP) CompileVLK(name.c_str(), source, path, file, "comp", defines, comp_bytecode);
    if (compilation & COMPILATION_VERT) CompileVLK(name.c_str(), source, path, file, "vert", defines, vert_bytecode);
    if (compilation & COMPILATION_TESC) CompileVLK(name.c_str(), source, path, file, "tesc", defines, tesc_bytecode);
    if (compilation & COMPILATION_TESE) CompileVLK(name.c_str(), source, path, file, "tese", defines, tese_bytecode);
    if (compilation & COMPILATION_GEOM) CompileVLK(name.c_str(), source, path, file, "geom", defines, geom_bytecode);
    if (compilation & COMPILATION_FRAG) CompileVLK(name.c_str(), source, path, file, "frag", defines, frag_bytecode);
    if (compilation & COMPILATION_TASK) CompileVLK(name.c_str(), source, path, file, "task", defines, task_bytecode);
    if (compilation & COMPILATION_MESH) CompileVLK(name.c_str(), source, path, file, "mesh", defines, mesh_bytecode);
    if (compilation & COMPILATION_RGEN) CompileVLK(name.c_str(), source, path, file, "rgen", defines, rgen_bytecode);
    if (compilation & COMPILATION_ISEC) CompileVLK(name.c_str(), source, path, file, "isec", defines, isec_bytecode);
    if (compilation & COMPILATION_MISS) CompileVLK(name.c_str(), source, path, file, "miss", defines, miss_bytecode);
    if (compilation & COMPILATION_CHIT) CompileVLK(name.c_str(), source, path, file, "chit", defines, chit_bytecode);
    if (compilation & COMPILATION_AHIT) CompileVLK(name.c_str(), source, path, file, "ahit", defines, ahit_bytecode);
    if (compilation & COMPILATION_CALL) CompileVLK(name.c_str(), source, path, file, "call", defines, call_bytecode);

    {
      const auto create_shader_module = [this, device](const char* stage, const std::vector<char>& bytecode)
      {
        auto create_info = VkShaderModuleCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        create_info.codeSize = bytecode.size();
        create_info.pCode = reinterpret_cast<const uint32_t*>(bytecode.data());

        const auto label = name + "." + stage;
        VkShaderModule shader_module{};
        const auto result = VulkanCreationResult(label.c_str(), [&] {
          return vkCreateShaderModule(device->GetDevice(), &create_info, nullptr, &shader_module);
        });
        if (result != VK_SUCCESS)
          throw std::runtime_error("vkCreateShaderModule failed for " + label +
            " (VkResult " + std::to_string(result) + ")");

        return shader_module;
      };

      if (!comp_bytecode.empty())
      {
        comp_module = create_shader_module("comp", comp_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        create_info.module = comp_module;
        create_info.pName = "cs_main";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!vert_bytecode.empty())
      {
        vert_module = create_shader_module("vert", vert_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_VERTEX_BIT;
        create_info.module = vert_module;
        create_info.pName = "vs_main";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!tesc_bytecode.empty())
      {
        tesc_module = create_shader_module("tesc", tesc_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT;
        create_info.module = tesc_module;
        create_info.pName = "hs_main";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!tese_bytecode.empty())
      {
        tese_module = create_shader_module("tese", tese_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT;
        create_info.module = tese_module;
        create_info.pName = "ds_main";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!geom_bytecode.empty())
      {
        geom_module = create_shader_module("geom", geom_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_GEOMETRY_BIT;
        create_info.module = geom_module;
        create_info.pName = "gs_main";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!frag_bytecode.empty())
      {
        frag_module = create_shader_module("frag", frag_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        create_info.module = frag_module;
        create_info.pName = "ps_main";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      // RTX shaders
      if (!rgen_bytecode.empty())
      {
        auto shader_group = VkRayTracingShaderGroupCreateInfoKHR{};
        shader_group.sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR;
        shader_group.type = VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR;
        shader_group.generalShader = uint32_t(stages.size()); // rgen shader;
        shader_group.intersectionShader = VK_SHADER_UNUSED_KHR;
        shader_group.closestHitShader = VK_SHADER_UNUSED_KHR;
        shader_group.anyHitShader = VK_SHADER_UNUSED_KHR;
        groups.push_back(shader_group);

        rgen_module = create_shader_module("rgen", rgen_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_RAYGEN_BIT_KHR;
        create_info.module = rgen_module;
        create_info.pName = "rgen";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!isec_bytecode.empty())
      {
        auto shader_group = VkRayTracingShaderGroupCreateInfoKHR{};
        shader_group.sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR;
        shader_group.type = VK_RAY_TRACING_SHADER_GROUP_TYPE_PROCEDURAL_HIT_GROUP_KHR;
        shader_group.generalShader = VK_SHADER_UNUSED_KHR;
        shader_group.intersectionShader = uint32_t(stages.size());
        shader_group.closestHitShader = VK_SHADER_UNUSED_KHR;
        shader_group.anyHitShader = VK_SHADER_UNUSED_KHR;
        groups.push_back(shader_group);

        isec_module = create_shader_module("isec", isec_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_INTERSECTION_BIT_KHR;
        create_info.module = isec_module;
        create_info.pName = "isec";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!miss_bytecode.empty())
      {
        auto shader_group = VkRayTracingShaderGroupCreateInfoKHR{};
        shader_group.sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR;
        shader_group.type = VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR;
        shader_group.generalShader = uint32_t(stages.size()); // miss shader;
        shader_group.intersectionShader = VK_SHADER_UNUSED_KHR;
        shader_group.closestHitShader = VK_SHADER_UNUSED_KHR;
        shader_group.anyHitShader = VK_SHADER_UNUSED_KHR;
        groups.push_back(shader_group);

        miss_module = create_shader_module("miss", miss_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_MISS_BIT_KHR;
        create_info.module = miss_module;
        create_info.pName = "miss";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!chit_bytecode.empty())
      {
        auto shader_group = VkRayTracingShaderGroupCreateInfoKHR{};
        shader_group.sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR;
        shader_group.type = VK_RAY_TRACING_SHADER_GROUP_TYPE_TRIANGLES_HIT_GROUP_KHR;
        shader_group.generalShader = VK_SHADER_UNUSED_KHR;
        shader_group.intersectionShader = VK_SHADER_UNUSED_KHR;
        shader_group.closestHitShader = uint32_t(stages.size()); // chit shader;
        shader_group.anyHitShader = VK_SHADER_UNUSED_KHR;
        groups.push_back(shader_group);

        chit_module = create_shader_module("chit", chit_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR;
        create_info.module = chit_module;
        create_info.pName = "chit";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!ahit_bytecode.empty())
      {
        auto shader_group = VkRayTracingShaderGroupCreateInfoKHR{};
        shader_group.sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR;
        shader_group.type = VK_RAY_TRACING_SHADER_GROUP_TYPE_TRIANGLES_HIT_GROUP_KHR;
        shader_group.generalShader = VK_SHADER_UNUSED_KHR;
        shader_group.intersectionShader = VK_SHADER_UNUSED_KHR;
        shader_group.closestHitShader = VK_SHADER_UNUSED_KHR;
        shader_group.anyHitShader = uint32_t(stages.size()); // ahit shader;
        groups.push_back(shader_group);

        ahit_module = create_shader_module("ahit", ahit_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_ANY_HIT_BIT_KHR;
        create_info.module = ahit_module;
        create_info.pName = "ahit";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!call_bytecode.empty())
      {
        auto shader_group = VkRayTracingShaderGroupCreateInfoKHR{};
        shader_group.sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR;
        shader_group.type = VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR;
        shader_group.generalShader = uint32_t(stages.size());
        shader_group.intersectionShader = VK_SHADER_UNUSED_KHR;
        shader_group.closestHitShader = VK_SHADER_UNUSED_KHR;
        shader_group.anyHitShader = VK_SHADER_UNUSED_KHR; // ahit shader;
        groups.push_back(shader_group);

        call_module = create_shader_module("call", call_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_CALLABLE_BIT_KHR;
        create_info.module = call_module;
        create_info.pName = "call";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!task_bytecode.empty())
      {
        task_module = create_shader_module("task", task_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_TASK_BIT_EXT;
        create_info.module = task_module;
        create_info.pName = "as_main";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }

      if (!mesh_bytecode.empty())
      {
        mesh_module = create_shader_module("mesh", mesh_bytecode);

        auto create_info = VkPipelineShaderStageCreateInfo{};
        create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        create_info.stage = VK_SHADER_STAGE_MESH_BIT_EXT;
        create_info.module = mesh_module;
        create_info.pName = "mesh_main";
        create_info.pSpecializationInfo = nullptr;
        stages.push_back(create_info);
      }
    }


    {

    // vertex input info
    const auto get_format = [this](Format format)
    {
      switch (format)
      {
      default: return VK_FORMAT_UNDEFINED;
      case FORMAT_R32G32B32A32_FLOAT: return VK_FORMAT_R32G32B32A32_SFLOAT;
      case FORMAT_R32G32B32A32_UINT: return VK_FORMAT_R32G32B32A32_UINT;
      case FORMAT_R32G32B32A32_SINT: return VK_FORMAT_R32G32B32A32_SINT;
      case FORMAT_R32G32B32_FLOAT: return VK_FORMAT_R32G32B32_SFLOAT;
      case FORMAT_R32G32B32_UINT: return VK_FORMAT_R32G32B32_UINT;
      case FORMAT_R32G32B32_SINT: return VK_FORMAT_R32G32B32_SINT;
      case FORMAT_R16G16B16A16_FLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT;
      case FORMAT_R16G16B16A16_UNORM: return VK_FORMAT_R16G16B16A16_UNORM;
      case FORMAT_R16G16B16A16_UINT: return VK_FORMAT_R16G16B16A16_UINT;
      case FORMAT_R16G16B16A16_SNORM: return VK_FORMAT_R16G16B16A16_SNORM;
      case FORMAT_R16G16B16A16_SINT: return VK_FORMAT_R16G16B16A16_SINT;
      case FORMAT_R32G32_FLOAT: return VK_FORMAT_R32G32_SFLOAT;
      case FORMAT_R32G32_UINT: return VK_FORMAT_R32G32_UINT;
      case FORMAT_R32G32_SINT: return VK_FORMAT_R32G32_SINT;
      case FORMAT_D32_FLOAT_S8X24_UINT: return VK_FORMAT_D32_SFLOAT_S8_UINT;
      case FORMAT_R8G8B8A8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM;
      case FORMAT_R8G8B8A8_SRGB: return VK_FORMAT_R8G8B8A8_SRGB;
      case FORMAT_R8G8B8A8_UINT: return VK_FORMAT_R8G8B8A8_UINT;
      case FORMAT_R8G8B8A8_SNORM: return VK_FORMAT_R8G8B8A8_SNORM;
      case FORMAT_R8G8B8A8_SINT: return VK_FORMAT_R8G8B8A8_SINT;
      case FORMAT_R16G16_FLOAT: return VK_FORMAT_R16G16_SFLOAT;
      case FORMAT_R16G16_UNORM: return VK_FORMAT_R16G16_UNORM;
      case FORMAT_R16G16_UINT: return VK_FORMAT_R16G16_UINT;
      case FORMAT_R16G16_SNORM: return VK_FORMAT_R16G16_SNORM;
      case FORMAT_R16G16_SINT: return VK_FORMAT_R16G16_SINT;
      case FORMAT_D32_FLOAT: return VK_FORMAT_D32_SFLOAT;
      case FORMAT_R32_FLOAT: return VK_FORMAT_R32_SFLOAT;
      case FORMAT_R32_UINT: return VK_FORMAT_R32_UINT;
      case FORMAT_R32_SINT: return VK_FORMAT_R32_SINT;
      case FORMAT_D24_UNORM_S8_UINT: return VK_FORMAT_D24_UNORM_S8_UINT;
      case FORMAT_R8G8_UNORM: return VK_FORMAT_R8G8_UNORM;
      case FORMAT_R8G8_UINT: return VK_FORMAT_R8G8_UINT;
      case FORMAT_R8G8_SNORM: return VK_FORMAT_R8G8_SNORM;
      case FORMAT_R8G8_SINT: return VK_FORMAT_R8G8_SINT;
      case FORMAT_R16_FLOAT: return VK_FORMAT_R16_SFLOAT;
      case FORMAT_D16_UNORM: return VK_FORMAT_D16_UNORM;
      case FORMAT_R16_UNORM: return VK_FORMAT_R16_UNORM;
      case FORMAT_R16_UINT: return VK_FORMAT_R16_UINT;
      case FORMAT_R16_SNORM: return VK_FORMAT_R16_SNORM;
      case FORMAT_R16_SINT: return VK_FORMAT_R16_SINT;
      case FORMAT_R8_UNORM: return VK_FORMAT_R8_UNORM;
      case FORMAT_R8_UINT: return VK_FORMAT_R8_UINT;
      case FORMAT_R8_SNORM: return VK_FORMAT_R8_SNORM;
      case FORMAT_R8_SINT: return VK_FORMAT_R8_SINT;
      case FORMAT_BC1_UNORM: return VK_FORMAT_BC1_RGB_UNORM_BLOCK;
      case FORMAT_BC1_SRGB: return VK_FORMAT_BC1_RGB_SRGB_BLOCK;
      case FORMAT_BC2_UNORM: return VK_FORMAT_BC2_UNORM_BLOCK;
      case FORMAT_BC2_SRGB: return VK_FORMAT_BC2_SRGB_BLOCK;
      case FORMAT_BC3_UNORM: return VK_FORMAT_BC3_UNORM_BLOCK;
      case FORMAT_BC3_SRGB: return VK_FORMAT_BC3_SRGB_BLOCK;
      case FORMAT_BC4_UNORM: return VK_FORMAT_BC4_UNORM_BLOCK;
      case FORMAT_BC4_SNORM: return VK_FORMAT_BC4_SNORM_BLOCK;
      case FORMAT_BC5_UNORM: return VK_FORMAT_BC5_UNORM_BLOCK;
      case FORMAT_BC5_SNORM: return VK_FORMAT_BC5_SNORM_BLOCK;
      case FORMAT_B5G6R5_UNORM: return VK_FORMAT_B5G6R5_UNORM_PACK16;
      case FORMAT_B5G5R5A1_UNORM: return VK_FORMAT_B5G5R5A1_UNORM_PACK16;
      case FORMAT_B8G8R8A8_UNORM: return VK_FORMAT_B8G8R8A8_UNORM;
      case FORMAT_B8G8R8A8_SRGB: return VK_FORMAT_B8G8R8A8_SRGB;
      case FORMAT_BC6H_UF16: return VK_FORMAT_BC6H_UFLOAT_BLOCK;
      case FORMAT_BC6H_SF16: return VK_FORMAT_BC6H_SFLOAT_BLOCK;
      case FORMAT_BC7_UNORM: return VK_FORMAT_BC7_UNORM_BLOCK;
      case FORMAT_BC7_SRGB: return VK_FORMAT_BC7_SRGB_BLOCK;
      }
    };

    auto desc_max = 0u;
    std::map<uint32_t, VkVertexInputBindingDescription> desc_map;

    input_attributes.resize(ia_state.attributes.size());
    for (uint32_t i = 0; i < uint32_t(input_attributes.size()); ++i)
    {
      input_attributes[i].location = i;
      input_attributes[i].binding = ia_state.attributes[i].slot;
      input_attributes[i].format = get_format(ia_state.attributes[i].format);
      input_attributes[i].offset = ia_state.attributes[i].offset;

      const auto& attribute = ia_state.attributes[i];
      desc_map[attribute.slot] = { attribute.slot, attribute.stride, attribute.instance ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX };
      desc_max = std::max(desc_max, attribute.slot);
    }

    input_bindings.resize(desc_max + 1, VkVertexInputBindingDescription{ 0, 0, VK_VERTEX_INPUT_RATE_VERTEX });
    for (const auto& desc_item : desc_map)
    {
      input_bindings[desc_item.first] = desc_item.second;
    }

    input_state.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    input_state.vertexBindingDescriptionCount = uint32_t(input_bindings.size());
    input_state.pVertexBindingDescriptions = input_bindings.data();
    input_state.vertexAttributeDescriptionCount = uint32_t(input_attributes.size());
    input_state.pVertexAttributeDescriptions = input_attributes.data();

    use_mesh_pipeline = ia_state.topology == TOPOLOGY_UNKNOWN;

    // input assembly
    const auto get_topology = [](Topology topology)
    {
      switch (topology)
      {
      default:                          return VkPrimitiveTopology(-1);
      case TOPOLOGY_POINTLIST:          return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
      case TOPOLOGY_LINELIST:           return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
      case TOPOLOGY_LINESTRIP:          return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
      case TOPOLOGY_TRIANGLELIST:       return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
      case TOPOLOGY_TRIANGLESTRIP:      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
      case TOPOLOGY_LINELIST_ADJ:       return VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY;
      case TOPOLOGY_LINESTRIP_ADJ:      return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY;
      case TOPOLOGY_TRIANGLELIST_ADJ:   return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST_WITH_ADJACENCY;
      case TOPOLOGY_TRIANGLESTRIP_ADJ:  return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP_WITH_ADJACENCY;
      //case TOPOLOGY_PATCH_LIST: return VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
      }
    };

    assembly_state.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly_state.topology = get_topology(ia_state.topology);
    assembly_state.primitiveRestartEnable = VK_FALSE;

    // viewport state
    raster_viewports.resize(rc_state.viewports.size());
    for (uint32_t i = 0; i < uint32_t(raster_viewports.size()); ++i)
    {
      const auto& viewport = rc_state.viewports[i];
      raster_viewports[i].x = viewport.origin_x;
      raster_viewports[i].y = viewport.origin_y;
      raster_viewports[i].width = viewport.extent_x;
      raster_viewports[i].height = viewport.extent_y;
      raster_viewports[i].minDepth = viewport.min_z;
      raster_viewports[i].maxDepth = viewport.max_z;
    }

    raster_scissors.resize(rc_state.viewports.size());
    for (uint32_t i = 0; i < uint32_t(rc_state.viewports.size()); ++i)
    {
      raster_scissors[i].offset = { (int32_t)rc_state.viewports[i].origin_x, (int32_t)rc_state.viewports[i].origin_y };
      raster_scissors[i].extent = { (uint32_t)rc_state.viewports[i].extent_x, (uint32_t)rc_state.viewports[i].extent_y };
    }

    viewport_state.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport_state.viewportCount = uint32_t(raster_viewports.size());
    viewport_state.pViewports = raster_viewports.data();
    viewport_state.scissorCount = uint32_t(raster_scissors.size());
    viewport_state.pScissors = raster_scissors.data();

    // rasterization state
    const auto get_fill = [](Fill fill)
    {
      switch (fill)
      {
      default:           return VK_POLYGON_MODE_FILL;
      case FILL_POINT:   return VK_POLYGON_MODE_POINT;
      case FILL_LINE:    return VK_POLYGON_MODE_LINE;
      case FILL_SOLID:   return VK_POLYGON_MODE_FILL;
      }
    };

    const auto get_cull = [](Cull cull)
    {
      switch (cull)
      {
      default:          return VK_CULL_MODE_NONE;
      case CULL_NONE:   return VK_CULL_MODE_NONE;
      case CULL_FRONT:  return VK_CULL_MODE_FRONT_BIT;
      case CULL_BACK:   return VK_CULL_MODE_BACK_BIT;
      }
    };

    rasterization_state.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterization_state.depthClampEnable = VK_FALSE;
    rasterization_state.rasterizerDiscardEnable = VK_FALSE;
    rasterization_state.polygonMode = get_fill(rc_state.fill_mode);
    rasterization_state.lineWidth = rc_state.line_width;
    rasterization_state.cullMode = get_cull(rc_state.cull_mode);
    rasterization_state.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rasterization_state.depthBiasEnable = VK_FALSE;
    rasterization_state.depthBiasConstantFactor = 0.0f;
    rasterization_state.depthBiasClamp = 0.0f;
    rasterization_state.depthBiasSlopeFactor = 0.0f;

    // multisample state
    multisample_state.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample_state.sampleShadingEnable = VK_FALSE;
    multisample_state.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    multisample_state.minSampleShading = 1.0f;
    multisample_state.pSampleMask = nullptr;
    multisample_state.alphaToCoverageEnable = om_state.atc_enabled ? VK_TRUE : VK_FALSE;
    multisample_state.alphaToOneEnable = VK_FALSE;

    // color blend
    const auto get_operand = [](Operand operand)
    {
      switch (operand)
      {
      default:                         return VK_BLEND_FACTOR_ZERO;
      case OPERAND_ZERO:               return VK_BLEND_FACTOR_ZERO;
      case OPERAND_ONE:                return VK_BLEND_FACTOR_ONE;
      case OPERAND_SRC_COLOR:          return VK_BLEND_FACTOR_SRC_COLOR;
      case OPERAND_INV_SRC_COLOR:      return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
      case OPERAND_SRC_ALPHA:          return VK_BLEND_FACTOR_SRC_ALPHA;
      case OPERAND_INV_SRC_ALPHA:      return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      case OPERAND_DEST_ALPHA:         return VK_BLEND_FACTOR_DST_ALPHA;
      case OPERAND_INV_DEST_ALPHA:     return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
      case OPERAND_DEST_COLOR:         return VK_BLEND_FACTOR_DST_COLOR;
      case OPERAND_INV_DEST_COLOR:     return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
      case OPERAND_SRC_ALPHA_SAT:      return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
      }
    };

    const auto get_operation = [](Operation operation)
    {
      switch (operation)
      {
      default:                        return VK_BLEND_OP_ADD;
      case OPERATION_ADD:             return VK_BLEND_OP_ADD;
      case OPERATION_SUBTRACT:        return VK_BLEND_OP_SUBTRACT;
      case OPERATION_REV_SUBTRACT:    return VK_BLEND_OP_REVERSE_SUBTRACT;
      case OPERATION_MIN:             return VK_BLEND_OP_MIN;
      case OPERATION_MAX:             return VK_BLEND_OP_MAX;
      }
    };


    colorblend_attachments.resize(om_state.target_blends.size());
    for (size_t i = 0; i < om_state.target_blends.size(); ++i)
    {
      colorblend_attachments[i].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
      colorblend_attachments[i].blendEnable = om_state.target_blends[i].blend_enabled ? VK_TRUE : VK_FALSE;
      colorblend_attachments[i].srcColorBlendFactor = get_operand(om_state.target_blends[i].src_color);
      colorblend_attachments[i].dstColorBlendFactor = get_operand(om_state.target_blends[i].dst_color);
      colorblend_attachments[i].colorBlendOp = get_operation(om_state.target_blends[i].blend_color);
      colorblend_attachments[i].srcAlphaBlendFactor = get_operand(om_state.target_blends[i].src_alpha);
      colorblend_attachments[i].dstAlphaBlendFactor = get_operand(om_state.target_blends[i].dst_alpha);
      colorblend_attachments[i].alphaBlendOp = get_operation(om_state.target_blends[i].blend_alpha);
    }

    colorblend_state.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorblend_state.logicOpEnable = VK_FALSE;
    colorblend_state.logicOp = VK_LOGIC_OP_COPY;
    colorblend_state.attachmentCount = uint32_t(colorblend_attachments.size());
    colorblend_state.pAttachments = colorblend_attachments.data();
    colorblend_state.blendConstants[0] = 0.0f;
    colorblend_state.blendConstants[1] = 0.0f;
    colorblend_state.blendConstants[2] = 0.0f;
    colorblend_state.blendConstants[3] = 0.0f;

    // depth stencil state
    const auto get_comparison = [](Comparison comparison)
    {
      switch (comparison)
      {
      default:                          return VK_COMPARE_OP_ALWAYS;
      case COMPARISON_NEVER:            return VK_COMPARE_OP_NEVER;
      case COMPARISON_LESS:             return VK_COMPARE_OP_LESS;
      case COMPARISON_EQUAL:            return VK_COMPARE_OP_EQUAL;
      case COMPARISON_LESS_EQUAL:       return VK_COMPARE_OP_LESS_OR_EQUAL;
      case COMPARISON_GREATER:          return VK_COMPARE_OP_GREATER;
      case COMPARISON_NOT_EQUAL:        return VK_COMPARE_OP_NOT_EQUAL;
      case COMPARISON_GREATER_EQUAL:    return VK_COMPARE_OP_GREATER_OR_EQUAL;
      case COMPARISON_ALWAYS:           return VK_COMPARE_OP_ALWAYS;
      }
    };

    const auto get_action = [](Action action)
    {
      switch (action)
      {
      default:                return VK_STENCIL_OP_KEEP;
      case ACTION_UNKNOWN:    return VK_STENCIL_OP_KEEP;
      case ACTION_KEEP:       return VK_STENCIL_OP_KEEP;
      case ACTION_ZERO:       return VK_STENCIL_OP_ZERO;
      case ACTION_REPLACE:    return VK_STENCIL_OP_REPLACE;
      case ACTION_INCR_SAT:   return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
      case ACTION_DECR_SAT:   return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
      case ACTION_INVERT:     return VK_STENCIL_OP_INVERT;
      case ACTION_INCR:       return VK_STENCIL_OP_INCREMENT_AND_WRAP;
      case ACTION_DECR:       return VK_STENCIL_OP_DECREMENT_AND_WRAP;
      }
    };


    const auto get_control_points = [](Topology topology)
    {
      switch (topology)
      {
      default: return 0;
      case TOPOLOGY_UNKNOWN: return 0;
      case TOPOLOGY_POINTLIST: return 1;
      case TOPOLOGY_LINELIST: return 1;
      case TOPOLOGY_LINESTRIP: return 1;
      case TOPOLOGY_TRIANGLELIST: return 1;
      case TOPOLOGY_TRIANGLESTRIP: return 1;
      case TOPOLOGY_LINELIST_ADJ: return 1;
      case TOPOLOGY_LINESTRIP_ADJ: return 1;
      case TOPOLOGY_TRIANGLELIST_ADJ: return 1;
      case TOPOLOGY_TRIANGLESTRIP_ADJ: return 1;
      case TOPOLOGY_1_CONTROL_POINT_PATCHLIST: return 1;
      case TOPOLOGY_2_CONTROL_POINT_PATCHLIST: return 2;
      case TOPOLOGY_3_CONTROL_POINT_PATCHLIST: return 3;
      case TOPOLOGY_4_CONTROL_POINT_PATCHLIST: return 4;
      case TOPOLOGY_5_CONTROL_POINT_PATCHLIST: return 5;
      case TOPOLOGY_6_CONTROL_POINT_PATCHLIST: return 6;
      case TOPOLOGY_7_CONTROL_POINT_PATCHLIST: return 7;
      case TOPOLOGY_8_CONTROL_POINT_PATCHLIST: return 8;
      case TOPOLOGY_9_CONTROL_POINT_PATCHLIST: return 9;
      case TOPOLOGY_10_CONTROL_POINT_PATCHLIST: return 10;
      case TOPOLOGY_11_CONTROL_POINT_PATCHLIST: return 11;
      case TOPOLOGY_12_CONTROL_POINT_PATCHLIST: return 12;
      case TOPOLOGY_13_CONTROL_POINT_PATCHLIST: return 13;
      case TOPOLOGY_14_CONTROL_POINT_PATCHLIST: return 14;
      case TOPOLOGY_15_CONTROL_POINT_PATCHLIST: return 15;
      case TOPOLOGY_16_CONTROL_POINT_PATCHLIST: return 16;
      case TOPOLOGY_17_CONTROL_POINT_PATCHLIST: return 17;
      case TOPOLOGY_18_CONTROL_POINT_PATCHLIST: return 18;
      case TOPOLOGY_19_CONTROL_POINT_PATCHLIST: return 19;
      case TOPOLOGY_20_CONTROL_POINT_PATCHLIST: return 20;
      case TOPOLOGY_21_CONTROL_POINT_PATCHLIST: return 21;
      case TOPOLOGY_22_CONTROL_POINT_PATCHLIST: return 22;
      case TOPOLOGY_23_CONTROL_POINT_PATCHLIST: return 23;
      case TOPOLOGY_24_CONTROL_POINT_PATCHLIST: return 24;
      case TOPOLOGY_25_CONTROL_POINT_PATCHLIST: return 25;
      case TOPOLOGY_26_CONTROL_POINT_PATCHLIST: return 26;
      case TOPOLOGY_27_CONTROL_POINT_PATCHLIST: return 27;
      case TOPOLOGY_28_CONTROL_POINT_PATCHLIST: return 28;
      case TOPOLOGY_29_CONTROL_POINT_PATCHLIST: return 29;
      case TOPOLOGY_30_CONTROL_POINT_PATCHLIST: return 30;
      case TOPOLOGY_31_CONTROL_POINT_PATCHLIST: return 31;
      case TOPOLOGY_32_CONTROL_POINT_PATCHLIST: return 32;
      }
    };

    VkStencilOpState front_op_state = {};
    front_op_state.failOp = get_action(ds_state.stencil_fface_mode.stencil_fail);
    front_op_state.passOp = get_action(ds_state.stencil_fface_mode.stencil_pass);
    front_op_state.depthFailOp = get_action(ds_state.stencil_fface_mode.depth_fail);
    front_op_state.compareOp = get_comparison(ds_state.stencil_fface_mode.comparison);
    front_op_state.compareMask = ds_state.stencil_rmask;
    front_op_state.writeMask = ds_state.stencil_wmask;
    front_op_state.reference = ds_state.stencil_reference;

    VkStencilOpState back_op_state = {};
    back_op_state.failOp = get_action(ds_state.stencil_bface_mode.stencil_fail);
    back_op_state.passOp = get_action(ds_state.stencil_bface_mode.stencil_pass);
    back_op_state.depthFailOp = get_action(ds_state.stencil_bface_mode.depth_fail);
    back_op_state.compareOp = get_comparison(ds_state.stencil_bface_mode.comparison);
    back_op_state.compareMask = ds_state.stencil_rmask;
    back_op_state.writeMask = ds_state.stencil_wmask;
    back_op_state.reference = ds_state.stencil_reference;

    depthstencil_state.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthstencil_state.depthTestEnable = ds_state.depth_enabled ? VK_TRUE : VK_FALSE;
    depthstencil_state.depthWriteEnable = ds_state.depth_write ? VK_TRUE : VK_FALSE;
    depthstencil_state.depthCompareOp = get_comparison(ds_state.depth_comparison);
    depthstencil_state.depthBoundsTestEnable = VK_FALSE;
    depthstencil_state.stencilTestEnable = ds_state.stencil_enabled ? VK_TRUE : VK_FALSE;
    depthstencil_state.front = front_op_state;
    depthstencil_state.back = back_op_state;
    depthstencil_state.minDepthBounds = 0.0f;
    depthstencil_state.maxDepthBounds = 0.0f;

    tessellation_state.sType = VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO;
    tessellation_state.patchControlPoints = get_control_points(ia_state.topology);
    }
  }

  void VLKConfig::Use()
  {
    for (const auto& batch : batches)
    {
      batch->Use();
    }
  }

  void VLKConfig::Discard()
  {
    if (discarded) return;
    discarded = true;
    for (const auto& batch : batches) batch->Discard();
    batches.clear();

    auto pass = reinterpret_cast<VLKPass*>(&this->GetPass());
    auto device = reinterpret_cast<VLKDevice*>(&pass->GetDevice());

    stages.clear();
    
    if (vert_module)
    {
      vkDestroyShaderModule(device->GetDevice(), vert_module, nullptr);
      vert_module = nullptr;
    }

    if (tesc_module)
    {
      vkDestroyShaderModule(device->GetDevice(), tesc_module, nullptr);
      tesc_module = nullptr;
    }

    if (tese_module)
    {
      vkDestroyShaderModule(device->GetDevice(), tese_module, nullptr);
      tese_module = nullptr;
    }

    if (geom_module)
    {
      vkDestroyShaderModule(device->GetDevice(), geom_module, nullptr);
      geom_module = nullptr;
    }

    if (frag_module)
    {
      vkDestroyShaderModule(device->GetDevice(), frag_module, nullptr);
      frag_module = nullptr;
    }

    if (comp_module)
    {
      vkDestroyShaderModule(device->GetDevice(), comp_module, nullptr);
      comp_module = nullptr;
    }

    //RTX shaders
    if (isec_module)
    {
      vkDestroyShaderModule(device->GetDevice(), isec_module, nullptr);
      isec_module = nullptr;
    }
    if (call_module)
    {
      vkDestroyShaderModule(device->GetDevice(), call_module, nullptr);
      call_module = nullptr;
    }
    if (rgen_module)
    {
      vkDestroyShaderModule(device->GetDevice(), rgen_module, nullptr);
      rgen_module = nullptr;
    }

    if (chit_module)
    {
      vkDestroyShaderModule(device->GetDevice(), chit_module, nullptr);
      chit_module = nullptr;
    }

    if (ahit_module)
    {
      vkDestroyShaderModule(device->GetDevice(), ahit_module, nullptr);
      ahit_module = nullptr;
    }

    if (miss_module)
    {
      vkDestroyShaderModule(device->GetDevice(), miss_module, nullptr);
      miss_module = nullptr;
    }

    if (task_module)
    {
      vkDestroyShaderModule(device->GetDevice(), task_module, nullptr);
      task_module = nullptr;
    }
    
    if (mesh_module)
    {
      vkDestroyShaderModule(device->GetDevice(), mesh_module, nullptr);
      mesh_module = nullptr;
    }
  }

  VLKConfig::VLKConfig(const std::string& name,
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
    InitializeVulkanObject(*this);
  }

  VLKConfig::VLKConfig(const std::string& name,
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
    InitializeVulkanObject(*this);
  }

  VLKConfig::~VLKConfig()
  {
    VLKConfig::Discard();
  }
}
