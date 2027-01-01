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
//#include "d11_mesh.h"

#include <dxgi.h>
#include <d3d11_1.h>

#include <wrl/client.h>

namespace RayGene3D
{
  class D11Batch : public Batch
  {
  protected:
    std::vector<Microsoft::WRL::ComPtr<ID3D11SamplerState>> sampler_states;
    // D3D11 binds an array of borrowed interface pointers.
    std::vector<ID3D11SamplerState*> sampler_items;

  protected:
    std::vector<ID3D11Buffer*> ub_items;
    std::vector<ID3D11Buffer*> sb_items;
    std::vector<ID3D11ShaderResourceView*> rr_items;
    std::vector<ID3D11UnorderedAccessView*> wr_items;

  //public:
  //  Mesh& CreateMesh(const std::string& name,
  //    const std::pair<const Mesh::Subset*, uint32_t>& subsets,
  //    const std::pair<const ViewBinding*, uint32_t>& vtx_views = {},
  //    const std::pair<const ViewBinding*, uint32_t>& idx_views = {}
  //  ) override
  //  {
  //    return meshes.emplace_back(std::make_shared<D11Mesh>(name, *this, subsets, vtx_views, idx_views));
  //  }

  private:
    void PrepareBindings();

  public:
    void Use() override;

  public:
    D11Batch(const std::string& name,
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
    virtual ~D11Batch();
  };
}