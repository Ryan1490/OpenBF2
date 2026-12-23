// [TEMP] Compares BinTreeCuller's searches for one kind of content (docs/grid-search.md) with its shipped frustum search, over made-up
// trees, views and changes; and all shipped searches with those of a twin tree that never learnt its contents. `bf2_grid_search_check
// time` also prints what both frustum searches cost in a forest. The objects are tokens: no engine state is modelled and no game file
// is read.
#include "../BF2/Core/Debug.h"
#include "../BF2/Math/Frustum.h"
#include "../BF2/Scene/Object/BinTreeCuller.h"
#include "../BF2/Scene/Object/GridSearch.h"
#include "../BF2/Scene/Object/LineReader.h"
#include "../BF2/Scene/Object/ObjectPredicator.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <random>
#include <vector>

using namespace dice::hfe;
using namespace dice::hfe::world;

bool ObjectPredicator::predicateSurface(int) { return true; }

// Frustum::getCornerForPlane's complaint; nothing here calls it.
Debug::Debug(DebugType, const std::string&, int, const std::string&) {}
Debug::~Debug() {}

namespace {

unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (condition)
        return;
    if (++failures <= 20)
        std::printf("FAIL: %s\n", message);
}

struct Thing
{
    bool visible, disabled, moves, mesh, child, marked;
    CullerObject* culled;
    CullerObject* twin;
    bool still() const { return !mesh && !child && !marked; }
};

Thing& of(IObject* object) { return *reinterpret_cast<Thing*>(object); }
IObject* token(Thing& thing) { return reinterpret_cast<IObject*>(&thing); }

unsigned marksRead = 0;
GridMark contentOfThing(IObject* object, bool marked)
{
    ++marksRead;
    const Thing& thing = of(object);
    const bool draws = thing.mesh || thing.child || marked;
    GridMark mark;
    mark.content = static_cast<unsigned char>((thing.moves ? kGridMoves : 0) | (thing.mesh ? kGridMesh : 0) | (draws ? kGridDraws : 0));
    mark.still = !draws && thing.visible && !thing.disabled ? 1u : 0u;
    return mark;
}

struct Filter : ObjectPredicator
{
    bool moves;
    unsigned asked;
    explicit Filter(bool m) : moves(m), asked(0) {}
    virtual bool predicate(IObject* object)
    {
        ++asked;
        return of(object).visible && (!moves || of(object).moves);
    }
    virtual unsigned int getFlags() const { return moves ? 10u : 2u; }
    virtual bool performCulling(IObject*) { return true; }
};

std::mt19937 dice_(20261223u);
float between(float low, float high) { return low + (high - low) * static_cast<float>(dice_() % 1000003u) / 1000003.0f; }
bool oneIn(unsigned n) { return dice_() % n == 0; }

Vec3 somewhere(float size)
{
    const Vec3 place = { between(-size, size), between(0.0f, 40.0f), between(-size, size) };
    return place;
}

Frustum someView(float size)
{
    const float yaw = between(-3.14f, 3.14f), pitch = between(-0.6f, 0.6f);
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const Vec3 eye = somewhere(size);
    Mat4 m = Mat4::getIdentity();
    m.m[0] = cy;       m.m[1] = 0.0f; m.m[2] = -sy;
    m.m[4] = sy * sp;  m.m[5] = cp;   m.m[6] = cy * sp;
    m.m[8] = sy * cp;  m.m[9] = -sp;  m.m[10] = cy * cp;
    m.m[12] = eye.x;   m.m[13] = eye.y; m.m[14] = eye.z;
    Frustum view;
    view.setPerspective(between(0.3f, 1.9f), between(1.0f, 2.4f), 0.1f, between(20.0f, size * 2.0f), m);
    return view;
}

typedef std::vector<IObject*> List;

// getObjectsFromGridInternal drops a disabled object right after the search, wherever it stands.
List withoutDisabled(const List& all)
{
    List kept;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (!all[i] || !of(all[i]).disabled)
            kept.push_back(all[i]);
    return kept;
}

List withMesh(const List& all)
{
    List kept;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (of(all[i]).mesh)
            kept.push_back(all[i]);
    return kept;
}

bool sameButStill(const List& shipped, const List& found)
{
    if (shipped.size() != found.size())
        return false;
    for (std::size_t i = 0; i < shipped.size(); ++i)
        if (found[i] ? found[i] != shipped[i] : !of(shipped[i]).still())
            return false;
    return true;
}

unsigned nullsSeen = 0;
void compare(BinTreeCuller& culler, const Frustum& view)
{
    List inside, across, insideNow, acrossNow;

    Filter visible(false), visibleNow(false);
    culler.getObjects(view, inside, across, &visible);
    check(culler.getObjectsWith(kGridDraws, view, insideNow, acrossNow, &visibleNow), "the search is offered");
    check(sameButStill(withoutDisabled(inside), withoutDisabled(insideNow)), "drawn: what is wholly in view, in order");
    check(withoutDisabled(across) == withoutDisabled(acrossNow), "drawn: what is partly in view, in order");
    check(visibleNow.asked <= visible.asked, "drawn: no object is asked about in vain");
    for (std::size_t i = 0; i < insideNow.size(); ++i)
        nullsSeen += insideNow[i] ? 0u : 1u;

    inside.clear(); across.clear(); insideNow.clear(); acrossNow.clear();
    Filter moves(true), movesNow(true);
    culler.getObjects(view, inside, across, &moves);
    culler.getObjectsWith(kGridMoves, view, insideNow, acrossNow, &movesNow);
    check(inside == insideNow && across == acrossNow, "moving: the same objects in the same order");

    inside.clear(); across.clear(); insideNow.clear(); acrossNow.clear();
    culler.getObjects(view, inside, across, 0);
    culler.getObjectsWith(kGridMesh, view, insideNow, acrossNow, 0);
    check(withMesh(inside) == insideNow && withMesh(across) == acrossNow, "ahead: the objects with a geometry, in order");
}

// Every shipped search, asked of the tree and of its twin.
void compareTwins(BinTreeCuller& culler, BinTreeCuller& twin, float size)
{
    const Vec3 at = somewhere(size), other = somewhere(size), way = somewhere(size * 0.4f);
    const Vec3 low = { at.x < other.x ? at.x : other.x, 0.0f, at.z < other.z ? at.z : other.z };
    const Vec3 high = { at.x < other.x ? other.x : at.x, 40.0f, at.z < other.z ? other.z : at.z };
    const float radius = between(1.0f, size);
    List a, b, c, d;
    Filter filterA(false), filterB(false);
    culler.getObjects(at, radius, a, &filterA);
    twin.getObjects(at, radius, b, &filterB);
    culler.getAllObjects(a);
    twin.getAllObjects(b);
    if (!b.empty())                                                         // the box search needs a tree
    {
        culler.getObjects(low, high, a, &filterA);
        twin.getObjects(low, high, b, &filterB);
    }
    check(a == b && filterA.asked == filterB.asked, "spheres, boxes and the whole tree: the same objects in the same order");
    std::vector<std::pair<float, IObject*> > lineA, lineB;
    LineScratch readA, readB;
    culler.getObjects(at, way, lineA);
    twin.getObjects(at, way, lineB);
    culler.readObjects(at, way, readA);
    twin.readObjects(at, way, readB);
    check(lineA == lineB && readA.candidates == readB.candidates, "lines: the same objects at the same distances");
    const Frustum view = someView(size);
    a.clear(); b.clear();
    culler.getObjects(view, a, c, &filterA);
    twin.getObjects(view, b, d, &filterB);
    check(a == b && c == d, "the shipped frustum search: the same");
}

// A tree of things in which one in `rare` is worth a visit.
struct World
{
    BinTreeCuller culler;
    BinTreeCuller twin;                                                     // the same places, and never a search for one content
    std::deque<Thing> things;
    float size;
    unsigned rare;

    World(float s, unsigned r) : size(s), rare(r) {}

    Thing& add()
    {
        Thing thing = { !oneIn(12), oneIn(15), oneIn(rare * 2), oneIn(rare), oneIn(rare * 3), false, 0, 0 };
        things.push_back(thing);
        put(things.back());
        return things.back();
    }
    void put(Thing& thing)
    {
        const Vec3 place = somewhere(size);
        const float radius = between(0.0f, 12.0f);
        thing.culled = culler.createObject(place, radius, token(thing));
        thing.twin = twin.createObject(place, radius, token(thing));
    }
    void optimize()
    {
        culler.optimize();
        twin.optimize();
    }
    Thing& any() { return things[dice_() % things.size()]; }

    void change()
    {
        Thing& thing = any();
        if (!thing.culled)
        {
            put(thing);
            return;
        }
        switch (dice_() % 9u)
        {
        case 0: thing.visible = !thing.visible; break;
        case 1: thing.disabled = !thing.disabled; break;
        case 2: thing.moves = !thing.moves; break;
        case 3: thing.mesh = !thing.mesh; break;
        case 4: thing.child = !thing.child; break;
        case 5: thing.marked = true; culler.contentChanged(thing.culled, true); return;
        case 6:                                                             // the object changed, and the grid hears of it as it moves
        {
            const Vec3 place = somewhere(size);
            const float radius = between(0.0f, 12.0f);
            thing.mesh = !thing.mesh;
            thing.culled = culler.updateObject(thing.culled, place, radius);
            thing.twin = twin.updateObject(thing.twin, place, radius);
            return;
        }
        case 7:
            culler.destroyObject(thing.culled);
            twin.destroyObject(thing.twin);
            thing.culled = 0;
            thing.marked = false;
            return;
        default: add(); return;
        }
        culler.contentChanged(thing.culled, false);
    }
};

void randomWorlds()
{
    for (unsigned round = 0; round < 160; ++round)
    {
        World world(round % 3 ? 300.0f : 60.0f, 1u + round % 9);
        const unsigned count = round < 8 ? round : 5u + dice_() % 500u;
        for (unsigned i = 0; i < count; ++i)
            world.add();
        if (oneIn(2))
            world.optimize();
        for (unsigned step = 0; step < 25; ++step)
        {
            compare(world.culler, someView(world.size));
            compareTwins(world.culler, world.twin, world.size);
            check(world.culler.wrongContent() == 0, "every node knows what is below it");
            if (world.things.empty())
                continue;
            for (unsigned changes = dice_() % 12u; changes; --changes)
                world.change();
            if (oneIn(40))
                world.optimize();
            if (oneIn(60))
            {
                world.culler.clear();
                world.twin.clear();
                for (std::size_t i = 0; i < world.things.size(); ++i)
                    world.things[i].culled = 0, world.things[i].marked = false;
            }
        }
    }
    check(nullsSeen > 1000, "the random worlds do hold still objects");
}

void refusals()
{
    Thing thing = { true, false, false, false, false, false, 0, 0 };
    BinTreeCuller culler;
    List inside, across;
    const Frustum view = someView(50.0f);
    check(culler.getObjectsWith(kGridDraws, view, inside, across, 0) && inside.empty() && across.empty(), "an empty tree finds nothing");
    thing.culled = culler.createObject(somewhere(50.0f), 1.0f, token(thing));

    GridMark (*const kept)(IObject*, bool) = BinTreeCuller::contentOf;
    BinTreeCuller::contentOf = 0;
    check(!culler.getObjectsWith(kGridDraws, view, inside, across, 0) && inside.empty() && across.empty(),
          "nothing is offered to a host that does not say what its objects hold");
    culler.contentChanged(thing.culled, true);
    check(culler.wrongContent() == 0, "a tree that nobody searched knows nothing wrong");
    BinTreeCuller::contentOf = kept;

    Frustum all;                                                            // six empty planes: a point is inside, a sphere across
    all.setPerspective(1.5f, 1.0f, 0.1f, 5000.0f, Mat4::getIdentity());
    culler.getObjectsWith(kGridMesh, all, inside, across, 0);
    check(inside.empty() && across.empty(), "a thing without a geometry is not looked for ahead");
    marksRead = 0;
    culler.contentChanged(thing.culled, false);
    check(marksRead == 1, "a change reads one object");
    culler.contentChanged(thing.culled, false);
    check(culler.wrongContent() == 0, "a mark from before the first search is remembered");
    thing.marked = true;
    compare(culler, all);

    Thing quiet = { true, false, false, false, false, false, 0, 0 };
    quiet.culled = culler.createObject(somewhere(50.0f), 1.0f, token(quiet));
    check(culler.wrongContent() == 0, "a new object is known");
    quiet.visible = false;
    check(culler.wrongContent() != 0, "a change that nobody told is found by the control");
}

double milliseconds()
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 47,800 trees and 6,700 placed objects over 2 km, seen from 350 m: the figures of fh2's pogostje.
void time()
{
    World world(1000.0f, 1u);
    for (unsigned i = 0; i < 54500u; ++i)
    {
        const bool placed = i % 8u == 0;
        const Thing thing = { true, false, false, placed, false, false, 0, 0 };
        world.things.push_back(thing);
        world.put(world.things.back());
    }
    world.optimize();
    std::vector<Frustum> views;
    for (unsigned i = 0; i < 200; ++i)
    {
        Frustum view = someView(900.0f);
        view.setPerspective(1.7f, 2.39f, 0.1f, 350.0f, view.m_transformation);
        views.push_back(view);
    }
    List inside, across;
    const double before = milliseconds();
    world.culler.getObjectsWith(kGridMesh, views[0], inside, across, 0);
    const double first = milliseconds() - before;       // it reads what every object holds
    double spent[4] = { 0, 0, 0, 0 };
    std::size_t found = 0, nulls = 0;
    for (unsigned pass = 0; pass < 4; ++pass)
        for (std::size_t i = 0; i < views.size(); ++i)
        {
            Filter visible(false), moves(true);
            for (int kind = 0; kind < 4; ++kind)
            {
                inside.clear(); across.clear();
                const double start = milliseconds();
                if (kind == 0)
                    world.culler.getObjects(views[i], inside, across, &visible);
                else
                    world.culler.getObjectsWith(kind == 1 ? kGridDraws : kind == 2 ? kGridMoves : kGridMesh, views[i], inside, across,
                                                kind == 1 ? &visible : kind == 2 ? &moves : 0);
                spent[kind] += milliseconds() - start;
                if (kind == 0)
                    found += inside.size() + across.size();
                if (kind == 1)
                    for (std::size_t n = 0; n < inside.size(); ++n)
                        nulls += inside[n] ? 0u : 1u;
            }
        }
    const double searches = 4.0 * views.size();
    std::printf("per search: %.0f objects, %.0f of them left out | ms: shipped %.4f, drawn %.4f, moving %.4f, ahead %.4f; the first %.2f\n",
                found / searches, nulls / searches, spent[0] / searches, spent[1] / searches, spent[2] / searches, spent[3] / searches, first);
}

} // namespace

int main(int argc, char** argv)
{
    BinTreeCuller::contentOf = &contentOfThing;
    refusals();
    randomWorlds();
    if (argc > 1 && std::strcmp(argv[1], "time") == 0)
        time();
    std::printf("grid search: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
