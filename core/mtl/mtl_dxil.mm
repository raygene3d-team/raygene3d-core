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


#include "mtl_dxil.h"

#include <dxc/dxcapi.h>

#include <cstring>
#include <string>

namespace RayGene3D
{
  namespace
  {
    // Releases a COM object (IUnknown) when it goes out of scope.
    template <typename T>
    struct ComPtr
    {
      T* ptr{ nullptr };
      ComPtr() = default;
      ~ComPtr() { if (ptr) ptr->Release(); }
      ComPtr(const ComPtr&) = delete;
      ComPtr& operator=(const ComPtr&) = delete;
      T** operator&() { return &ptr; }
      T* operator->() const { return ptr; }
    };

    std::wstring ToWide(const std::string& text)
    {
      return std::wstring(text.begin(), text.end());
    }

  }

  std::vector<uint32_t> MTLCompileHLSLToSPIRV(const std::string& source,
    const std::string& include_dir,
    const std::string& entry,
    const std::string& profile,
    const std::vector<std::pair<std::string, std::string>>& defines,
    std::string& error)
  {
    ComPtr<IDxcUtils> utils;
    ComPtr<IDxcCompiler3> compiler;
    if (FAILED(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils))) ||
      FAILED(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler))))
    {
      error = "dxcompiler: failed to create DXC instances";
      return {};
    }

    ComPtr<IDxcIncludeHandler> include_handler;
    utils->CreateDefaultIncludeHandler(&include_handler);

    // Mirrors the scripted pipeline (tools/msl/build_msl.sh): -spirv, Vulkan 1.2 target,
    // USE_SPIRV/USE_MSL so the shared shader headers select the Vulkan-compatible branches.
    std::vector<std::wstring> args_storage{
      L"-spirv",
      L"-fspv-target-env=vulkan1.2",
      L"-E", ToWide(entry),
      L"-T", ToWide(profile),
      L"-HV", L"2021",
      L"-D", L"USE_SPIRV=1",
      L"-D", L"USE_MSL=1",
      L"-I", ToWide(include_dir),
    };
    for (const auto& define : defines)
    {
      const std::string value = define.second.empty() ? define.first : define.first + "=" + define.second;
      args_storage.push_back(L"-D");
      args_storage.push_back(ToWide(value));
    }

    std::vector<LPCWSTR> args;
    args.reserve(args_storage.size());
    for (const auto& arg : args_storage) args.push_back(arg.c_str());

    DxcBuffer source_buffer{};
    source_buffer.Ptr = source.data();
    source_buffer.Size = source.size();
    source_buffer.Encoding = DXC_CP_UTF8;

    ComPtr<IDxcResult> result;
    if (FAILED(compiler->Compile(&source_buffer, args.data(), UINT32(args.size()),
      include_handler.ptr, IID_PPV_ARGS(&result))) || !result.ptr)
    {
      error = "dxcompiler: Compile call failed";
      return {};
    }

    HRESULT status = S_OK;
    result->GetStatus(&status);
    if (FAILED(status))
    {
      ComPtr<IDxcBlobUtf8> errors;
      if (result->HasOutput(DXC_OUT_ERRORS) && SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr)) && errors.ptr)
      {
        error.assign(errors->GetStringPointer(), errors->GetStringLength());
      }
      if (error.empty()) error = "dxcompiler: compilation failed";
      return {};
    }

    ComPtr<IDxcBlob> object;
    if (!result->HasOutput(DXC_OUT_OBJECT) ||
      FAILED(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr)) || !object.ptr)
    {
      error = "dxcompiler: no SPIR-V object produced";
      return {};
    }

    // SPIR-V is a stream of 32-bit words; the DXC blob is always 4-byte aligned.
    const auto* words = static_cast<const uint32_t*>(object->GetBufferPointer());
    return std::vector<uint32_t>(words, words + object->GetBufferSize() / sizeof(uint32_t));
  }
}
