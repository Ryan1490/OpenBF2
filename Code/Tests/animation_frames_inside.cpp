// [CHOSEN, not recovered] docs/retail-fixes.md, "An animation is asked for the frames that it has". No engine.
#include "../BF2/Animation/BoneAnimation/FramesInside.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

struct Frames { int a, b; float fraction; };

// BoneAnimation::updateFrameCache as the images have it: 24 frames in a second.
Frames inRetail(float time, int count, bool loops)
{
    const float normalised = time * (24.0f / static_cast<float>(count));
    int         span = count;
    Frames      out = { -1, 0, 0.0f };
    if (!loops)
    {
        span = count - 1;
        if (normalised < 1.0f)
        {
            if (normalised <= 0.0f)
                out = Frames{ 0, 1, 0.0f };
        }
        else
            out = Frames{ count - 2, count - 1, 1.0f };
    }
    if (out.a == -1)
    {
        float integral;
        float fraction = std::modf(normalised, &integral);
        if (fraction < 0.0f)
            fraction = fraction + 1.0f;
        out.fraction = std::modf(fraction * static_cast<float>(span), &integral);
        out.a = integral == integral ? static_cast<int>(integral) : (std::numeric_limits<int>::min)();      // CVTTSS2SI
        if (out.a >= count)
            out.a = 0;
        out.b = out.a + 1;
        if (out.b >= count)
            out.b = 0;
    }
    return out;
}

bool isInside(const Frames& frames, int count) { return frames.a >= 0 && frames.a < count && frames.b >= 0 && frames.b < count && frames.fraction >= 0.0f && frames.fraction <= 1.0f; }

} // anonymous namespace

int main()
{
    const float none = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
    check(!isInside(inRetail(0.0f, 1, false), 1), "retail wants the second frame of an animation that has one");
    check(!isInside(inRetail(none, 30, true), 30), "and one from far away for a time that is no number");

    for (const int count : { 1, 2, 3, 24, 300 })
        for (const bool loops : { false, true })
            for (const float time : { 0.0f, -1.0f, 0.01f, 0.041f, 0.5f, 1.0f, 12.4999f, 12.5f, 1.0e9f, endless, -endless, none })
            {
                const Frames before = inRetail(time, count, loops);
                Frames       after = before;
                dice::anim::keepFramesInside(count, after.a, after.fraction, after.b);
                check(isInside(after, count), "only the frames that there are");
                if (isInside(before, count))
                    check(before.a == after.a && before.b == after.b && before.fraction == after.fraction, "those that were right stay as they are");
            }

    std::printf(s_failed ? "animation frames: %d check(s) failed\n" : "animation frames: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
