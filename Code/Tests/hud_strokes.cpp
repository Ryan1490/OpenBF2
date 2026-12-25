// The rings, lines and courses of the HUD (Menu/HudExtended/HudStrokes.h): how much of the screen they cover, where, and that they stay finite.
#include "../BF2/Menu/HudExtended/HudStrokes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace dice::hfe::hud::extended;

namespace {

int s_wrong = 0;
void check(bool right, const char* what)
{
    if (!right)
    {
        ++s_wrong;
        std::printf("WRONG: %s\n", what);
    }
}

struct Sum
{
    double area = 0.0, left = 1.0e9, right = -1.0e9, top = 1.0e9, bottom = -1.0e9, x = 0.0, y = 0.0;
    int    patches = 0;
    bool   sound = true;
    Brush  brush()
    {
        return [this](const Patch& patch) {
            ++patches;
            for (int i = 0; i < 4; ++i)
            {
                sound = sound && std::isfinite(patch.at[i].x) && std::isfinite(patch.at[i].y) && patch.seen[i] >= 0.0 && patch.seen[i] <= 1.0 + 1.0e-9;
                if (patch.seen[i] <= 0.0)
                    continue;
                left = std::min(left, patch.at[i].x);
                right = std::max(right, patch.at[i].x);
                top = std::min(top, patch.at[i].y);
                bottom = std::max(bottom, patch.at[i].y);
            }
            const int three[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
            for (const int(&t)[3] : three)
            {
                const Dot &a = patch.at[t[0]], &b = patch.at[t[1]], &c = patch.at[t[2]];
                const double size = 0.5 * std::fabs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)), seen = (patch.seen[t[0]] + patch.seen[t[1]] + patch.seen[t[2]]) / 3.0;
                area += size * seen;
                x += size * seen * (a.x + b.x + c.x) / 3.0;
                y += size * seen * (a.y + b.y + c.y) / 3.0;
            }
        };
    }
};

bool near(double is, double wanted, double part) { return std::fabs(is - wanted) <= std::fabs(wanted) * part + 1.0e-9; }

const double kPi = 3.14159265358979323846;

void rings()
{
    RingLook look;
    look.middle = Dot{ 100.0, 50.0 };
    look.radius = 40.0;
    look.thickness = 6.0;
    look.pixel = 0.5;
    Sum whole;
    ring(look, 0.0, 1.0, whole.brush());
    const double area = kPi * (40.0 * 40.0 - 34.0 * 34.0);
    check(near(whole.area, area, 0.01), "a ring covers what it should");
    check(near(whole.right - whole.left, 80.0, 0.02) && near(whole.bottom - whole.top, 80.0, 0.02), "a ring is as wide as high");
    check(whole.patches < 400, "a ring takes few quads");

    Sum half;
    ring(look, 0.0, 0.5, half.brush());
    check(near(half.area, 0.5 * area, 0.02), "half of it is half of it");
    check(half.left > 99.0 && half.x / half.area > 110.0, "it fills clockwise from the top: the right half first");

    look.from = 90.0;
    look.to = -90.0;
    Sum back;
    ring(look, 0.0, 0.5, back.brush());
    check(near(back.area, 0.25 * area, 0.03) && back.y / back.area < 45.0 && back.x / back.area > 105.0, "from the right to the top, against the clock");

    look.from = 0.0;
    look.to = 360.0;
    look.parts = 8;
    look.gap = 9.0;
    Sum parts;
    ring(look, 0.0, 1.0, parts.brush());
    check(near(parts.area, area * (360.0 - 72.0) / 360.0, 0.02), "eight parts with gaps of nine degrees");
    Sum some;
    ring(look, 0.0, 0.25, some.brush());
    check(near(some.area, 0.25 * parts.area, 0.03), "a quarter of eight parts is two of them");

    look.parts = 1;
    look.thickness = 0.1;
    Sum thin;
    ring(look, 0.0, 1.0, thin.brush());
    check(near(thin.area, 2.0 * kPi * 39.95 * 0.1, 0.03), "a ring thinner than a pixel is a faint one");

    look.thickness = 0.0;
    Sum disc;
    look.thickness = 100.0;
    ring(look, 0.0, 1.0, disc.brush());
    check(near(disc.area, kPi * 1600.0, 0.01), "thicker than its radius: a disc");

    look.thickness = 6.0;
    look.wide = 2.0;
    Sum wide;
    ring(look, 0.0, 1.0, wide.brush());
    check(near(wide.right - wide.left, 40.0, 0.02) && near(wide.bottom - wide.top, 80.0, 0.02), "round where a unit is twice as wide as high");
    check(whole.sound && half.sound && back.sound && parts.sound && thin.sound && disc.sound && wide.sound, "no ring goes to infinity");

    Sum none;
    ring(look, 0.4, 0.4, none.brush());
    look.radius = 0.0;
    ring(look, 0.0, 1.0, none.brush());
    check(none.patches == 0, "nothing of nothing");
}

void lines()
{
    LineLook look;
    look.thickness = 3.0;
    look.pixel = 0.5;
    Sum one;
    line({ { 0.0, 0.0 }, { 100.0, 0.0 } }, look, one.brush());
    check(near(one.area, 300.0, 0.02), "a line covers its length and its thickness");
    Sum bent;
    line({ { 0.0, 0.0 }, { 100.0, 0.0 }, { 100.0, 50.0 } }, look, bent.brush());
    check(near(bent.area, 450.0, 0.03), "a bend adds nothing and leaves no hole");
    Sum twice;
    line({ { 0.0, 0.0 }, { 0.0, 0.0 }, { 100.0, 0.0 }, { 100.0, 0.0 } }, look, twice.brush());
    check(near(twice.area, one.area, 0.001), "a point on another one says nothing");
    Sum back;
    line({ { 0.0, 0.0 }, { 100.0, 0.0 }, { 0.0, 0.0 } }, look, back.brush());
    check(back.sound && back.right < 110.0, "back on itself: no spike");
    look.closed = true;
    Sum box;
    line({ { 0.0, 0.0 }, { 40.0, 0.0 }, { 40.0, 40.0 }, { 0.0, 40.0 } }, look, box.brush());
    check(near(box.area, 480.0, 0.03), "a closed line comes round");
    look.closed = false;
    look.arrow = 12.0;
    Sum arrow;
    line({ { 0.0, 0.0 }, { 100.0, 0.0 } }, look, arrow.brush());
    check(near(arrow.area, 88.0 * 3.0 + 0.5 * 12.0 * 10.8, 0.05) && arrow.right <= 100.01, "a head at its end, and not beyond it");
    look.arrow = 0.0;
    look.thickness = 0.1;
    Sum thin;
    line({ { 0.0, 0.0 }, { 100.0, 0.0 } }, look, thin.brush());
    check(near(thin.area, 10.0, 0.02), "thinner than a pixel: fainter");
    Sum none;
    line({ { 5.0, 5.0 } }, look, none.brush());
    line({}, look, none.brush());
    check(none.patches == 0, "one point is no line");
    check(one.sound && bent.sound && twice.sound && box.sound && arrow.sound && thin.sound, "no line goes to infinity");
}

void courses()
{
    Course           course;
    std::vector<Dot> at;
    course.set(2.0, 41);
    for (int i = 0; i <= 200; ++i)
        course.read(i * 0.01, i * 0.01);
    course.points(2.0, at);
    check(at.size() >= 40 && at.size() <= 43, "a reading each twentieth of a second");
    check(at.front().x < 0.06 && std::fabs(at.back().x - 1.0) < 1.0e-9 && std::fabs(at.back().y - 2.0) < 1.0e-9, "from the oldest to the newest");
    bool rises = true;
    for (size_t i = 1; i < at.size(); ++i)
        rises = rises && at[i].x >= at[i - 1].x && at[i].y >= at[i - 1].y;
    check(rises, "in their order");
    course.read(5.0, 100.0);
    course.points(100.0, at);
    check(at.size() == 2 && at.front().y == 5.0, "after a long pause it begins anew");
    course.read(1.0, 3.0);
    course.points(3.0, at);
    check(at.size() == 2 && at.back().y == 1.0, "and after a new round");
}

} // anonymous namespace

void panels()
{
    // A sheet with round corners: as large as it should be, within its place, and soft at its edge.
    {
        bool inside = true, right = true, large = true;
        for (const double radius : { 0.0, 6.0, 25.0, 400.0 })
        {
            double surface = 0.0;
            panel(Dot{ 10.0, 20.0 }, Dot{ 110.0, 70.0 }, radius, 1.25, 0.5, [&](const Patch& patch) {
                double area = 0.0, seen = 0.0;
                for (int c = 0; c < 4; ++c)
                {
                    const Dot &a = patch.at[c], &b = patch.at[(c + 1) % 4];
                    area += 0.5 * (a.x * b.y - b.x * a.y) * 1.25;
                    seen += 0.25 * patch.seen[c];
                    inside = inside && a.x > 9.0 && a.x < 111.0 && a.y > 19.0 && a.y < 71.0;
                }
                right = right && area > -1.0e-6;
                surface += area * seen;
            });
            const double r = std::min(radius, 25.0);
            large = large && std::fabs(surface - (125.0 * 50.0 - (4.0 - 3.14159265358979) * r * r)) < 40.0;
        }
        check(large, "a sheet with round corners covers what it should");
        check(inside && right, "it stays in its place, and none of its pieces is turned over");
        std::vector<Dot> way = { { 0.0, 0.0 }, { 10.0, 0.0 }, { 10.0, 10.0 } };
        firstOf(way, 0.75, 1.0);
        check(way.size() == 3 && std::fabs(way.back().y - 5.0) < 1.0e-9, "three quarters of a line");
        firstOf(way, 0.0, 1.0);
        check(way.empty(), "nothing of it");
    }
}

int main()
{
    rings();
    lines();
    courses();
    panels();
    std::printf(s_wrong ? "hud strokes: %d wrong\n" : "hud strokes: all right\n", s_wrong);
    return s_wrong != 0;
}
