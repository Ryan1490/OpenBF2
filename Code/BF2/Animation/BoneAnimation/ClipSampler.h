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
    // Unknown formats stay on the caller. Opt in only when all mutable
    // sampling state is private to the current job or its output.
    enum Policy { CallerOnly, WorkerLocal };
    ClipSampler(void* clip, Sample sample, Policy access = CallerOnly)
        : source(clip), evaluate(sample), policy(access) {}
    bool workerLocal() const { return policy == WorkerLocal; }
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
    Policy policy;
};

}}
