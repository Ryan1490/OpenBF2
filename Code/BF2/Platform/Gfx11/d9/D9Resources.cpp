// [CHOSEN, not recovered] DX11 renderer: textures, surfaces and buffers of the D3D9 shaped layer.
#include "D9Device.h"
#include "../Switch.h"
#include "../../../Core/DepthMode.h"
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cstdlib>

namespace bf2d9 {

using bf2rhi::Format;

const FormatMap* findFormat(D3DFORMAT format)
{
    static const FormatMap kFormats[] = {
        { D3DFMT_A8R8G8B8, Format::BGRA8, 4, false, Convert::None },
        { D3DFMT_X8R8G8B8, Format::BGRX8, 4, false, Convert::None },
        { D3DFMT_A8B8G8R8, Format::RGBA8, 4, false, Convert::None },
        { D3DFMT_X8B8G8R8, Format::RGBA8, 4, false, Convert::A8B8G8R8X },
        { D3DFMT_R8G8B8, Format::BGRX8, 3, false, Convert::R8G8B8 },
        { D3DFMT_R5G6B5, Format::B5G6R5, 2, false, Convert::None },
        { D3DFMT_A1R5G5B5, Format::BGR5A1, 2, false, Convert::None },
        { D3DFMT_X1R5G5B5, Format::BGR5A1, 2, false, Convert::X1R5G5B5 },
        { D3DFMT_A4R4G4B4, Format::BGRA4, 2, false, Convert::None },
        { D3DFMT_X4R4G4B4, Format::BGRA4, 2, false, Convert::X4R4G4B4 },
        { D3DFMT_L8, Format::BGRA8, 1, false, Convert::L8 },       // D3D9 reads (L, L, L, 1)
        { D3DFMT_A8L8, Format::BGRA8, 2, false, Convert::A8L8 },   // (L, L, L, A)
        { D3DFMT_A8, Format::A8, 1, false, Convert::None },
        { D3DFMT_L16, Format::R16, 2, false, Convert::None },      // replicated by the shader if ever needed
        { D3DFMT_G16R16, Format::RG16, 4, false, Convert::None },
        { D3DFMT_A16B16G16R16, Format::RGBA16, 8, false, Convert::None },
        { D3DFMT_R16F, Format::R16F, 2, false, Convert::None },
        { D3DFMT_G16R16F, Format::RG16F, 4, false, Convert::None },
        { D3DFMT_A16B16G16R16F, Format::RGBA16F, 8, false, Convert::None },
        { D3DFMT_R32F, Format::R32F, 4, false, Convert::None },
        { D3DFMT_G32R32F, Format::RG32F, 8, false, Convert::None },
        { D3DFMT_A32B32G32R32F, Format::RGBA32F, 16, false, Convert::None },
        { D3DFMT_V8U8, Format::RG8Snorm, 2, false, Convert::None },
        { D3DFMT_Q8W8V8U8, Format::RGBA8Snorm, 4, false, Convert::None },
        { D3DFMT_DXT1, Format::BC1, 8, true, Convert::None },
        { D3DFMT_DXT2, Format::BC2, 16, true, Convert::None },
        { D3DFMT_DXT3, Format::BC2, 16, true, Convert::None },
        { D3DFMT_DXT4, Format::BC3, 16, true, Convert::None },
        { D3DFMT_DXT5, Format::BC3, 16, true, Convert::None },
        { D3DFMT_D16, Format::D16, 2, false, Convert::None },
        { D3DFMT_D16_LOCKABLE, Format::D16, 2, false, Convert::None },
        { D3DFMT_D24S8, Format::D24S8, 4, false, Convert::None },
        { D3DFMT_D24X8, Format::D24S8, 4, false, Convert::None },
        { static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')), Format::D24S8, 4, false, Convert::None },
        { static_cast<D3DFORMAT>(MAKEFOURCC('D', 'F', '2', '4')), Format::D24S8, 4, false, Convert::None },
        { static_cast<D3DFORMAT>(MAKEFOURCC('D', 'F', '1', '6')), Format::D16, 2, false, Convert::None },
        { D3DFMT_D32, Format::D32F, 4, false, Convert::None },
        // The colour target without memory that depth-only passes bind in Direct3D 9: here the smallest real one.
        { static_cast<D3DFORMAT>(MAKEFOURCC('N', 'U', 'L', 'L')), Format::R8, 1, false, Convert::None },
        { D3DFMT_D32F_LOCKABLE, Format::D32F, 4, false, Convert::None },
    };
    for (const FormatMap& f : kFormats)
        if (f.d3d == format) {
            // Core/DepthMode.h: the depth buffers of the world. D24X8 and D16 are shadow maps, with projections of their own.
            static const FormatMap kReversed[] = {
                { D3DFMT_D24S8, Format::ReversedDepth, 4, false, Convert::None },
                { static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')), Format::ReversedDepth, 4, false, Convert::None },
                { static_cast<D3DFORMAT>(MAKEFOURCC('D', 'F', '2', '4')), Format::ReversedDepth, 4, false, Convert::None },
                { D3DFMT_D32, Format::ReversedDepth, 4, false, Convert::None },
                { D3DFMT_D32F_LOCKABLE, Format::ReversedDepth, 4, false, Convert::None },
            };
            if (bf2depth::reversed())
                for (const FormatMap& r : kReversed)
                    if (r.d3d == format) return &r;
            return &f;
        }
    return nullptr;
}

uint32_t rowBytes(const FormatMap& f, uint32_t width) { return (f.block ? (width + 3) / 4 : width) * f.bytes; }
uint32_t rowCount(const FormatMap& f, uint32_t height) { return f.block ? (height + 3) / 4 : height; }

namespace {

// Bytes per pixel of the uploaded data.
uint32_t uploadBytes(const FormatMap& f)
{
    switch (f.convert) {
    case Convert::L8:
    case Convert::A8L8:
    case Convert::R8G8B8: return 4;
    default: return f.bytes;
    }
}

void convertRow(Convert c, const uint8_t* source, uint8_t* out, uint32_t width)
{
    for (uint32_t x = 0; x < width; ++x) {
        switch (c) {
        case Convert::L8:
            out[0] = out[1] = out[2] = source[x];
            out[3] = 255;
            out += 4;
            break;
        case Convert::A8L8:
            out[0] = out[1] = out[2] = source[x * 2];
            out[3] = source[x * 2 + 1];
            out += 4;
            break;
        case Convert::R8G8B8:
            std::memcpy(out, source + x * 3, 3);
            out[3] = 255;
            out += 4;
            break;
        case Convert::X1R5G5B5:
            out[0] = source[x * 2];
            out[1] = source[x * 2 + 1] | 0x80;
            out += 2;
            break;
        case Convert::X4R4G4B4:
            out[0] = source[x * 2];
            out[1] = source[x * 2 + 1] | 0xF0;
            out += 2;
            break;
        case Convert::A8B8G8R8X:
            std::memcpy(out, source + x * 4, 3);
            out[3] = 255;
            out += 4;
            break;
        default: break;
        }
    }
}

} // namespace

void Image::memoryFor(uint32_t sub)
{
    Level& l = data[sub];
    if (!l.memory.empty()) return;
    l.memory.resize(static_cast<size_t>(l.slice) * l.depth);
    g_heldBytes.textures.fetch_add(static_cast<long long>(l.memory.size()), std::memory_order_relaxed);
}

void Image::upload(uint32_t sub, const RECT* rect)
{
    if (!texture || data[sub].memory.empty()) return;
    const Level& l = data[sub];
    const FormatMap& f = *format;
    RECT r = { 0, 0, static_cast<LONG>(l.width), static_cast<LONG>(l.height) };
    if (rect) r = *rect;
    if (f.block) {
        r.left &= ~3;
        r.top &= ~3;
        r.right = std::min<LONG>(l.width, (r.right + 3) & ~3);
        r.bottom = std::min<LONG>(l.height, (r.bottom + 3) & ~3);
    }
    if (r.right <= r.left || r.bottom <= r.top) return;
    if (sub < 64) uploadedMask |= 1ull << sub;
    const uint32_t width = r.right - r.left, height = r.bottom - r.top;
    const uint32_t columns = rowBytes(f, width), rows = rowCount(f, height);
    const size_t skip = static_cast<size_t>(f.block ? r.top / 4 : r.top) * l.pitch +
                        static_cast<size_t>(f.block ? r.left / 4 : r.left) * f.bytes;
    const uint32_t pitch = f.convert == Convert::None ? columns : width * uploadBytes(f);
    bf2rhi::Region region;
    region.face = sub / levels;
    region.level = sub % levels;
    region.x = r.left;
    region.y = r.top;
    region.width = width;
    region.height = height;
    region.depth = l.depth;
    uint8_t* const packed = device->active().commands().updateTexture(texture, region, pitch, pitch * rows, pitch * rows * l.depth);
    for (uint32_t z = 0; z < l.depth; ++z) {
        for (uint32_t y = 0; y < rows; ++y) {
            const uint8_t* source = l.memory.data() + static_cast<size_t>(z) * l.slice + skip +
                                    static_cast<size_t>(y) * l.pitch;
            uint8_t* out = packed + (static_cast<size_t>(z) * rows + y) * pitch;
            if (f.convert == Convert::None) std::memcpy(out, source, columns);
            else convertRow(f.convert, source, out, width);
        }
    }
    if (faces == 6 && std::getenv("BF2_DX_CUBELOG")) // [TEMP] cube uploads
        std::fprintf(stderr, "[TEMP cube] fmt %u edge %u face %u level %u rect %ldx%ld first bytes %02x %02x %02x %02x\n", unsigned(d3dFormat),
                     unsigned(data[0].width), unsigned(sub / levels), unsigned(sub % levels), long(width), long(height),
                     l.memory[0], l.memory[1], l.memory[2], l.memory[3]);
    device->active().sendUploads();
}

bool Image::download(uint32_t sub)
{
    if (!texture || format->convert != Convert::None || data[sub].depth > 1) return false;
    if (Device::boundContext()) { Device::refuseInContext("texture read-back"); return false; }
    device->flush();
    device->syncGpu();
    std::vector<uint8_t> pixels;
    {   // the queue is empty after syncGpu(); the lock keeps the submit thread out of the context while it is read
        const std::unique_lock<std::mutex> gpu = device->lockGpu();
        if (!device->gpu().readTexture(texture, sub % levels, sub / levels, pixels)) return false;
    }
    memoryFor(sub);
    Level& l = data[sub];
    const uint32_t columns = rowBytes(*format, l.width), rows = rowCount(*format, l.height);
    for (uint32_t y = 0; y < rows && static_cast<size_t>(y + 1) * columns <= pixels.size(); ++y)
        std::memcpy(l.memory.data() + static_cast<size_t>(y) * l.pitch,
                    pixels.data() + static_cast<size_t>(y) * columns, columns);
    return true;
}

void Image::giveBack(uint32_t sub)
{
    // The small levels stay: together they weigh little, and a look at the colour of a picture takes one of them.
    const size_t kSmall = 16 * 1024;
    Level& l = data[sub];
    if (!givesBack || reopened > 2 || l.memory.size() <= kSmall) return;
    g_heldBytes.textures.fetch_sub(static_cast<long long>(l.memory.size()), std::memory_order_relaxed);
    std::vector<uint8_t>().swap(l.memory);
    l.onCardOnly = true;
}

void Image::bringBack(uint32_t sub)
{
    Level& l = data[sub];
    if (!l.onCardOnly) return;
    l.onCardOnly = false;
    if (reopened < 255) ++reopened;
    if (!download(sub)) log("a texture of %ux%u could not be read back from the card", unsigned(l.width), unsigned(l.height));
}

HRESULT Image::lock(uint32_t face, uint32_t level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags)
{
    D9_SHARED_LOCK();
    if (!out || face >= faces || level >= levels || locked) return D3DERR_INVALIDCALL;
    const uint32_t sub = face * levels + level;
    Level& l = data[sub];
    if (flags & D3DLOCK_DISCARD) l.onCardOnly = false;
    else bringBack(sub);
    const bool fresh = l.memory.empty();
    memoryFor(sub);
    // memory kept from earlier locks is current unless the GPU writes this image
    const bool written = (usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL)) != 0;
    if ((written || (fresh && texture)) && !(flags & D3DLOCK_DISCARD) && written) download(sub);
    lockRect = { 0, 0, static_cast<LONG>(l.width), static_cast<LONG>(l.height) };
    if (rect) lockRect = *rect;
    lockSub = sub;
    lockFlags = flags;
    locked = true;
    out->Pitch = l.pitch;
    out->pBits = l.memory.data() +
                 static_cast<size_t>(format->block ? lockRect.top / 4 : lockRect.top) * l.pitch +
                 static_cast<size_t>(format->block ? lockRect.left / 4 : lockRect.left) * format->bytes;
    return D3D_OK;
}

HRESULT Image::unlock(uint32_t face, uint32_t level)
{
    D9_SHARED_LOCK();
    if (!locked || lockSub != face * levels + level) return D3DERR_INVALIDCALL;
    locked = false;
    if (!(lockFlags & D3DLOCK_READONLY)) upload(lockSub, &lockRect);
    giveBack(lockSub);
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ surfaces

namespace {

void describe(const Image& image, uint32_t level, D3DRESOURCETYPE type, D3DSURFACE_DESC* out)
{
    const Level& l = image.data[level];
    out->Format = image.d3dFormat;
    out->Type = type;
    out->Usage = image.usage;
    out->Pool = image.pool;
    const uint32_t samples = image.texture ? image.texture->samples : 1;
    out->MultiSampleType = samples > 1 ? static_cast<D3DMULTISAMPLE_TYPE>(samples) : D3DMULTISAMPLE_NONE;
    out->MultiSampleQuality = 0;
    out->Width = l.width;
    out->Height = l.height;
}

HRESULT surfaceOf(BaseTexture& base, IUnknown* owner, uint32_t face, uint32_t level, IDirect3DSurface9** out)
{
    Image& image = *base.image;
    if (!out || face >= image.faces || level >= image.levels) return D3DERR_INVALIDCALL;
    const size_t at = static_cast<size_t>(face) * image.levels + level;
    // GetSurfaceLevel is called from job threads too: the lazily created surface objects need one narrow lock (two threads could both create and one would free
    // the object the other returned).
    static std::mutex surfaceMutex;
    std::lock_guard<std::mutex> surfaceLock(surfaceMutex);
    if (base.surfaces.size() <= at) base.surfaces.resize(static_cast<size_t>(image.faces) * image.levels);
    if (!base.surfaces[at]) base.surfaces[at].reset(new Surface(base.image, face, level, owner));
    base.surfaces[at]->AddRef();
    *out = base.surfaces[at].get();
    return D3D_OK;
}

template<class T> HRESULT deviceOf(T* device, IDirect3DDevice9** out)
{
    if (!out) return D3DERR_INVALIDCALL;
    device->AddRef();
    *out = device;
    return D3D_OK;
}

} // namespace

HRESULT Surface::GetDevice(IDirect3DDevice9** out) { return deviceOf(image->device, out); }

HRESULT Surface::GetDesc(D3DSURFACE_DESC* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    describe(*image, level, D3DRTYPE_SURFACE, out);
    return D3D_OK;
}

Held* heldOf(IDirect3DBaseTexture9* texture)
{
    if (!texture) return nullptr;
    switch (texture->GetType()) {
    case D3DRTYPE_TEXTURE: return static_cast<Texture*>(static_cast<IDirect3DTexture9*>(texture));
    case D3DRTYPE_CUBETEXTURE: return static_cast<CubeTexture*>(static_cast<IDirect3DCubeTexture9*>(texture));
    case D3DRTYPE_VOLUMETEXTURE: return static_cast<VolumeTexture*>(static_cast<IDirect3DVolumeTexture9*>(texture));
    default: return nullptr;
    }
}

BaseTexture* fromInterface(IDirect3DBaseTexture9* texture)
{
    if (!texture) return nullptr;
    switch (texture->GetType()) {
    case D3DRTYPE_TEXTURE: return &static_cast<Texture*>(static_cast<IDirect3DTexture9*>(texture))->base;
    case D3DRTYPE_CUBETEXTURE: return &static_cast<CubeTexture*>(static_cast<IDirect3DCubeTexture9*>(texture))->base;
    case D3DRTYPE_VOLUMETEXTURE:
        return &static_cast<VolumeTexture*>(static_cast<IDirect3DVolumeTexture9*>(texture))->base;
    default: return nullptr;
    }
}

HRESULT Texture::GetDevice(IDirect3DDevice9** out) { return deviceOf(base.image->device, out); }
HRESULT CubeTexture::GetDevice(IDirect3DDevice9** out) { return deviceOf(base.image->device, out); }
HRESULT VolumeTexture::GetDevice(IDirect3DDevice9** out) { return deviceOf(base.image->device, out); }

HRESULT Texture::GetLevelDesc(UINT level, D3DSURFACE_DESC* out)
{
    if (!out || level >= base.image->levels) return D3DERR_INVALIDCALL;
    describe(*base.image, level, D3DRTYPE_SURFACE, out);
    return D3D_OK;
}

HRESULT Texture::GetSurfaceLevel(UINT level, IDirect3DSurface9** out) { return surfaceOf(base, this, 0, level, out); }

HRESULT CubeTexture::GetLevelDesc(UINT level, D3DSURFACE_DESC* out)
{
    if (!out || level >= base.image->levels) return D3DERR_INVALIDCALL;
    describe(*base.image, level, D3DRTYPE_SURFACE, out);
    return D3D_OK;
}

HRESULT CubeTexture::GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** out)
{
    return surfaceOf(base, this, face, level, out);
}

HRESULT VolumeTexture::GetLevelDesc(UINT level, D3DVOLUME_DESC* out)
{
    if (!out || level >= base.image->levels) return D3DERR_INVALIDCALL;
    const Level& l = base.image->data[level];
    out->Format = base.image->d3dFormat;
    out->Type = D3DRTYPE_VOLUME;
    out->Usage = base.image->usage;
    out->Pool = base.image->pool;
    out->Width = l.width;
    out->Height = l.height;
    out->Depth = l.depth;
    return D3D_OK;
}

HRESULT VolumeTexture::LockBox(UINT level, D3DLOCKED_BOX* out, const D3DBOX* box, DWORD flags)
{
    D9_SHARED_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    D3DLOCKED_RECT rect;
    const HRESULT hr = base.image->lock(0, level, &rect, nullptr, flags);
    if (FAILED(hr)) return hr;
    const Level& l = base.image->data[level];
    out->RowPitch = l.pitch;
    out->SlicePitch = l.slice;
    out->pBits = static_cast<uint8_t*>(rect.pBits);
    if (box) {
        const FormatMap& f = *base.image->format;
        out->pBits = static_cast<uint8_t*>(rect.pBits) + static_cast<size_t>(box->Front) * l.slice +
                     static_cast<size_t>(f.block ? box->Top / 4 : box->Top) * l.pitch +
                     static_cast<size_t>(f.block ? box->Left / 4 : box->Left) * f.bytes;
    }
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ buffers

HRESULT BufferData::lock(UINT offset, UINT size, void** out, DWORD flags)
{
    D9_SHARED_LOCK();
    if (!out || storage || offset > memory.size()) return D3DERR_INVALIDCALL;
    if (!size) size = static_cast<UINT>(memory.size()) - offset;
    if (static_cast<size_t>(offset) + size > memory.size()) return D3DERR_INVALIDCALL;
    // nested locks upload the union at the last unlock
    if (!locks) {
        lockOffset = offset;
        lockSize = size;
        lockFlags = flags;
    } else {
        const uint32_t end = std::max(lockOffset + lockSize, offset + size);
        lockOffset = std::min(lockOffset, offset);
        lockSize = end - lockOffset;
    }
    ++locks;
    *out = memory.data() + offset;
    return D3D_OK;
}

HRESULT BufferData::unlock()
{
    D9_SHARED_LOCK();
    if (!locks) return D3DERR_INVALIDCALL;
    if (--locks) return D3D_OK;
    if ((lockFlags & D3DLOCK_READONLY) || !lockSize) return D3D_OK;
    ++generation;
    for (auto& c : converted) {
        Converted& copy = c.second;
        copy.from = copy.from == copy.to ? lockOffset : std::min(copy.from, lockOffset);
        copy.to = std::max(copy.to, lockOffset + lockSize);
    }
    const bool convertedOnly = vertices && !dynamic() && !converted.empty();
    if (dynamic() || convertedOnly) {
        if (dynamic()) perfStats().written += lockSize;
        else device->active().streamsWritten();
        // D3D11 keeps the contents only with no-overwrite; a discard makes everything outside undefined, as in D3D9.
        const uint32_t end = lockOffset + lockSize;
        const bool anew = dynamic() && (lockFlags & D3DLOCK_DISCARD) != 0;
        if (anew || waitFrom == waitTo) {
            waitFrom = lockOffset;
            waitTo = end;
        } else {
            waitFrom = std::min(waitFrom, lockOffset);
            waitTo = std::max(waitTo, end);
        }
        waitDiscard = waitDiscard || anew;
    } else device->active().sendEarly(*this, lockOffset, lockSize, false);
    return D3D_OK;
}

HRESULT VertexBuffer::GetDevice(IDirect3DDevice9** out) { return deviceOf(data.device, out); }
HRESULT IndexBuffer::GetDevice(IDirect3DDevice9** out) { return deviceOf(data.device, out); }

HRESULT VertexBuffer::GetDesc(D3DVERTEXBUFFER_DESC* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    *out = { D3DFMT_VERTEXDATA, D3DRTYPE_VERTEXBUFFER, data.usage, data.pool,
             static_cast<UINT>(data.memory.size()), fvf };
    return D3D_OK;
}

HRESULT IndexBuffer::GetDesc(D3DINDEXBUFFER_DESC* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    *out = { format, D3DRTYPE_INDEXBUFFER, data.usage, data.pool, static_cast<UINT>(data.memory.size()) };
    return D3D_OK;
}

} // namespace bf2d9

namespace bf2gfx11 {

void keepNoCopy(IDirect3DBaseTexture9* texture)
{
    static const bool keepAll = std::getenv("BF2_DX_KEEPCOPIES") != nullptr;
    bf2d9::BaseTexture* const base = keepAll ? nullptr : bf2d9::fromInterface(texture);
    if (!base || !base->image) return;
    bf2d9::Image& image = *base->image;
    // Only what Image::download() can read back, and only the pool that may be locked at all.
    image.givesBack = image.texture && image.pool == D3DPOOL_MANAGED && image.format->convert == bf2d9::Convert::None && image.data[0].depth == 1 &&
                      !(image.usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL | D3DUSAGE_DYNAMIC));
}

} // namespace bf2gfx11
