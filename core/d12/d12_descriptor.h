#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

namespace RayGene3D
{
  // A retained view can return its index without accessing a destroyed device.
  // Only the allocation bitmap is shared. The device still owns the native heap.
  class D12DescriptorSlot
  {
    std::shared_ptr<std::vector<bool>> slots;
    uint32_t index{ UINT32_MAX };

  public:
    D12DescriptorSlot() = default;
    D12DescriptorSlot(const D12DescriptorSlot&) = delete;
    D12DescriptorSlot& operator=(const D12DescriptorSlot&) = delete;

    void Acquire(const std::shared_ptr<std::vector<bool>>& pool)
    {
      if (slots) throw std::logic_error("Descriptor already allocated");
      const auto free_slot = std::find(pool->begin(), pool->end(), false);
      if (free_slot == pool->end()) throw std::runtime_error("D3D12 descriptor heap exhausted");
      index = static_cast<uint32_t>(free_slot - pool->begin());
      slots = pool;
      *free_slot = true;
    }

    uint32_t GetIndex() const noexcept { return index; }
    explicit operator bool() const noexcept { return bool(slots); }

    ~D12DescriptorSlot()
    {
      if (slots) (*slots)[index] = false;
    }
  };
}
