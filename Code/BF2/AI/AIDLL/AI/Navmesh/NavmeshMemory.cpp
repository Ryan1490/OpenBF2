// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshMemory.h"

#include <algorithm>
#include <cstdlib>

#include "../../../../External/recastnavigation/Recast/Include/RecastAlloc.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const std::size_t kSlab = 4u << 20, kAlign = 16;

thread_local NavmeshArena* t_arena = 0;

void* takeBlock(std::size_t size, rcAllocHint)
{
    return t_arena ? t_arena->take(size) : std::malloc(size);
}

void giveBlock(void* block)
{
    if (t_arena)
        t_arena->give(block);
    else
        std::free(block);
}

std::size_t aligned(std::size_t size)
{
    return (size + kAlign - 1) & ~(kAlign - 1);
}

} // namespace

NavmeshArena::~NavmeshArena()
{
    for (std::size_t i = 0; i < m_slabs.size(); ++i)
        std::free(m_slabs[i].data);
}

void* NavmeshArena::take(std::size_t size)
{
    const std::size_t head = aligned(sizeof(Head)), whole = head + aligned(size);
    if (whole < size)
        return 0;
    while (m_slab < m_slabs.size() && m_slabs[m_slab].size - m_slabs[m_slab].used < whole)
        ++m_slab;
    if (m_slab == m_slabs.size())
    {
        Slab slab = {0, std::max(kSlab, whole + kAlign), 0, 0};
        slab.data = static_cast<char*>(std::malloc(slab.size));
        if (!slab.data)
        {
            m_slab = m_slabs.empty() ? 0 : m_slabs.size() - 1;
            return 0;
        }
        slab.used = aligned(reinterpret_cast<std::size_t>(slab.data)) - reinterpret_cast<std::size_t>(slab.data);
        m_slabs.push_back(slab);
    }
    Slab& slab = m_slabs[m_slab];
    Head* const own = reinterpret_cast<Head*>(slab.data + slab.used);
    own->before = slab.last;
    own->back = false;
    slab.last = own;
    slab.used += whole;
    return reinterpret_cast<char*>(own) + head;
}

void NavmeshArena::give(void* block)
{
    reinterpret_cast<Head*>(static_cast<char*>(block) - aligned(sizeof(Head)))->back = true;
    for (;;)
    {
        Slab& slab = m_slabs[m_slab];
        while (slab.last && slab.last->back)
        {
            slab.used = static_cast<std::size_t>(reinterpret_cast<char*>(slab.last) - slab.data);
            slab.last = slab.last->before;
        }
        if (slab.last || !m_slab)
            return;
        --m_slab;
    }
}

NavmeshMemory::NavmeshMemory()
{
    rcAllocSetCustom(&takeBlock, &giveBlock);
}

NavmeshMemory::Use::Use(NavmeshMemory& memory) : m_memory(memory), m_before(t_arena)
{
    {
        const std::lock_guard<std::mutex> hold(memory.m_lock);
        if (!memory.m_idle.empty())
        {
            m_arena = std::move(memory.m_idle.back());
            memory.m_idle.pop_back();
        }
    }
    if (!m_arena)
        m_arena.reset(new NavmeshArena);
    t_arena = m_arena.get();
}

NavmeshMemory::Use::~Use()
{
    t_arena = m_before;
    const std::lock_guard<std::mutex> hold(m_memory.m_lock);
    m_memory.m_idle.push_back(std::move(m_arena));
}

void NavmeshMemory::rest()
{
    const std::lock_guard<std::mutex> hold(m_lock);
    m_idle.clear();
}

} // namespace ai
} // namespace hfe
} // namespace dice
