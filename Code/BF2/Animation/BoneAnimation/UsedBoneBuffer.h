#pragma once
#include <vector>

namespace dice { namespace anim {
// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/8
// Each call owns its list, even if gathering geometry re-enters animation.
// Deferred poses swap their own previous list back into bones.
class UsedBoneBuffer
{
public:
    std::vector<int> bones;
    // [CHOSEN, not recovered] #6: a nested call may already have returned a spare.
    bool releasesStorage() const
    {
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_REUSE_BONES) && BF2_ANIM_REUSE_BONES
        return bones.capacity() && idle().capacity();
#else
        return bones.capacity() != 0;
#endif
    }
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_REUSE_BONES) && BF2_ANIM_REUSE_BONES
    UsedBoneBuffer() { bones.swap(idle()); }
    UsedBoneBuffer(const UsedBoneBuffer&) = delete;
    UsedBoneBuffer& operator=(const UsedBoneBuffer&) = delete;

    ~UsedBoneBuffer()
    {
        auto& spare = idle();
        if (bones.capacity() > spare.capacity())
        {
            bones.clear();
            bones.swap(spare);
        }
    }

private:
    static std::vector<int>& idle()
    {
        static thread_local std::vector<int> storage;
        return storage;
    }
#endif
};
}}
