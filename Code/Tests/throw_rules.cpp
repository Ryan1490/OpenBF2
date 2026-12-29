// What a bot throws or lobs (AI/AIDLL/AI/Brain/ThrowRules.h): where it is when it goes off, bounces and all, and which way it has
// to leave his hand for that to be where he wants it.
// cl /std:c++14 /EHsc throw_rules.cpp
#include "../BF2/AI/AIDLL/AI/Brain/ThrowRules.h"

#include <cstdio>

using namespace dice::hfe;
using namespace dice::hfe::ai::brain;

static int bad = 0, all = 0;
#define CHECK(what, x) do { ++all; if (!(x)) { ++bad; std::printf("BAD line %d: %s\n", __LINE__, what); } } while (0)

static Vec3 v(float x, float y, float z) { const Vec3 a = {x, y, z}; return a; }

// A floor at 0, and one box that goes from `low` to `high`. Of what most things are made of in the game.
struct Yard
{
    Vec3 low, high;
    bool box;
    float elasticity, friction;
    int rays;
    Yard() : low(v(0, 0, 0)), high(v(0, 0, 0)), box(false), elasticity(0.0f), friction(1.0f), rays(0) {}

    bool operator()(const Vec3& from, const Vec3& to, Surface& first)
    {
        ++rays;
        float nearest = 2.0f;
        const float a[3] = {from.x, from.y, from.z}, b[3] = {to.x, to.y, to.z};
        const float l[3] = {low.x, low.y, low.z}, h[3] = {high.x, high.y, high.z};
        if (from.y > 0.0f && to.y <= 0.0f)
        {
            nearest = from.y / (from.y - to.y);
            first.normal = v(0, 1, 0);
        }
        for (int i = 0; box && i < 3; ++i)
            for (int side = 0; side < 2; ++side)
            {
                const float plane = side ? h[i] : l[i], way = b[i] - a[i];
                if (side ? !(a[i] > plane && b[i] <= plane) : !(a[i] < plane && b[i] >= plane))
                    continue;
                const float share = (plane - a[i]) / way;
                bool in = share < nearest;
                for (int j = 0; j < 3 && in; ++j)
                    in = j == i || (a[j] + (b[j] - a[j]) * share >= l[j] && a[j] + (b[j] - a[j]) * share <= h[j]);
                if (!in)
                    continue;
                nearest = share;
                float n[3] = {0, 0, 0};
                n[i] = side ? 1.0f : -1.0f;
                first.normal = v(n[0], n[1], n[2]);
            }
        if (nearest > 1.0f)
            return false;
        first.at = v(a[0] + (b[0] - a[0]) * nearest, a[1] + (b[1] - a[1]) * nearest, a[2] + (b[2] - a[2]) * nearest);
        first.elasticity = elasticity;
        first.friction = friction;
        first.water = false;
        return true;
    }
};

// The hand grenade of bf2 and of AIX, and the shell of a launcher.
static Flight hand(float speed, float life) { const Flight f = {speed, -14.73f, 0.0f, life, true, 0.5f, 0.25f, 1.0f}; return f; }
static Flight shell() { const Flight f = {45.0f, -14.73f * 0.75f, 0.02f, 15.0f, false, 0.0f, 0.0f, 0.0f}; return f; }

static float gap(const Vec3& a, const Vec3& b)
{
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

// Looks for the way until it knows, a few flights at a time as the game does.
static ThrowSearch look(const Flight& flight, const Vec3& from, const Vec3& at, float good, Yard& yard)
{
    ThrowSearch search;
    search.start(flight, from, at, good, 0.0f);
    for (int i = 0; i < 200 && !search.done(); ++i)
        search.step(1, yard);
    return search;
}

int main()
{
    Yard yard;
    float low = 0.0f, high = 0.0f;

    // Two ways to the same place: one flat, one steep.
    CHECK("30 m is in reach", elevations(hand(30, 3.6f), 30.0f, 0.0f, low, high));
    CHECK("the flat one", low > 0.2f && low < 0.32f);
    CHECK("the steep one", high > 1.25f && high < 1.37f);
    CHECK("80 m is not", !elevations(hand(30, 3.6f), 80.0f, 0.0f, low, high));
    CHECK("nor is a roof 40 m up", !elevations(hand(30, 3.6f), 20.0f, 40.0f, low, high));
    CHECK("down from a roof", elevations(hand(30, 3.6f), 20.0f, -12.0f, low, high) && low < 0.0f);
    Flight slow = shell();
    slow.drag = 0.5f;
    float lowSlow = 0.0f, highSlow = 0.0f;
    CHECK("the air counts", elevations(shell(), 60, 0, low, high) && elevations(slow, 60, 0, lowSlow, highSlow) && lowSlow > low + 0.02f);

    // What flies steep goes off above their heads.
    const Vec3 from = v(0, 1.6f, 0);
    CHECK("steep", elevations(hand(30, 3.6f), 30.0f, -1.6f, low, high));
    Landing end = fly(hand(30, 3.6f), from, leaves(v(1, 0, 0), high, 30.0f), yard);
    CHECK("in the air", end.inAir && end.bounces == 0);
    CHECK("high up", end.at.y > 4.0f && end.top > 20.0f);
    end = fly(hand(30, 3.6f), from, leaves(v(1, 0, 0), low, 30.0f), yard);
    CHECK("the flat one touches", !end.inAir && end.bounces > 0);
    CHECK("and goes on from there", end.at.x > 31.0f && end.at.y < 0.3f);
    CHECK("until it is time", std::fabs(end.time - 3.6f) < 0.1f);

    // A shell goes off where it hits.
    CHECK("shell", elevations(shell(), 50.0f, -1.6f, low, high));
    end = fly(shell(), from, leaves(v(1, 0, 0), low, 45.0f), yard);
    CHECK("at the first touch", end.bounces == 1 && std::fabs(end.at.x - 50.0f) < 1.0f && end.time < 2.0f);

    // The search: short of the place, so that the last bounce ends there.
    const float ways[] = {10, 15, 20, 25, 30, 35, 40};
    for (int i = 0; i < 7; ++i)
    {
        const Vec3 at = v(ways[i], 0, 0);
        ThrowSearch search = look(hand(30, 3.6f), from, at, 2.5f, yard);
        CHECK("he finds a way", search.found());
        CHECK("it ends there", gap(search.landing().at, at) <= 2.5f);
        CHECK("he does not throw at the sky", search.landing().top < 9.0f);
        CHECK("he throws softly what is close", ways[i] > 20 || search.share() < 0.9f);
        CHECK("and holds it back as long", std::fabs(search.held() - (search.share() < 1.0f ? search.share() : 0.0f)) < 0.001f);
        search = look(hand(25, 2.8f), from, at, 2.5f, yard);
        CHECK("bf2: he finds a way", search.found() && gap(search.landing().at, at) <= 2.5f && !search.landing().inAir);
        search = look(shell(), from, at, 2.5f, yard);
        CHECK("shell: there", search.found() && gap(search.landing().at, at) <= 2.5f && search.landing().top < 6.0f);
    }

    // Behind a wall as high as two men: over it.
    yard.box = true;
    yard.low = v(14, -1, -30);
    yard.high = v(14.4f, 3.5f, 30);
    ThrowSearch over = look(hand(25, 2.8f), from, v(22, 0, 0), 3.0f, yard);
    CHECK("over the wall", over.found() && over.landing().at.x > 14.4f);
    CHECK("not in the air", !over.landing().inAir);

    // One that cannot be dosed has only the hard throw: the flat arc or nothing, never one that goes off up there.
    Flight hard = hand(30, 3.6f);
    hard.builds = 0.0f;
    ThrowSearch only = look(hard, from, v(30, 0, 0), 3.0f, over.done() ? *new Yard : yard);
    CHECK("hard", only.found() && only.share() == 1.0f && !only.landing().inAir);

    ThrowSearch tower = look(shell(), from, v(22, 0, 0), 3.0f, yard);
    CHECK("no shell goes up a hundred metres to come down behind a wall", !tower.found());

    // Behind the corner of a high house, a wall across the street: off that wall.
    yard.low = v(8, -1, -30);
    yard.high = v(9, 30, 1.0f);
    struct Street
    {
        Yard house, wall;
        bool operator()(const Vec3& a, const Vec3& b, Surface& first)
        {
            Surface other;
            const bool one = house(a, b, first), two = wall(a, b, other);
            if (two && (!one || gap(a, other.at) < gap(a, first.at)))
                first = other;
            return one || two;
        }
    } street;
    street.house = yard;
    street.wall = yard;
    street.wall.low = v(-5, -1, 6);
    street.wall.high = v(60, 30, 7);
    ThrowSearch bank;
    bank.start(hand(25, 2.8f), from, v(14, 0, -2), 4.0f, 0.0f);
    int steps = 0;
    for (; steps < 300 && !bank.done(); ++steps)
        bank.step(1, street);
    CHECK("off the wall", bank.found() && gap(bank.landing().at, v(14, 0, -2)) <= 4.0f && bank.landing().bounces > 0);
    CHECK("he does not think for ever", steps < 80);

    // In a room without a way out: no.
    Yard shut;
    shut.box = true;
    shut.low = v(2, -1, -200);
    shut.high = v(3, 200, 200);
    ThrowSearch none = look(hand(25, 2.8f), from, v(20, 0, 0), 3.0f, shut);
    CHECK("no way", none.done() && !none.found());

    // Never at his own feet, whatever he wants.
    ThrowSearch near;
    near.start(hand(25, 2.8f), from, v(4, 0, 0), 3.0f, 9.0f);
    Yard open;
    for (int i = 0; i < 200 && !near.done(); ++i)
        near.step(1, open);
    CHECK("too close to himself", !near.found());

    // From where he stands now, the same way: the place it is aimed at stays, the angle follows.
    ThrowSearch moved = look(hand(30, 3.6f), from, v(25, 0, 0), 2.5f, open);
    Vec3 one = {0, 0, 0}, two = {0, 0, 0};
    CHECK("the way it leaves", moved.way(from, one) && moved.way(v(0.5f, 1.3f, 0.5f), two));
    CHECK("a unit vector", std::fabs(gap(one, v(0, 0, 0)) - 1.0f) < 0.001f);
    const Landing again = fly(hand(30, 3.6f), v(0.5f, 1.3f, 0.5f), v(two.x * 30 * moved.share(), two.y * 30 * moved.share(), two.z * 30 * moved.share()), open);
    CHECK("still there", gap(again.at, v(25, 0, 0)) < 4.0f);
    // A little harder than he meant: lower, and it ends there all the same.
    const float harder = moved.share() + 0.07f;
    CHECK("he sees how hard it is", moved.way(from, two, harder) && two.y < one.y);
    CHECK("and allows for it", gap(fly(hand(30, 3.6f), from, v(two.x * 30 * harder, two.y * 30 * harder, two.z * 30 * harder), open).at, v(25, 0, 0)) < 3.5f);
    CHECK("too soft to get there: as he meant", moved.way(from, two, 0.2f));

    // Rolling: on the flat it stops, and it does not go through a wall.
    Yard flat;
    end = fly(hand(12, 30.0f), v(0, 0.5f, 0), v(8, -1, 0), flat);
    CHECK("comes to rest", end.rests && end.at.x > 1.0f && end.at.x < 25.0f);
    flat.box = true;
    flat.low = v(3, -1, -5);
    flat.high = v(4, 5, 5);
    end = fly(hand(12, 30.0f), v(0, 0.5f, 0), v(8, -1, 0), flat);
    CHECK("on this side of the wall", end.at.x < 3.0f);

    // Sixty tick steps do not take a thousand looks.
    Yard count;
    fly(hand(30, 3.6f), from, leaves(v(1, 0, 0), 0.2f, 30.0f), count);
    CHECK("few looks", count.rays < 90);

    std::printf("throw_rules: %d checks, %d bad\n", all, bad);
    return bad ? 1 : 0;
}
