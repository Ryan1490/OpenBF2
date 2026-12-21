#pragma once
// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/9
#include "SkeletonDefinition.h"
#include <cmath>

namespace dice { namespace anim {

// Renderer-owned snapshot of solved transforms. Never install this buffer
// into the source skeleton. Keep it alive until the last draw using it.
template<std::size_t N>
class DisplayPose
{
    static_assert(N > 0, "display pose needs storage");
    alignas(16) hfe::Mat4 matrices[N];
    bool selected[N];
    std::size_t count = 0;
public:
    const hfe::Mat4* data() const { return count ? matrices : nullptr; }
    std::size_t size() const { return count; }

    // [CHOSEN, not recovered] #9. Diagnostic for the stock AIX 3P hierarchy
    // only. The renderer has ordinals, not SKE names. The display test checks
    // this range against the complete named subtree. No pointer is retained.
    bool previewLeftArm(const hfe::Mat4* simulation, std::size_t bones, bool humanSkin)
    {
        count = 0;
        if (!simulation || !humanSkin || bones != 80 || bones > N)
            return false;
        for (std::size_t i = 0; i < bones; ++i)
        {
            matrices[i] = simulation[i];
            if (i >= 15 && i <= 29)
                matrices[i].m[13] += 0.125f;
        }
        count = bones;
        return true;
    }

    // Diagnostic world-space offset, applied once to an entire subtree.
    // Build from simulation every time rather than accumulating differences.
    bool build(const Skeleton& source, const SkeletonDefinition& rig,
               int root, const hfe::Vec3& delta)
    {
        count = 0;
        if (!source.m_transforms || !source.m_boneTemplates || rig.size() > N ||
            source.m_boneCount != int(rig.size()) || root < 0 || root >= source.m_boneCount ||
            !std::isfinite(delta.x) || !std::isfinite(delta.y) || !std::isfinite(delta.z))
            return false;
        for (int i : rig.order())
        {
            const int parent = rig.parent(i);
            if (source.m_boneTemplates[i].m_parentIndex != parent)
                return false;
            selected[i] = i == root || (parent >= 0 && selected[parent]);
            matrices[i] = source.m_transforms[i];
            if (selected[i])
            {
                if (delta.x != 0) matrices[i].m[12] += delta.x;
                if (delta.y != 0) matrices[i].m[13] += delta.y;
                if (delta.z != 0) matrices[i].m[14] += delta.z;
            }
        }
        count = rig.size();
        return true;
    }
};

}}
