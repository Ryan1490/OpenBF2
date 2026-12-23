// [CHOSEN, not recovered] docs/weather.md. What wheels, rotors, steps and shots throw up from snow. A mod paints it for the light of a clear day,
// often several times as white as a screen can be: under clouds it would stay that white, and what is grey would be darker than the snow
// below. Here all of it is as much darker than on a clear day as that snow is. The game draws each puff black at its lower end, which nobody
// sees of one that is four times white; with colours that fit on the screen one would, so that end is raised (lowerEnd). These effects are
// known by their names, as the material is.
//
// The other smoke has the light for it, which the weather makes darker. The shaders of the lowest quality give it none: here it gets that too.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/PluginAbi.h"
#include "DimTexels.h"
#include "WeatherConstants.h"

#include "../Terrain.h"
#include "../XpLightManager.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/Texture.h"
#include "../../RendDX9/TextureAtlas/TextureAtlas.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace geom {
extern IBase* g_Terrain;
extern LightManager* g_LightManager;

namespace weatherfx {

namespace {

// How bright each of their pictures is, or the part that they have of one. Of this level: the next may have another in the same place.
std::map<const void*, float> g_bright;

bool ofSnow(const std::string& name)
{
    static const char word[] = "snow";
    return std::search(name.begin(), name.end(), word, word + 4, [](char a, char b) { return (a | 32) == b; }) != name.end();
}

// Of its two colours one is grey, and the other black or no further from it than a warm white. What flies up with the snow has a colour, and
// keeps it: earth, rock and fire.
bool isWhite(const float* first, const float* second)
{
    const auto grey = [](const float* colour) {
        const float high = std::max(std::max(colour[0], colour[1]), colour[2]);
        return high > 0.0f ? std::min(std::min(colour[0], colour[1]), colour[2]) / high : 1.0f;
    };
    const float a = grey(first), b = grey(second);
    return std::max(a, b) >= 0.8f && std::min(a, b) >= 0.6f;
}

// 0 to 1, from one of the small sizes of the picture. 1 where it cannot be read.
float brightnessOf(const dx9rend::EngineTexture* texture, const dx9rend::TextureAtlasEntry* part)
{
    if (!texture || !texture->baseTexture || texture->baseTexture->GetType() != D3DRTYPE_TEXTURE)
        return 1.0f;
    IDirect3DTexture9* const picture = static_cast<IDirect3DTexture9*>(texture->baseTexture);
    const float left = part ? part->uOffset : 0.0f, top = part ? part->vOffset : 0.0f;
    const float width = part ? part->width : 1.0f, height = part ? part->height : 1.0f;
    D3DSURFACE_DESC desc;
    unsigned level = 0;
    const unsigned levels = picture->GetLevelCount();
    if (FAILED(picture->GetLevelDesc(0, &desc)))
        return 1.0f;
    while (level + 1 < levels && std::max(desc.Width * width, desc.Height * height) > 64.0f)
        if (FAILED(picture->GetLevelDesc(++level, &desc)))
            return 1.0f;
    const int kind = desc.Format == D3DFMT_DXT1 ? 1 : desc.Format == D3DFMT_DXT3 ? 3 : desc.Format == D3DFMT_DXT5 ? 5 : 0;
    D3DLOCKED_RECT locked;
    if ((!kind && desc.Format != D3DFMT_A8R8G8B8) || desc.Pool == D3DPOOL_DEFAULT || FAILED(picture->LockRect(level, &locked, 0, D3DLOCK_READONLY)))
        return 1.0f;
    const unsigned grain = kind ? 4 : 1, bytes = kind == 1 ? 8 : kind ? 16 : 4;
    const auto first = [&](float from, unsigned size) { return static_cast<unsigned>(within(from) * size) / grain; };
    const auto last = [&](float to, unsigned size) { return (static_cast<unsigned>(std::ceil(within(to) * size)) + grain - 1) / grain; };
    Seen seen = { 0.0f, 0.0f };
    for (unsigned y = first(top, desc.Height), below = last(top + height, desc.Height); y < below; ++y)
        for (unsigned x = first(left, desc.Width), beyond = last(left + width, desc.Width); x < beyond; ++x)
        {
            const unsigned char* const at = static_cast<const unsigned char*>(locked.pBits) + y * locked.Pitch + x * bytes;
            if (kind)
                seeBlock(kind, at, seen);
            else
                seePlain(at, seen);
        }
    picture->UnlockRect(level);
    return seen.weight > 0.01f ? seen.light / seen.weight : 1.0f;
}

// The snow on the ground, as its shaders show it: SnowLight, SnowIn and GROUND_SNOW_SUN of openbf2_weather.fxh.
void snowHere(float colour[3])
{
    Vec3 temporary;
    const Vec3 sun = *static_cast<Terrain*>(g_Terrain)->getSunColor(&temporary);
    const float direct = 0.5f * 1.15f * g_look.sunLeft * std::max(0.0f, g_look.sun.y) * (0.3f * sun.x + 0.55f * sun.y + 0.15f * sun.z);
    skyOnSnow(g_look, colour);
    for (int k = 0; k < 3; ++k)
    {
        const float lit = g_look.colours.snow[k] * (colour[k] + direct);
        colour[k] = std::min(lit, 0.6f) + 0.37f * (1.0f - std::exp(-std::max(lit - 0.6f, 0.0f) / 0.37f));
    }
}

} // namespace

SnowPuff paintSmoke(const std::string& name, const dx9rend::EngineTexture* texture, const dx9rend::TextureAtlasEntry* part, float* first, float* second,
                    float asked, float lit)
{
    SnowPuff puff = { 0.0f, 1.0f };
    if (!g_look.shown || !g_LightManager || !g_Terrain)
        return puff;
    // The light for smoke on a clear day, and in this picture.
    const Vec3 sun = g_LightManager->getEffectSunColor();
    const float clear[3] = { g_look.smoke.x, g_look.smoke.y, g_look.smoke.z }, now[3] = { sun.x, sun.y, sun.z };
    float* const colours[2] = { first, second };
    if (!ofSnow(name) || !isWhite(first, second))
    {
        if (asked != lit)
            for (float* const colour : colours)
                for (int k = 0; k < 3; ++k)
                    colour[k] *= lightFor(now[k], asked) / std::max(0.02f, lightFor(clear[k], asked))
                               * lightFor(clear[k], lit) / std::max(0.02f, lightFor(now[k], lit));
        return puff;
    }
    const void* const key = part ? static_cast<const void*>(part) : texture;
    std::map<const void*, float>::iterator bright = g_bright.find(key);
    if (bright == g_bright.end())
        bright = g_bright.insert(std::make_pair(key, brightnessOf(texture, part))).first;
    float snow[3];
    snowHere(snow);
    for (float* const colour : colours)
    {
        const float high = std::max(std::max(colour[0], colour[1]), colour[2]);
        if (high <= 0.0f)
            continue;
        float strength = 0.0f;
        for (int k = 0; k < 3; ++k)
        {
            // No whiter than white on a clear day, and white has the colour of the snow.
            const float own = colour[k] * lightFor(clear[k], lit), shown = std::min(own, 1.0f / std::max(0.05f, bright->second));
            strength = std::max(strength, own * bright->second);
            colour[k] = shown * snow[k] / std::max(0.02f, lightFor(now[k], lit));
        }
        if (strength > puff.strength)
        {
            puff.strength = strength;
            puff.left = std::max(std::max(colour[0], colour[1]), colour[2]) / high;
        }
    }
    return puff;
}

float lowerEndOf(const SnowPuff& puff, float high, float low) { return lowerEnd(puff.strength, high, low); }

void forgetSnow() { g_bright.clear(); }

} // namespace weatherfx
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
