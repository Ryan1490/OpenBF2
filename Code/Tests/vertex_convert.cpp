// VertexConvert.h against the plain loop it replaced: every element type, odd strides and offsets, counts from none to many.
#include "../BF2/Platform/Gfx11/d9/VertexConvert.h"
#include <cstdio>
#include <random>
#include <vector>

using bf2d9::IntegerElement;

static void plain(IntegerElement type, const uint8_t* src, float* f)
{
    if (type == IntegerElement::UByte4) {
        for (int k = 0; k < 4; ++k) f[k] = static_cast<float>(src[k]);
    } else if (type == IntegerElement::Dec3N || type == IntegerElement::UDec3) {
        uint32_t bits;
        std::memcpy(&bits, src, 4);
        for (int k = 0; k < 3; ++k) {
            const uint32_t raw = (bits >> (10 * k)) & 0x3FF;
            if (type == IntegerElement::UDec3) f[k] = static_cast<float>(raw);
            else {
                const int32_t signedValue = static_cast<int32_t>(raw << 22) >> 22;
                f[k] = std::max(-1.0f, static_cast<float>(signedValue) / 511.0f);
            }
        }
        f[3] = 1.0f;
    } else {
        const int n = type == IntegerElement::Short2 ? 2 : 4;
        for (int k = 0; k < n; ++k) {
            int16_t value;
            std::memcpy(&value, src + 2 * k, 2);
            f[k] = static_cast<float>(value);
        }
    }
}

int main()
{
    std::mt19937 random(9);
    int wrong = 0, cases = 0;
    for (const IntegerElement type : { IntegerElement::Short2, IntegerElement::Short4, IntegerElement::UByte4, IntegerElement::UDec3, IntegerElement::Dec3N })
        for (const uint32_t stride : { 8u, 12u, 16u, 20u, 28u, 32u, 36u, 52u, 64u })
            for (const uint32_t source : { 0u, 4u, stride - 8u })
                for (const size_t count : { size_t(0), size_t(1), size_t(7), size_t(1000) }) {
                    const uint32_t target = stride + 16;
                    std::vector<uint8_t> in(count * stride), a(count * target, 0), b(count * target, 0);
                    for (uint8_t& x : in) x = static_cast<uint8_t>(random());
                    for (size_t v = 0; v < count; ++v) {
                        std::memcpy(&a[v * target], &in[v * stride], stride);
                        plain(type, &in[v * stride + source], reinterpret_cast<float*>(&a[v * target + stride]));
                    }
                    bf2d9::copyVertices(in.data(), count, stride, target, b.data());
                    bf2d9::convertElement(type, in.data() + source, count, stride, target, b.data() + stride);
                    ++cases;
                    if (a != b) ++wrong;
                }
    std::printf("vertex_convert: %d cases, %d wrong\n", cases, wrong);
    return wrong != 0;
}
