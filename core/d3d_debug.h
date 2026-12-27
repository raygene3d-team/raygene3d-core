#pragma once
#include <vector>
#include <wrl/client.h>

namespace RayGene3D
{
  // D3D11 and D3D12 expose the same severity ordering and queue operations.
  template<class Queue, class Message, class DeviceType>
  void LogD3DMessages(DeviceType* device)
  {
    Microsoft::WRL::ComPtr<Queue> queue;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(queue.GetAddressOf()))))
    {
      BLAST_WARN("D3D debug layer unavailable");
      return;
    }
    const auto count = queue->GetNumStoredMessagesAllowedByRetrievalFilter();
    for (UINT64 i = 0; i < count; ++i)
    {
      SIZE_T size = 0;
      if (FAILED(queue->GetMessage(i, nullptr, &size))) continue;
      std::vector<char> storage(size);
      auto* message = reinterpret_cast<Message*>(storage.data());
      if (SUCCEEDED(queue->GetMessage(i, message, &size)) && message->Severity <= 2)
      {
        BLAST_LOG_LEVEL(message->Severity <= 1 ? Logger::Level::Error : Logger::Level::Warning, "D3D %s [%u] %s", message->Severity <= 1 ? "error" : "warning",
          unsigned(message->ID), message->pDescription);
      }
    }
    queue->ClearStoredMessages();
  }
}
