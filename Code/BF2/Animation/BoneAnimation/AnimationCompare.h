// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/7
#pragma once
#include <cstddef>
#include <cstring>

namespace dice { namespace anim { namespace compare {

enum Field { Equal, Shape, Local, Transform, BoneState, Target, Constraint, HandleMatrix,
             Missing, Extra, Order, Overflow };
struct Difference
{
    Field field;
    std::size_t index;
    unsigned component;
};

inline bool same(const float& a, const float& b)
{
    return std::memcmp(&a, &b, sizeof(float)) == 0;
}

template<class Matrix>
Difference matrix(const Matrix& a, const Matrix& b, Field field, std::size_t index)
{
    for (unsigned k = 0; k < 16; ++k)
        if (!same(a.m[k], b.m[k]))
            return {field, index, k};
    return {};
}

// Only completed poses are comparable. All pending stages must have been consumed.
template<class Snapshot>
Difference pose(const Snapshot& a, const Snapshot& b)
{
    const std::size_t n = a.locals.size();
    if (b.locals.size() != n || a.transforms.size() != n || b.transforms.size() != n ||
        a.enabled.size() != n || b.enabled.size() != n || a.handleIndex.size() != n ||
        b.handleIndex.size() != n || a.handles.size() != b.handles.size() ||
        !a.stages.empty() || !b.stages.empty())
        return {Shape, 0, 0};
    for (std::size_t i = 0; i < n; ++i)
    {
        Difference diff = matrix(a.locals[i], b.locals[i], Local, i);
        if (diff.field != Equal)
            return diff;
        diff = matrix(a.transforms[i], b.transforms[i], Transform, i);
        if (diff.field != Equal)
            return diff;
        if (a.enabled[i] != b.enabled[i] || a.handleIndex[i] != b.handleIndex[i])
            return {BoneState, i, 0};
    }
    for (std::size_t i = 0; i < a.handles.size(); ++i)
    {
        const auto& x = a.handles[i];
        const auto& y = b.handles[i];
        if (x.m_boneIndex != y.m_boneIndex || x.m_effectorBoneIndex != y.m_effectorBoneIndex)
            return {Constraint, i, 0};
        if (!same(x.m_target.x, y.m_target.x)) return {Target, i, 0};
        if (!same(x.m_target.y, y.m_target.y)) return {Target, i, 1};
        if (!same(x.m_target.z, y.m_target.z)) return {Target, i, 2};
        const Difference diff = matrix(x.m_transform, y.m_transform, HandleMatrix, i);
        if (diff.field != Equal)
            return diff;
    }
    return {};
}

struct Event
{
    float time;
    int type, id;
    unsigned message;
};

// Fill caller-owned storage before dispatch, then observe messages in order.
// The observer cannot consume a player cursor or invoke a gameplay callback.
class Events
{
    Event* const data;
    const std::size_t capacity;
    std::size_t count = 0, seen = 0;
    Difference first{};
public:
    Events(Event* buffer, std::size_t size) : data(buffer), capacity(buffer ? size : 0) {}

    bool expect(const Event& event)
    {
        if (count == capacity)
        {
            first = {Overflow, count, 0};
            return false;
        }
        data[count++] = event;
        return true;
    }

    void observe(const Event& actual)
    {
        const auto index = seen++;
        if (first.field != Equal)
            return;
        if (index == count)
        {
            first = {Extra, index, 0};
            return;
        }
        const Event& ref = data[index];
        if (actual.type != ref.type || actual.id != ref.id ||
            actual.message != ref.message || !same(actual.time, ref.time))
            first = {Order, index, 0};
    }

    std::size_t published() const { return seen; }

    Difference finish() const
    {
        if (first.field != Equal)
            return first;
        return seen == count ? Difference{} : Difference{Missing, seen, 0};
    }
};

}}}
