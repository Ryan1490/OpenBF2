// docs/command-assets.md, "How it looks": the places where the enemy blinds somebody's side, on the map of the original game.
#include <cstdio>
#include <vector>

#include "../BF2/Menu/MapHoles.h"

using namespace dice::hfe::holes;

namespace {
int failures = 0;
void check(bool good, const char* what)
{
    if (!good)
    {
        std::printf("not so: %s\n", what);
        ++failures;
    }
}
bool near(double a, double b, double most = 0.01) { return std::fabs(a - b) <= most; }

void comesAndGoes()
{
    std::vector<Hole> all;
    const Told one = { 7, 100.0, -50.0, 80.0, 24 };
    look(all, { one }, 0.0);
    check(all.size() == 1 && near(all[0].x, 100.0) && near(all[0].z, -50.0) && near(all[0].radius, 80.0) && all[0].alpha < 0.01, "it is where it is from the first moment, and not to be seen yet");
    for (int i = 0; i < 6; ++i)
        look(all, { one }, 0.05);
    check(near(all[0].alpha, 0.5, 0.02) && near(all[0].x, 100.0), "it comes in place, in a moment");
    look(all, { one }, 5.0);
    check(near(all[0].alpha, 1.0) && all[0].left == 24, "then it is all there, also after a while in which nobody looked at the map");
    look(all, {}, 0.2);
    check(all.size() == 1 && all[0].alpha > 0.4 && all[0].alpha < 0.7, "it goes in a moment as well");
    look(all, {}, 0.5);
    check(all.empty(), "and is gone");
}

void glides()
{
    std::vector<Hole> all;
    look(all, { { 1, 0.0, 0.0, 60.0, 30 } }, 0.0);
    look(all, { { 1, 0.0, 0.0, 60.0, 30 } }, 1.0);
    double before = 0.0, most = 0.0;
    for (int i = 0; i < 60; ++i)                // the craft goes 10 metres between two words of the server
    {
        look(all, { { 1, 10.0, 0.0, 60.0, 30 } }, 1.0 / 60.0);
        most = (std::max)(most, all[0].x - before);
        check(all[0].x >= before && all[0].x <= 10.0, "never back, and never too far");
        before = all[0].x;
    }
    check(before > 9.0 && most < 1.2, "it goes along with its craft, without a jump");
    look(all, { { 2, 500.0, 500.0, 60.0, 30 } }, 0.02);
    check(all.size() == 2 && near(all[1].x, 500.0), "another one does not come from there");
}

void covers()
{
    std::vector<Hole> all;
    look(all, { { 1, 100.0, 100.0, 50.0, 30 } }, 0.0);
    check(!hides(all, 100.0, 100.0), "as long as it is not to be seen it hides nothing");
    look(all, { { 1, 100.0, 100.0, 50.0, 30 } }, 1.0);
    check(hides(all, 100.0, 100.0) && hides(all, 135.0, 135.0) && !hides(all, 136.0, 136.0) && !hides(all, 100.0, 151.0), "what stands in it, and nothing else");
}

struct Piece { double x, y, wide, high; Part part; float light; };

// The rows close up, stay in their circle and on the map, and cover all of it.
void drawn()
{
    const Box map = { 600.0, 20.0, 180.0, 180.0 };
    for (const double reach : { 6.0, 25.0, 60.0, 140.0 })
        for (const double x : { 690.0, 610.0, 560.0 })
        {
            std::vector<Piece> all;
            const double y = 100.0;
            rows(x, y, reach, map, 2.5, [&all](double left, double top, double wide, double high, Part part, float light) { all.push_back({ left, top, wide, high, part, light }); });
            double ground = 0.0;
            int streaks = 0;
            for (const Piece& one : all)
            {
                check(one.wide > 0.0 && one.high > 0.0 && one.x >= map.x - 0.001 && one.y >= map.y - 0.001 && one.x + one.wide <= map.x + map.wide + 0.001 && one.y + one.high <= map.y + map.high + 0.001, "on the map");
                const double far = (std::max)(std::hypot(one.x - x, one.y + 0.5 * one.high - y), std::hypot(one.x + one.wide - x, one.y + 0.5 * one.high - y));
                check(far <= reach + 0.8, "in its circle");
                check(one.light >= 0.0f && one.light <= 1.0f, "a light");
                ground += one.part == Ground ? one.wide * one.high : 0.0;
                streaks += one.part == Streak;
            }
            double all_ = 0.0;                  // the circle, as far as it is on the map
            for (double px = map.x + 0.25; px < map.x + map.wide; px += 0.5)
                for (double py = map.y + 0.25; py < map.y + map.high; py += 0.5)
                    all_ += std::hypot(px - x, py - y) < reach ? 0.25 : 0.0;
            check(near(ground, all_, 2.0 + 0.02 * all_), "all of it is dark");
            check(all_ < 60.0 || streaks > 3, "and lines jump in it");
            check(all.size() < 420, "without too many pieces");
        }
}

void ringed()
{
    const Box map = { 0.0, 0.0, 200.0, 200.0 };
    int all = 0, beside = 0;
    double long_ = 0.0;
    ring(100.0, 100.0, 50.0, map, [&](double x, double y, double wide, double angle) {
        ++all;
        long_ += wide;
        check(near(std::hypot(x - 100.0, y - 100.0), 50.0, 0.6), "on its edge");
        check(near(std::remainder(angle - std::atan2(y - 100.0, x - 100.0) - 1.5707963, 3.14159265), 0.0, 0.01), "along it");
    });
    check(all >= 24 && all <= 140 && long_ > 314.0 && long_ < 370.0, "closed, without great overlaps");
    ring(0.0, 100.0, 50.0, map, [&](double x, double, double, double) { ++beside; check(x >= 0.0, "nothing beside the map"); });
    check(beside > all / 3 && beside < 2 * all / 3 + 2, "half of it");
}
}

int main()
{
    comesAndGoes();
    glides();
    covers();
    drawn();
    ringed();
    if (!failures)
        std::printf("map_holes: all good\n");
    return failures ? 1 : 0;
}
