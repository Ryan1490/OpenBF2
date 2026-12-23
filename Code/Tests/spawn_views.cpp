// [CHOSEN, not recovered] Game/Kits/SpawnViews: where the game is seen from on the page of the spawn, and on the way into the soldier.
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

// Flat ground at 0 and a few boxes.
struct World
{
    std::vector<Box> boxes;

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
            if (through && in < met.distance)
            {
                met.what = mapviews::Object;
                met.distance = in;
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

} // anonymous namespace

int main()
{
    place();
    shoulder();
    running();
    vehicle();
    way();
    std::printf(s_failed ? "spawn views: %d check(s) failed\n" : "spawn views: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
