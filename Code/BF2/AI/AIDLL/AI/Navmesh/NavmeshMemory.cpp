// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshMemory.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <functional>
#include <new>
#include <thread>

#include "../../../../External/recastnavigation/Recast/Include/RecastAlloc.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const std::size_t kSlab = 4u << 20, kAlign = 16;

// Which arena each thread works in. Not a thread_local: macOS never unloads a library that has one, and the AI's has to start
// anew with every level (BF2AI::clear). More threads than desks: the others go on with the heap.
struct Desk
{
    std::atomic<std::thread::id> who;
    NavmeshArena* arena;

    Desk() : who(std::thread::id()), arena(0) {}
};
const std::size_t kDesks = 96;
Desk s_desks[kDesks];

// Each thread begins to look at a place of its own, and has its desk there unless somebody else does.
std::size_t placeOf(std::thread::id who) { return std::hash<std::thread::id>()(who) % kDesks; }

Desk* deskOf(std::thread::id who)
{
    const std::size_t first = placeOf(who);
    for (std::size_t i = 0; i < kDesks; ++i)
    {
        Desk& desk = s_desks[(first + i) % kDesks];
        if (desk.who.load(std::memory_order_relaxed) == who)
            return &desk;
    }
    return 0;
}

NavmeshArena* arenaHere()
{
    const Desk* const desk = deskOf(std::this_thread::get_id());
    return desk ? desk->arena : 0;
}

// The one this thread had before.
NavmeshArena* sitDown(NavmeshArena* arena)
{
    const std::thread::id nobody, me = std::this_thread::get_id();
    Desk* desk = deskOf(me);
    const std::size_t first = placeOf(me);
    for (std::size_t i = 0; !desk && arena && i < kDesks; ++i)
    {
        std::thread::id free = nobody;
        Desk& other = s_desks[(first + i) % kDesks];
        if (other.who.compare_exchange_strong(free, me))
            desk = &other;
    }
    if (!desk)
        return 0;
    NavmeshArena* const before = desk->arena;
    desk->arena = arena;
    if (!arena)
        desk->who.store(nobody);
    return before;
}

void* takeBlock(std::size_t size, rcAllocHint)
{
    NavmeshArena* const arena = arenaHere();
    void* const block = arena ? arena->take(size) : std::malloc(size);
    if (!block)
        throw std::bad_alloc();
    return block;
}

void giveBlock(void* block)
{
    if (NavmeshArena* const arena = arenaHere())
        arena->give(block);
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
        m_slab = m_slabs.empty() ? 0 : m_slabs.size() - 1;      // as long as there is no other one
        m_slabs.reserve(m_slabs.size() + 1);
        Slab slab = {0, std::max(kSlab, whole + kAlign), 0, 0};
        slab.data = static_cast<char*>(std::malloc(slab.size));
        if (!slab.data)
            return 0;
        slab.used = aligned(reinterpret_cast<std::size_t>(slab.data)) - reinterpret_cast<std::size_t>(slab.data);
        m_slabs.push_back(slab);
        m_slab = m_slabs.size() - 1;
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

NavmeshMemory::NavmeshMemory() : m_used(0)
{
    rcAllocSetCustom(&takeBlock, &giveBlock);
}

NavmeshMemory::Use::Use(NavmeshMemory& memory) : m_memory(memory), m_before(0)
{
    {
        const std::lock_guard<std::mutex> hold(memory.m_lock);
        memory.m_idle.reserve(memory.m_idle.size() + memory.m_used + 1);        // giving it back takes no memory
        if (!memory.m_idle.empty())
        {
            m_arena = std::move(memory.m_idle.back());
            memory.m_idle.pop_back();
        }
        else
            m_arena.reset(new NavmeshArena);
        ++memory.m_used;
    }
    m_before = sitDown(m_arena.get());
}

NavmeshMemory::Use::~Use()
{
    sitDown(m_before);
    const std::lock_guard<std::mutex> hold(m_memory.m_lock);
    if (m_arena->isEmpty())                             // else Recast was stopped halfway
        m_memory.m_idle.push_back(std::move(m_arena));
    --m_memory.m_used;
}

void NavmeshMemory::rest()
{
    const std::lock_guard<std::mutex> hold(m_lock);
    m_idle.clear();
}

} // namespace ai
} // namespace hfe
} // namespace dice
