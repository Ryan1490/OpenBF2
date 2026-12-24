// [CHOSEN, not recovered] See LightmapImage.h.

// The editor, its RendDX9 flavour and the stand-alone check are its only images.
#if (defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR) || defined(BF2_LIGHTMAP_CHECK)

#include "LightmapImage.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dice {
namespace hfe {
namespace geom {

namespace {

inline int expand5(int v) { return (v << 3) | (v >> 2); }
inline int expand6(int v) { return (v << 2) | (v >> 4); }

// For each 8-bit value, the two 5- or 6-bit endpoints whose two-thirds mix lies nearest to it: a flat block keeps
// its value within a step or two instead of the endpoint format's eight.
struct FlatTables
{
    unsigned char five[256][2];
    unsigned char six[256][2];

    FlatTables()
    {
        fill(five, 32, expand5);
        fill(six, 64, expand6);
    }
    static void fill(unsigned char (*table)[2], int count, int (*expand)(int))
    {
        for (int value = 0; value < 256; ++value)
        {
            int best = 1 << 30;
            for (int a = 0; a < count; ++a)
                for (int b = 0; b < count; ++b)
                {
                    const int mixed = (2 * expand(a) + expand(b)) / 3;
                    // Near endpoints first: decoders round the mix differently.
                    const int error = 100 * std::abs(mixed - value) + std::abs(expand(a) - expand(b));
                    if (error < best)
                    {
                        best = error;
                        table[value][0] = static_cast<unsigned char>(a);
                        table[value][1] = static_cast<unsigned char>(b);
                    }
                }
        }
    }
};

const FlatTables& flatTables()
{
    static const FlatTables tables;
    return tables;
}

inline unsigned int pack565(const float* c)
{
    const int r = std::min(31, std::max(0, static_cast<int>(c[0] * (31.0f / 255.0f) + 0.5f)));
    const int g = std::min(63, std::max(0, static_cast<int>(c[1] * (63.0f / 255.0f) + 0.5f)));
    const int b = std::min(31, std::max(0, static_cast<int>(c[2] * (31.0f / 255.0f) + 0.5f)));
    return static_cast<unsigned int>((r << 11) | (g << 5) | b);
}

inline void unpack565(unsigned int v, int* c)
{
    c[0] = expand5(static_cast<int>(v >> 11));
    c[1] = expand6(static_cast<int>((v >> 5) & 63u));
    c[2] = expand5(static_cast<int>(v & 31u));
}

void palette(unsigned int first, unsigned int second, int (*out)[3])
{
    unpack565(first, out[0]);
    unpack565(second, out[1]);
    for (int k = 0; k < 3; ++k)
    {
        if (first > second)
        {
            out[2][k] = (2 * out[0][k] + out[1][k]) / 3;
            out[3][k] = (out[0][k] + 2 * out[1][k]) / 3;
        }
        else
        {
            out[2][k] = (out[0][k] + out[1][k]) / 2;
            out[3][k] = 0;
        }
    }
}

// The nearest palette entry of every texel, and the block's squared error.
int chooseIndices(const int (*c)[3], unsigned int first, unsigned int second, unsigned int& indices)
{
    int entries[4][3];
    palette(first, second, entries);
    const int usable = first > second ? 4 : 1;
    int total = 0;
    indices = 0;
    for (int i = 0; i < 16; ++i)
    {
        int best = 1 << 30;
        unsigned int chosen = 0;
        for (int e = 0; e < usable; ++e)
        {
            const int r = c[i][0] - entries[e][0], g = c[i][1] - entries[e][1], b = c[i][2] - entries[e][2];
            const int error = r * r + g * g + b * b;
            if (error < best)
            {
                best = error;
                chosen = static_cast<unsigned int>(e);
            }
        }
        indices |= chosen << (2 * i);
        total += best;
    }
    return total;
}

inline void order(unsigned int& first, unsigned int& second)
{
    if (first < second)
        std::swap(first, second);
}

inline void write(unsigned char* out, unsigned int first, unsigned int second, unsigned int indices)
{
    out[0] = static_cast<unsigned char>(first);
    out[1] = static_cast<unsigned char>(first >> 8);
    out[2] = static_cast<unsigned char>(second);
    out[3] = static_cast<unsigned char>(second >> 8);
    for (int i = 0; i < 4; ++i)
        out[4 + i] = static_cast<unsigned char>(indices >> (8 * i));
}

} // anonymous namespace


void compressDxt1Block(const unsigned int* texels, unsigned char* out)
{
    int c[16][3];
    int low[3] = { 255, 255, 255 }, high[3] = { 0, 0, 0 }, sum[3] = { 0, 0, 0 };
    for (int i = 0; i < 16; ++i)
    {
        c[i][0] = static_cast<int>((texels[i] >> 16) & 255u);
        c[i][1] = static_cast<int>((texels[i] >> 8) & 255u);
        c[i][2] = static_cast<int>(texels[i] & 255u);
        for (int k = 0; k < 3; ++k)
        {
            low[k] = std::min(low[k], c[i][k]);
            high[k] = std::max(high[k], c[i][k]);
            sum[k] += c[i][k];
        }
    }
    if (low[0] == high[0] && low[1] == high[1] && low[2] == high[2])
    {
        const FlatTables& t = flatTables();
        const unsigned char* const r = t.five[low[0]];
        const unsigned char* const g = t.six[low[1]];
        const unsigned char* const b = t.five[low[2]];
        unsigned int first = (static_cast<unsigned int>(r[0]) << 11) | (static_cast<unsigned int>(g[0]) << 5) | b[0];
        unsigned int second = (static_cast<unsigned int>(r[1]) << 11) | (static_cast<unsigned int>(g[1]) << 5) | b[1];
        unsigned int indices = first == second ? 0u : 0xAAAAAAAAu;          // entry 2: two thirds of the first
        if (first < second)
        {
            std::swap(first, second);
            indices = 0xFFFFFFFFu;                                          // entry 3: two thirds of the second
        }
        write(out, first, second, indices);
        return;
    }

    // The block's principal axis, by power iteration from its box's diagonal.
    const float mean[3] = { sum[0] / 16.0f, sum[1] / 16.0f, sum[2] / 16.0f };
    float cov[6] = { 0, 0, 0, 0, 0, 0 };
    for (int i = 0; i < 16; ++i)
    {
        const float r = c[i][0] - mean[0], g = c[i][1] - mean[1], b = c[i][2] - mean[2];
        cov[0] += r * r; cov[1] += r * g; cov[2] += r * b;
        cov[3] += g * g; cov[4] += g * b; cov[5] += b * b;
    }
    float axis[3] = { static_cast<float>(high[0] - low[0]), static_cast<float>(high[1] - low[1]) * (cov[1] < 0.0f ? -1.0f : 1.0f),
                      static_cast<float>(high[2] - low[2]) * ((cov[1] != 0.0f ? cov[2] : cov[4]) < 0.0f ? -1.0f : 1.0f) };
    for (int pass = 0; pass < 6; ++pass)
    {
        const float x = cov[0] * axis[0] + cov[1] * axis[1] + cov[2] * axis[2];
        const float y = cov[1] * axis[0] + cov[3] * axis[1] + cov[4] * axis[2];
        const float z = cov[2] * axis[0] + cov[4] * axis[1] + cov[5] * axis[2];
        const float largest = std::max(std::fabs(x), std::max(std::fabs(y), std::fabs(z)));
        if (largest <= 0.0f)
            break;
        axis[0] = x / largest; axis[1] = y / largest; axis[2] = z / largest;
    }
    const float length = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
    float from = 1.0e9f, to = -1.0e9f;
    for (int i = 0; i < 16; ++i)
    {
        const float t = ((c[i][0] - mean[0]) * axis[0] + (c[i][1] - mean[1]) * axis[1] + (c[i][2] - mean[2]) * axis[2])
                      / length;
        from = std::min(from, t);
        to = std::max(to, t);
    }
    float a[3], b[3];
    for (int k = 0; k < 3; ++k)
    {
        a[k] = mean[k] + axis[k] * to;
        b[k] = mean[k] + axis[k] * from;
    }
    unsigned int first = pack565(a), second = pack565(b);
    order(first, second);
    unsigned int indices;
    int error = chooseIndices(c, first, second, indices);

    // Least-squares endpoints for the chosen indices, kept while they lower the error.
    for (int pass = 0; pass < 3 && error > 0 && first != second; ++pass)
    {
        static const float kShare[4] = { 1.0f, 0.0f, 2.0f / 3.0f, 1.0f / 3.0f };
        float aa = 0, ab = 0, bb = 0, ax[3] = { 0, 0, 0 }, bx[3] = { 0, 0, 0 };
        for (int i = 0; i < 16; ++i)
        {
            const float s = kShare[(indices >> (2 * i)) & 3u], r = 1.0f - s;
            aa += s * s; ab += s * r; bb += r * r;
            for (int k = 0; k < 3; ++k)
            {
                ax[k] += s * c[i][k];
                bx[k] += r * c[i][k];
            }
        }
        const float determinant = aa * bb - ab * ab;
        if (std::fabs(determinant) < 1.0e-6f)
            break;
        for (int k = 0; k < 3; ++k)
        {
            a[k] = (ax[k] * bb - bx[k] * ab) / determinant;
            b[k] = (bx[k] * aa - ax[k] * ab) / determinant;
        }
        unsigned int newFirst = pack565(a), newSecond = pack565(b), newIndices;
        order(newFirst, newSecond);
        const int newError = chooseIndices(c, newFirst, newSecond, newIndices);
        if (newError >= error)
            break;
        first = newFirst;
        second = newSecond;
        indices = newIndices;
        error = newError;
    }
    write(out, first, second, indices);
}

void decodeDxt1Block(const unsigned char* block, unsigned int* texels)
{
    const unsigned int first = block[0] | (static_cast<unsigned int>(block[1]) << 8);
    const unsigned int second = block[2] | (static_cast<unsigned int>(block[3]) << 8);
    int entries[4][3];
    palette(first, second, entries);
    for (int i = 0; i < 16; ++i)
    {
        const int* const e = entries[(block[4 + i / 4] >> (2 * (i % 4))) & 3u];
        texels[i] = 0xFF000000u | (static_cast<unsigned int>(e[0]) << 16) | (static_cast<unsigned int>(e[1]) << 8)
                  | static_cast<unsigned int>(e[2]);
    }
}

void makeLightmapFile(const unsigned int* texels, unsigned int width, unsigned int height,
                      std::vector<unsigned char>& file)
{
    unsigned int levels = 1;
    size_t bytes = 128;
    for (unsigned int w = width, h = height; ; w = std::max(1u, w / 2), h = std::max(1u, h / 2), ++levels)
    {
        bytes += 8 * static_cast<size_t>((w + 3) / 4) * ((h + 3) / 4);
        if (w == 1 && h == 1)
            break;
    }
    file.assign(bytes, 0);
    // The header D3DX writes, which every DICE lightmap has: no linear size, the mip count always.
    unsigned int header[32] = { 0x20534444u, 124u, 0x00021007u, height, width, 0u, 0u, levels };
    header[19] = 32u;
    header[20] = 4u;
    header[21] = 0x31545844u;                                   // 'DXT1'
    header[27] = 0x00401008u;
    std::memcpy(file.data(), header, sizeof(header));

    std::vector<unsigned int> level(texels, texels + static_cast<size_t>(width) * height);
    unsigned char* out = file.data() + 128;
    for (unsigned int w = width, h = height; ; )
    {
        for (unsigned int by = 0; by < h; by += 4)
            for (unsigned int bx = 0; bx < w; bx += 4, out += 8)
            {
                unsigned int block[16];
                for (unsigned int i = 0; i < 16; ++i)           // a level under four texels repeats
                    block[i] = level[static_cast<size_t>(std::min(by + i / 4, h - 1)) * w + std::min(bx + i % 4, w - 1)];
                compressDxt1Block(block, out);
            }
        if (w == 1 && h == 1)
            break;
        const unsigned int nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
        for (unsigned int y = 0; y < nh; ++y)
            for (unsigned int x = 0; x < nw; ++x)
            {
                unsigned int channels[4] = { 2, 2, 2, 2 };      // rounds the average of four
                for (unsigned int i = 0; i < 4; ++i)
                {
                    const unsigned int texel = level[static_cast<size_t>(std::min(2 * y + i / 2, h - 1)) * w
                                                     + std::min(2 * x + i % 2, w - 1)];
                    for (unsigned int k = 0; k < 4; ++k)
                        channels[k] += (texel >> (8 * k)) & 255u;
                }
                level[static_cast<size_t>(y) * nw + x] = (channels[0] >> 2) | ((channels[1] >> 2) << 8)
                                                       | ((channels[2] >> 2) << 16) | ((channels[3] >> 2) << 24);
            }
        w = nw;
        h = nh;
    }
}

void makePlainLightmapFile(const unsigned int* texels, unsigned int width, unsigned int height,
                           std::vector<unsigned char>& file)
{
    const size_t bytes = 4 * static_cast<size_t>(width) * height;
    file.resize(128 + bytes);
    unsigned int header[32] = { 0x20534444u, 124u, 0x00001007u, height, width, 0u, 0u, 1u };
    header[19] = 32u;
    header[20] = 0x41u;                                         // RGB with alpha
    header[22] = 32u;
    header[23] = 0x00FF0000u;
    header[24] = 0x0000FF00u;
    header[25] = 0x000000FFu;
    header[26] = 0xFF000000u;
    header[27] = 0x1000u;
    std::memcpy(file.data(), header, sizeof(header));
    std::memcpy(file.data() + 128, texels, bytes);
}

void dilateLightmap(unsigned int* texels, unsigned int* out, unsigned int width, unsigned int height)
{
    std::memcpy(out, texels, 4 * static_cast<size_t>(width) * height);
    for (unsigned int y = 1; y + 1 < height; ++y)
        for (unsigned int x = 1; x + 1 < width; ++x)
        {
            const size_t at = static_cast<size_t>(y) * width + x;
            if (texels[at] != 0)
                continue;
            unsigned int count = 0, sums[4] = { 0, 0, 0, 0 };
            for (unsigned int i = 0; i < 9; ++i)
            {
                const unsigned int texel = texels[at + (i / 3) * width + i % 3 - width - 1];
                if (!texel)
                    continue;
                for (unsigned int k = 0; k < 4; ++k)
                    sums[k] += (texel >> (8 * k)) & 255u;
                ++count;
            }
            if (count)
                out[at] = (sums[0] / count) | ((sums[1] / count) << 8) | ((sums[2] / count) << 16)
                        | ((sums[3] / count) << 24);
        }
    std::memcpy(texels, out, 4 * static_cast<size_t>(width) * height);
}

unsigned int oneLight(const OneLightSample* samples, size_t count, float white)
{
    size_t seen = 0, facing = 0;
    double lamps = 0.0, sky = 0.0, openSky = 0.0, sun = 0.0;
    float strongest = 0.0f;
    for (size_t i = 0; i < count; ++i)
    {
        const OneLightSample& sample = samples[i];
        if (sample.inGround)
            continue;
        ++seen;
        lamps += sample.lamps;
        sky += std::min(1.0f, std::max(0.0f, sample.sky));
        openSky += std::min(1.0f, std::max(0.0f, sample.openSky));
        if (!sample.facesSun)
            continue;
        ++facing;
        const float arrives = std::min(1.0f, std::max(0.0f, sample.sun));
        sun += arrives;
        strongest = std::max(strongest, arrives);
    }
    const double share = !seen ? 0.0 : openSky > 0.0 ? std::min(1.0, sky / openSky) : 1.0;
    const unsigned int blue = static_cast<unsigned int>(255.0 * (static_cast<double>(white) * (1.0 - share) + share) + 0.5);
    if (!seen)
        return 0xFF000000u | blue;
    // The mean over what faces the sun, against the strongest: how much of it is lit.
    const double lit = strongest > 0.0f ? sun / (static_cast<double>(facing) * strongest) : 0.0;
    const unsigned int red = static_cast<unsigned int>(lamps / static_cast<double>(seen) + 0.5);
    const unsigned int green = static_cast<unsigned int>(255.0 * strongest * std::min(1.0, 20.0 * lit) + 0.5);
    return 0xFF000000u | red << 16 | green << 8 | blue;
}

bool isOneLightFile(const unsigned char* data, size_t size)
{
    const size_t blocks = static_cast<size_t>(kOneLightSide / 4) * (kOneLightSide / 4);
    unsigned int header[32];
    if (size < sizeof(header) + 8 * blocks)
        return false;
    std::memcpy(header, data, sizeof(header));
    if (header[0] != 0x20534444u || header[3] != kOneLightSide || header[4] != kOneLightSide || header[21] != 0x31545844u)
        return false;
    const unsigned char* const first = data + sizeof(header);
    unsigned int texels[16];
    decodeDxt1Block(first, texels);
    for (size_t i = 1; i < 16; ++i)
        if (texels[i] != texels[0])
            return false;
    for (size_t b = 1; b < blocks; ++b)
        if (std::memcmp(first, first + 8 * b, 8) != 0)
            return false;
    return true;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_EDITOR || BF2_LIGHTMAP_CHECK
