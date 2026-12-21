#pragma once
// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/9
#include "Skeleton.h"
#include <algorithm>
#include <utility>
#include <vector>

namespace dice { namespace anim {

// Bind once after SKE loading and before publication. Ordinals address BAF
// tracks. Interned name IDs address attachments and are not track numbers.
class SkeletonDefinition
{
    std::vector<short> parents;
    std::vector<std::pair<short, int>> names;
    std::vector<int> traversal;
public:
    bool bind(const Skeleton::BoneTemplate* bones, int count)
    {
        parents.clear();
        names.clear();
        traversal.clear();
        if (!bones || count <= 0 || count > 32768)
            return false;
        for (int i = 0; i < count; ++i)
        {
            const auto& b = bones[i];
            if (b.m_index != i || b.m_parentIndex < -1 || b.m_parentIndex >= count)
                return false;
        }
        std::vector<unsigned char> state(count, 0);
        std::vector<int> path;
        traversal.reserve(count);
        for (int i = 0; i < count; ++i)
        {
            int p = i;
            while (p >= 0 && !state[p])
            {
                state[p] = 1;
                path.push_back(p);
                p = bones[p].m_parentIndex;
            }
            if (p >= 0 && state[p] == 1)
            {
                traversal.clear();
                return false;
            }
            while (!path.empty())
            {
                state[path.back()] = 2;
                traversal.push_back(path.back());
                path.pop_back();
            }
        }
        parents.reserve(count);
        names.reserve(count);
        for (int i = 0; i < count; ++i)
        {
            parents.push_back(bones[i].m_parentIndex);
            names.emplace_back(bones[i].m_nameId, i);
        }
        std::sort(names.begin(), names.end());
        return true;
    }

    std::size_t size() const { return parents.size(); }
    const std::vector<int>& order() const { return traversal; }
    int parent(std::size_t i) const { return i < size() ? parents[i] : -1; }
    int find(short nameId) const
    {
        // Match Skeleton::getBoneIndex: first ordinal wins for duplicate names.
        const auto it = std::lower_bound(names.begin(), names.end(), std::make_pair(nameId, 0));
        return it != names.end() && it->first == nameId ? it->second : -1;
    }
};

}}
