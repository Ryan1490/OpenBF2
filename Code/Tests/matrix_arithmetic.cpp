// [CHOSEN, not recovered] Math/MatrixArithmetic.h: the products that go a row at a time have the bits of the loops of the
// original, for ordinary numbers, for very large and very small ones, zeros of both signs and infinities, and with outputs
// that alias an input. A NaN has to be a NaN; which one is not compared.
//   cl /nologo /EHsc /O2 /std:c++17 Code\\Tests\\matrix_arithmetic.cpp && matrix_arithmetic
#include "../BF2/Math/MatrixArithmetic.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>

using namespace dice::hfe::matrixarith;

namespace {

// The loops as they stand in the header for aliased outputs.
void loopFull4(float* out, const float* left, const float* right)
{
    static const unsigned char order[16][4] = {
        {0,2,1,3}, {3,1,0,2}, {3,1,0,2}, {0,3,2,1}, {1,2,3,0}, {1,0,3,2}, {1,0,3,2}, {2,1,0,3},
        {3,0,2,1}, {1,0,3,2}, {1,0,3,2}, {0,1,3,2}, {2,1,3,0}, {0,3,2,1}, {0,3,2,1}, {2,3,1,0}
    };
    for (unsigned int column = 0; column < 4; ++column)
        for (unsigned int row = 0; row < 4; ++row)
            out[row * 4 + column] = dot<4>(left, right, row, column, order[row * 4 + column]);
}

void loopAffine4(float* out, const float* left, const float* right)
{
    static const unsigned char order[12][3] = {
        {0,1,2}, {1,0,2}, {0,2,1}, {2,1,0}, {2,1,0}, {0,2,1}, {2,1,0}, {2,1,0}, {0,2,1}, {2,1,0}, {2,1,0}, {0,2,1}
    };
    for (unsigned int column = 0; column < 3; ++column)
        for (unsigned int row = 0; row < 4; ++row)
        {
            const unsigned char (&o)[3] = order[row * 3 + column];
            float value = left[row * 4 + o[0]] * right[o[0] * 4 + column];
            for (unsigned int i = 1; i < 3; ++i)
                value = value + left[row * 4 + o[i]] * right[o[i] * 4 + column];
            if (row == 3)
                value = value + right[12 + column];
            out[row * 4 + column] = value;
        }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

bool same(const float* a, const float* b)
{
    for (int i = 0; i < 16; ++i)
        if (std::memcmp(a + i, b + i, 4) != 0 && !(std::isnan(a[i]) && std::isnan(b[i])))
            return false;
    return true;
}

} // namespace

int main()
{
    std::mt19937 random(20261223u);
    unsigned int wrong = 0;
    const int count = 2000000;
    for (int n = 0; n < count; ++n)
    {
        float left[16], right[16], ours[16], loops[16];
        for (int i = 0; i < 32; ++i)
        {
            float& f = i < 16 ? left[i] : right[i - 16];
            const std::uint32_t bits = random();
            const int kind = n % 8;
            if (kind < 4) f = (static_cast<std::int32_t>(bits) / 2147483648.0f) * (kind == 0 ? 1.0f : kind == 1 ? 2000.0f : kind == 2 ? 1e-3f : 8.0f);
            else if (kind < 6) std::memcpy(&f, &bits, 4);           // any bits at all
            else switch (bits % 7)
            {
            case 0: f = 0.0f; break;
            case 1: f = -0.0f; break;
            case 2: f = 1.0f; break;
            case 3: f = kind == 7 ? HUGE_VALF : 1e30f; break;
            case 4: f = 1e-42f; break;
            default: f = static_cast<std::int32_t>(bits) / 1e6f; break;
            }
        }
        full4(ours, left, right);
        loopFull4(loops, left, right);
        if (!same(ours, loops)) ++wrong;
        affine4(ours, left, right, false);
        loopAffine4(loops, left, right);
        if (!same(ours, loops)) ++wrong;
        if (n % 16 == 0)
        {
            float a[16], b[16];
            std::memcpy(a, left, sizeof a); std::memcpy(b, left, sizeof b);
            full4(a, a, right); loopFull4(b, b, right);
            if (!same(a, b)) ++wrong;
            std::memcpy(a, right, sizeof a); std::memcpy(b, right, sizeof b);
            affine4(a, left, a, false); loopAffine4(b, left, b);
            if (!same(a, b)) ++wrong;
        }
    }
    std::printf("matrix arithmetic: %d products of each kind, %u different\n", count, wrong);

    float left[16], right[16], out[16];
    for (int i = 0; i < 16; ++i) { left[i] = 0.01f * i + 0.3f; right[i] = 1.0f - 0.02f * i; }
    const auto time = [&](void (*product)(float*, const float*, const float*))
    {
        const auto start = std::chrono::steady_clock::now();
        for (int n = 0; n < 20000000; ++n) { product(out, left, right); left[n & 7] = out[n & 7] * 0.25f; }
        return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / 20000000;
    };
    std::printf("full4   %.1f ns, loops %.1f ns\n", time([](float* o, const float* a, const float* b) { full4(o, a, b); }), time(loopFull4));
    std::printf("affine4 %.1f ns, loops %.1f ns\n", time([](float* o, const float* a, const float* b) { affine4(o, a, b, false); }), time(loopAffine4));
    return wrong ? 1 : 0;
}
