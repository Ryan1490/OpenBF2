#pragma once
// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/9
#include "../../Math/Quat.h"
#include "../../Math/Vec3.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace dice { namespace anim {

// Each lane is aligned independently, including the 12-byte translation.
struct alignas(16) PoseRotation { hfe::Quat value; };
struct alignas(16) PoseTranslation { hfe::Vec3 value; };
static_assert(sizeof(PoseRotation) == 16 && sizeof(PoseTranslation) == 16, "pose stride");

template<std::size_t N> class PoseStorage;

// Non-owning view. A clear only touches the presence bits. Consumers must
// choose their own fallback for an absent track, even after a previous write.
class PoseBuffer
{
public:
    std::size_t size() const { return count; }
    void clear() { std::memset(mask, 0, ((count + 63) / 64) * sizeof(*mask)); }
    bool valid(std::size_t i) const
    {
        return i < count && (mask[i / 64] & (std::uint64_t(1) << (i % 64)));
    }
    bool write(std::size_t i, const hfe::Quat& q, const hfe::Vec3& p)
    {
        if (i >= count)
            return false;
        rotations[i].value = q;
        translations[i].value = p;
        mask[i / 64] |= std::uint64_t(1) << (i % 64);
        return true;
    }
    bool read(std::size_t i, hfe::Quat& q, hfe::Vec3& p) const
    {
        if (!valid(i))
            return false;
        q = rotations[i].value;
        p = translations[i].value;
        return true;
    }
    const hfe::Quat* rotation(std::size_t i) const { return valid(i) ? &rotations[i].value : nullptr; }
    const hfe::Vec3* translation(std::size_t i) const { return valid(i) ? &translations[i].value : nullptr; }

private:
    template<std::size_t N> friend class PoseStorage;
    PoseBuffer(PoseRotation* r, PoseTranslation* t, std::uint64_t* bits, std::size_t n)
        : rotations(r), translations(t), mask(bits), count(n) {}
    PoseRotation* rotations;
    PoseTranslation* translations;
    std::uint64_t* mask;
    std::size_t count;
};

// Place in aligned instance or worker storage. No pointers to self are stored.
template<std::size_t N>
class PoseStorage
{
    static_assert(N > 0, "pose needs storage");
    PoseRotation rotations[N];
    PoseTranslation translations[N];
    std::uint64_t mask[(N + 63) / 64]{};
public:
    PoseBuffer view() & { return PoseBuffer(rotations, translations, mask, N); }
};

}}
