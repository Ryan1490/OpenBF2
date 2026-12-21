#pragma once
// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/9
#include "BoneAnimation.h"
#include "ClipSampler.h"

namespace dice { namespace anim {

// The native decoder has a mutable frame cache. Use serially until a job
// provides its own cache. Never advance the game's RNG for a preview.
inline ClipSampler bafSampler(BoneAnimation& clip)
{
    return ClipSampler(&clip, [](void* source, float time, PoseBuffer output) {
        auto& baf = *static_cast<BoneAnimation*>(source);
        if (!baf.m_loaded || baf.m_jitterChance || !baf.m_compressed.frameCount ||
            !baf.m_boneIds || !baf.m_boneIdToIndex || baf.m_maxBoneId >= output.size() ||
            !std::isfinite(time * baf.m_invLength))
            return false;
        // A non-looping one-frame clip at time zero requests frame 1 in
        // updateFrameCache. An interior time makes both endpoints frame 0.
        if (!baf.looping && baf.m_compressed.frameCount == 1)
        {
            time = baf.length * 0.5f;
            if (!(time * baf.m_invLength > 0 && time * baf.m_invLength < 1))
                return false;
        }
        if (time == -1.0f) // uninitialized native cache sentinel
            return false;
        for (int track = 0; track < baf.m_boneCount; ++track)
        {
            const auto bone = baf.m_boneIds[track];
            hfe::Quat rotation;
            hfe::Vec3 translation;
            baf.getValue(bone, time, rotation, translation, 1.0f);
            if (!output.write(bone, rotation, translation))
                return false;
        }
        return true;
    }, clip.m_jitterChance ? ClipSampler::CallerOnly : ClipSampler::WorkerLocal);
}

}}
