// [CHOSEN, not recovered] docs/smoke-volume.md. Smoke that fills the room it is in.
//   cl /EHsc /O2 /std:c++14 smoke_volume.cpp ..\BF2\Game\Smoke\SmokeVolume.cpp
#include "../BF2/Game/Smoke/SmokeVolume.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

using namespace dice::hfe;
using namespace dice::hfe::world::smoke;

static int s_failures = 0;
static void check(bool good, const std::string& what)
{
    if (!good) { ++s_failures; std::printf("FAILED: %s\n", what.c_str()); }
}

struct Place
{
    std::vector<Vec3> corners;
    void face(Vec3 a, Vec3 b, Vec3 c, Vec3 d)       // four corners, going round
    {
        const Vec3 all[6] = { a, b, c, a, c, d };
        corners.insert(corners.end(), all, all + 6);
    }
    // A wall along x at that z, from x0 to x1 and y0 to y1, with a hole in it: hx0 to hx1, hy0 to hy1.
    void wallX(float z, float x0, float x1, float y0, float y1, float hx0 = 0, float hx1 = 0, float hy0 = 0, float hy1 = 0)
    {
        if (!(hx1 > hx0)) { part(z, x0, x1, y0, y1); return; }
        part(z, x0, hx0, y0, y1); part(z, hx1, x1, y0, y1); part(z, hx0, hx1, y0, hy0); part(z, hx0, hx1, hy1, y1);
    }
    void part(float z, float x0, float x1, float y0, float y1) { if (x1 > x0 && y1 > y0) face({ x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z }); }
    void wallZ(float x, float z0, float z1, float y0, float y1) { face({ x, y0, z0 }, { x, y0, z1 }, { x, y1, z1 }, { x, y1, z0 }); }
    void floor(float y, float x0 = -40, float x1 = 40, float z0 = -40, float z1 = 40) { face({ x0, y, z0 }, { x1, y, z0 }, { x1, y, z1 }, { x0, y, z1 }); }
};
// Five by four metres and three high about the middle, walls of 10 cm: two faces. The door is in the wall at z 2.
static Place room(float hx0 = 0, float hx1 = 0, float hy0 = 0, float hy1 = 0, float turned = 0)
{
    Place p;
    for (int side = 0; side < 2; ++side)
    {
        const float o = side * 0.1f;
        p.wallX(2.0f + o, -2.5f - o, 2.5f + o, 0, 3 + o, hx0, hx1, hy0, hy1);
        p.wallX(-2.0f - o, -2.5f - o, 2.5f + o, 0, 3 + o);
        p.wallZ(2.5f + o, -2.0f - o, 2.0f + o, 0, 3 + o);
        p.wallZ(-2.5f - o, -2.0f - o, 2.0f + o, 0, 3 + o);
        p.floor(3.0f + o, -2.5f - o, 2.5f + o, -2.0f - o, 2.0f + o);
    }
    p.floor(0.0f);
    for (Vec3& c : p.corners)                       // askew to the cells
    {
        const float x = c.x * std::cos(turned) - c.z * std::sin(turned), z = c.x * std::sin(turned) + c.z * std::cos(turned);
        c.x = x + 0.07f; c.z = z + 0.03f; c.y += 0.04f;
    }
    return p;
}
static Vec3 turn(float x, float y, float z, float turned) { return { x * std::cos(turned) - z * std::sin(turned) + 0.07f, y + 0.04f, x * std::sin(turned) + z * std::cos(turned) + 0.03f }; }

static double s_slowest = 0;
static Volume fill(const Place& p, Vec3 from, float cubic, float heat = 0, float windX = 0)
{
    Making m; m.from = from; m.cubic = cubic; m.heat = heat; m.windX = windX;
    Volume v;
    const auto t = std::chrono::steady_clock::now();
    v.make(m, p.corners);
    s_slowest = (std::max)(s_slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
    return v;
}
static Moment whole(const Volume& v) { Moment m; m.front = v.frontAt(1.0f); return m; }
static float cubicOf(const Volume& v, const Moment& m)
{
    float sum = 0;
    for (int z = 0; z < kAcross; ++z) for (int y = 0; y < kHigh; ++y) for (int x = 0; x < kAcross; ++x)
        sum += v.thickAt({ v.low().x + (x + 0.5f) * kCell, v.low().y + (y + 0.5f) * kCell, v.low().z + (z + 0.5f) * kCell }, m);
    return sum * kCell * kCell * kCell;
}
static std::string number(float v) { char t[32]; std::sprintf(t, "%.2f", v); return t; }

int main()
{
    for (int k = 0; k < 4; ++k)                      // four ways that the room can stand
    {
        const float a = k * 0.29f;
        const std::string how = " (turned " + number(a) + ")";
        // A closed room: full to the corners, nothing outside, thicker than in the open.
        {
            const Volume v = fill(room(0, 0, 0, 0, a), turn(1, 0.05f, -1, a), 300);
            const Moment m = whole(v);
            check(v.thickAt(turn(0, 1.5f, 0, a), m) > 0.95f && v.thickAt(turn(-2.2f, 2.6f, 1.7f, a), m) > 0.8f && v.thickAt(turn(2.2f, 0.4f, 1.7f, a), m) > 0.8f, "a closed room is full" + how);
            check(v.full() > 1.9f, "and thicker: " + number(v.full()) + how);
            float out = 0;
            for (float s = -2.4f; s < 2.4f; s += 0.1f) for (float y = 0.2f; y < 2.9f; y += 0.1f)
                out = (std::max)(out, (std::max)(v.thickAt(turn(s, y, 2.35f, a), m), v.thickAt(turn(s, y, -2.35f, a), m)));
            check(out < 0.05f, "nothing of it behind the walls: " + number(out) + how);
            check(v.between(turn(-6, 1.5f, 3, a), turn(6, 1.5f, 3, a), m) < 0.05f, "who stands outside sees all along the wall" + how);
            check(v.between(turn(0, 1.5f, 5, a), turn(0, 1.5f, -5, a), m) > 4.0f, "and nobody sees through the room" + how);
        }
        // A door: the room fills first, then it comes out of the door, and not through the wall beside it.
        {
            const Volume v = fill(room(-0.5f, 0.5f, 0, 2.1f, a), turn(1.5f, 0.05f, -1, a), 280);        // sixty cubic metres, and it gathers there
            Moment early; early.front = v.frontAt(0.2f);
            const Moment m = whole(v);
            check(v.thickAt(turn(0, 1.0f, 3.2f, a), early) < 0.15f && v.thickAt(turn(1, 1, -0.5f, a), early) > 0.3f, "first the room: " + number(v.thickAt(turn(0, 1.0f, 3.2f, a), early)) + ", " + number(v.thickAt(turn(1, 1, -0.5f, a), early)) + how);
            check(v.thickAt(turn(0, 1.0f, 3.2f, a), m) > 0.8f, "then out of the door: " + number(v.thickAt(turn(0, 1.0f, 3.2f, a), m)) + how);
            check(v.thickAt(turn(-2.2f, 2.6f, -1.7f, a), m) > 0.7f, "the far corner as well" + how);
            check(v.thickAt(turn(0, 1.0f, -3.0f, a), m) < 0.05f, "nothing yet behind the house: " + number(v.thickAt(turn(0, 1.0f, -3.0f, a), m)) + how);
        }
        // A window of 80 cm lets it out, a chink of 15 cm where two walls do not meet does not.
        {
            const Volume v = fill(room(-0.4f, 0.4f, 1.0f, 1.8f, a), turn(0, 0.05f, 0, a), 280);
            check(v.thickAt(turn(0, 1.4f, 3.0f, a), whole(v)) > 0.5f, "out of a window" + how);
        }
    }
    {
        const Volume v = fill(room(0.0f, 0.15f, 1.0f, 1.15f), { 0, 0.1f, 0 }, 160);
        check(v.thickAt({ 0.1f, 1.1f, 3.0f }, whole(v)) < 0.05f, "a chink is no window");
    }
    // In the open: half a ball on the ground, as much of it as was asked for; cold is flat, hot is high.
    {
        Place p; p.floor(0.03f);
        const Volume v = fill(p, { 3.1f, 0.1f, -2.2f }, 1500), cold = fill(p, { 3.1f, 0.1f, -2.2f }, 1500, -1), hot = fill(p, { 3.1f, 0.1f, -2.2f }, 700, 1);
        const float all = cubicOf(v, whole(v));
        check(all > 1400 && all < 1600, "as much as was asked for: " + number(all));
        const float side = v.between({ 3.1f, 1, -2.2f }, { 30, 1, -2.2f }, whole(v)), up = v.between({ 3.1f, 1, -2.2f }, { 3.1f, 30, -2.2f }, whole(v)), skew = v.between({ 3.1f, 1, -2.2f }, { 20, 1, 14.7f }, whole(v));
        check(side > 7 && side < 12 && std::fabs(up + 1 - side) < 2.5f && std::fabs(skew - side) < 2.5f, "round, but for its heaps: " + number(side) + ", " + number(up) + " up, " + number(skew) + " across");
        const Moment c = whole(cold), h = whole(hot);
        check(cold.between({ 3.1f, 1, -2.2f }, { 30, 1, -2.2f }, c) > 1.8f * cold.between({ 3.1f, 1, -2.2f }, { 3.1f, 30, -2.2f }, c), "cold smoke is flat");
        check(hot.between({ 3.1f, 1, -2.2f }, { 3.1f, 30, -2.2f }, h) > 1.4f * hot.between({ 3.1f, 1, -2.2f }, { 30, 1, -2.2f }, h), "hot smoke is high");
        const Volume blown = fill(p, { 0, 0.1f, 0 }, 1500, 0, 10);
        check(blown.between({ 0, 1, 0 }, { 30, 1, 0 }, whole(blown)) > 1.4f * blown.between({ 0, 1, 0 }, { -30, 1, 0 }, whole(blown)), "the wind takes it along");
        float before = 0; bool grows = true;
        for (int i = 1; i <= 20; ++i) { const float f = v.frontAt(i / 20.0f); grows = grows && f >= before; before = f; }
        check(grows && v.frontAt(0) == 0 && std::fabs(before - v.reach()) < 1e-4f, "it grows and never shrinks");
    }
    // Under a ceiling hot smoke lies above, cold smoke below.
    {
        Place p; p.floor(0.03f); p.floor(4.0f); p.wallZ(-1.5f, -40, 40, 0, 4); p.wallZ(1.5f, -40, 40, 0, 4);
        const Volume hot = fill(p, { 0, 0.1f, 0 }, 300, 1), cold = fill(p, { 0, 0.1f, 0 }, 300, -1);      // ten metres of a passage of twelve square metres
        check(hot.thickAt({ 0, 3.6f, 5.0f }, whole(hot)) > 0.3f + hot.thickAt({ 0, 0.4f, 5.0f }, whole(hot)), "hot smoke goes along the ceiling");
        check(cold.thickAt({ 0, 0.4f, 5.0f }, whole(cold)) > 0.3f + cold.thickAt({ 0, 3.6f, 5.0f }, whole(cold)), "cold smoke along the floor");
    }
    // A guardhouse: walls to the height of the chest, open above them, and a roof that stands out by more than a metre. Heavy smoke fills it, falls out and runs along the ground; it does not lie on
    // the roof, as if it had come through. Hot smoke does go over it.
    {
        Place p; p.floor(0.03f);
        p.wallX(2.2f, -2.2f, 2.2f, 0, 1.2f); p.wallX(-2.2f, -2.2f, 2.2f, 0, 1.2f); p.wallZ(2.2f, -2.2f, 2.2f, 0, 1.2f); p.wallZ(-2.2f, -2.2f, 2.2f, 0, 1.2f);
        for (float y = 2.5f; y < 3.0f; y += 0.4f) p.floor(y, -3.5f, 3.5f, -3.5f, 3.5f);
        const float o = 3.5f;
        p.wallX(o, -o, o, 2.5f, 2.9f); p.wallX(-o, -o, o, 2.5f, 2.9f); p.wallZ(o, -o, o, 2.5f, 2.9f); p.wallZ(-o, -o, o, 2.5f, 2.9f);
        const Volume heavy = fill(p, { 0, 0.1f, 0 }, 400, -0.5f), hot = fill(p, { 0, 0.1f, 0 }, 400, 0.5f);
        const auto over = [](const Volume& v) { float sum = 0; int n = 0; for (float x = -3; x < 3.1f; x += 0.5f) for (float z = -3; z < 3.1f; z += 0.5f, ++n) sum += v.thickAt({ x, 3.4f, z }, whole(v)); return sum / n; };
        float about = 0; int places = 0;
        for (float angle = 0; angle < 6.2f; angle += 0.3f, ++places) about += heavy.thickAt({ 5.0f * std::cos(angle), 0.6f, 5.0f * std::sin(angle) }, whole(heavy));
        check(heavy.thickAt({ 1, 1.8f, 1 }, whole(heavy)) > 0.9f && about / places > 0.4f, "a guardhouse is full, and so is the ground about it: " + number(about / places));
        check(over(heavy) < 0.05f, "nothing lies on its roof: " + number(over(heavy)));
        check(over(hot) > 0.15f, "but hot smoke goes over it: " + number(over(hot)));
    }
    // Under the roof of a hangar there is as much of it as in the open, under a low ceiling less than half.
    {
        Place open; open.floor(0.03f);
        Place hangar = open; hangar.floor(9.0f);
        Place low = open; low.floor(2.6f);
        const auto wide = [](const Place& p) { const Volume v = fill(p, { 0, 0.1f, 0 }, 200, -0.5f); int n = 0; for (float x = -13; x < 13; x += 0.25f) for (float y = 0.2f; y < 9; y += 0.25f) for (float z = -13; z < 13; z += 0.25f) n += v.thickAt({ x, y, z }, whole(v)) > 0.5f; return n / 64.0f; };
        const float outside = wide(open), hall = wide(hangar), room = wide(low);
        check(std::fabs(hall - outside) < 0.03f * outside && room < 0.62f * outside && room > 0.25f * outside, "cubic metres that are thick, outside, in a hangar and in a low room: " + number(outside) + ", " + number(hall) + ", " + number(room));
    }
    // Stairs from a floor of 3 m down to the ground: cold smoke gets to the bottom.
    {
        Place p; p.floor(0.03f); p.floor(3.0f, -8, 0, -2, 2); p.wallX(2, -8, 8, 0, 6); p.wallX(-2, -8, 8, 0, 6); p.wallZ(-8, -2, 2, 0, 6);
        for (int s = 0; s < 12; ++s) { const float y = 3 - 0.25f * s, x = 0.3f * s; p.face({ x, y, -2 }, { x + 0.3f, y, -2 }, { x + 0.3f, y, 2 }, { x, y, 2 }); p.wallZ(x, -2, 2, y, y + 0.25f); }
        const Volume v = fill(p, { -3, 3.1f, 0 }, 260, -0.8f);
        check(v.thickAt({ 3.5f, 0.5f, 0 }, whole(v)) > 0.5f, "down the stairs: " + number(v.thickAt({ 3.5f, 0.5f, 0 }, whole(v))));
        check(v.thickAt({ -4, 1.5f, 0 }, whole(v)) < 0.05f, "and not through the floor");
    }
    // Holes, thinning out, and what one sees through.
    {
        Place p; p.floor(0.03f);
        const Volume v = fill(p, { 0, 0.1f, 0 }, 1500);
        Moment m = whole(v);
        const float through = v.between({ -20, 1, 0 }, { 20, 1, 0 }, m);
        const Hole blast = { { 0, 1, 0 }, { 0, 1, 0 }, 4, 1 }, shot = { { -20, 1, 0 }, { 20, 1, 0 }, 0.4f, 1 };
        m.holes = &blast; m.holeCount = 1;
        check(v.thickAt({ 0, 1, 0 }, m) < 0.01f && v.thickAt({ 0, 1, 5 }, m) > 0.9f && v.between({ -20, 1, 0 }, { 20, 1, 0 }, m) < through - 5, "an explosion clears a hole");
        m.holes = &shot;
        check(v.between({ -20, 1, 0 }, { 20, 1, 0 }, m) < 0.2f * through && v.between({ -20, 1, 3 }, { 20, 1, 3 }, m) > 0.8f * v.between({ -20, 1, 3 }, { 20, 1, 3 }, whole(v)), "a round leaves a way through, no wider than itself");
        m = whole(v); m.thick = 0.5f;
        check(std::fabs(v.between({ -20, 1, 0 }, { 20, 1, 0 }, m) - 0.5f * through) < 0.1f, "half as thick");
        check(std::fabs(leftOf(2.5f, 2.5f) - 0.05f) < 0.001f && leftOf(0, 2.5f) == 1.0f, "a twentieth");
    }
    // Two computers: the faces in another order, the place a centimetre apart.
    {
        Place p = room(-0.5f, 0.5f, 0, 2.1f, 0.4f), q;
        for (std::size_t i = p.corners.size(); i >= 3; i -= 3) q.corners.insert(q.corners.end(), p.corners.begin() + (i - 3), p.corners.begin() + i);
        const Volume a = fill(p, { 0.40f, 0.12f, 0.40f }, 160), b = fill(q, { 0.40f, 0.12f, 0.40f }, 160), c = fill(q, { 0.41f, 0.12f, 0.41f }, 160);
        check(a.texels() == b.texels() && a.reach() == b.reach(), "the same volume on two computers");
        check(a.texels() == c.texels(), "and a centimetre apart as well");
    }
    // The sky: all of it before the house, little of it in the far corner, more at the door.
    {
        const Volume v = fill(room(-0.5f, 0.5f, 0, 2.1f), { 1.5f, 0.1f, -1 }, 160);
        const auto sky = [&](float x, float y, float z) { return v.texels()[(static_cast<int>((x - v.low().x) / kCell) + static_cast<int>((y - v.low().y) / kCell) * kAcross + static_cast<int>((z - v.low().z) / kCell) * kAcross * kHigh) * 4 + 2]; };
        check(sky(0, 1, 3.5f) == 255 && sky(0, 1, 1.5f) > 120 && sky(-2, 2.5f, -1.5f) > 0 && sky(-2, 2.5f, -1.5f) < 60, "the sky comes in by the door: " + number(sky(0, 1, 1.5f)) + ", " + number(sky(-2, 2.5f, -1.5f)));
    }
    // Where all of it is.
    {
        Place p; p.floor(0.03f);
        const Volume v = fill(p, { 0, 0.1f, 0 }, 400);
        Vec3 low, high, lessLow, lessHigh;
        v.box(v.reach(), low, high);
        v.box(2.0f, lessLow, lessHigh);
        check(low.x < -5 && high.x > 5 && low.y > -0.3f && low.y < 0.3f && high.y > 7 && high.y < 12 && lessHigh.x < 5 && lessHigh.x > 1, "a box about it: " + number(low.x) + " to " + number(high.x) + ", up to " + number(high.y) + ", at first to " + number(lessHigh.x));
        bool within = true;
        for (float z = -13; z < 13; z += 0.5f)
            for (float y = 0.3f; y < 10; y += 0.5f)
                for (float x = -13; x < 13; x += 0.5f)
                    if (v.thickAt({ x, y, z }, whole(v)) > 0.01f && (x < low.x || x > high.x || y > high.y || z < low.z || z > high.z)) within = false;
        check(within, "with all of it inside");
        check(v.texels()[0] == 255 && v.texels()[1] == 0, "and nobody knows how far the corner is");
    }
    // The room of an effect: what a wall parts, and how much room there is beside it.
    for (const float a : { 0.0f, 0.29f, 0.58f, 1.2f })
    {
        const std::string how = " (turned " + number(a) + ")";
        Making making;
        making.from = turn(1.0f, 0.1f, -1.0f, a);
        making.cubic = 900.0f;
        making.room = true;
        Volume v;
        v.make(making, room(-0.5f, 0.5f, 0, 2.1f, a).corners);
        const Cells cells = v.cells();
        int through = 0, stopped = 0, ways = 0;
        for (float y = 0.4f; y < 2.8f; y += 0.4f)
            for (float s = -1.6f; s < 1.7f; s += 0.4f)
            {
                through += parted(cells, turn(s, y, 0.4f, a), turn(s + 0.1f, y, -0.6f, a)) ? 1 : 0;             // within the room
                stopped += parted(cells, turn(1.5f, y, s, a), turn(3.1f, y, s, a)) ? 1 : 0;                      // through its side
                ++ways;
            }
        check(through == 0 && stopped == ways, "nothing parts the room, its wall does: " + number(static_cast<float>(through)) + ", " + number(static_cast<float>(stopped)) + " of " + number(static_cast<float>(ways)) + how);
        check(!parted(cells, turn(0, 1, 1.2f, a), turn(0, 1, 3.2f, a)) && parted(cells, turn(1.5f, 1, 1.2f, a), turn(1.5f, 1, 3.2f, a)), "out by the door, not beside it" + how);
        float low[3], high[3];
        clearAbout(cells, turn(0, 1.2f, -0.2f, a), 9.0f, low, high);
        const float wide = low[0] + high[0], tall = low[1] + high[1];
        clearAbout(cells, turn(2.1f, 1.2f, -0.2f, a), 9.0f, low, high);
        const float beside = (std::min)((std::min)(low[0], high[0]), (std::min)(low[2], high[2]));
        check(wide > 2.2f && wide < 9.0f && tall > 1.5f && tall < 4.0f && beside < 0.9f, "how wide and high the room is, and that one side of it is near: " + number(wide) + ", " + number(tall) + ", " + number(beside) + how);
    }
    {
        Making making; making.from = Vec3{ 0, 0.1f, 0 }; making.cubic = 900.0f; making.room = true;
        Place p; p.floor(0.03f);
        Volume v; v.make(making, p.corners);
        const Cells cells = v.cells();
        bool any = false;
        for (float x = -13; x < 13; x += 0.7f) any = any || parted(cells, Vec3{ x, 2, 0 }, Vec3{ x + 0.6f, 2.2f, 0.3f });
        float low[3], high[3];
        clearAbout(cells, Vec3{ 0, 1, 0 }, 30.0f, low, high);
        check(!any && low[0] == 30.0f && high[0] == 30.0f && high[1] == 30.0f && low[2] == 30.0f && high[2] == 30.0f && low[1] < 1.3f, "in the open there is no wall, not even at the end of what is known; the ground is " + number(low[1]) + " m below");
        check(parted(cells, Vec3{ 0, 0.4f, 0 }, Vec3{ 0, -0.6f, 0 }), "but the ground is one");
    }
    // A wall that falls while the room is full: what is out stays as it was, and it streams through the hole.
    for (int k = 0; k < 2; ++k)
    {
        const float  a = k * 0.6f;
        const Place  shut = room(0, 0, 0, 0, a), open = room(-1.0f, 1.0f, 0, 2.2f, a);
        Making       making; making.from = turn(0, 0.1f, 0, a); making.cubic = 120.0f; making.heat = -0.6f;
        Volume       before, after;
        before.make(making, shut.corners);
        const Moment full = whole(before);
        after.make(making, open.corners, &before, full.front);
        const float  had = after.amountAt(full.front);
        Moment       now = full, later = full;
        now.front = after.frontWith(had);
        later.front = after.frontWith(after.amount());
        float worst = 0;
        for (float x = -2; x <= 2; x += 0.5f) for (float y = 0.3f; y < 2.8f; y += 0.5f) for (float z = -1.5f; z <= 1.5f; z += 0.5f)
            worst = (std::max)(worst, std::fabs(before.thickAt(turn(x, y, z, a), full) - after.thickAt(turn(x, y, z, a), now)));
        check(worst < 0.03f, "the smoke in the room is as it was when its wall falls: " + number(worst));
        check(before.thickAt(turn(0, 1, 3.5f, a), full) == 0 && after.thickAt(turn(0, 1, 3.5f, a), now) < 0.05f, "nothing is outside yet: " + number(after.thickAt(turn(0, 1, 3.5f, a), now)));
        check(later.front > now.front + 1.0f && after.thickAt(turn(0, 0.6f, 3.2f, a), later) > 0.3f, "and then it is: " + number(now.front) + " m, " + number(later.front) + " m, " + number(after.thickAt(turn(0, 0.6f, 3.2f, a), later)));
        check(after.thickAt(turn(0, 1, -3.5f, a), later) < 0.5f, "less of it behind the house: " + number(after.thickAt(turn(0, 1, -3.5f, a), later)));
        Volume same; same.make(making, shut.corners, &before, full.front);
        check(same.thickAt(turn(0, 1, 3.5f, a), full) == 0 && std::fabs(same.frontWith(same.amount()) - full.front) < 5.0f, "a wall that has not fallen still holds it");
        Volume again; again.make(making, open.corners, &before, full.front);
        check(again.texels() == after.texels(), "the same twice");
    }
    // Nothing around it, and where it cannot be.
    {
        Volume v; const Moment m; check(v.thickAt({ 0, 0, 0 }, m) == 0 && v.between({ 0, 0, 0 }, { 1, 1, 1 }, m) == 0 && v.frontAt(1) == 0, "none");
        const Volume air = fill(Place(), { 0, 50, 0 }, 900);
        check(air.thickAt({ 0, 50, 3 }, whole(air)) > 0.9f, "in the air, without a floor");
    }
    std::printf("slowest volume: %.1f ms\n%d failures\n", s_slowest, s_failures);
    return s_failures ? 1 : 0;
}
