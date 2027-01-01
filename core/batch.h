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
#include "view.h"
//#include "mesh.h"

namespace RayGene3D
{
  class Config;

  class Batch : public Usable //TODO Rename into Batch
  {
  protected:
    Config& config;

  public:
    using SBOffset = std::optional<std::array<uint32_t, 4>>;
    using PushData = std::optional<std::array<uint8_t, 128>>;

  public:
    static const uint32_t va_limit =16u;
    static const uint32_t ia_limit = 1u;

  public:
    struct Graphic
    {
      uint32_t idx_count{ 0 };
      uint32_t ins_count{ 0 };
      uint32_t idx_offset{ 0 };
      uint32_t vtx_offset{ 0 };
      uint32_t ins_offset{ 0 };
    };

    struct Compute
    {
      uint32_t grid_x{ 0 };
      uint32_t grid_y{ 0 };
      uint32_t grid_z{ 0 };
    };

  public:
    struct Entity
    {
      std::vector<ViewBinding> va_views; //vertex arrays
      std::vector<ViewBinding> ia_views; //index_arrays
      ViewBinding arg_view;
      Range ins_or_grid_x;
      Range vtx_or_grid_y;
      Range idx_or_grid_z;
      SBOffset sb_offset{ std::nullopt };
      PushData push_data{ std::nullopt };
    };

  public:
    struct Sampler
    {
      enum Filtering
      {
        FILTERING_UNKNOWN = 0,
        FILTERING_NEAREST = 1,
        FILTERING_LINEAR = 2,
        FILTERING_ANISOTROPIC = 3,
      };

      enum Addressing
      {
        ADDRESSING_UNKNOWN = 0,
        ADDRESSING_REPEAT = 1,
        ADDRESSING_MIRROR = 2,
        ADDRESSING_CLAMP = 3,
        ADDRESSING_BORDER = 4,
      };

      enum Comparison
      {
        COMPARION_UNKNOWN = 0,
        COMPARISON_NEVER = 1,
        COMPARISON_LESS = 2,
        COMPARISON_EQUAL = 3,
        COMPARISON_LESS_EQUAL = 4,
        COMPARISON_GREATER = 5,
        COMPARISON_NOT_EQUAL = 6,
        COMPARISON_GREATER_EQUAL = 7,
        COMPARISON_ALWAYS = 8,
      };

      Filtering filtering{ FILTERING_LINEAR };
      int anisotropy{ 16 };
      Addressing addressing{ ADDRESSING_CLAMP };
      Comparison comparison{ COMPARISON_NEVER };
      float color[4]{ 0.0f, 0.0f, 0.0f, 0.0f };
      float min_lod{-FLT_MAX };
      float max_lod{ FLT_MAX };
      float bias_lod{ 0.0f };
    };

  protected:
    std::vector<Entity> entities;

  protected:
    std::vector<Sampler> samplers;

  protected:
    std::vector<ViewBinding> ub_views; //uniform buffers
    std::vector<ViewBinding> sb_views; //shifted buffers

  protected:
    std::vector<ViewBinding> ri_views; //read-only images
    std::vector<ViewBinding> wi_views; //read-write images

  protected:
    std::vector<ViewBinding> rb_views; //read-only buffers
    std::vector<ViewBinding> wb_views; //read-write buffers

    template<class Visitor>
    void ForEachBoundView(Visitor visit) const
    {
      for (const auto& entity : entities)
      {
        for (const auto& view : entity.va_views) visit(view);
        for (const auto& view : entity.ia_views) visit(view);
        visit(entity.arg_view);
      }
      for (const auto* group : { &ub_views, &sb_views, &ri_views, &wi_views, &rb_views, &wb_views })
        for (const auto& view : *group) visit(view);
    }

  //protected:
  //  std::list<std::unique_ptr<Mesh>> meshes;
    
  public:
    Config& GetConfig() { return config; }
    const Config& GetConfig() const { return config; }

  //public:
  //  virtual Mesh& CreateMesh(const std::string& name,
  //    const std::pair<const Mesh::Subset*, uint32_t>& subsets,
  //    const std::pair<const ViewBinding*, uint32_t>& vtx_views = {},
  //    const std::pair<const ViewBinding*, uint32_t>& idx_views = {}
  //  ) = 0;
  //  void VisitMesh(std::function<void(const std::shared_ptr<Mesh>&)> visitor) { for (const auto& mesh : meshes) visitor(mesh); }
  //  void DestroyMesh(const std::shared_ptr<Mesh>& mesh) { meshes.remove(mesh); }

  public:
    void Use() override = 0;

  public:
    Batch(const std::string& name,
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
    virtual ~Batch();
  };

}