// [CHOSEN, not recovered] docs/retail-fixes.md: A wheeled vehicle changes gear on a slope; A tank rolls out when its driver leaves.
#undef NDEBUG                   // these checks are asserts, also in an optimized build
#include "../BF2/Game/Objects/Game/DriveFixes.h"

#include <cassert>
#include <cmath>
#include <cstdio>

using namespace dice::hfe::world;

int main()
{
    const float kDegree = 3.14159265f / 180.0f;
    assert(slopeGear(std::sin(10.5f * kDegree)) == 3 && slopeGear(std::sin(13.5f * kDegree)) == 3);
    assert(slopeGear(std::sin(15.0f * kDegree)) == 2 && slopeGear(std::sin(19.5f * kDegree)) == 2);
    assert(slopeGear(std::sin(21.0f * kDegree)) == 1 && slopeGear(1.0f) == 1);

    // From its fastest, 14 m/s with a differential of 16, a tank rolls for 3.5 seconds and 25 metres, ahead and back.
    for (int way = -1; way <= 1; way += 2)
    {
        float input = static_cast<float>(way), rolled = 0.0f;
        int steps = 0;
        for (; input != 0.0f && steps < 300; ++steps)
        {
            input = rollOut(input, 16.0f, 1.0f / 30.0f);
            rolled += std::fabs(input) * 14.0f / 30.0f;
        }
        assert(steps >= 104 && steps <= 106 && rolled > 23.0f && rolled < 26.0f);
    }
    assert(rollOut(0.0f, 16.0f, 1.0f / 30.0f) == 0.0f && rollOut(0.001f, 0.0f, 1.0f / 30.0f) == 0.0f);
    std::puts("Drive fixes OK: gears on a slope, a tank rolls out");
    return 0;
}
