// [CHOSEN, not recovered] DX11 renderer: the one decoder of a bf2rhi::CommandList. No graphics API here.
#include "RhiCommandStream.h"
#include <cstring>

namespace bf2rhi {

using namespace stream;

bool replay(const CommandList& list, CommandSink& sink)
{
    const CommandBytes& data = list.data();
    const auto& objects = list.objects();
    auto object = [&](int32_t index) { return index < 0 ? nullptr : objects[index].get(); };
    auto buffer = [&](int32_t i) { return static_cast<Buffer*>(object(i)); };
    auto texture = [&](int32_t i) { return static_cast<Texture*>(object(i)); };
    bool inPass = false;

    for (size_t at = 0; at < data.size();) {
        const uint8_t op = data[at++];
        uint32_t size;
        std::memcpy(&size, &data[at], sizeof size);
        at += sizeof size;
        auto read = [&](auto& arguments) -> const uint8_t* {
            std::memcpy(&arguments, &data[at], sizeof arguments);
            const uint8_t* payload = data.data() + at + sizeof arguments;
            at += sizeof arguments + size;
            return payload;
        };
        switch (op) {
        case OpBeginPass: {
            Pass a;
            read(a);
            PassTargets p = {};
            p.colorCount = a.colorCount;
            for (uint32_t i = 0; i < MaxTargets; ++i)
                p.color[i] = { texture(a.color[i]), a.face[i], a.level[i], static_cast<LoadOp>(a.load[i]),
                               static_cast<StoreOp>(a.store[i]), a.clear[i] };
            p.depth = texture(a.depth);
            p.depthLoad = static_cast<LoadOp>(a.depthLoad);
            p.depthStore = static_cast<StoreOp>(a.depthStore);
            p.clearDepth = a.clearDepth;
            p.clearStencil = a.clearStencil;
            p.depthReadOnly = a.depthReadOnly != 0;
            inPass = true;
            sink.beginPass(p);
            break;
        }
        case OpEndPass: {
            uint8_t unused;
            read(unused);
            inPass = false;
            sink.endPass();
            break;
        }
        case OpViewport: { Viewport v; read(v); sink.viewport(v); break; }
        case OpScissor: { Rect r; read(r); sink.scissor(r); break; }
        case OpClear: { Clear a; read(a); sink.clear(a.flags, a.rgba, a.depth, a.stencil); break; }
        case OpPipeline: { Bind a; read(a); sink.pipeline(static_cast<Pipeline*>(object(a.object))); break; }
        case OpStencilReference: { uint8_t value; read(value); sink.stencilReference(value); break; }
        case OpBlendFactor: { struct { float v[4]; } a; read(a); sink.blendFactor(a.v); break; }
        case OpVertexBuffer: {
            VertexBuffer a;
            read(a);
            sink.vertexBuffer(a.stream, buffer(a.object), a.offset, a.stride);
            break;
        }
        case OpIndexBuffer: {
            IndexBuffer a;
            read(a);
            sink.indexBuffer(buffer(a.object), a.wide != 0, a.offset);
            break;
        }
        case OpConstants: {
            Slot a;
            const uint32_t length = size;
            const uint8_t* payload = read(a);
            sink.constants(static_cast<Stage>(a.stage), a.slot, payload, length);
            break;
        }
        case OpTexture: {
            Slot a;
            read(a);
            sink.texture(static_cast<Stage>(a.stage), a.slot, texture(a.object));
            break;
        }
        case OpSampler: {
            Slot a;
            read(a);
            sink.sampler(static_cast<Stage>(a.stage), a.slot, static_cast<Sampler*>(object(a.object)));
            break;
        }
        case OpDraw: { Draw a; read(a); sink.draw(a.count, a.first); break; }
        case OpDrawIndexed: { Draw a; read(a); sink.drawIndexed(a.count, a.first, a.baseVertex, a.instances); break; }
        case OpUpdateBuffer: {
            UpdateBuffer a;
            const uint32_t length = size;
            const uint8_t* payload = read(a);
            sink.updateBuffer(buffer(a.object), a.offset, payload, length, a.discard != 0);
            break;
        }
        case OpUpdateTexture: {
            UpdateTexture a;
            const uint8_t* payload = read(a);
            sink.updateTexture(texture(a.object), a.region, payload, a.rowPitch, a.slicePitch);
            break;
        }
        case OpCopyTexture: {
            CopyTexture a;
            read(a);
            sink.copyTexture(texture(a.destination), a.to, texture(a.source), a.from);
            break;
        }
        case OpDispatch: {
            Dispatch a;
            const uint32_t length = size;
            const uint8_t* payload = read(a);
            Buffer* writes[MaxComputeWrites];
            Texture* reads[MaxComputeReads];
            for (uint32_t i = 0; i < MaxComputeWrites; ++i) writes[i] = buffer(a.writes[i]);
            for (uint32_t i = 0; i < MaxComputeReads; ++i) reads[i] = texture(a.reads[i]);
            sink.dispatch(static_cast<Compute*>(object(a.program)), writes, reads, payload, length, a.groups);
            break;
        }
        case OpShare: {
            Share a;
            read(a);
            Buffer* buffers[MaxSharedBuffers];
            Texture* textures[MaxSharedTextures];
            for (uint32_t i = 0; i < MaxSharedBuffers; ++i) buffers[i] = buffer(a.buffers[i]);
            for (uint32_t i = 0; i < MaxSharedTextures; ++i) textures[i] = texture(a.textures[i]);
            sink.share(buffers, textures);
            break;
        }
        case OpCopyStorage: {
            CopyStorage a;
            read(a);
            sink.copyStorage(texture(a.destination), a.to, buffer(a.source), a.offset, a.rowPitch);
            break;
        }
        case OpBeginQuery:
        case OpEndQuery: {
            Bind a;
            read(a);
            Query* q = static_cast<Query*>(object(a.object));
            if (op == OpBeginQuery) sink.beginQuery(q);
            else sink.endQuery(q);
            break;
        }
        default:
            return false;
        }
    }
    if (inPass) sink.endPass();
    return true;
}

} // namespace bf2rhi
