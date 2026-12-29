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

bf2rhi::BufferRef storageOf(IDirect3DVertexBuffer9* buffer)
{
    return buffer && static_cast<bf2d9::VertexBuffer*>(buffer)->data.storage ? static_cast<bf2d9::VertexBuffer*>(buffer)->data.buffer : nullptr;
}
bf2rhi::TextureRef textureOf(IDirect3DBaseTexture9* texture)
{
    const bf2d9::BaseTexture* const t = texture ? bf2d9::fromInterface(texture) : nullptr;
    return t && t->image && t->image->texture && t->image->texture->samples == 1 ? t->image->texture : nullptr;
}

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
    return runProgram(device, program, writes, 2u, reads, constants, bytes, x, y, z);
}

bool runProgram(IDirect3DDevice9* device, const CardProgram& program, IDirect3DVertexBuffer9* const* writes, unsigned howMany, IDirect3DBaseTexture9* const (&reads)[4],
                const void* constants, unsigned bytes, unsigned x, unsigned y, unsigned z)
{
    D9_DEVICE_LOCK();
    if (!device || !active() || !x || !y || !z) return false;
    bf2d9::Device* const d = static_cast<bf2d9::Device*>(device);
    bf2rhi::BufferRef buffers[bf2rhi::MaxComputeWrites];
    bf2rhi::TextureRef textures[bf2rhi::MaxComputeReads];
    for (unsigned i = 0; i < howMany && i < bf2rhi::MaxComputeWrites; ++i) buffers[i] = storageOf(writes[i]);
    for (int i = 0; i < 4; ++i) textures[i] = textureOf(reads[i]);
    if (!buffers[0]) return false;
    const uint32_t groups[3] = { x, y, z };
    d->commands().dispatch(static_cast<const Program&>(program).compute, buffers, textures, constants, bytes, groups);
    return true;
}

bool writeStorage(IDirect3DDevice9* device, IDirect3DVertexBuffer9* storage, unsigned offset, const void* data, unsigned bytes)
{
    D9_DEVICE_LOCK();
    const bf2rhi::BufferRef to = device && active() ? storageOf(storage) : nullptr;
    if (!to || !data || !bytes || offset + bytes > to->size) return false;
    static_cast<bf2d9::Device*>(device)->commands().updateBuffer(to, offset, data, bytes, false);
    return true;
}

bool storageToTexture(IDirect3DDevice9* device, IDirect3DVertexBuffer9* storage, unsigned offset, unsigned rowBytes, IDirect3DBaseTexture9* texture, unsigned x, unsigned y, unsigned width, unsigned height)
{
    D9_DEVICE_LOCK();
    const bf2rhi::BufferRef from = device && active() ? storageOf(storage) : nullptr;
    const bf2rhi::TextureRef to = device && active() ? textureOf(texture) : nullptr;
    if (!from || !to || !width || !height || rowBytes % 256 || offset % 512 || offset + rowBytes * height > from->size) return false;
    bf2rhi::Region region;
    region.x = x;
    region.y = y;
    region.width = width;
    region.height = height;
    static_cast<bf2d9::Device*>(device)->commands().copyStorage(to, region, from, offset, rowBytes);
    return true;
}

bool shareWithDraws(IDirect3DDevice9* device, IDirect3DVertexBuffer9* const (&buffers)[3], IDirect3DBaseTexture9* const (&textures)[3])
{
    D9_DEVICE_LOCK();
    if (!cardPrograms(device)) return false;
    bf2rhi::BufferRef b[bf2rhi::MaxSharedBuffers];
    bf2rhi::TextureRef t[bf2rhi::MaxSharedTextures];
    for (int i = 0; i < 3; ++i) { b[i] = storageOf(buffers[i]); t[i] = textureOf(textures[i]); }
    static_cast<bf2d9::Device*>(device)->commands().share(b, t);
    return true;
}

} // namespace bf2gfx11
