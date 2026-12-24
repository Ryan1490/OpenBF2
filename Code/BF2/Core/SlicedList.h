// [CHOSEN, not recovered] docs/kits.md. The few entries of a large map that somebody wants, kept up to date a part of the map at a time: a level can have tens of
// thousands of objects, and a page looks several times a second. Without the engine: Code/Tests/sliced_list.cpp.
#ifndef CORE_SLICEDLIST_H
#define CORE_SLICEDLIST_H

#include <cstddef>
#include <vector>

namespace dice {
namespace hfe {

template <class Key>
class SlicedList
{
public:
    // keep(key, value) says whether an entry belongs to the list. The first time the whole map is gone through, afterwards `part` entries with each call. What has
    // left the map in the meantime can still be in the list: the caller looks each of them up.
    template <class Map, class Keep> const std::vector<Key>& look(const Map& map, std::size_t part, Keep keep)
    {
        typename Map::const_iterator entry = m_under ? map.lower_bound(m_from) : map.begin();
        for (std::size_t seen = 0; entry != map.end() && (!m_whole || seen < part); ++entry, ++seen)
            if (keep(entry->first, entry->second))
                m_next.push_back(entry->first);
        m_under = entry != map.end();
        if (m_under)
            m_from = entry->first;
        else
        {
            m_known.swap(m_next);
            m_next.clear();
            m_whole = true;
        }
        return m_known;
    }

    void clear() { *this = SlicedList(); }

private:
    std::vector<Key> m_known, m_next;
    Key              m_from = Key();
    bool             m_under = false, m_whole = false;
};

} // namespace hfe
} // namespace dice

#endif // CORE_SLICEDLIST_H
