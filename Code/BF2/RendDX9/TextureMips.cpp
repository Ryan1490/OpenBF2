// [CHOSEN, not recovered] See TextureMips.h.

#if defined(BF2_IMAGE_RENDDX9) || defined(BF2_TEXTURE_MIPS_CHECK)

#include "TextureMips.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace dice {
namespace hfe {
namespace dx9rend {

namespace {

// D3DFORMAT values.
const unsigned int kDxt1 = 0x31545844u, kDxt3 = 0x33545844u, kDxt5 = 0x35545844u;
const unsigned int kA8R8G8B8 = 21, kX8R8G8B8 = 22, kR5G6B5 = 23, kX1R5G5B5 = 24, kA1R5G5B5 = 25, kA4R4G4B4 = 26;
const unsigned int kL8 = 50;

struct Texel
{
    unsigned char c[4];         // red, green, blue, alpha
};

typedef std::vector<Texel> Image;

inline bool compressed(unsigned int format) { return format == kDxt1 || format == kDxt3 || format == kDxt5; }

inline Texel fromBits565(unsigned int v)
{
    const unsigned int r = v >> 11, g = (v >> 5) & 63u, b = v & 31u;
    const Texel t = { { static_cast<unsigned char>((r << 3) | (r >> 2)), static_cast<unsigned char>((g << 2) | (g >> 4)),
                        static_cast<unsigned char>((b << 3) | (b >> 2)), 255 } };
    return t;
}

inline unsigned int toBits565(const int* c)
{
    return static_cast<unsigned int>(((c[0] * 31 + 127) / 255) << 11 | ((c[1] * 63 + 127) / 255) << 5 | ((c[2] * 31 + 127) / 255));
}

// ---- reading -----------------------------------------------------------------------------------------

void blockPalette(unsigned int first, unsigned int second, bool fourColours, Texel* palette)
{
    palette[0] = fromBits565(first);
    palette[1] = fromBits565(second);
    for (int i = 0; i < 3; ++i)
    {
        const int a = palette[0].c[i], b = palette[1].c[i];
        palette[2].c[i] = static_cast<unsigned char>(fourColours ? (2 * a + b) / 3 : (a + b) / 2);
        palette[3].c[i] = static_cast<unsigned char>(fourColours ? (a + 2 * b) / 3 : 0);
    }
    palette[2].c[3] = 255;
    palette[3].c[3] = fourColours ? 255 : 0;
}

void alphaRamp(unsigned int first, unsigned int second, unsigned int* ramp)
{
    ramp[0] = first;
    ramp[1] = second;
    if (first > second)
        for (unsigned int k = 1; k < 7; ++k)
            ramp[k + 1] = ((7 - k) * first + k * second) / 7;
    else
    {
        for (unsigned int k = 1; k < 5; ++k)
            ramp[k + 1] = ((5 - k) * first + k * second) / 5;
        ramp[6] = 0;
        ramp[7] = 255;
    }
}

void readBlock(unsigned int format, const unsigned char* block, Texel* out)
{
    const unsigned char* const colours = format == kDxt1 ? block : block + 8;
    const unsigned int first = colours[0] | colours[1] << 8, second = colours[2] | colours[3] << 8;
    Texel palette[4];
    blockPalette(first, second, format != kDxt1 || first > second, palette);
    for (int i = 0; i < 16; ++i)
        out[i] = palette[(colours[4 + i / 4] >> (2 * (i % 4))) & 3];
    if (format == kDxt3)
        for (int i = 0; i < 16; ++i)
            out[i].c[3] = static_cast<unsigned char>(((block[i / 2] >> (4 * (i % 2))) & 15) * 17);
    else if (format == kDxt5)
    {
        unsigned int ramp[8];
        alphaRamp(block[0], block[1], ramp);
        unsigned long long bits = 0;
        for (int i = 0; i < 6; ++i)
            bits |= static_cast<unsigned long long>(block[2 + i]) << (8 * i);
        for (int i = 0; i < 16; ++i)
            out[i].c[3] = static_cast<unsigned char>(ramp[(bits >> (3 * i)) & 7u]);
    }
}

void readImage(unsigned int format, unsigned int width, unsigned int height, const unsigned char* data, Image& out)
{
    out.resize(static_cast<size_t>(width) * height);
    if (compressed(format))
    {
        const size_t unit = format == kDxt1 ? 8 : 16;
        for (unsigned int y = 0; y < height; y += 4)
            for (unsigned int x = 0; x < width; x += 4, data += unit)
            {
                Texel block[16];
                readBlock(format, data, block);
                for (unsigned int j = 0; j < 4 && y + j < height; ++j)
                    for (unsigned int i = 0; i < 4 && x + i < width; ++i)
                        out[static_cast<size_t>(y + j) * width + x + i] = block[4 * j + i];
            }
        return;
    }
    for (size_t i = 0; i < out.size(); ++i)
    {
        Texel& t = out[i];
        if (format == kA8R8G8B8 || format == kX8R8G8B8)
        {
            t.c[0] = data[4 * i + 2];
            t.c[1] = data[4 * i + 1];
            t.c[2] = data[4 * i];
            t.c[3] = data[4 * i + 3];
            continue;
        }
        if (format == kL8)
        {
            t.c[0] = t.c[1] = t.c[2] = data[i];
            t.c[3] = 255;
            continue;
        }
        const unsigned int v = data[2 * i] | data[2 * i + 1] << 8;
        if (format == kR5G6B5)
            t = fromBits565(v);
        else if (format == kA4R4G4B4)
        {
            t.c[0] = static_cast<unsigned char>(((v >> 8) & 15u) * 17u);
            t.c[1] = static_cast<unsigned char>(((v >> 4) & 15u) * 17u);
            t.c[2] = static_cast<unsigned char>((v & 15u) * 17u);
            t.c[3] = static_cast<unsigned char>((v >> 12) * 17u);
        }
        else
        {
            for (int k = 0; k < 3; ++k)
            {
                const unsigned int five = (v >> (10 - 5 * k)) & 31u;
                t.c[k] = static_cast<unsigned char>((five << 3) | (five >> 2));
            }
            t.c[3] = format == kX1R5G5B5 || (v & 0x8000u) ? 255 : 0;
        }
    }
}

// ---- halving -----------------------------------------------------------------------------------------

void halve(const Image& in, unsigned int width, unsigned int height, Image& out)
{
    const unsigned int w = std::max(1u, width / 2), h = std::max(1u, height / 2);
    const unsigned int right = width > 1 ? 1 : 0, below = height > 1 ? 1 : 0;
    out.resize(static_cast<size_t>(w) * h);
    for (unsigned int y = 0; y < h; ++y)
    {
        const Texel* const upper = &in[static_cast<size_t>(y << below) * width];
        const Texel* const lower = &in[static_cast<size_t>((y << below) + below) * width];
        for (unsigned int x = 0; x < w; ++x)
            for (int k = 0; k < 4; ++k)
                out[static_cast<size_t>(y) * w + x].c[k] = static_cast<unsigned char>(
                    (upper[x << right].c[k] + upper[(x << right) + right].c[k] + lower[x << right].c[k]
                     + lower[(x << right) + right].c[k] + 2) / 4);
    }
}

// ---- writing -----------------------------------------------------------------------------------------

// The two ends of the line the block's colours lie along, from their spread.
void colourLine(const Texel* texels, unsigned int used, int* low, int* high)
{
    float mean[3] = { 0.0f, 0.0f, 0.0f };
    int count = 0;
    for (int i = 0; i < 16; ++i)
        if (used >> i & 1u)
        {
            ++count;
            for (int k = 0; k < 3; ++k)
                mean[k] += texels[i].c[k];
        }
    for (int k = 0; k < 3; ++k)
        mean[k] /= static_cast<float>(count);
    float spread[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    for (int i = 0; i < 16; ++i)
        if (used >> i & 1u)
        {
            const float r = texels[i].c[0] - mean[0], g = texels[i].c[1] - mean[1], b = texels[i].c[2] - mean[2];
            spread[0] += r * r;
            spread[1] += r * g;
            spread[2] += r * b;
            spread[3] += g * g;
            spread[4] += g * b;
            spread[5] += b * b;
        }
    float axis[3] = { 1.0f, 1.0f, 1.0f };
    for (int step = 0; step < 4; ++step)
    {
        const float x = axis[0] * spread[0] + axis[1] * spread[1] + axis[2] * spread[2];
        const float y = axis[0] * spread[1] + axis[1] * spread[3] + axis[2] * spread[4];
        const float z = axis[0] * spread[2] + axis[1] * spread[4] + axis[2] * spread[5];
        const float largest = std::max(std::fabs(x), std::max(std::fabs(y), std::fabs(z)));
        if (!(largest > 0.0001f))
            break;
        axis[0] = x / largest;
        axis[1] = y / largest;
        axis[2] = z / largest;
    }
    const float length = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
    float from = 1.0e9f, to = -1.0e9f;
    for (int i = 0; i < 16; ++i)
        if (used >> i & 1u)
        {
            float along = 0.0f;
            for (int k = 0; k < 3; ++k)
                along += (texels[i].c[k] - mean[k]) * axis[k];
            along /= length;
            from = std::min(from, along);
            to = std::max(to, along);
        }
    for (int k = 0; k < 3; ++k)
    {
        // The ends move in by a sixteenth: the colours between them are then nearer to the block's.
        const float inset = (to - from) / 16.0f;
        low[k] = std::min(255, std::max(0, static_cast<int>(mean[k] + axis[k] * (from + inset) + 0.5f)));
        high[k] = std::min(255, std::max(0, static_cast<int>(mean[k] + axis[k] * (to - inset) + 0.5f)));
    }
}

void writeColours(const Texel* texels, bool mayCut, unsigned char* out)
{
    unsigned int used = 0;
    for (int i = 0; i < 16; ++i)
        if (!mayCut || texels[i].c[3] >= 128)
            used |= 1u << i;
    unsigned int first = 0, second = 0, indices = 0;
    if (used == 0)
        indices = 0xFFFFFFFFu;                      // three colours, all of it cut out
    else
    {
        int low[3], high[3];
        colourLine(texels, used, low, high);
        first = toBits565(high);
        second = toBits565(low);
        const bool cut = used != 0xFFFFu;
        if (cut ? first > second : first < second)
            std::swap(first, second);
        Texel palette[4];
        blockPalette(first, second, first > second || !mayCut, palette);
        const int choices = cut || (mayCut && first == second) ? 3 : 4;
        for (int i = 0; i < 16; ++i)
        {
            unsigned int best = 3;
            if (used >> i & 1u)
            {
                int nearest = 0x7FFFFFFF;
                for (int p = 0; p < choices; ++p)
                {
                    int distance = 0;
                    for (int k = 0; k < 3; ++k)
                    {
                        const int d = texels[i].c[k] - palette[p].c[k];
                        distance += d * d;
                    }
                    if (distance < nearest)
                    {
                        nearest = distance;
                        best = static_cast<unsigned int>(p);
                    }
                }
            }
            indices |= best << (2 * i);
        }
    }
    out[0] = static_cast<unsigned char>(first);
    out[1] = static_cast<unsigned char>(first >> 8);
    out[2] = static_cast<unsigned char>(second);
    out[3] = static_cast<unsigned char>(second >> 8);
    std::memcpy(out + 4, &indices, 4);
}

void writeAlpha(const Texel* texels, unsigned char* out)
{
    unsigned int low = 255, high = 0;
    for (int i = 0; i < 16; ++i)
    {
        low = std::min<unsigned int>(low, texels[i].c[3]);
        high = std::max<unsigned int>(high, texels[i].c[3]);
    }
    out[0] = static_cast<unsigned char>(high);
    out[1] = static_cast<unsigned char>(low);
    unsigned int ramp[8];
    alphaRamp(high, low, ramp);
    unsigned long long bits = 0;
    if (high > low)
        for (int i = 0; i < 16; ++i)
        {
            unsigned long long best = 0;
            int nearest = 256;
            for (int p = 0; p < 8; ++p)
            {
                const int distance = std::abs(static_cast<int>(ramp[p]) - static_cast<int>(texels[i].c[3]));
                if (distance < nearest)
                {
                    nearest = distance;
                    best = static_cast<unsigned long long>(p);
                }
            }
            bits |= best << (3 * i);
        }
    for (int i = 0; i < 6; ++i)
        out[2 + i] = static_cast<unsigned char>(bits >> (8 * i));
}

void writeImage(unsigned int format, unsigned int width, unsigned int height, const Image& in, MipLevel& out)
{
    if (compressed(format))
    {
        const size_t unit = format == kDxt1 ? 8 : 16;
        out.resize(static_cast<size_t>((width + 3) / 4) * ((height + 3) / 4) * unit);
        unsigned char* data = out.data();
        for (unsigned int y = 0; y < height; y += 4)
            for (unsigned int x = 0; x < width; x += 4, data += unit)
            {
                Texel block[16];
                for (unsigned int i = 0; i < 16; ++i)
                    block[i] = in[static_cast<size_t>(std::min(y + i / 4, height - 1)) * width
                                  + std::min(x + i % 4, width - 1)];
                if (format == kDxt3)
                    for (int i = 0; i < 8; ++i)
                        data[i] = static_cast<unsigned char>((block[2 * i].c[3] + 8) / 17
                                                             | ((block[2 * i + 1].c[3] + 8) / 17) << 4);
                else if (format == kDxt5)
                    writeAlpha(block, data);
                writeColours(block, format == kDxt1, format == kDxt1 ? data : data + 8);
            }
        return;
    }
    const size_t bytes = format == kL8 ? 1 : format == kA8R8G8B8 || format == kX8R8G8B8 ? 4 : 2;
    out.resize(in.size() * bytes);
    for (size_t i = 0; i < in.size(); ++i)
    {
        const Texel& t = in[i];
        if (bytes == 4)
        {
            out[4 * i] = t.c[2];
            out[4 * i + 1] = t.c[1];
            out[4 * i + 2] = t.c[0];
            out[4 * i + 3] = t.c[3];
            continue;
        }
        if (bytes == 1)
        {
            out[i] = t.c[0];
            continue;
        }
        const int c[3] = { t.c[0], t.c[1], t.c[2] };
        unsigned int v;
        if (format == kR5G6B5)
            v = toBits565(c);
        else if (format == kA4R4G4B4)
            v = static_cast<unsigned int>(((t.c[3] + 8) / 17) << 12 | ((c[0] + 8) / 17) << 8 | ((c[1] + 8) / 17) << 4 | (c[2] + 8) / 17);
        else
            v = (t.c[3] >= 128 ? 0x8000u : 0u) | static_cast<unsigned int>(((c[0] * 31 + 127) / 255) << 10
                | ((c[1] * 31 + 127) / 255) << 5 | (c[2] * 31 + 127) / 255);
        out[2 * i] = static_cast<unsigned char>(v);
        out[2 * i + 1] = static_cast<unsigned char>(v >> 8);
    }
}

inline bool powerOfTwo(unsigned int value) { return value && !(value & (value - 1)); }

} // anonymous namespace

bool canMakeMipLevels(unsigned int format, unsigned int width, unsigned int height)
{
    return powerOfTwo(width) && powerOfTwo(height) && width <= 8192 && height <= 8192
        && (compressed(format) ? width >= 4 && height >= 4
                               : (format >= kA8R8G8B8 && format <= kA4R4G4B4) || format == kL8);
}

unsigned int mipLevelCount(unsigned int width, unsigned int height, unsigned int smallest)
{
    unsigned int count = 1;
    for (unsigned int side = std::min(width, height); side / 2 >= std::max(1u, smallest); side /= 2)
        ++count;
    return count;
}

void makeMipLevels(unsigned int format, unsigned int width, unsigned int height, unsigned int count,
                   const unsigned char* data, std::vector<MipLevel>& levels)
{
    makeMipLevelsAs(format, format, width, height, count, data, levels);
}

void makeMipLevelsAs(unsigned int format, unsigned int outFormat, unsigned int width, unsigned int height,
                     unsigned int count, const unsigned char* data, std::vector<MipLevel>& levels)
{
    levels.clear();
    Image image, smaller;
    readImage(format, width, height, data, image);
    for (unsigned int level = 1; level < count; ++level)
    {
        halve(image, width, height, smaller);
        image.swap(smaller);
        width = std::max(1u, width / 2);
        height = std::max(1u, height / 2);
        levels.push_back(MipLevel());
        writeImage(outFormat, width, height, image, levels.back());
    }
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9 || BF2_TEXTURE_MIPS_CHECK
