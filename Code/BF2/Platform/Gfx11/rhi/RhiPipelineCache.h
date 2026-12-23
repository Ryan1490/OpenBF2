// [CHOSEN, not recovered] DX11 renderer: one immutable pipeline per distinct PipelineDesc (a D3D12 PSO each).
#pragma once
#include "Rhi.h"
#include <atomic>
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
    static uint64_t fresh() { static std::atomic<uint64_t> next{ 1ull << 20 }; return next.fetch_add(1ull << 20); } // distinct per cache object
    static void build(std::string& key, const PipelineDesc& desc);
    mutable std::mutex lock_;
    std::atomic<uint64_t> generation_{ fresh() }; // bumped by clear(): a per-thread last-hit entry from before it is stale
    std::unordered_map<std::string, PipelineRef> pipelines_;
};

} // namespace bf2rhi
