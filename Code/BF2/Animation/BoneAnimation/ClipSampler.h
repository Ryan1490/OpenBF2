#pragma once
// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/9
#include "PoseBuffer.h"
#include <cmath>

namespace dice { namespace anim {

// Borrowed clip; one indirect call per pose, never per bone. A false result
// means the caller must use its legacy path, not publish a partial pose.
class ClipSampler
{
public:
    using Sample = bool (*)(void*, float, PoseBuffer);
    ClipSampler(void* clip, Sample sample) : source(clip), evaluate(sample) {}
    bool sample(float seconds, PoseBuffer output) const
    {
        output.clear();
        if (!source || !evaluate || !std::isfinite(seconds))
            return false;
        if (evaluate(source, seconds, output))
            return true;
        output.clear();
        return false;
    }
private:
    void* source;
    Sample evaluate;
};

}}
