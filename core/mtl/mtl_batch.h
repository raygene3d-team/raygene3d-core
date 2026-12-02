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
#ifndef __OBJC__
#error "mtl_batch.h must be included only from Objective-C++ (.mm) files"
#endif
#include "../batch.h"
#import <Metal/Metal.h>

namespace RayGene3D
{
  // Metal shares one buffer index table between vertex-array slots and shader resources.
  // Vertex-array slots are offset by this base so they never collide with the shader
  // buffers bound at indices 0..N (for example the shadow constant buffer at buffer(0)).
  inline constexpr uint32_t MTL_VERTEX_BUFFER_BASE = 16u;

  class MTLBatch : public Batch
  {
  protected:
    std::vector<id<MTLSamplerState>> sampler_states; // owned

  public:
    const std::vector<id<MTLSamplerState>>& GetSamplerStates() const { return sampler_states; }

  public:
    void Initialize() override;
    void Use() override;
    void Discard() override;

  public:
    MTLBatch(const std::string& name,
      Config& config,
      const std::pair<const Batch::Entity*, size_t>& entities,
      const std::pair<const Batch::Sampler*, size_t>& samplers,
      const std::pair<const std::shared_ptr<View>*, size_t>& ub_views,
      const std::pair<const std::shared_ptr<View>*, size_t>& sb_views,
      const std::pair<const std::shared_ptr<View>*, size_t>& ri_views,
      const std::pair<const std::shared_ptr<View>*, size_t>& wi_views,
      const std::pair<const std::shared_ptr<View>*, size_t>& rb_views,
      const std::pair<const std::shared_ptr<View>*, size_t>& wb_views);
    virtual ~MTLBatch();
    MTLBatch(const MTLBatch&) = delete;
    MTLBatch& operator=(const MTLBatch&) = delete;
  };
}
