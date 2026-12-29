// [CHOSEN, not recovered] Our D3DX: pixels that keep their place are converted a block at a time (D3DXPixels.cpp). They have to come out as on the way that
// takes each pixel by itself, which a colour key that no pixel has still takes.
#include "../BF2/Platform/Gfx/Metal/D3DXHelpers.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace bf2d3dx {
void stop(const char* name) { std::printf("stop: %s\n", name); std::exit(2); }
std::uint16_t half(float) { return 0; }
float unhalf(std::uint16_t) { return 0; }
}

static double milliseconds(std::chrono::steady_clock::time_point from)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

int main()
{
    using namespace bf2d3dx;
    const struct { D3DFORMAT from, to; const char* name; } pairs[] = {
        { D3DFMT_DXT1, D3DFMT_A8R8G8B8, "DXT1 to A8R8G8B8" }, { D3DFMT_DXT3, D3DFMT_A8R8G8B8, "DXT3 to A8R8G8B8" },
        { D3DFMT_DXT5, D3DFMT_A8R8G8B8, "DXT5 to A8R8G8B8" }, { D3DFMT_DXT5, D3DFMT_A8B8G8R8, "DXT5 to A8B8G8R8" },
        { D3DFMT_DXT1, D3DFMT_X8R8G8B8, "DXT1 to X8R8G8B8" }, { D3DFMT_DXT1, D3DFMT_R5G6B5, "DXT1 to R5G6B5" },
        { D3DFMT_DXT5, D3DFMT_A4R4G4B4, "DXT5 to A4R4G4B4" }, { D3DFMT_A8R8G8B8, D3DFMT_X8R8G8B8, "A8R8G8B8 to X8R8G8B8" },
        { D3DFMT_A4R4G4B4, D3DFMT_A8R8G8B8, "A4R4G4B4 to A8R8G8B8" },
    };
    const unsigned sizes[][2] = { { 64, 64 }, { 37, 21 }, { 4, 4 }, { 2, 2 }, { 1, 1 }, { 256, 8 } };
    const D3DCOLOR nobody = 0x01020304;
    std::mt19937 dice(12);
    int checks = 0, wrong = 0;
    for (const auto& p : pairs)
        for (const auto& s : sizes) {
            const unsigned w = s[0], h = s[1], sp = rowBytes(p.from, w) + 8, rows = (h + blockSize(p.from) - 1) / blockSize(p.from), dp = rowBytes(p.to, w) + 12;
            Bytes source(std::size_t(sp) * rows), quick(std::size_t(dp) * h, 0xCD), slow(std::size_t(dp) * h, 0xCD);
            for (auto& b : source) b = static_cast<unsigned char>(dice());
            const bool a = convert(source.data(), p.from, w, h, sp, quick.data(), p.to, w, h, dp, D3DX_FILTER_NONE);
            const bool b = convert(source.data(), p.from, w, h, sp, slow.data(), p.to, w, h, dp, D3DX_FILTER_NONE, nobody);
            ++checks;
            if (!a || !b || quick != slow) { ++wrong; std::printf("%s, %u x %u: not the same\n", p.name, w, h); }
        }
    {
        const unsigned n = 1024;
        Bytes source(rowBytes(D3DFMT_DXT5, n) * (n / 4)), quick(std::size_t(n) * n * 4), slow(quick.size());
        for (auto& b : source) b = static_cast<unsigned char>(dice());
        const auto t0 = std::chrono::steady_clock::now();
        convert(source.data(), D3DFMT_DXT5, n, n, rowBytes(D3DFMT_DXT5, n), quick.data(), D3DFMT_A8R8G8B8, n, n, n * 4, D3DX_FILTER_NONE);
        const double fast = milliseconds(t0);
        const auto t1 = std::chrono::steady_clock::now();
        convert(source.data(), D3DFMT_DXT5, n, n, rowBytes(D3DFMT_DXT5, n), slow.data(), D3DFMT_A8R8G8B8, n, n, n * 4, D3DX_FILTER_NONE, nobody);
        std::printf("1024 x 1024 of DXT5: %.1f ms, pixel by pixel %.1f ms\n", fast, milliseconds(t1));
        ++checks;
        if (quick != slow) { ++wrong; std::printf("the large one: not the same\n"); }
    }
    // Larger and smaller: the rows and then the columns. A half can go up or down where both ways add in another order; nothing else may differ.
    const D3DFORMAT eights[] = { D3DFMT_A8R8G8B8, D3DFMT_X8R8G8B8, D3DFMT_R8G8B8 };
    const unsigned stretches[][4] = { { 64, 64, 32, 32 }, { 37, 21, 64, 32 }, { 100, 60, 128, 64 }, { 128, 8, 64, 4 }, { 5, 3, 8, 4 }, { 1, 7, 1, 3 }, { 200, 150, 17, 9 }, { 2, 2, 1, 1 } };
    for (const auto from : eights)
        for (const auto to : eights)
            for (const DWORD filter : { DWORD(D3DX_DEFAULT), DWORD(D3DX_FILTER_LINEAR), DWORD(D3DX_FILTER_TRIANGLE), DWORD(D3DX_FILTER_BOX), DWORD(D3DX_FILTER_POINT) })
                for (const auto& s : stretches) {
                    const unsigned sp = rowBytes(from, s[0]) + 4, dp = rowBytes(to, s[2]) + 8;
                    Bytes source(std::size_t(sp) * s[1]), quick(std::size_t(dp) * s[3], 0xCD), slow(quick);
                    for (auto& b : source) b = static_cast<unsigned char>(dice());
                    const bool a = convert(source.data(), from, s[0], s[1], sp, quick.data(), to, s[2], s[3], dp, filter);
                    const bool b = convert(source.data(), from, s[0], s[1], sp, slow.data(), to, s[2], s[3], dp, filter, nobody);
                    int most = 0;
                    std::size_t other = 0;
                    for (std::size_t i = 0; i < quick.size(); ++i) { const int d = std::abs(int(quick[i]) - int(slow[i])); most = d > most ? d : most; other += d != 0; }
                    ++checks;
                    // Of four that are halved each way every fourth sum ends in a half.
                    const std::size_t may = filter == D3DX_FILTER_BOX || s[2] * 2 == s[0] ? quick.size() * 2 / 5 : quick.size() / 50 + 2;
                    if (!a || !b || most > 1 || other > may) { ++wrong; std::printf("%u x %u to %u x %u, formats %d and %d, filter %lx: %d at most, %u of %u\n", s[0], s[1], s[2], s[3], int(from), int(to), (unsigned long)filter, most, unsigned(other), unsigned(quick.size())); }
                }
    {
        const unsigned w = 3440, h = 1440;
        Bytes source(std::size_t(w) * h * 4), large(std::size_t(4096) * 2048 * 4);
        for (std::size_t i = 0; i < source.size(); ++i) source[i] = static_cast<unsigned char>(i * 31 >> 7);
        const auto t0 = std::chrono::steady_clock::now();
        const bool a = convert(source.data(), D3DFMT_X8R8G8B8, w, h, w * 4, large.data(), D3DFMT_X8R8G8B8, 4096, 2048, 4096 * 4, D3DX_DEFAULT);
        std::printf("3440 x 1440 to 4096 x 2048: %.1f ms\n", milliseconds(t0));
        ++checks;
        wrong += a ? 0 : 1;
    }
    std::printf("%d checks, %d wrong\n", checks, wrong);
    return wrong ? 1 : 0;
}
