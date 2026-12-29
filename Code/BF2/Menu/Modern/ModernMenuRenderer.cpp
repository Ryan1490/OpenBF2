// [CHOSEN, not recovered] See ModernMenuRenderer.h.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ModernMenuRenderer.h"

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/Log.h>

#include <cstring>
#include <vector>

namespace modernmenu {
namespace {

const DWORD kVertexFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

D3DMATRIX identity()
{
    D3DMATRIX m = {};
    m._11 = m._22 = m._33 = m._44 = 1.0f;
    return m;
}

// D3DXCreateTextureFromFileInMemoryEx, bound at run time so that no D3DX import is added. It reads
// png, jpg, tga, bmp and dds.
typedef HRESULT (WINAPI *CreateTextureFromMemory)(
    IDirect3DDevice9*, LPCVOID, UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, DWORD, DWORD,
    D3DCOLOR, void*, PALETTEENTRY*, IDirect3DTexture9**);

CreateTextureFromMemory imageLoader()
{
    static CreateTextureFromMemory loader = []() -> CreateTextureFromMemory {
        const char* const libraries[] = { "d3dx9_43.dll", "d3dx9_25.dll" };
        for (const char* name : libraries)
        {
            HMODULE module = LoadLibraryA(name);
            if (!module)
                continue;
            FARPROC proc = GetProcAddress(module, "D3DXCreateTextureFromFileInMemoryEx");
            if (proc)
                return reinterpret_cast<CreateTextureFromMemory>(proc);
        }
        return nullptr;
    }();
    return loader;
}

// The minimap of a level stays compressed, with the smaller sizes it has: 11 MB for 4096 points and 43 for 8192, in place of 64 and
// 256, and nothing to decode. Its alpha, which means water, is filled up in the file. False for any other image.
bool staysCompressed(Rml::String& data)
{
    const size_t header = 128;
    if (data.size() <= header || data.compare(0, 4, "DDS ") != 0)
        return false;
    const Rml::String kind = data.substr(84, 4);
    static const char kFull[2][9] = { "\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF", "\xFF\xFF\0\0\0\0\0\0" };
    if (kind == "DXT3" || kind == "DXT5")
        for (size_t block = header; block + 16 <= data.size(); block += 16)
            std::memcpy(&data[block], kFull[kind == "DXT5"], 8);
    return kind == "DXT1" || kind == "DXT3" || kind == "DXT5";
}

} // namespace

RendererD3D9::RendererD3D9(IDirect3DDevice9* device)
    : m_device(device), m_saved(nullptr), m_transform(identity())
{
}

RendererD3D9::~RendererD3D9()
{
    if (m_saved)
        m_saved->Release();
}

bool RendererD3D9::beginFrame(int x, int y, int width, int height, int screenWidth, int screenHeight,
                              bool clearOutside)
{
    if (!m_device || width <= 0 || height <= 0)
        return false;
    if (FAILED(m_device->CreateStateBlock(D3DSBT_ALL, &m_saved)))
    {
        m_saved = nullptr;
        return false;
    }

    if (clearOutside && (width < screenWidth || height < screenHeight))
    {
        D3DVIEWPORT9 whole = { 0, 0, static_cast<DWORD>(screenWidth), static_cast<DWORD>(screenHeight), 0.0f, 1.0f };
        m_device->SetViewport(&whole);
        const LONG right = x + width, bottom = y + height;
        const D3DRECT bars[4] = { { 0, 0, screenWidth, y }, { 0, bottom, screenWidth, screenHeight },
                                  { 0, y, x, bottom }, { right, y, screenWidth, bottom } };
        for (const D3DRECT& bar : bars)
            if (bar.x2 > bar.x1 && bar.y2 > bar.y1)
                m_device->Clear(1, &bar, D3DCLEAR_TARGET, 0xFF000000, 1.0f, 0);
    }
    m_originX = x;
    m_originY = y;
    D3DVIEWPORT9 viewport = { static_cast<DWORD>(x), static_cast<DWORD>(y), static_cast<DWORD>(width),
                              static_cast<DWORD>(height), 0.0f, 1.0f };
    m_device->SetViewport(&viewport);

    // Pixel units, origin top left. The 0.5 offset puts texel centres on pixel centres in D3D9.
    D3DMATRIX projection = identity();
    projection._11 = 2.0f / width;
    projection._22 = -2.0f / height;
    projection._33 = 0.0f;
    projection._43 = 0.5f;
    projection._41 = -1.0f - 1.0f / width;
    projection._42 = 1.0f + 1.0f / height;
    const D3DMATRIX unit = identity();
    m_device->SetTransform(D3DTS_PROJECTION, &projection);
    m_device->SetTransform(D3DTS_VIEW, &unit);
    m_transform = unit;

    m_device->SetVertexShader(nullptr);
    m_device->SetPixelShader(nullptr);
    m_device->SetFVF(kVertexFormat);

    m_device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    m_device->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
    m_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    m_device->SetRenderState(D3DRS_LIGHTING, FALSE);
    m_device->SetRenderState(D3DRS_ZENABLE, FALSE);
    m_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    m_device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    m_device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    m_device->SetRenderState(D3DRS_FOGENABLE, FALSE);
    m_device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    m_device->SetRenderState(D3DRS_CLIPPING, TRUE);
    m_device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    m_device->SetRenderState(D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF);
    m_device->SetRenderState(D3DRS_TEXTUREFACTOR, 0xFFFFFFFF);
    m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    m_device->SetRenderState(D3DRS_COLORWRITEENABLE, 0x0F);
    // RmlUi gives premultiplied alpha.
    m_device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    m_device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    m_device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    m_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
    m_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);

    m_device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    m_device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    m_device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);     // the minimap of a level alone has smaller sizes
    m_device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    m_device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    m_device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
    m_device->SetSamplerState(0, D3DSAMP_MAXMIPLEVEL, 0);

    m_device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    m_device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    m_device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    m_device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

    m_masks = false;
    m_mask = 0;
    IDirect3DSurface9* depth = nullptr;
    if (SUCCEEDED(m_device->GetDepthStencilSurface(&depth)) && depth)
    {
        D3DSURFACE_DESC about = {};
        depth->GetDesc(&about);
        const D3DFORMAT readable = static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z'));       // a depth that shaders can read, with a stencil
        m_masks = (about.Format == D3DFMT_D24S8 || about.Format == D3DFMT_D24FS8 || about.Format == D3DFMT_D24X4S4 || about.Format == D3DFMT_D15S1 || about.Format == readable)
               && about.Width >= static_cast<UINT>(x + width) && about.Height >= static_cast<UINT>(y + height);
        depth->Release();
    }
    return true;
}

void RendererD3D9::endFrame()
{
    if (!m_saved)
        return;
    m_saved->Apply();
    m_saved->Release();
    m_saved = nullptr;
}

Rml::CompiledGeometryHandle RendererD3D9::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                          Rml::Span<const int> indices)
{
    Geometry* geometry = new Geometry;
    geometry->vertices.reserve(vertices.size());
    for (const Rml::Vertex& v : vertices)
    {
        Vertex out;
        out.x = v.position.x;
        out.y = v.position.y;
        out.z = 0.0f;
        out.colour = D3DCOLOR_ARGB(v.colour.alpha, v.colour.red, v.colour.green, v.colour.blue);
        out.u = v.tex_coord.x;
        out.v = v.tex_coord.y;
        geometry->vertices.push_back(out);
    }
    geometry->indices.assign(indices.begin(), indices.end());
    return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry);
}

void RendererD3D9::RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation,
                                  Rml::TextureHandle texture)
{
    const Geometry* geometry = reinterpret_cast<const Geometry*>(handle);
    if (!geometry || geometry->vertices.empty() || geometry->indices.empty())
        return;

    D3DMATRIX translate = identity();
    translate._41 = translation.x;
    translate._42 = translation.y;
    // world = translate * transform (row vectors).
    D3DMATRIX world = {};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 4; ++k)
                world.m[r][c] += translate.m[r][k] * m_transform.m[k][c];
    m_device->SetTransform(D3DTS_WORLD, &world);

    IDirect3DTexture9* d3dTexture = reinterpret_cast<IDirect3DTexture9*>(texture);
    m_device->SetTexture(0, d3dTexture);
    const DWORD op = d3dTexture ? D3DTOP_MODULATE : D3DTOP_SELECTARG2;
    m_device->SetTextureStageState(0, D3DTSS_COLOROP, op);
    m_device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    m_device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    m_device->SetTextureStageState(0, D3DTSS_ALPHAOP, op);
    m_device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    m_device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);

    m_device->DrawIndexedPrimitiveUP(
        D3DPT_TRIANGLELIST, 0, static_cast<UINT>(geometry->vertices.size()),
        static_cast<UINT>(geometry->indices.size() / 3), geometry->indices.data(), D3DFMT_INDEX32,
        geometry->vertices.data(), sizeof(Vertex));
}

void RendererD3D9::ReleaseGeometry(Rml::CompiledGeometryHandle geometry)
{
    delete reinterpret_cast<Geometry*>(geometry);
}

// Some mods draw the things of their kits as black shapes, for a light HUD: on these dark pages nobody would see them. Whether all that is there of this icon is black.
static bool isBlackShape(const Rml::String& source, const D3DSURFACE_DESC& desc, const D3DLOCKED_RECT& locked)
{
    Rml::String path = source;
    for (char& one : path)
        one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
    if (path.find("game:") == Rml::String::npos || path.find("icons") == Rml::String::npos)
        return false;
    UINT seen = 0;
    for (UINT y = 0; y < desc.Height; ++y)
    {
        const unsigned char* p = static_cast<const unsigned char*>(locked.pBits) + y * locked.Pitch;
        for (UINT x = 0; x < desc.Width; ++x, p += 4)
            if (p[3] > 40)
            {
                if (p[0] > 40 || p[1] > 40 || p[2] > 40)
                    return false;
                ++seen;
            }
    }
    return seen > 0 && seen < desc.Width * desc.Height / 10 * 9;
}

// Each smaller size out of the one before it. The colours are premultiplied already, so nothing dark comes in from where the picture is empty.
// One size is open at a time: with Direct3D 12 a texture has no second one open, and what D3DX leaves in them without a filter is a corner of the picture.
static void halve(IDirect3DTexture9& texture, const D3DSURFACE_DESC& desc)
{
    std::vector<unsigned char> before(static_cast<std::size_t>(desc.Width) * desc.Height * 4), after;
    D3DLOCKED_RECT open = {};
    if (FAILED(texture.LockRect(0, &open, nullptr, D3DLOCK_READONLY)))
        return;
    for (UINT y = 0; y < desc.Height; ++y)
        std::memcpy(&before[static_cast<std::size_t>(y) * desc.Width * 4], static_cast<const unsigned char*>(open.pBits) + y * open.Pitch, desc.Width * 4);
    texture.UnlockRect(0);
    for (DWORD level = 1; level < texture.GetLevelCount(); ++level)
    {
        const UINT widest = desc.Width >> (level - 1) ? desc.Width >> (level - 1) : 1, highest = desc.Height >> (level - 1) ? desc.Height >> (level - 1) : 1;
        const UINT wide = widest > 1 ? widest / 2 : 1, high = highest > 1 ? highest / 2 : 1, right = widest > 1 ? 4 : 0, below = highest > 1 ? widest * 4 : 0;
        after.resize(static_cast<std::size_t>(wide) * high * 4);
        for (UINT y = 0; y < high; ++y)
            for (UINT x = 0; x < wide; ++x)
            {
                const unsigned char* const s = &before[(static_cast<std::size_t>(2) * y * widest + 2 * x) * 4];
                for (int i = 0; i < 4; ++i)
                    after[(static_cast<std::size_t>(y) * wide + x) * 4 + i] = static_cast<unsigned char>((s[i] + s[i + right] + s[i + below] + s[i + right + below] + 2) / 4);
            }
        if (FAILED(texture.LockRect(level, &open, nullptr, 0)))
            return;
        for (UINT y = 0; y < high; ++y)
            std::memcpy(static_cast<unsigned char*>(open.pBits) + y * open.Pitch, &after[static_cast<std::size_t>(y) * wide * 4], wide * 4);
        texture.UnlockRect(level);
        before.swap(after);
    }
}

Rml::TextureHandle RendererD3D9::LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source)
{
    CreateTextureFromMemory load = imageLoader();
    Rml::FileInterface* files = Rml::GetFileInterface();
    Rml::String data;
    const bool found = files && files->LoadFile(source, data);
    if (!load || !found || data.empty())
    {
        Rml::Log::Message(Rml::Log::LT_WARNING, "cannot read image %s", source.c_str());
        return 0;
    }
    IDirect3DTexture9* texture = nullptr;
    const bool ground = source.find("ingameMap.dds") != Rml::String::npos;
    const bool compressed = ground && staysCompressed(data);
    // The flags of the map are drawn much smaller than their pictures: these get their smaller sizes here.
    const bool sizes = !ground && source.find("images/flags/") != Rml::String::npos;
    // UINT(-2) = D3DX_DEFAULT_NONPOW2, UINT(-3) = D3DX_FROM_FILE, filter 1 = D3DX_FILTER_NONE, else one mip level.
    if (FAILED(load(m_device, data.data(), static_cast<UINT>(data.size()), UINT(-2), UINT(-2), compressed ? UINT(-3) : sizes ? 0 : 1, 0,
                    compressed ? D3DFMT_UNKNOWN : D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, 1, 1, 0, nullptr, nullptr, &texture)))
    {
        Rml::Log::Message(Rml::Log::LT_WARNING, "cannot decode image %s", source.c_str());
        return 0;
    }
    D3DSURFACE_DESC desc = {};
    texture->GetLevelDesc(0, &desc);
    D3DLOCKED_RECT locked = {};
    if (!compressed && SUCCEEDED(texture->LockRect(0, &locked, nullptr, 0)))
    {
        const bool black = isBlackShape(source, desc, locked);
        // Premultiply, as RmlUi expects.
        for (UINT y = 0; y < desc.Height; ++y)
        {
            unsigned char* p = static_cast<unsigned char*>(locked.pBits) + y * locked.Pitch;
            for (UINT x = 0; x < desc.Width; ++x, p += 4)
            {
                if (ground)
                    p[3] = 255;
                if (black)
                    p[0] = 228, p[1] = 220, p[2] = 214;     // as our words are
                const unsigned a = p[3];
                if (a == 255)
                    continue;
                p[0] = static_cast<unsigned char>(p[0] * a / 255);
                p[1] = static_cast<unsigned char>(p[1] * a / 255);
                p[2] = static_cast<unsigned char>(p[2] * a / 255);
            }
        }
        texture->UnlockRect(0);
    }
    if (sizes)
        halve(*texture, desc);
    dimensions.x = static_cast<int>(desc.Width);
    dimensions.y = static_cast<int>(desc.Height);
    return reinterpret_cast<Rml::TextureHandle>(texture);
}

Rml::TextureHandle RendererD3D9::GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i dimensions)
{
    IDirect3DTexture9* texture = nullptr;
    if (FAILED(m_device->CreateTexture(dimensions.x, dimensions.y, 1, 0, D3DFMT_A8R8G8B8,
                                       D3DPOOL_MANAGED, &texture, nullptr)))
    {
        Rml::Log::Message(Rml::Log::LT_WARNING, "cannot create a %dx%d texture",
                          dimensions.x, dimensions.y);
        return 0;
    }
    D3DLOCKED_RECT locked = {};
    if (FAILED(texture->LockRect(0, &locked, nullptr, 0)))
    {
        texture->Release();
        return 0;
    }
    for (int y = 0; y < dimensions.y; ++y)
    {
        const Rml::byte* in = source.data() + size_t(y) * dimensions.x * 4;
        unsigned char* out = static_cast<unsigned char*>(locked.pBits) + y * locked.Pitch;
        for (int x = 0; x < dimensions.x; ++x, in += 4, out += 4)
        {
            out[0] = in[2];
            out[1] = in[1];
            out[2] = in[0];
            out[3] = in[3];
        }
    }
    texture->UnlockRect(0);
    return reinterpret_cast<Rml::TextureHandle>(texture);
}

void RendererD3D9::ReleaseTexture(Rml::TextureHandle texture)
{
    if (texture)
        reinterpret_cast<IDirect3DTexture9*>(texture)->Release();
}

void RendererD3D9::EnableScissorRegion(bool enable)
{
    m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, enable ? TRUE : FALSE);
}

void RendererD3D9::SetScissorRegion(Rml::Rectanglei region)
{
    const RECT rect = { m_originX + region.Left(), m_originY + region.Top(), m_originX + region.Right(),
                        m_originY + region.Bottom() };
    m_device->SetScissorRect(&rect);
}

void RendererD3D9::EnableClipMask(bool enable)
{
    m_device->SetRenderState(D3DRS_STENCILENABLE, enable && m_masks ? TRUE : FALSE);
}

// As the renderers that come with RmlUi do it: inside, the stencil has the value that is asked for afterwards.
void RendererD3D9::RenderToClipMask(Rml::ClipMaskOperation operation, Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation)
{
    if (!m_masks)
        return;
    // The same mask serves for everything that comes after it, also for what lies outside of the region of the one that it is made for.
    DWORD region = FALSE;
    m_device->GetRenderState(D3DRS_SCISSORTESTENABLE, &region);
    m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    const bool within = operation == Rml::ClipMaskOperation::Intersect;
    if (!within)
        m_device->Clear(0, nullptr, D3DCLEAR_STENCIL, 0, 1.0f, 0);
    m_device->SetRenderState(D3DRS_STENCILENABLE, TRUE);
    m_device->SetRenderState(D3DRS_STENCILMASK, 0xFFFFFFFF);
    m_device->SetRenderState(D3DRS_STENCILWRITEMASK, 0xFFFFFFFF);
    m_device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
    m_device->SetRenderState(D3DRS_STENCILREF, 1);
    m_device->SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
    m_device->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
    m_device->SetRenderState(D3DRS_STENCILPASS, within ? D3DSTENCILOP_INCRSAT : D3DSTENCILOP_REPLACE);
    m_device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    RenderGeometry(geometry, translation, 0);
    m_device->SetRenderState(D3DRS_COLORWRITEENABLE, 0x0F);
    m_device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
    m_device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
    m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, region);
    m_mask = within ? m_mask + 1 : operation == Rml::ClipMaskOperation::SetInverse ? 0 : 1;
    m_device->SetRenderState(D3DRS_STENCILREF, m_mask);
}

void RendererD3D9::SetTransform(const Rml::Matrix4f* transform)
{
    if (!transform)
    {
        m_transform = identity();
        return;
    }
    // Rml matrices are column-major for column vectors. In memory that is the row-major matrix for
    // row vectors, which is what D3D9 takes.
    static_assert(sizeof(D3DMATRIX) == sizeof(Rml::Matrix4f), "4x4 float matrices");
    std::memcpy(&m_transform, transform->data(), sizeof(m_transform));
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
