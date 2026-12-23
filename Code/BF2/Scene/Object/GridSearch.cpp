// [CHOSEN, not recovered] docs/grid-search.md.

#include "GridSearch.h"

#if !DEDICATED

#include "BinTreeCuller.h"
#include "ObjectManager.h"
#include "ObjectPredicator.h"
#include "../../Core/ClassManager.h"
#include "../../Core/Ids.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;      // Core/Globals.cpp
extern IBase*        objectManager;

namespace world {
namespace gridsearch {
namespace {

const unsigned int kVisualUpdate = 0x1000u;     // ObjectDrawer calls handleVisualUpdate. IObject.h does not name it

enum Mode { kOff = 0, kOn = 1, kAlternate = 2 };

int fromEnvironment(const char* name, int otherwise)
{
    const char* const text = std::getenv(name);
    return text && *text ? std::atoi(text) : otherwise;
}

// BF2_GRID_MARKS: 0 searches as shipped, 2 changes sides every two seconds (BF2_GRID_LOG tells the two apart).
Mode mode()
{
    static const int asked = fromEnvironment("BF2_GRID_MARKS", kOn);
    return asked == kOff ? kOff : asked == kAlternate ? kAlternate : kOn;
}

// BF2_GRID_CHECK: 1 repeats every search as shipped and compares; 2 also calls an object in 64 still when it is not, to show that a
// difference is reported.
int checking()
{
    static const int asked = fromEnvironment("BF2_GRID_CHECK", 0);
    return asked;
}

// What ObjectDrawer does for an object without a geometry or a child: its visual update, the visible state of its decals, and the
// transform of its geometry part. A plain SimpleObject has nothing more; any other class counts as something to draw.
GridMark contentOf(IObject* object, bool marked)
{
    const unsigned int flags = object->getFlags();
    const bool mesh = object_detail::LayoutAccess::geometry(object) != 0;
    const bool draws = mesh || marked || (flags & kVisualUpdate) != 0 || object->getChild()
        || object->getTemplate()->getClassID() != CID_SimpleObjectTemplate || object->getGeometryPart() > 0;
    GridMark mark;
    mark.still = !draws && (flags & (IObject::OFIsVisible | IObject::OFIsDisabled)) == IObject::OFIsVisible ? 1u : 0u;
    mark.content = static_cast<unsigned char>(((flags & IObject::OFHasMobilePhysics) != 0 ? kGridMoves : 0)
                                              | (mesh ? kGridMesh : 0) | (draws ? kGridDraws : 0));
    return mark;
}

GridMark falseContentOf(IObject* object, bool marked)
{
    GridMark mark = contentOf(object, marked);
    if (mark.content && (reinterpret_cast<std::uintptr_t>(object) >> 6) % 64u == 0u)
    {
        mark.still = 1u;
        mark.content = 0;
    }
    return mark;
}

bool still(IObject* object) { return (contentOf(object, false).content & kGridDraws) == 0; }

ObjectManager* manager() { return reinterpret_cast<ObjectManager*>(objectManager); }

typedef std::chrono::steady_clock Clock;

enum Kind { kDrawn, kMoving, kAhead, kKinds };

// BF2_GRID_LOG: one line every two seconds.
struct Log
{
    std::FILE*        file;
    bool              marks;                    // the side these two seconds are on
    Clock::time_point start;
    unsigned          searches[kKinds], found[kKinds], left[kKinds];
    double            ms[kKinds];
    unsigned          marked, compared, different, wrong;       // objects, since the start
};
Log g_log;

bool registered = false;
bool enabled = true;            // game.gridSearch

void clearCounts()
{
    for (int i = 0; i < kKinds; ++i)
    {
        g_log.searches[i] = g_log.found[i] = g_log.left[i] = 0;
        g_log.ms[i] = 0.0;
    }
}

void writeLog()
{
    if (!g_log.file || !g_log.searches[kDrawn])
        return;
    std::fputs(g_log.marks ? "marks  " : "shipped", g_log.file);
    static const char* const names[kKinds] = { "drawn", "moving", "ahead" };
    for (int i = 0; i < kKinds; ++i)
    {
        const double searches = g_log.searches[i] ? g_log.searches[i] : 1u;
        std::fprintf(g_log.file, " | %s %u: found %.1f left out %.1f ms %.4f", names[i], g_log.searches[i], g_log.found[i] / searches,
                     g_log.left[i] / searches, g_log.ms[i] / searches);
    }
    std::fprintf(g_log.file, " | marked %u | compared %u different %u wrong %u\n", g_log.marked, g_log.compared, g_log.different,
                 g_log.wrong);
    std::fflush(g_log.file);
    clearCounts();
}

// Once a frame or so: the first search of the drawing.
void turn()
{
    const Clock::time_point now = Clock::now();
    if (std::chrono::duration<double>(now - g_log.start).count() < 2.0)
        return;
    writeLog();
    if (checking() && registered)
        g_log.wrong += manager()->wrongGridContent();
    g_log.start = Clock::now();
    if (mode() == kAlternate)
        g_log.marks = enabled && !g_log.marks;
}

// The search of this kind, for what it is after or as shipped.
void find(Kind kind, bool marks, bool collision, const Frustum& frustum, std::vector<IObject*>& out, ObjectPredicator* predicator,
          float fadeStep)
{
    static const unsigned int wanted[kKinds] = { kGridDraws, kGridMoves, kGridMesh };
    if (marks)
        manager()->searchGrid(wanted[kind], collision, frustum, out, predicator, fadeStep);
    else if (kind == kAhead)
        manager()->getObjectsFromGridNoCullConst(frustum, out, predicator, false, 0.0f, 0.0f);
    else if (collision)
        manager()->getObjectsFromGrid(frustum, out, predicator, true, 0.0f, fadeStep);
    else
        manager()->getNoCollisionObjectsFromGrid(frustum, out, predicator, true, 0.0f, fadeStep);
}

void search(Kind kind, bool collision, const Frustum& frustum, std::vector<IObject*>& out, ObjectPredicator* predicator, float fadeStep)
{
    if (!g_log.file)
    {
        find(kind, g_log.marks, collision, frustum, out, predicator, fadeStep);
        return;
    }
    const Clock::time_point start = Clock::now();
    find(kind, g_log.marks, collision, frustum, out, predicator, fadeStep);
    g_log.ms[kind] += std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    ++g_log.searches[kind];
    g_log.found[kind] += static_cast<unsigned>(out.size());
    if (kind == kDrawn)
        for (std::size_t i = 0; i < out.size(); ++i)
            g_log.left[kind] += out[i] ? 0u : 1u;
}

// The shipped search again. It fades nothing further with no time gone by, so it keeps the objects that the first one kept.
void compare(Kind kind, bool collision, const Frustum& frustum, const std::vector<IObject*>& found, ObjectPredicator* predicator)
{
    std::vector<IObject*> shipped;
    find(kind, false, collision, frustum, shipped, predicator, 0.0f);

    const bool meshOnly = kind == kAhead;       // streamTouchGeometry looks at no other object, from a static tree or not
    std::size_t at = 0;
    for (std::size_t i = 0; i < shipped.size(); ++i)
    {
        ++g_log.compared;
        IObject* const object = shipped[i];
        if (meshOnly && !object_detail::LayoutAccess::geometry(object))
            continue;
        while (meshOnly && at < found.size() && !object_detail::LayoutAccess::geometry(found[at]))
            ++at;
        const bool same = at < found.size() && (found[at] ? found[at] == object : still(object));
        g_log.different += same ? 0u : 1u;
        ++at;
    }
    while (meshOnly && at < found.size() && !object_detail::LayoutAccess::geometry(found[at]))
        ++at;
    g_log.different += at == found.size() ? 0u : 1u;
}

bool drawn(bool collision, const Frustum& frustum, std::vector<IObject*>& out, float fadeStep)
{
    if (collision)
        turn();
    ObjectFlagPredicator visible(IObject::OFIsVisible);
    search(kDrawn, collision, frustum, out, &visible, fadeStep);
    if (checking() && g_log.marks)
        compare(kDrawn, collision, frustum, out, &visible);
    return true;
}

bool ahead(const Frustum& frustum, std::vector<IObject*>& out)
{
    search(kAhead, true, frustum, out, 0, 0.0f);
    if (checking() && g_log.marks)
        compare(kAhead, true, frustum, out, 0);
    return true;
}

void marked(IObject* object)
{
    if (CullerObject* const place = object->getGridCullerObject())
    {
        place->getCuller()->contentChanged(place, true);
        ++g_log.marked;
    }
}

bool checksDrawing() { return checking() && g_log.marks; }

void checked(unsigned int compared, unsigned int different)
{
    g_log.compared += compared;
    g_log.different += different;
}

const GridSearch g_host = { &drawn, &ahead, &marked, &checksDrawing, &checked };

} // anonymous namespace

void moving(const Frustum& frustum, std::vector<IObject*>& out, ObjectPredicator& predicator)
{
    if (!registered)
    {
        manager()->getObjectsFromGrid(frustum, out, &predicator, true, 0.0f, 0.0f);
        return;
    }
    search(kMoving, true, frustum, out, &predicator, 0.0f);
    if (checking() && g_log.marks)
        compare(kMoving, true, frustum, out, &predicator);
}

bool isEnabled() { return registered && enabled && mode() != kOff; }

void setEnabled(bool on)
{
    enabled = on;
    const bool marks = on && mode() != kOff;
    if (!registered || marks == g_log.marks)
        return;
    writeLog();                                 // what it counted so far is the other side's
    clearCounts();
    g_log.marks = marks;
    g_log.start = Clock::now();
}

void registerHost()
{
    const char* const path = std::getenv("BF2_GRID_LOG");
    if (mode() == kOff && !(path && *path))
        return;                                 // every search as shipped, with nothing in between
    if (path && *path)
        g_log.file = std::fopen(path, "a");
    if (g_log.file)
    {
        std::fprintf(g_log.file, "run marks %d check %d\n", static_cast<int>(mode()), checking());
        std::fflush(g_log.file);
    }
    g_log.marks = enabled && mode() != kOff;
    g_log.start = Clock::now();
    clearCounts();
    if (mode() != kOff)
        BinTreeCuller::contentOf = checking() == 2 ? &falseContentOf : &contentOf;
    registered = true;
    classManager->registerSimpleSingleton(std::string(kGridSearchName), const_cast<GridSearch*>(&g_host));
}

void unregisterHost()
{
    if (!registered)
        return;
    registered = false;
    BinTreeCuller::contentOf = 0;
    if (g_log.file)
    {
        writeLog();
        std::fclose(g_log.file);
        g_log.file = 0;
    }
    classManager->unregisterSimpleSingleton(std::string(kGridSearchName));
}

} // namespace gridsearch
} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
