#pragma once

#include <spirv/unified1/spirv.hpp>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>

namespace RayGene3D
{
  // DXC declares Geometry for fragment PrimitiveId. Vulkan permits Tessellation
  // instead (VUID-PrimitiveId-Fragment-04333), even in a vertex/fragment pipeline.
  inline void AdaptFragmentPrimitiveId(std::span<char> code, bool geometry, bool tessellation,
    const std::string& name)
  {
    if (geometry) return;

    // Config stores bytecode as bytes. Read words without assuming uint32_t alignment.
    const auto word = [&](size_t i) {
      uint32_t value;
      std::memcpy(&value, code.data() + i * sizeof(value), sizeof(value));
      return value;
    };
    const auto words = code.size() / sizeof(uint32_t);
    if (code.size() % sizeof(uint32_t) || words < 5 || word(0) != spv::MagicNumber)
      throw std::runtime_error(name + ": invalid fragment SPIR-V header");

    size_t geometry_operand = 0;
    bool primitive_id = false;
    bool needs_geometry = false;
    for (size_t i = 5; i < words;)
    {
      const auto instruction = word(i);
      const auto count = instruction >> spv::WordCountShift;
      const auto op = instruction & spv::OpCodeMask;
      if (!count || count > words - i)
        throw std::runtime_error(name + ": invalid fragment SPIR-V instruction");

      if (op == spv::OpCapability && count == 2)
      {
        switch (word(i + 1))
        {
        case spv::CapabilityGeometry: geometry_operand = i + 1; break;
        case spv::CapabilityGeometryPointSize:
        case spv::CapabilityGeometryStreams:
        case spv::CapabilityGeometryShaderPassthroughNV:
        case spv::CapabilityMultiViewport: needs_geometry = true; break;
        }
      }
      else if (op == spv::OpDecorate || op == spv::OpMemberDecorate)
      {
        const size_t decoration = op == spv::OpDecorate ? 2 : 3;
        if (count == decoration + 2 && word(i + decoration) == spv::DecorationBuiltIn)
        {
          const auto builtin = word(i + decoration + 1);
          primitive_id |= builtin == spv::BuiltInPrimitiveId;
          needs_geometry |= builtin == spv::BuiltInLayer;
        }
      }
      // All capabilities and decorations precede the function bodies in DXC output.
      if (op == spv::OpFunction) break;
      i += count;
    }

    if (!geometry_operand) return;
    if (!primitive_id || needs_geometry)
      throw std::runtime_error(name + ": fragment shader requires Vulkan geometryShader");
    if (!tessellation)
      throw std::runtime_error(name + ": fragment PrimitiveId requires Vulkan geometryShader or tessellationShader");

    const uint32_t replacement = spv::CapabilityTessellation;
    std::memcpy(code.data() + geometry_operand * sizeof(replacement), &replacement, sizeof(replacement));
  }
}
