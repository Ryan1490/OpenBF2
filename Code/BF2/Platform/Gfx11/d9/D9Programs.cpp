// [CHOSEN, not recovered] See ../CardPrograms.h.
#include "D9Device.h"
#include "../CardPrograms.h"
#include "../Switch.h"
#include "../fx/Sm5Compiler.h"

namespace bf2gfx11 {
namespace {

struct Program final : CardProgram {
    bf2rhi::ComputeRef compute;
};

bf2d9::Device* deviceOf(IDirect3DDevice9* device) { return device && active() ? static_cast<bf2d9::Device*>(device)->home() : nullptr; }

} // namespace

bool cardPrograms(IDirect3DDevice9* device)
{
    bf2d9::Device* const d = deviceOf(device);
    return d && d->gpu().computes();
}

std::unique_ptr<CardProgram> makeProgram(IDirect3DDevice9* device, const std::string& text, std::string& error)
{
    if (!cardPrograms(device)) return nullptr;
    bf2fx::Bytes code;
    if (!compileSm5(text, "main", ComputeStage, code, error)) return nullptr;
    std::unique_ptr<Program> out(new Program);
    out->compute = deviceOf(device)->gpu().createCompute(code.data(), code.size());
    if (!out->compute) {
        error = deviceOf(device)->gpu().lastError();
        return nullptr;
    }
    return std::unique_ptr<CardProgram>(out.release());
}

IDirect3DVertexBuffer9* makeStorage(IDirect3DDevice9* device, unsigned bytes)
{
    if (!cardPrograms(device) || !bytes) return nullptr;
    bf2d9::Device* const d = deviceOf(device);
    bf2d9::VertexBuffer* const b = new bf2d9::VertexBuffer;
    b->data.device = d;
    b->data.usage = D3DUSAGE_WRITEONLY;
    b->data.pool = D3DPOOL_DEFAULT;
    b->data.vertices = true;
    b->data.storage = true;
    b->data.buffer = d->gpu().createStorage(bytes);
    if (!b->data.buffer) {
        b->Release();
        return nullptr;
    }
    return b;
}

bool runProgram(IDirect3DDevice9* device, const CardProgram& program, IDirect3DVertexBuffer9* const (&writes)[2], IDirect3DBaseTexture9* const (&reads)[4],
                const void* constants, unsigned bytes, unsigned x, unsigned y, unsigned z)
{
    D9_DEVICE_LOCK();
    if (!device || !active() || !x || !y || !z) return false;
    bf2d9::Device* const d = static_cast<bf2d9::Device*>(device);
    bf2rhi::BufferRef buffers[bf2rhi::MaxComputeWrites];
    bf2rhi::TextureRef textures[bf2rhi::MaxComputeReads];
    for (int i = 0; i < 2; ++i)
        if (writes[i] && static_cast<bf2d9::VertexBuffer*>(writes[i])->data.storage) buffers[i] = static_cast<bf2d9::VertexBuffer*>(writes[i])->data.buffer;
    for (int i = 0; i < 4; ++i)
        if (const bf2d9::BaseTexture* const t = reads[i] ? bf2d9::fromInterface(reads[i]) : nullptr)
            if (t->image && t->image->texture && t->image->texture->samples == 1) textures[i] = t->image->texture;
    if (!buffers[0]) return false;
    const uint32_t groups[3] = { x, y, z };
    d->commands().dispatch(static_cast<const Program&>(program).compute, buffers, textures, constants, bytes, groups);
    return true;
}

} // namespace bf2gfx11
