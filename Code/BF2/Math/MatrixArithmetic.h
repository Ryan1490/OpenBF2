// [INFERRED] Shared packaging of the client images' matrix accumulation orders.
#ifndef BF2_MATH_MATRIXARITHMETIC_H
#define BF2_MATH_MATRIXARITHMETIC_H

#if defined(_M_X64) || defined(__x86_64__)
#define BF2_MATRIX_LANES 1
#include <emmintrin.h>
#endif

namespace dice { namespace hfe { namespace matrixarith {

// Each sequence indexes the products in a row/column dot product, before any transpose.
// Stores remain column-major for mutating products, including when inputs alias output.
template<unsigned int Size, unsigned int Terms>
inline float dot(const float* left, const float* right, unsigned int row, unsigned int column,
                 const unsigned char (&order)[Terms])
{
    float value = left[row * Size + order[0]] * right[order[0] * Size + column];
    for (unsigned int i = 1; i < Terms; ++i)
        value = value + left[row * Size + order[i]] * right[order[i] * Size + column];
    return value;
}

#if defined(BF2_MATRIX_LANES)
// [CHOSEN, not recovered] A row of the result at a time: the same products, added in the same order in each of its elements.
// Code/Tests/matrix_arithmetic.cpp compares every bit with the loops, which stay for outputs that alias an input: there an
// element that is written changes the ones after it.
inline bool apart(const float* out, const float* in, unsigned int count = 16)
{
    return out + count <= in || in + count <= out;
}

// The element of a lane comes from the product with that number.
template<int L0, int L1, int L2, int L3, int K>
inline __m128 laneOf(const __m128 (&products)[4])
{
    return _mm_and_ps(products[K], _mm_castsi128_ps(_mm_set_epi32(L3 == K ? -1 : 0, L2 == K ? -1 : 0, L1 == K ? -1 : 0, L0 == K ? -1 : 0)));
}
template<int L0, int L1, int L2, int L3>
inline __m128 lanes(const __m128 (&products)[4])
{
    if (L0 == L1 && L1 == L2 && L2 == L3)
        return products[L0];
    const bool has0 = L0 == 0 || L1 == 0 || L2 == 0 || L3 == 0, has1 = L0 == 1 || L1 == 1 || L2 == 1 || L3 == 1;
    const bool has2 = L0 == 2 || L1 == 2 || L2 == 2 || L3 == 2, has3 = L0 == 3 || L1 == 3 || L2 == 3 || L3 == 3;
    __m128 low = has0 ? laneOf<L0, L1, L2, L3, 0>(products) : laneOf<L0, L1, L2, L3, 1>(products);
    if (has0 && has1)
        low = _mm_or_ps(low, laneOf<L0, L1, L2, L3, 1>(products));
    __m128 high = has2 ? laneOf<L0, L1, L2, L3, 2>(products) : laneOf<L0, L1, L2, L3, 3>(products);
    if (has2 && has3)
        high = _mm_or_ps(high, laneOf<L0, L1, L2, L3, 3>(products));
    return !(has0 || has1) ? high : !(has2 || has3) ? low : _mm_or_ps(low, high);
}
inline void rowProducts(__m128 (&products)[4], const float* row, const __m128 (&right)[4])
{
    for (unsigned int k = 0; k < 4; ++k)
        products[k] = _mm_mul_ps(_mm_set1_ps(row[k]), right[k]);
}
#endif

// BF2.exe 0x006D9620; RendDX9 0x10077A30.
inline void full4(float* out, const float* left, const float* right)
{
#if defined(BF2_MATRIX_LANES)
    if (apart(out, left) && apart(out, right))
    {
        const __m128 columns[4] = { _mm_loadu_ps(right), _mm_loadu_ps(right + 4), _mm_loadu_ps(right + 8), _mm_loadu_ps(right + 12) };
        __m128 p[4];
        // The four orders of a row, read downwards; the first two products of an element may change places.
        rowProducts(p, left, columns);
        _mm_storeu_ps(out, _mm_add_ps(_mm_add_ps(_mm_add_ps(lanes<0,1,1,0>(p), lanes<2,3,3,3>(p)), lanes<1,0,0,2>(p)), lanes<3,2,2,1>(p)));
        rowProducts(p, left + 4, columns);
        _mm_storeu_ps(out + 4, _mm_add_ps(_mm_add_ps(_mm_add_ps(p[1], lanes<2,0,0,2>(p)), lanes<3,3,3,0>(p)), lanes<0,2,2,3>(p)));
        rowProducts(p, left + 8, columns);
        _mm_storeu_ps(out + 8, _mm_add_ps(_mm_add_ps(_mm_add_ps(p[0], lanes<3,1,1,1>(p)), lanes<2,3,3,3>(p)), lanes<1,2,2,2>(p)));
        rowProducts(p, left + 12, columns);
        _mm_storeu_ps(out + 12, _mm_add_ps(_mm_add_ps(_mm_add_ps(lanes<2,0,0,2>(p), lanes<1,3,3,3>(p)), lanes<3,2,2,1>(p)), lanes<0,1,1,0>(p)));
        return;
    }
#endif
    static const unsigned char order[16][4] = {
        {0,2,1,3}, {3,1,0,2}, {3,1,0,2}, {0,3,2,1},
        {1,2,3,0}, {1,0,3,2}, {1,0,3,2}, {2,1,0,3},
        {3,0,2,1}, {1,0,3,2}, {1,0,3,2}, {0,1,3,2},
        {2,1,3,0}, {0,3,2,1}, {0,3,2,1}, {2,3,1,0}
    };
    for (unsigned int column = 0; column < 4; ++column)
        for (unsigned int row = 0; row < 4; ++row)
            out[row * 4 + column] = dot<4>(left, right, row, column, order[row * 4 + column]);
}

// BF2.exe 0x006D9840 / 0x006D9CC0; RendDX9 0x10077C50 / 0x10078180.
inline void affine4(float* out, const float* left, const float* right, bool rotationOnly)
{
#if defined(BF2_MATRIX_LANES)
    if (!rotationOnly && apart(out, left) && apart(out, right))
    {
        const __m128 three = _mm_castsi128_ps(_mm_set_epi32(0, -1, -1, -1)), third = _mm_castsi128_ps(_mm_set_epi32(0, -1, 0, 0));
        const __m128 x = _mm_and_ps(_mm_loadu_ps(right), three), y = _mm_and_ps(_mm_loadu_ps(right + 4), three);
        const __m128 z = _mm_and_ps(_mm_loadu_ps(right + 8), three), move = _mm_and_ps(_mm_loadu_ps(right + 12), three);
        for (unsigned int row = 0; row < 4; ++row)
        {
            const __m128 a = _mm_mul_ps(_mm_set1_ps(left[row * 4]), x), b = _mm_mul_ps(_mm_set1_ps(left[row * 4 + 1]), y);
            const __m128 c = _mm_mul_ps(_mm_set1_ps(left[row * 4 + 2]), z);
            // {0,1,2} {1,0,2} {0,2,1} in the first row, {2,1,0} {2,1,0} {0,2,1} in the others: the third column has two of
            // its products the other way round.
            const __m128 first = row ? c : a, second = b, last = row ? a : c;
            const __m128 swap = _mm_and_ps(_mm_xor_ps(second, last), third);
            __m128 sum = _mm_add_ps(_mm_add_ps(first, _mm_xor_ps(second, swap)), _mm_xor_ps(last, swap));
            if (row == 3)
                sum = _mm_or_ps(_mm_and_ps(_mm_add_ps(sum, move), three), _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f));
            else
                sum = _mm_and_ps(sum, three);
            _mm_storeu_ps(out + row * 4, sum);
        }
        return;
    }
#endif
    static const unsigned char affineOrder[12][3] = {
        {0,1,2}, {1,0,2}, {0,2,1},
        {2,1,0}, {2,1,0}, {0,2,1},
        {2,1,0}, {2,1,0}, {0,2,1},
        {2,1,0}, {2,1,0}, {0,2,1}
    };
    static const unsigned char rotationZ[3][3] = {{0,1,2}, {2,1,0}, {2,1,0}};
    for (unsigned int column = 0; column < 3; ++column)
        for (unsigned int row = 0; row < (rotationOnly ? 3u : 4u); ++row)
        {
            const unsigned char (&order)[3] = rotationOnly && column == 2
                ? rotationZ[row] : affineOrder[row * 3 + column];
            // Translation is added before the final store, as in the x87 listing.
            float value = left[row * 4 + order[0]] * right[order[0] * 4 + column];
            for (unsigned int i = 1; i < 3; ++i)
                value = value + left[row * 4 + order[i]] * right[order[i] * 4 + column];
            if (row == 3)
                value = value + right[12 + column];
            out[row * 4 + column] = value;
        }
    if (!rotationOnly)
    {
        out[3] = out[7] = out[11] = 0.0f;
        out[15] = 1.0f;
    }
}

// RendDX9 0x10078F70: the by-value product is transposed; every input precedes output.
inline void returned4(float* out, const float* left, const float* right)
{
    static const unsigned char order[16][4] = {
        {2,0,1,3}, {2,0,1,3}, {2,0,1,3}, {2,1,3,0},
        {3,2,1,0}, {3,2,1,0}, {3,2,1,0}, {2,0,3,1},
        {1,3,2,0}, {1,3,2,0}, {1,3,2,0}, {1,3,2,0},
        {3,2,1,0}, {3,2,1,0}, {3,2,1,0}, {2,0,1,3}
    };
    float result[16];
    for (int column = 3; column >= 0; --column)
        for (unsigned int row = 0; row < 4; ++row)
            result[column * 4 + row] = dot<4>(left, right, row, column, order[row * 4 + column]);
    for (unsigned int i = 0; i < 16; ++i)
        out[i] = result[i];
}

// RendDX9 0x1007C180 (mutating) and 0x1007C2C0 / BF2.exe 0x006DD900 (by value).
inline void full3(float* out, const float* left, const float* right, bool byValue)
{
    static const unsigned char mutating[9][3] = {
        {0,1,2}, {1,2,0}, {0,1,2}, {1,0,2}, {2,1,0}, {2,1,0}, {1,0,2}, {2,1,0}, {2,1,0}
    };
    static const unsigned char returned[9][3] = {
        {0,2,1}, {2,1,0}, {0,2,1}, {2,1,0}, {2,1,0}, {2,1,0}, {1,2,0}, {1,0,2}, {1,2,0}
    };
    if (byValue)
    {
        for (int row = 2; row >= 0; --row)
            for (unsigned int column = 0; column < 3; ++column)
                out[row * 3 + column] = dot<3>(left, right, row, column, returned[row * 3 + column]);
    }
    else
    {
        for (unsigned int column = 0; column < 3; ++column)
            for (unsigned int row = 0; row < 3; ++row)
                out[row * 3 + column] = dot<3>(left, right, row, column, mutating[row * 3 + column]);
    }
}

}}} // namespace dice::hfe::matrixarith
#endif
