// [CHOSEN, not recovered] DX11 renderer: pipeline cache. No graphics API here.
#include "RhiPipelineCache.h"

namespace bf2rhi {
namespace {

// Single values only: whole structs would put their padding into the key.
template<class T> void add(std::string& key, const T& value)
{
    key.append(reinterpret_cast<const char*>(&value), sizeof value);
}

void add(std::string& key, const StencilFace& f)
{
    add(key, f.fail);
    add(key, f.depthFail);
    add(key, f.pass);
    add(key, f.compare);
}

} // namespace

std::string PipelineCache::key(const PipelineDesc& d)
{
    std::string key;
    build(key, d);
    return key;
}

void PipelineCache::build(std::string& key, const PipelineDesc& d)
{
    key.clear();
    key.reserve(256);
    add(key, d.vertex ? d.vertex->id : uint64_t(0));
    add(key, d.pixel ? d.pixel->id : uint64_t(0));
    add(key, d.topology);
    add(key, static_cast<uint32_t>(d.elements.size()));
    for (const VertexElement& e : d.elements) {
        key += e.semantic;
        key += '\0';
        add(key, e.semanticIndex);
        add(key, e.stream);
        add(key, e.offset);
        add(key, e.format);
        add(key, e.instanceStep);
    }
    add(key, d.raster.cull);
    add(key, d.raster.fill);
    add(key, d.raster.scissor);
    add(key, d.raster.pixelCentre);
    add(key, d.raster.depthBias);
    add(key, d.raster.slopeBias);
    add(key, d.depth.test);
    add(key, d.depth.write);
    add(key, d.depth.compare);
    add(key, d.depth.stencil);
    add(key, d.depth.readMask);
    add(key, d.depth.writeMask);
    add(key, d.depth.front);
    add(key, d.depth.back);
    add(key, d.blend.enable);
    add(key, d.blend.src);
    add(key, d.blend.dst);
    add(key, d.blend.srcAlpha);
    add(key, d.blend.dstAlpha);
    add(key, d.blend.op);
    add(key, d.blend.opAlpha);
    add(key, d.blend.writeMask);
    add(key, d.colorFormats);
    add(key, d.depthFormat);
    add(key, d.samples);
    add(key, d.sampleMask);
    add(key, d.blend.alphaToCoverage);
}

PipelineRef PipelineCache::get(Device& device, const PipelineDesc& desc)
{
    // [CHOSEN, not recovered] Per thread: the key buffer is reused (no allocation per call). No pipeline is remembered by a thread: it would hold the
    // device until this library is unloaded, where the driver waits for its own threads for ever. The draws remember theirs (Device::pipelineSlots_).
    static thread_local std::string text;
    build(text, desc);
    std::lock_guard<std::mutex> lock(lock_);
    const auto found = pipelines_.find(text);
    if (found != pipelines_.end()) return found->second;
    PipelineRef out = device.createPipeline(desc);
    if (out) pipelines_.emplace(text, out);
    return out;
}

size_t PipelineCache::size() const
{
    std::lock_guard<std::mutex> lock(lock_);
    return pipelines_.size();
}

void PipelineCache::clear()
{
    std::lock_guard<std::mutex> lock(lock_);
    pipelines_.clear();
}

} // namespace bf2rhi
