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


#include "pass.h"
#include "resource.h"
#include <stdexcept>

namespace RayGene3D
{
  Pass::Pass(const std::string& name,
    Device& device,
    Pass::Type type,
    uint32_t size_x,
    uint32_t size_y,
    size_t layers,
    const std::pair<const Pass::RTAttachment*, size_t>& rt_attachments,
    const std::pair<const Pass::DSAttachment*, size_t>& ds_attachments)
    : Usable(name)
    , device(device)
    , type(type)
    , size_x(size_x)
    , size_y(size_y)
    , layers(layers)
    , rt_attachments(rt_attachments.first, rt_attachments.first + rt_attachments.second)
    , ds_attachments(ds_attachments.first, ds_attachments.first + ds_attachments.second)
  {
    const auto validate = [&](const auto& attachments) {
      for (const auto& item : attachments)
        if (!item.view || &item.view->GetResource().GetDevice() != &device)
          throw std::invalid_argument("Attachment requires a view on this device");
    };
    validate(this->rt_attachments);
    validate(this->ds_attachments);
    for (const auto& item : this->rt_attachments) item.view->AddBinding();
    for (const auto& item : this->ds_attachments) item.view->AddBinding();
  }

  Pass::~Pass()
  {
    for (const auto& item : rt_attachments) if (item.view) item.view->RemoveBinding();
    for (const auto& item : ds_attachments) if (item.view) item.view->RemoveBinding();
  }
}
