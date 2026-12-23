// [CHOSEN, not recovered] docs/weather.md. The pictures of the sky that a map brings for its water, its windows and its vehicles to
// mirror were taken in its own weather: under clouds they shine blue. Any shader of any mod reads them, so it is their texels
// that lose colour and light while the weather lasts, and get back the very bytes that they had.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "WeatherFx.h"
#include "DimTexels.h"

#include "../Terrain.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/Texture.h"
#include "../../RendMisc/EnvMapSystem/EnvMapManager.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
extern IBase* g_Terrain;

namespace weatherfx {

namespace {

const int    kSteps   = 32;             // from no clouds to the darkest storm
const int    kLeap    = 3;              // steps that are not taken one face at a time
const size_t kMost    = 48u << 20;      // bytes of such pictures that are kept; those past it stay as they are
const int    kLookEvery = 90;           // pictures
const int    kRest    = 3000;           // pictures under a clear sky before they are let go: a plane comes back down through the clouds

struct Mirror
{
    IDirect3DCubeTexture9* cube;        // ours too: the level may be gone before the weather
    D3DFORMAT format;
    unsigned  edge, levels;
    std::vector<unsigned char> own;     // as the file had it: the levels of each face after one another
    size_t    faceBytes;
    int       shown[6];                 // the step that a face has
    bool      seen;
};

std::vector<Mirror> g_mirrors;
size_t g_bytes = 0;
int    g_looked = 0;
int    g_rested = 0;
size_t g_next = 0;                      // of all faces, the one whose turn it is

bool packed(D3DFORMAT format) { return format == D3DFMT_DXT1 || format == D3DFMT_DXT3 || format == D3DFMT_DXT5; }
bool plain(D3DFORMAT format) { return format == D3DFMT_A8R8G8B8 || format == D3DFMT_X8R8G8B8; }

unsigned rowBytes(D3DFORMAT format, unsigned edge)
{
    return plain(format) ? 4 * edge : std::max(1u, (edge + 3) / 4) * (format == D3DFMT_DXT1 ? 8 : 16);
}
unsigned rows(D3DFORMAT format, unsigned edge) { return plain(format) ? edge : std::max(1u, (edge + 3) / 4); }

void dimRow(D3DFORMAT format, const Dimming& how, const unsigned char* from, unsigned char* to, unsigned bytes)
{
    if (plain(format))
        for (unsigned i = 0; i < bytes; i += 4)
            dimPlain(how, from + i, to + i);
    else if (format == D3DFMT_DXT1)
        for (unsigned i = 0; i < bytes; i += 8)
            dimBlock(how, true, from + i, to + i);
    else
        for (unsigned i = 0; i < bytes; i += 16)
        {
            std::memcpy(to + i, from + i, 8);
            dimBlock(how, false, from + i + 8, to + i + 8);
        }
}

// Reads a face into `own` or writes it, darker by `how` or as it was.
bool face(Mirror& mirror, int which, bool read, const Dimming* how)
{
    size_t at = mirror.faceBytes * which;
    for (unsigned level = 0; level < mirror.levels; ++level)
    {
        const unsigned edge = std::max(1u, mirror.edge >> level), bytes = rowBytes(mirror.format, edge), count = rows(mirror.format, edge);
        D3DLOCKED_RECT locked;
        if (FAILED(mirror.cube->LockRect(static_cast<D3DCUBEMAP_FACES>(which), level, &locked, 0, read ? D3DLOCK_READONLY : 0)))
            return false;
        for (unsigned row = 0; row < count; ++row, at += bytes)
        {
            unsigned char* const texels = static_cast<unsigned char*>(locked.pBits) + row * locked.Pitch;
            if (read)
                std::memcpy(&mirror.own[at], texels, bytes);
            else if (how)
                dimRow(mirror.format, *how, &mirror.own[at], texels, bytes);
            else
                std::memcpy(texels, &mirror.own[at], bytes);
        }
        mirror.cube->UnlockRect(static_cast<D3DCUBEMAP_FACES>(which), level);
    }
    return true;
}

void leave(Mirror& mirror)
{
    for (int i = 0; i < 6; ++i)
        if (mirror.shown[i])
            face(mirror, i, false, 0);
    g_bytes -= mirror.own.size();
    mirror.cube->Release();
}

void meet(const dx9rend::EngineTexture* texture)
{
    if (!texture || !texture->baseTexture || texture->baseTexture->GetType() != D3DRTYPE_CUBETEXTURE)
        return;
    IDirect3DCubeTexture9* const cube = static_cast<IDirect3DCubeTexture9*>(texture->baseTexture);
    for (size_t i = 0; i < g_mirrors.size(); ++i)
        if (g_mirrors[i].cube == cube)
        {
            g_mirrors[i].seen = true;
            return;
        }
    D3DSURFACE_DESC desc;
    if (FAILED(cube->GetLevelDesc(0, &desc)) || desc.Pool != D3DPOOL_MANAGED || !(packed(desc.Format) || plain(desc.Format)))
        return;
    Mirror mirror;
    mirror.cube = cube;
    mirror.format = desc.Format;
    mirror.edge = desc.Width;
    mirror.levels = cube->GetLevelCount();
    mirror.seen = true;
    mirror.faceBytes = 0;
    for (unsigned level = 0; level < mirror.levels; ++level)
    {
        const unsigned edge = std::max(1u, mirror.edge >> level);
        mirror.faceBytes += static_cast<size_t>(rowBytes(mirror.format, edge)) * rows(mirror.format, edge);
    }
    if (g_bytes + 6 * mirror.faceBytes > kMost)
        return;
    mirror.own.resize(6 * mirror.faceBytes);
    for (int i = 0; i < 6; ++i)
    {
        mirror.shown[i] = 0;
        if (!face(mirror, i, true, 0))
            return;
    }
    cube->AddRef();
    g_bytes += mirror.own.size();
    g_mirrors.push_back(Mirror());
    std::swap(g_mirrors.back(), mirror);
}

void look()
{
    for (size_t i = 0; i < g_mirrors.size(); ++i)
        g_mirrors[i].seen = false;
    if (const Terrain* const terrain = static_cast<const Terrain*>(g_Terrain))
        if (terrain->m_waterEnvMap)
            meet(static_cast<const dx9rend::EngineTexture*>(terrain->m_waterEnvMap->texture));
    if (Rend::EnvMapManager* const manager = static_cast<Rend::EnvMapManager*>(Rend::g_EnvMapManager))
        for (std::map<std::string, Rend::EnvMapEntry*>::const_iterator it = manager->m_maps.begin(); it != manager->m_maps.end(); ++it)
            if (it->second)
                meet(it->second->texture);
    for (size_t i = 0; i < g_mirrors.size();)
        if (g_mirrors[i].seen)
            ++i;
        else
        {
            leave(g_mirrors[i]);
            g_mirrors.erase(g_mirrors.begin() + i);
        }
}

} // anonymous namespace

void dimMirrors(float cloud, float storm)
{
    const int step = std::max(0, static_cast<int>((0.55f * cloud + 0.45f * storm) * kSteps + 0.5f));
    g_rested = step ? 0 : g_rested + 1;
    if (!step && (g_mirrors.empty() || g_rested > kRest))
    {
        forgetMirrors();
        return;
    }
    if (--g_looked <= 0)
    {
        g_looked = kLookEvery;
        look();
    }
    const float over = std::min(1.0f, static_cast<float>(step) / (0.55f * kSteps));
    const float dark = std::max(0.0f, (static_cast<float>(step) / kSteps - 0.55f) / 0.45f);
    const Dimming how = { 0.8f * over, (1.0f - 0.22f * over) * (1.0f - 0.45f * dark) };
    const size_t faces = 6 * g_mirrors.size();
    bool one = false;                                           // a face a picture, unless it has far to go
    for (size_t i = 0; i < faces; ++i)
    {
        const size_t at = (g_next + i) % faces;
        Mirror& mirror = g_mirrors[at / 6];
        int& shown = mirror.shown[at % 6];
        const int away = std::abs(shown - step);
        if (away == 0 || (one && away < kLeap))
            continue;
        if (!one)
            g_next = at + 1;
        one = true;
        face(mirror, static_cast<int>(at % 6), false, step ? &how : 0);
        shown = step;
    }
}

// The smallest picture of the side that looks up, from the bytes of the file.
bool skyAbove(float color[3])
{
    if (g_mirrors.empty())
        return false;
    const Mirror& mirror = g_mirrors[0];
    const size_t last = mirror.faceBytes - static_cast<size_t>(rowBytes(mirror.format, std::max(1u, mirror.edge >> (mirror.levels - 1))))
                                               * rows(mirror.format, std::max(1u, mirror.edge >> (mirror.levels - 1)));
    const unsigned char* const texel = &mirror.own[mirror.faceBytes * D3DCUBEMAP_FACE_POSITIVE_Y + last];
    if (plain(mirror.format))
        for (int k = 0; k < 3; ++k)
            color[k] = texel[2 - k] / 255.0f;
    else
    {
        const unsigned char* const block = texel + (mirror.format == D3DFMT_DXT1 ? 0 : 8);
        const unsigned a = block[0] | block[1] << 8, b = block[2] | block[3] << 8;
        color[0] = ((a >> 11) + (b >> 11)) / 62.0f;
        color[1] = ((a >> 5 & 63) + (b >> 5 & 63)) / 126.0f;
        color[2] = ((a & 31) + (b & 31)) / 62.0f;
    }
    return true;
}

void forgetMirrors()
{
    for (size_t i = 0; i < g_mirrors.size(); ++i)
        leave(g_mirrors[i]);
    g_mirrors.clear();
    g_looked = 0;
}

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
