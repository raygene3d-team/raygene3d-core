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

// Umbrella header for the backend device factories. core.cpp includes only this file.
// Each backend factory is declared in its own header and defined in its own translation
// unit, so backend SDK headers (Vulkan, D3D, Metal) never reach core.cpp.
#ifdef RAYGENE_ENABLE_VULKAN
#include "vlk/vlk_factory.h"
#endif

#ifdef RAYGENE_ENABLE_METAL
#include "mtl/mtl_factory.h"
#endif

#ifdef RAYGENE_ENABLE_DX11
#include "d11/d11_factory.h"
#endif
#ifdef RAYGENE_ENABLE_DX12
#include "d12/d12_factory.h"
#endif
