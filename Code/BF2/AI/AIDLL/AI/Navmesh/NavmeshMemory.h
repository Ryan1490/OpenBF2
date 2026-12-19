// [CHOSEN, not recovered] docs/navmesh.md. Memory for the making of one square. Recast asks for thousands of blocks a square;
// the heap of the process hands them out to one thread at a time, and slowly once a level has been loaded into it. Each thread
// that makes squares works in an arena of its own instead.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHMEMORY_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHMEMORY_H

#include <cstddef>
#include <memory>
#include <mutex>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {

// Blocks come back in almost the order they were taken: one is used again once all those after it are back.
class NavmeshArena
{
public:
    NavmeshArena() : m_slab(0) {}
    ~NavmeshArena();

    void* take(std::size_t size);       // null when there is no memory left
    void give(void* block);

private:
    NavmeshArena(const NavmeshArena&);
    NavmeshArena& operator=(const NavmeshArena&);

    struct Head
    {
        Head* before;
        bool back;
    };
    struct Slab
    {
        char* data;
        std::size_t size, used;
        Head* last;
    };
    std::vector<Slab> m_slabs;
    std::size_t m_slab;
};

// The arenas of one builder.
class NavmeshMemory
{
public:
    NavmeshMemory();

    // While one lives, whatever Recast asks for on its thread comes from an arena. Nothing taken may outlive it.
    class Use
    {
    public:
        explicit Use(NavmeshMemory& memory);
        ~Use();

    private:
        Use(const Use&);
        Use& operator=(const Use&);

        NavmeshMemory& m_memory;
        std::unique_ptr<NavmeshArena> m_arena;
        NavmeshArena* const m_before;
    };

    // Gives back what no thread is using.
    void rest();

private:
    std::mutex m_lock;
    std::vector<std::unique_ptr<NavmeshArena> > m_idle;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
