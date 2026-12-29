// [CHOSEN, not recovered] DX11 renderer: recording side of bf2rhi::CommandList. No graphics API here.
#include "RhiCommandStream.h"
#include <atomic>
#include <cstring>

namespace bf2rhi {

using namespace stream;

Object::Object() : id([] { static std::atomic<uint64_t> next(1); return next.fetch_add(1); }()) {}

void CommandList::reset()
{
    data_.clear();
    objects_.clear();
    inPass_ = false;
    lastUse_ = false;
}

template<class T> uint8_t* CommandList::put(uint8_t op, const T& arguments, const void* payload, uint32_t size)
{
    uint8_t* to = data_.grow(1 + sizeof size + sizeof(T) + size);
    *to++ = op;
    std::memcpy(to, &size, sizeof size);
    to += sizeof size;
    std::memcpy(to, &arguments, sizeof(T));
    if (size && payload) std::memcpy(to + sizeof(T), payload, size);
    return to + sizeof(T);
}

int32_t CommandList::keep(const std::shared_ptr<Object>& object)
{
    if (!object) return -1;
    for (size_t i = objects_.size(), n = 0; i > 0 && n < 8; --i, ++n)
        if (objects_[i - 1] == object) return static_cast<int32_t>(i - 1);
    objects_.push_back(object);
    return static_cast<int32_t>(objects_.size() - 1);
}

void CommandList::beginPass(const PassDesc& pass)
{
    endPass();
    Pass a = {};
    a.colorCount = pass.colorCount < MaxTargets ? pass.colorCount : MaxTargets;
    for (uint32_t i = 0; i < MaxTargets; ++i) {
        const PassColor& c = pass.color[i];
        const bool used = i < a.colorCount;
        a.color[i] = used ? keep(c.texture) : -1;
        a.face[i] = used ? c.face : 0;
        a.level[i] = used ? c.level : 0;
        a.load[i] = static_cast<uint8_t>(c.load);
        a.store[i] = static_cast<uint8_t>(c.store);
        std::memcpy(a.clear[i], c.clear, sizeof c.clear);
    }
    a.depth = keep(pass.depth);
    a.depthLoad = static_cast<uint8_t>(pass.depthLoad);
    a.depthStore = static_cast<uint8_t>(pass.depthStore);
    a.clearDepth = pass.clearDepth;
    a.clearStencil = pass.clearStencil;
    a.depthReadOnly = pass.depthReadOnly ? 1 : 0;
    put(OpBeginPass, a);
    inPass_ = true;
}

void CommandList::endPass()
{
    if (!inPass_) return;
    put(OpEndPass, uint8_t(0));
    inPass_ = false;
}

void CommandList::setViewport(const Viewport& viewport) { put(OpViewport, viewport); }
void CommandList::setScissor(const Rect& rect) { put(OpScissor, rect); }

void CommandList::clear(uint32_t flags, const float rgba[4], float depth, uint8_t stencil)
{
    Clear a = {};
    a.flags = flags;
    if (rgba) std::memcpy(a.rgba, rgba, sizeof a.rgba);
    a.depth = depth;
    a.stencil = stencil;
    put(OpClear, a);
}

void CommandList::setPipeline(const PipelineRef& pipeline) { put(OpPipeline, Bind{ keep(pipeline) }); }
void CommandList::setStencilReference(uint8_t value) { put(OpStencilReference, value); }

void CommandList::setBlendFactor(const float rgba[4])
{
    struct { float v[4]; } a;
    std::memcpy(a.v, rgba, sizeof a.v);
    put(OpBlendFactor, a);
}

void CommandList::setVertexBuffer(uint32_t stream, const BufferRef& buffer, uint32_t offset, uint32_t stride)
{
    put(OpVertexBuffer, VertexBuffer{ stream, offset, stride, keep(buffer) });
}

void CommandList::setIndexBuffer(const BufferRef& buffer, bool wide, uint32_t offset)
{
    put(OpIndexBuffer, IndexBuffer{ wide ? 1u : 0u, offset, keep(buffer) });
}

void CommandList::setConstants(Stage stage, uint32_t slot, const void* data, uint32_t size)
{
    put(OpConstants, Slot{ static_cast<uint8_t>(stage), slot, -1 }, data, size);
}

void CommandList::setTexture(Stage stage, uint32_t slot, const TextureRef& texture)
{
    put(OpTexture, Slot{ static_cast<uint8_t>(stage), slot, keep(texture) });
}

void CommandList::setSampler(Stage stage, uint32_t slot, const SamplerRef& sampler)
{
    put(OpSampler, Slot{ static_cast<uint8_t>(stage), slot, keep(sampler) });
}

void CommandList::draw(uint32_t vertices, uint32_t firstVertex) { put(OpDraw, Draw{ vertices, firstVertex, 0, 1 }); }

void CommandList::drawIndexed(uint32_t indices, uint32_t firstIndex, int32_t baseVertex, uint32_t instances)
{
    put(OpDrawIndexed, Draw{ indices, firstIndex, baseVertex, instances });
}

void CommandList::updateBuffer(const BufferRef& buffer, uint32_t offset, const void* data, uint32_t size, bool discard)
{
    // a dynamic buffer is written through upload memory and may change inside a pass
    if (buffer && !buffer->dynamic) endPass();
    put(OpUpdateBuffer, UpdateBuffer{ keep(buffer), offset, discard ? 1u : 0u }, data, size);
}

uint8_t* CommandList::updateBuffer(const BufferRef& buffer, uint32_t offset, uint32_t size, bool discard)
{
    if (buffer && !buffer->dynamic) endPass();
    return put(OpUpdateBuffer, UpdateBuffer{ keep(buffer), offset, discard ? 1u : 0u }, nullptr, size);
}

void CommandList::updateTexture(const TextureRef& texture, const Region& region, const void* data, uint32_t rowPitch,
                                uint32_t slicePitch, uint32_t size)
{
    endPass();
    put(OpUpdateTexture, UpdateTexture{ keep(texture), region, rowPitch, slicePitch }, data, size);
}

uint8_t* CommandList::updateTexture(const TextureRef& texture, const Region& region, uint32_t rowPitch, uint32_t slicePitch, uint32_t size)
{
    endPass();
    return put(OpUpdateTexture, UpdateTexture{ keep(texture), region, rowPitch, slicePitch }, nullptr, size);
}

void CommandList::copyTexture(const TextureRef& destination, const Region& to, const TextureRef& source,
                              const Region& from)
{
    endPass();
    put(OpCopyTexture, CopyTexture{ keep(destination), keep(source), to, from });
}

void CommandList::dispatch(const ComputeRef& program, const BufferRef (&writes)[MaxComputeWrites], const TextureRef (&reads)[MaxComputeReads], const void* constants, uint32_t size,
                           const uint32_t (&groups)[3])
{
    endPass();
    Dispatch d = {};
    d.program = keep(program);
    for (uint32_t i = 0; i < MaxComputeWrites; ++i) d.writes[i] = keep(writes[i]);
    for (uint32_t i = 0; i < MaxComputeReads; ++i) d.reads[i] = keep(reads[i]);
    for (int i = 0; i < 3; ++i) d.groups[i] = groups[i];
    put(OpDispatch, d, constants, size);
}

void CommandList::share(const BufferRef (&buffers)[MaxSharedBuffers], const TextureRef (&textures)[MaxSharedTextures])
{
    endPass();
    Share s = {};
    for (uint32_t i = 0; i < MaxSharedBuffers; ++i) s.buffers[i] = keep(buffers[i]);
    for (uint32_t i = 0; i < MaxSharedTextures; ++i) s.textures[i] = keep(textures[i]);
    put(OpShare, s);
}

void CommandList::copyStorage(const TextureRef& destination, const Region& to, const BufferRef& source, uint32_t offset, uint32_t rowPitch)
{
    endPass();
    put(OpCopyStorage, CopyStorage{ keep(destination), keep(source), to, offset, rowPitch });
}

void CommandList::beginQuery(const QueryRef& query) { put(OpBeginQuery, Bind{ keep(query) }); }
void CommandList::endQuery(const QueryRef& query) { put(OpEndQuery, Bind{ keep(query) }); }

} // namespace bf2rhi
