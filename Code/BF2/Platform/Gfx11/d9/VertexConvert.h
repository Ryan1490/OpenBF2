// [CHOSEN, not recovered] The vertex elements that Direct3D 9 hands to a shader as floats and Direct3D 11 and 12 do not: SHORT2, SHORT4, UBYTE4,
// UDEC3 and DEC3N. The vertices are copied as they are, and the floats go behind them (Device::convertStream). A map with much undergrowth makes new
// buffers all the time while the camera moves, 20,000 vertices each. Code/Tests/vertex_convert.cpp compares this with the plain loop. SSE2 only.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <emmintrin.h>

namespace bf2d9 {

enum class IntegerElement { Short2, Short4, UByte4, UDec3, Dec3N };

inline void copyVertices(const uint8_t* from, size_t count, uint32_t stride, uint32_t target, uint8_t* to)
{
    const uint32_t blocks = stride / 16, rest = stride % 16;
    for (size_t v = 0; v < count; ++v, from += stride, to += target) {
        for (uint32_t b = 0; b < blocks; ++b)
            _mm_storeu_si128(reinterpret_cast<__m128i*>(to + 16 * b), _mm_loadu_si128(reinterpret_cast<const __m128i*>(from + 16 * b)));
        if (rest) std::memcpy(to + 16 * blocks, from + 16 * blocks, rest);
    }
}

// `from` and `to` stand on the element of the first vertex and on its floats: two for Short2, four otherwise.
inline void convertElement(IntegerElement type, const uint8_t* from, size_t count, uint32_t stride, uint32_t target, uint8_t* to)
{
    const __m128i zero = _mm_setzero_si128();
    switch (type) {
    case IntegerElement::UByte4:
        for (size_t v = 0; v < count; ++v, from += stride, to += target) {
            int bits;
            std::memcpy(&bits, from, 4);
            const __m128i bytes = _mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128(bits), zero), zero);
            _mm_storeu_ps(reinterpret_cast<float*>(to), _mm_cvtepi32_ps(bytes));
        }
        break;
    case IntegerElement::Short2:
        for (size_t v = 0; v < count; ++v, from += stride, to += target) {
            int bits;
            std::memcpy(&bits, from, 4);
            const __m128i shorts = _mm_cvtsi32_si128(bits);
            const __m128 floats = _mm_cvtepi32_ps(_mm_srai_epi32(_mm_unpacklo_epi16(shorts, shorts), 16));
            _mm_storel_epi64(reinterpret_cast<__m128i*>(to), _mm_castps_si128(floats));
        }
        break;
    case IntegerElement::Short4:
        for (size_t v = 0; v < count; ++v, from += stride, to += target) {
            const __m128i shorts = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(from));
            _mm_storeu_ps(reinterpret_cast<float*>(to), _mm_cvtepi32_ps(_mm_srai_epi32(_mm_unpacklo_epi16(shorts, shorts), 16)));
        }
        break;
    default:
        for (size_t v = 0; v < count; ++v, from += stride, to += target) {
            uint32_t bits;
            std::memcpy(&bits, from, 4);
            float f[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
            for (int k = 0; k < 3; ++k) {
                const uint32_t raw = (bits >> (10 * k)) & 0x3FF;
                if (type == IntegerElement::UDec3) f[k] = static_cast<float>(raw);
                else f[k] = std::max(-1.0f, static_cast<float>(static_cast<int32_t>(raw << 22) >> 22) / 511.0f);   // sign of 10 bits
            }
            std::memcpy(to, f, sizeof f);
        }
        break;
    }
}

} // namespace bf2d9
