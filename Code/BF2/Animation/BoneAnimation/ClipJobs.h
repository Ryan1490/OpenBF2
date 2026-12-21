#pragma once
// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/9
#if !DEDICATED
#include "ClipSampler.h"
#include "BoneAnimation.h"
#include "../../Core/Jobs.h"

namespace dice { namespace anim {

// Each request owns its output. Allocate the request array before evaluation
// and keep sources and settings immutable until share returns.
template<std::size_t N>
struct ClipRequest
{
    ClipSampler clip{nullptr, nullptr};
    float time = 0;
    bool sampled = false;
    PoseStorage<N> output;
};

// A rejected request is left to the original caller in gameplay order.
// In particular, do not consume a random draw while evaluating a preview.
template<std::size_t N>
void sampleClips(ClipRequest<N>* requests, int count)
{
    if (!requests || count <= 0)
        return;
    hfe::jobs::share(count, 4, [requests](int begin, int end, int) {
        // A scope per piece also isolates nested and single-thread dispatch.
        LocalFrameCache frames;
        for (int i = begin; i < end; ++i)
        {
            auto& job = requests[i];
            auto pose = job.output.view();
            if (job.clip.workerLocal())
                job.sampled = job.clip.sample(job.time, pose);
            else
            {
                pose.clear();
                job.sampled = false;
            }
        }
    });
}

}}
#endif
