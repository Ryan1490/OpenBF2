// [CHOSEN, not recovered] Game/Kits/SpawnViews: where the game is seen from on the page of the spawn, and on the way into the soldier.
#include "../BF2/Game/GameClient/ViewField.h"
#include "../BF2/Game/Kits/SpawnViews.h"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace dice::hfe;
using spawnviews::View;
using spawnviews::Point;

namespace {

int s_failed = 0;

void check(bool good, const char* what)
{
    if (good)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

struct Box { Point low, high; };
struct Face { float x, high; int stops; };  // a wall across the world whose one side stops nothing: a line is stopped when it goes to the east (1) or to the west (-1)

// Flat ground at 0 and a few boxes.
struct World
{
    std::vector<Box> boxes;
    std::vector<Face> faces;
    bool shells = false;                    // of a box only the outside stops a line, as the faces of the game do: from inside one looks out

    mapviews::Met look(const Point& from, const Point& way, float reach) const
    {
        mapviews::Met met = { mapviews::Sky, reach };
        if (way.y < -0.0001f && from.y / -way.y < met.distance)
        {
            met.what = mapviews::Ground;
            met.distance = from.y / -way.y;
        }
        for (const Box& box : boxes)
        {
            float in = 0.0f, out = met.distance;
            const float at[] = { from.x, from.y, from.z }, along[] = { way.x, way.y, way.z };
            const float low[] = { box.low.x, box.low.y, box.low.z }, high[] = { box.high.x, box.high.y, box.high.z };
            bool through = true;
            for (int i = 0; i < 3 && through; ++i)
            {
                if (std::fabs(along[i]) < 0.00001f)
                {
                    through = at[i] > low[i] && at[i] < high[i];
                    continue;
                }
                const float a = (low[i] - at[i]) / along[i], b = (high[i] - at[i]) / along[i];
                in = std::fmax(in, std::fmin(a, b));
                out = std::fmin(out, std::fmax(a, b));
                through = in <= out;
            }
            if (through && in < met.distance && !(shells && in <= 0.0f))
            {
                met.what = mapviews::Object;
                met.distance = in;
            }
        }
        for (const Face& face : faces)
        {
            const float far = std::fabs(way.x) < 0.00001f ? -1.0f : (face.x - from.x) / way.x;
            if (way.x * face.stops > 0.0f && far > 0.0f && far < met.distance && from.y + way.y * far < face.high)
            {
                met.what = mapviews::Object;
                met.distance = far;
            }
        }
        return met;
    }

    mapviews::Eye eye() const { return [this](const Point& from, const Point& way, float reach) { return look(from, way, reach); }; }
};

float apart(const Point& a, const Point& b)
{
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

bool sees(const World& world, const Point& from, const Point& to)
{
    const float far = apart(from, to);
    const Point way = { (to.x - from.x) / far, (to.y - from.y) / far, (to.z - from.z) / far };
    return world.look(from, way, far).distance >= far - 0.05f;
}

bool inside(const World& world, const Point& at)
{
    for (const Box& box : world.boxes)
        if (at.x > box.low.x && at.x < box.high.x && at.y > box.low.y && at.y < box.high.y && at.z > box.low.z && at.z < box.high.z)
            return true;
    return false;
}

float turn(float a, float b) { return std::fabs(std::remainder(a - b, 360.0f)); }

void place()
{
    const Point spot = { 100.0f, 0.0f, 50.0f }, chest = { 100.0f, 1.2f, 50.0f };
    World open;
    const View free = spawnviews::place(spot, 90.0f, open.eye());
    check(turn(free.yaw, 90.0f) < 1.0f, "on open ground one looks the way the place looks");
    check(free.at.x < 96.0f && std::fabs(free.at.z - 50.0f) < 0.5f, "from behind the place");
    check(free.at.y > 2.0f && free.at.y < 6.0f, "from a little above");
    check(free.pitch < 0.0f && free.pitch > -40.0f, "and down a little");

    // A wall two metres behind the place: from another side, or closer, but never from inside or behind the wall.
    World wall;
    wall.boxes.push_back(Box{ { 97.0f, 0.0f, 0.0f }, { 98.0f, 20.0f, 100.0f } });
    const View beside = spawnviews::place(spot, 90.0f, wall.eye());
    check(sees(wall, beside.at, chest), "nothing stands between the view and the place");
    check(apart(beside.at, spot) > 4.0f, "another side is better than standing at the wall");

    // In a room of four by four, two and a half high.
    World room;
    room.boxes.push_back(Box{ { 97.0f, 0.0f, 47.0f }, { 98.0f, 3.0f, 53.0f } });
    room.boxes.push_back(Box{ { 102.0f, 0.0f, 47.0f }, { 103.0f, 3.0f, 53.0f } });
    room.boxes.push_back(Box{ { 97.0f, 0.0f, 47.0f }, { 103.0f, 3.0f, 48.0f } });
    room.boxes.push_back(Box{ { 97.0f, 0.0f, 52.0f }, { 103.0f, 3.0f, 53.0f } });
    room.boxes.push_back(Box{ { 97.0f, 2.5f, 47.0f }, { 103.0f, 3.0f, 53.0f } });
    const View inside = spawnviews::place(spot, 0.0f, room.eye());
    check(inside.at.x > 98.0f && inside.at.x < 102.0f && inside.at.z > 48.0f && inside.at.z < 52.0f && inside.at.y < 2.5f, "in a room the view stays in the room");
    check(sees(room, inside.at, chest), "and sees the place");

    // The free side looks at a wall five metres ahead: one looks where there is something to see.
    World blind;
    blind.boxes.push_back(Box{ { 105.0f, 0.0f, 0.0f }, { 106.0f, 30.0f, 100.0f } });
    const View away = spawnviews::place(spot, 90.0f, blind.eye());
    check(turn(away.yaw, 90.0f) > 25.0f, "not at a wall in front of the nose");
    check(turn(spawnviews::place(spot, 90.0f, blind.eye(), 0.0f).yaw, 90.0f) < 1.0f, "but the way it is told when it may not look aside");
    check(turn(spawnviews::place(spot, 90.0f, blind.eye(), 45.0f).yaw, 90.0f) < 45.0f, "and no farther aside than it may");
}

// Leaves stop no line.
void leaves()
{
    const Point spot = { 100.0f, 0.0f, 50.0f };
    World open;
    const auto crown = [](const Box& box) { return [box](const Point& at) { return static_cast<int>(at.x > box.low.x && at.x < box.high.x && at.y > box.low.y && at.y < box.high.y
                                                                                                  && at.z > box.low.z && at.z < box.high.z); }; };
    const Box behind = { { 86.0f, 2.0f, 44.0f }, { 97.0f, 12.0f, 56.0f } }, ahead = { { 103.0f, 1.0f, 40.0f }, { 116.0f, 12.0f, 60.0f } };
    const Box hangar = { { 0.0f, -5.0f, 0.0f }, { 200.0f, 40.0f, 200.0f } };
    const View beside = spawnviews::place(spot, 90.0f, open.eye(), 180.0f, crown(behind));
    check(!crown(behind)(beside.at), "the view is not in the crown of a tree");
    const View told = spawnviews::place(spot, 90.0f, open.eye(), 0.0f, crown(behind));
    check(!crown(behind)(told.at) && told.at.x < 99.0f, "nor when it has no other side: then it is closer, below the branches or before them");
    const View clear = spawnviews::place(spot, 90.0f, open.eye(), 180.0f, crown(ahead));
    check(turn(clear.yaw, 90.0f) > 25.0f, "one does not look into a tree");
    // A net just before the view on one side, trees some way off on all the others.
    const Box net = { { 93.2f, 0.0f, 40.0f }, { 99.5f, 8.0f, 60.0f } };
    const auto woods = [&](const Point& at) {
        const float far = std::sqrt((at.x - spot.x) * (at.x - spot.x) + (at.z - spot.z) * (at.z - spot.z));
        return crown(net)(at) + (far > 8.0f && std::fabs(at.z - spot.z) > 0.36f * (at.x - spot.x) ? 1 : 0);
    };
    check(turn(spawnviews::place(spot, 90.0f, open.eye(), 180.0f, woods).yaw, 90.0f) > 25.0f, "better trees far off than a net before the eyes");
    const View same = spawnviews::place(spot, 90.0f, open.eye(), 180.0f, crown(hangar)), free = spawnviews::place(spot, 90.0f, open.eye());
    check(apart(same.at, free.at) < 0.01f && turn(same.yaw, free.yaw) < 0.1f, "what is around everything changes nothing");
}

// The walls of the game stop a line from one side alone.
void walls()
{
    const Point spot = { 100.0f, 0.0f, 50.0f };
    World house;                            // the place is in it: its walls do not stop a line that leaves
    house.shells = true;
    house.boxes.push_back(Box{ { 96.0f, 0.0f, 46.0f }, { 104.0f, 6.0f, 54.0f } });
    const View seen = spawnviews::place(spot, 90.0f, house.eye());
    check(!inside(house, seen.at), "the middle of a group is in a wall: the view is not in it");
    check(seen.at.y > 0.0f, "nor below the ground");

    World thin;                             // a wall behind the place that stops nothing which comes from it
    thin.faces.push_back(Face{ 97.0f, 20.0f, 1 });
    const View before = spawnviews::place(spot, 90.0f, thin.eye(), 0.0f);
    check(before.at.x > 97.0f, "in front of a wall, not in it or behind it");

    // From behind a building to a soldier in front of it, by faces that look the other way.
    const View from = { { 0.0f, 2.0f, 0.0f }, 0.0f, 0.0f }, to = { { 0.0f, 2.0f, 30.0f }, 0.0f, 0.0f };
    World between;
    between.shells = true;
    between.boxes.push_back(Box{ { -5.0f, 0.0f, -1.0f }, { 5.0f, 8.0f, 12.0f } });      // `from` is in it
    check(!spawnviews::glides(from, to, between.eye()), "out of a building: no way through its wall");
    check(!spawnviews::glides(to, from, between.eye()), "nor into it");
    World behind;
    behind.faces.push_back(Face{ 5.0f, 9.0f, -1 });
    const View west = { { 0.0f, 2.0f, 0.0f }, 90.0f, 0.0f }, east = { { 12.0f, 2.0f, 0.0f }, 90.0f, 0.0f };
    check(!spawnviews::glides(west, east, behind.eye()), "a wall that only stops who comes the other way is a wall");
    World corner;                           // the straight line goes by, 15 centimetres beside it
    corner.boxes.push_back(Box{ { 0.15f, 0.0f, 10.0f }, { 6.0f, 8.0f, 20.0f } });
    check(!spawnviews::glides(from, to, corner.eye()), "a corner that the picture would cut is in the way, too");
    World open;
    check(spawnviews::glides(from, to, open.eye()), "over open ground it goes");

    // Into the soldier: from behind his eyes, and nothing between the two.
    const View eyes = { { 100.0f, 1.7f, 50.0f }, 90.0f, 0.0f };
    World door;                             // he stands two metres before a wall that stops nothing which comes from him
    door.faces.push_back(Face{ 98.0f, 10.0f, 1 });
    const View begins = spawnviews::into(eyes, door.eye());
    check(sees(door, begins.at, eyes.at) && begins.at.x > 98.0f, "the way in begins where his eyes are seen from");
    check(apart(spawnviews::into(eyes, open.eye()).at, eyes.at) > 4.0f, "and from some way off when there is room");
}

void dying()
{
    const Point body = { 10.0f, 0.0f, 10.0f };
    const View eyes = { { 10.0f, 0.6f, 10.0f }, 90.0f, -10.0f };
    World open;
    const View over = spawnviews::above(body, eyes, open.eye());
    check(over.at.y > 4.0f && over.at.y < 9.0f, "he sees himself from above");
    check(over.pitch < -45.0f, "looking down");
    World cellar;
    cellar.boxes.push_back(Box{ { -20.0f, 2.5f, -20.0f }, { 40.0f, 3.0f, 40.0f } });
    const View low = spawnviews::above(body, eyes, cellar.eye());
    check(low.at.y < 2.5f && low.at.y > 0.5f, "below a ceiling the view stays below it");
}

// Game/GameClient/ViewField.h
void field()
{
    check(viewfield::narrowed(1.2f, 1.2f, 1.0f) == 1.2f && viewfield::narrowed(1.2f, 0.0f, 0.7f) == 1.2f, "as the mod has it, and where its camera says nothing");
    check(std::fabs(viewfield::narrowed(1.2f, 1.2f, 0.75f) - 0.9f) < 0.001f, "three quarters of it");
    check(viewfield::narrowed(0.3f, 1.2f, 0.75f) == 0.3f, "a scope magnifies as before");
    const viewfield::Flight slow = viewfield::flight(0.25f, false, false, false), fast = viewfield::flight(3.0f, false, false, false);
    check(!slow.fast && slow.part == 0.25f, "a quarter of the pace: the stick is pushed a quarter");
    check(fast.fast && std::fabs(fast.part - 0.3f) < 0.001f, "three times: the fast key and a third of the stick");
    check(!viewfield::flight(3.0f, false, false, true).fast && viewfield::flight(3.0f, false, false, true).part == 1.0f, "up and down have no stick: not ten times as fast");
    check(viewfield::flight(0.25f, false, true, false).part == 1.0f && viewfield::flight(3.0f, true, false, false).part == 1.0f, "his own keys have the last word");
}

void roofs()                                // and on the roof of his vehicle
{
    // Hulls as slabs above his eyes: from `low` to `top`.
    struct Slab { float low, top; };
    const auto under = [](std::vector<Slab> slabs) {
        return [slabs](float high) {
            float nearest = -1.0f;
            for (const Slab& one : slabs)
                if (one.top <= high && (nearest < 0.0f || high - one.top < nearest))
                    nearest = high - one.top;
            return nearest;
        };
    };
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    check(near(spawnviews::roofOver(under({ { 0.7f, 0.8f } })), 0.8f), "the roof of a turret");
    check(near(spawnviews::roofOver(under({ { 0.2f, 0.3f }, { 1.9f, 2.0f } })), 0.3f), "of a cabin, and not the blades above it");
    check(near(spawnviews::roofOver(under({ { -1.2f, -1.0f } })), 0.0f), "none: only the floor below him");
    check(near(spawnviews::roofOver(under({})), 0.0f), "nor where there is no hull at all");
    World open;
    const View his = { { 0.0f, 3.0f, 0.0f }, 0.0f, 0.0f };
    const Point up = { 0.0f, 1.0f, 0.0f };
    const View over = spawnviews::mounted(his, up, 0.8f, open.eye());
    check(over.at.y > 3.9f && over.at.y < 4.3f && over.at.z < -0.4f && near(over.yaw, 0.0f), "over the roof, and a little behind it");
    const View bare = spawnviews::mounted(his, up, 0.0f, open.eye());
    check(bare.at.z > 0.1f && bare.at.y < 3.2f, "without one it is on his helmet");
}

void eyes()                                 // a camera on his helmet, before his face
{
    World open;
    const Point head = { 10.0f, 1.7f, 20.0f };
    const View ahead = spawnviews::eyes(head, 0.0f, 0.0f, open.eye());
    check(std::fabs(ahead.at.z - 20.22f) < 0.01f && std::fabs(ahead.at.x - 10.07f) < 0.01f && ahead.at.y > 1.7f && ahead.at.y < 1.75f, "before his eyes, a little to the right");
    check(ahead.yaw == 0.0f && ahead.pitch == 0.0f, "it looks where he looks");
    const View side = spawnviews::eyes(head, 90.0f, 0.0f, open.eye());
    check(std::fabs(side.at.x - 10.22f) < 0.01f && std::fabs(side.at.z - 19.93f) < 0.01f, "it turns with him");
    const View down = spawnviews::eyes(head, 0.0f, -80.0f, open.eye());
    check(down.at.y < 1.6f && std::fabs(down.at.z - 20.04f) < 0.02f, "and looks down with him, from before his face");
    World wall;
    wall.boxes.push_back(Box{ { 0.0f, 0.0f, 20.1f }, { 20.0f, 10.0f, 30.0f } });
    const View close = spawnviews::eyes(head, 0.0f, 0.0f, wall.eye());
    check(close.at.z < 20.1f && close.at.z >= 19.99f, "a wall before him: not through it");
}

void shoulder()
{
    const Point head = { 0.0f, 1.65f, 0.0f }, low = { 0.0f, 0.35f, 0.0f };
    World open;
    const View over = spawnviews::shoulder(head, 1.6f, 0.0f, 0.0f, open.eye());
    check(over.at.z < -0.5f && over.at.z > -0.9f, "close behind him: his head and his shoulder, not his back");
    check(over.at.x > 0.2f && over.at.x < 0.5f, "over his right shoulder");
    check(over.at.x / -over.at.z > 0.35f && over.at.x / -over.at.z < 0.75f, "his head is in the left of the picture, and in it");
    check(over.at.y > 1.6f && over.at.y < 1.8f, "at the height of his head");
    check(turn(over.yaw, 0.0f) < 0.1f && std::fabs(over.pitch) < 0.1f, "one looks where he looks");
    World wall;
    wall.boxes.push_back(Box{ { -5.0f, 0.0f, -2.0f }, { 5.0f, 5.0f, -1.0f } });
    const View close = spawnviews::shoulder(head, 1.6f, 0.0f, 0.0f, wall.eye());
    check(close.at.z > -1.0f, "a wall behind him: closer to him, not in the wall");
    const View up = spawnviews::shoulder(head, 1.6f, 0.0f, -60.0f, open.eye());
    check(up.at.y > over.at.y, "he looks down: the view is higher");
    const View down = spawnviews::shoulder(low, 0.25f, 0.0f, 60.0f, open.eye());
    check(down.at.y > 0.1f, "he lies and looks up: the view stays above the ground");
    check(spawnviews::shoulder(low, 0.25f, 0.0f, 0.0f, open.eye()).at.y > low.y + 0.25f, "he lies: his back is seen from above, not from inside");
}

void running()
{
    // moved 30 times a second, 5 metres in one, and seen 144 times
    float at = 0.0f, speed = 0.0f, before = 0.0f, least = 1.0f, most = 0.0f, behind = 0.0f;
    for (int picture = 1; picture <= 288; ++picture)
    {
        const float seconds = picture / 144.0f, target = 5.0f * std::floor(seconds * 30.0f) / 30.0f;
        spawnviews::follow(target, 1.0f / 144.0f, at, speed);
        if (picture > 144)
        {
            least = (std::min)(least, at - before);
            most = (std::max)(most, at - before);
            behind = (std::max)(behind, std::fabs(target - at));
        }
        before = at;
    }
    check(behind < 0.2f, "the view does not fall behind who runs");
    check(least > 0.5f * 5.0f / 144.0f && most < 1.5f * 5.0f / 144.0f, "and does not tremble with the steps of the simulation");
    float over = 0.0f;
    const float stop = at;
    for (int picture = 0; picture < 288; ++picture)
    {
        spawnviews::follow(stop, 1.0f / 144.0f, at, speed);
        over = (std::max)(over, at - stop);
    }
    check(over < 0.45f && std::fabs(at - stop) < 0.01f, "he stops: so does the view");
}

void vehicle()
{
    World open;
    const Point tank = { 0.0f, 2.0f, 0.0f };
    const View far = spawnviews::behind(tank, 4.0f, 90.0f, open.eye());
    check(far.at.x < -7.0f && far.at.x > -12.0f && far.at.y > 3.0f, "a tank from behind and above");
    const View jeep = spawnviews::behind(tank, 1.0f, 90.0f, open.eye());
    check(jeep.at.x < -4.0f && jeep.at.x > far.at.x, "something small from closer, but not from inside");
    World wall;
    wall.boxes.push_back(Box{ { -5.0f, 0.0f, -10.0f }, { -4.0f, 20.0f, 10.0f } });
    check(spawnviews::behind(tank, 4.0f, 90.0f, wall.eye()).at.x > -4.0f, "never from behind a wall");
}

void way()
{
    const View from = { { 0.0f, 10.0f, 0.0f }, 350.0f, -20.0f }, to = { { 10.0f, 2.0f, 4.0f }, 10.0f, 5.0f };
    const View begins = spawnviews::between(from, to, 0.0f), ends = spawnviews::between(from, to, 1.0f), half = spawnviews::between(from, to, 0.5f);
    check(apart(begins.at, from.at) < 0.001f && turn(begins.yaw, from.yaw) < 0.001f, "it begins where it was");
    check(apart(ends.at, to.at) < 0.001f && turn(ends.yaw, to.yaw) < 0.001f && std::fabs(ends.pitch - to.pitch) < 0.001f, "and ends where it goes");
    check(turn(half.yaw, 0.0f) < 0.001f, "the turn takes the short way");
    float before = -0.001f;
    bool grows = true;
    for (int i = 0; i <= 100; ++i)
    {
        const float now = spawnviews::eased(i / 100.0f);
        grows = grows && now >= before;
        before = now;
    }
    check(grows && spawnviews::eased(0.0f) == 0.0f && spawnviews::eased(1.0f) == 1.0f, "slow, fast, slow, and never back");
    check(spawnviews::eased(-3.0f) == 0.0f && spawnviews::eased(7.0f) == 1.0f, "nothing before the beginning or after the end");
    check(spawnviews::eased(0.1f) < 0.1f && spawnviews::eased(0.9f) > 0.9f, "the ends are slow");

    World open;
    const View near = { { 30.0f, 5.0f, 0.0f }, 0.0f, 0.0f }, far = { { 900.0f, 5.0f, 0.0f }, 0.0f, 0.0f }, here = { { 0.0f, 5.0f, 0.0f }, 0.0f, 0.0f };
    check(spawnviews::glides(here, near, open.eye()), "to a place near by the view glides");
    check(!spawnviews::glides(here, far, open.eye()), "across the map it does not");
    World wall;
    wall.boxes.push_back(Box{ { 10.0f, 0.0f, -50.0f }, { 11.0f, 50.0f, 50.0f } });
    check(!spawnviews::glides(here, near, wall.eye()), "and never through a wall");
}

// The one who has killed him, seen from there.
void facing()
{
    const float field = 42.0f / 57.29578f;
    const Point feet = { 0.0f, 0.0f, 0.0f };
    World open;
    float aside = 1000.0f;
    const View view = spawnviews::facing(feet, 1.8f, 0.0f, 0.0f, field, open.eye(), aside);
    const float far = std::sqrt(view.at.x * view.at.x + view.at.z * view.at.z);
    check(far > 4.2f && far < 5.2f, "on foot he fills half of the height of the picture");
    check(view.at.z > 3.0f && std::fabs(aside) == 26.0f && std::fabs(view.at.x) > 1.0f, "from the side of the one whom he has hit, beside the line between them");
    check(view.at.y > 1.0f && view.at.y < 2.0f, "from as high as a man");
    const Point way = mapviews::directionOf(view.yaw, view.pitch);
    check((way.x * -view.at.x + way.z * -view.at.z) / far > 0.98f, "and he is in the middle");

    World wall;                             // a house to the right of that line
    const float first = aside;
    wall.boxes.push_back(first > 0.0f ? Box{ { 0.8f, 0.0f, 0.8f }, { 9.0f, 6.0f, 9.0f } } : Box{ { -9.0f, 0.0f, 0.8f }, { -0.8f, 6.0f, 9.0f } });
    aside = 1000.0f;
    const View other = spawnviews::facing(feet, 1.8f, 0.0f, 0.0f, field, wall.eye(), aside);
    check(aside * first < 0.0f && std::sqrt(other.at.x * other.at.x + other.at.z * other.at.z) > 4.0f, "with a house there, from the other side of it");
    aside = first;
    spawnviews::facing(feet, 1.8f, 0.0f, 0.0f, field, wall.eye(), aside);
    check(aside * first < 0.0f, "also when he goes behind that house while he is looked at");
    aside = -60.0f;
    spawnviews::facing(feet, 1.8f, 0.0f, 30.0f, field, open.eye(), aside);
    check(aside == -60.0f, "with nothing between, the view stays on its side");

    World hall;                             // a room of three metres
    for (const Box& side : { Box{ { -9.0f, 0.0f, 1.5f }, { 9.0f, 4.0f, 2.0f } }, Box{ { -9.0f, 0.0f, -2.0f }, { 9.0f, 4.0f, -1.5f } },
                             Box{ { 1.5f, 0.0f, -9.0f }, { 2.0f, 4.0f, 9.0f } }, Box{ { -2.0f, 0.0f, -9.0f }, { -1.5f, 4.0f, 9.0f } } })
        hall.boxes.push_back(side);
    aside = 1000.0f;
    const View close = spawnviews::facing(feet, 1.8f, 0.0f, 0.0f, field, hall.eye(), aside);
    check(std::fabs(close.at.x) < 1.5f && std::fabs(close.at.z) < 1.5f, "the view never leaves the room that he is in");

    aside = 1000.0f;
    const View tank = spawnviews::facing(feet, 0.0f, 5.0f, 0.0f, field, open.eye(), aside);
    const float away = std::sqrt(tank.at.x * tank.at.x + tank.at.z * tank.at.z);
    check(away > 12.0f && away < 18.0f && tank.at.y > 3.0f, "a tank from further away, and from above");
}

} // anonymous namespace

int main()
{
    facing();
    place();
    walls();
    leaves();
    field();
    dying();
    eyes();
    roofs();
    shoulder();
    running();
    vehicle();
    way();
    std::printf(s_failed ? "spawn views: %d check(s) failed\n" : "spawn views: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
