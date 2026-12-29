// [CHOSEN, not recovered] See SharpIcons.h: the dots of a picture that has been read, whatever they are packed in, and the larger picture out of them.
#ifdef BF2_IMAGE_RENDDX9

#include "SharpIcons.h"
#include "SharpIconsTexture.h"

#include "../../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/Texture.h"

#include <d3d9.h>

namespace dice {
namespace hfe {
namespace geom {
namespace sharpicons {

static bool s_on = false;
bool on() { return s_on; }
void turn(bool on) { s_on = on; }           // those that are read from now on: the line of a mod stands before its HUD

namespace {

unsigned int of565(unsigned int value)
{
    const unsigned int r = value >> 11 & 31u, g = value >> 5 & 63u, b = value & 31u;
    return 0xFF000000u | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}

unsigned int between(unsigned int one, unsigned int two, unsigned int a, unsigned int b)
{
    unsigned int out = 0xFF000000u;
    for (int shift = 0; shift < 24; shift += 8)
        out |= ((one >> shift & 255u) * a + (two >> shift & 255u) * b) / (a + b) << shift;
    return out;
}

// One dot of a DXT texture.
unsigned int packed(const unsigned char* bits, int pitch, D3DFORMAT format, int x, int y)
{
    const bool plain = format == D3DFMT_DXT1;
    const unsigned char* const block = bits + y / 4 * pitch + x / 4 * (plain ? 8 : 16);
    const unsigned char* const colours = block + (plain ? 0 : 8);
    const unsigned int first = colours[0] | colours[1] << 8, second = colours[2] | colours[3] << 8;
    const int place = (y & 3) * 4 + (x & 3);
    const unsigned int which = colours[4 + (y & 3)] >> 2 * (x & 3) & 3u;
    const unsigned int one = of565(first), two = of565(second);
    const bool four = !plain || first > second;
    unsigned int dot = which == 0 ? one : which == 1 ? two : four ? between(one, two, which == 2 ? 2u : 1u, which == 2 ? 1u : 2u) : which == 2 ? between(one, two, 1u, 1u) : 0u;
    if (plain)
        return dot;
    unsigned int alpha;
    if (format == D3DFMT_DXT3 || format == D3DFMT_DXT2)
        alpha = (block[place / 2] >> (place & 1) * 4 & 15u) * 17u;
    else
    {
        unsigned long long steps = 0;
        for (int i = 0; i < 6; ++i)
            steps |= static_cast<unsigned long long>(block[2 + i]) << 8 * i;
        const unsigned int step = static_cast<unsigned int>(steps >> 3 * place & 7u), high = block[0], low = block[1];
        alpha = step == 0 ? high : step == 1 ? low : high > low ? ((8u - step) * high + (step - 1u) * low) / 7u : step == 6 ? 0u : step == 7 ? 255u : ((6u - step) * high + (step - 1u) * low) / 5u;
    }
    return (dot & 0xFFFFFFu) | alpha << 24;
}

bool dotsOf(IDirect3DTexture9* from, int left, int top, int width, int height, std::vector<unsigned int>& dots)
{
    D3DSURFACE_DESC what = {};
    D3DLOCKED_RECT  locked = {};
    if (!from || FAILED(from->GetLevelDesc(0, &what)) || left < 0 || top < 0 || left + width > static_cast<int>(what.Width) || top + height > static_cast<int>(what.Height))
        return false;
    const bool rows = what.Format == D3DFMT_A8R8G8B8 || what.Format == D3DFMT_X8R8G8B8;
    const bool blocks = what.Format == D3DFMT_DXT1 || what.Format == D3DFMT_DXT2 || what.Format == D3DFMT_DXT3 || what.Format == D3DFMT_DXT4 || what.Format == D3DFMT_DXT5;
    if ((!rows && !blocks) || FAILED(from->LockRect(0, &locked, 0, D3DLOCK_READONLY)))
        return false;
    const unsigned char* const bits = static_cast<const unsigned char*>(locked.pBits);
    dots.resize(static_cast<size_t>(width) * height);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            unsigned int& dot = dots[static_cast<size_t>(y) * width + x];
            if (rows)
                dot = reinterpret_cast<const unsigned int*>(bits + (top + y) * locked.Pitch)[left + x] | (what.Format == D3DFMT_X8R8G8B8 ? 0xFF000000u : 0u);
            else
                dot = packed(bits, locked.Pitch, what.Format, left + x, top + y);
        }
    from->UnlockRect(0);
    return true;
}

} // anonymous namespace

dx9rend::EngineTexture* sharpened(dx9rend::EngineTexture* from, int left, int top, int width, int height)
{
    std::vector<unsigned int> dots;
    if (!from || width < 4 || height < 4 || width > kLargest || height > kLargest || !dotsOf(static_cast<IDirect3DTexture9*>(from->baseTexture), left, top, width, height, dots))
        return 0;
    const std::vector<unsigned int> made = larger(dots, width, height);
    const int savedClass = dx9rend::textureManagerSwapDefaultMipClass(1), savedManaged = dx9rend::textureManagerSwapManaged(1);
    dx9rend::EngineTexture* texture = static_cast<dx9rend::EngineTexture*>(
        dx9rend::textureManagerCreateEmpty(static_cast<unsigned int>(width * kTimes), static_cast<unsigned int>(height * kTimes), 21, 1, 0, 0));
    dx9rend::textureManagerSwapManaged(savedManaged);
    dx9rend::textureManagerSwapDefaultMipClass(savedClass);
    IDirect3DTexture9* const base = texture ? static_cast<IDirect3DTexture9*>(texture->baseTexture) : 0;
    D3DLOCKED_RECT           locked = {};
    if (!base || FAILED(base->LockRect(0, &locked, 0, 0)))
    {
        dx9rend::textureReleaseRef(texture);
        return 0;
    }
    for (int y = 0; y < height * kTimes; ++y)
        std::copy(made.begin() + static_cast<size_t>(y) * width * kTimes, made.begin() + static_cast<size_t>(y + 1) * width * kTimes,
                  reinterpret_cast<unsigned int*>(static_cast<unsigned char*>(locked.pBits) + y * locked.Pitch));
    base->UnlockRect(0);
    return texture;
}

} // namespace sharpicons
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
