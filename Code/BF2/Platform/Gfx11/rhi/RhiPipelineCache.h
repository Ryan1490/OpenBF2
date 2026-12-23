// [CHOSEN, not recovered] DX11 renderer: one immutable pipeline per distinct PipelineDesc (a D3D12 PSO each).
#pragma once
#include "Rhi.h"
#include <mutex>
#include <unordered_map>

namespace bf2rhi {

// Safe to call from several recording threads.
class PipelineCache {
public:
    // Empty if the device refuses the description (Device::lastError says why); that is not cached.
    PipelineRef get(Device& device, const PipelineDesc& desc);
    size_t size() const;
    void clear();

    // The bytes that identify a description: every field, objects by id.
    static std::string key(const PipelineDesc& desc);

private:
    static void build(std::string& key, const PipelineDesc& desc);
    mutable std::mutex lock_;
    std::unordered_map<std::string, PipelineRef> pipelines_;
};

} // namespace bf2rhi
