// docs/command-assets.md, "Drones": where a craft that flies along a way is between two news of the server, and what these say.
#include <cstdio>
#include <vector>

#include "../BF2/Game/Command/CommandLink.h"
#include "../BF2/Game/Command/ZoneMotion.h"

using namespace dice::hfe::command;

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

// A loop of 90 metres to either side, or a straight way of 300 metres and then nothing more; news in steps of two metres, twice in a second and never quite so.
struct Seen { double least = 1.0e9, most = 0.0, off = 0.0, after = 0.0; };
Seen flight(double fast, bool loop, bool says)
{
    motion::Track track;
    Seen seen;
    double next = 0.0, before[2] = { 0.0, 0.0 };
    unsigned int lot = 7u;
    const auto truth = [&](double time, double (&at)[2], double (&goes)[2]) {
        const double turn = fast * time / 90.0, way = std::min(fast * time, 300.0);
        at[0] = loop ? 90.0 * std::sin(turn) : way;
        at[1] = loop ? 90.0 * std::cos(turn) : 0.0;
        goes[0] = loop ? fast * std::cos(turn) : way < 300.0 ? fast : 0.0;
        goes[1] = loop ? -fast * std::sin(turn) : 0.0;
    };
    for (int picture = 0; picture < 6000; ++picture)
    {
        const double time = picture * 0.007;
        double at[2], goes[2], x = 0.0, z = 0.0;
        truth(time, at, goes);
        if (time >= next)
        {
            double told[2];
            for (int i = 0; i < 2; ++i)
            {
                told[i] = std::floor(at[i] / 2.0 + 0.5) * 2.0;
                goes[i] = std::floor(goes[i] * 2.0 + 0.5) / 2.0;
            }
            motion::news(track, told[0], told[1], says ? goes : 0, time);
            lot = lot * 1664525u + 1013904223u;
            next = time + 0.5 + (lot >> 8 & 0xFFu) / 255.0 * 0.05;
        }
        motion::where(track, time, x, z);
        if (time > 4.0)
        {
            const double step = std::hypot(x - before[0], z - before[1]) / 0.007;
            if (loop || time < 300.0 / fast - 0.5)
            {
                seen.least = std::min(seen.least, step);
                seen.most = std::max(seen.most, step);
            }
            seen.off = std::max(seen.off, std::hypot(x - at[0], z - at[1]));
            seen.after = std::hypot(x - at[0], z - at[1]);
        }
        before[0] = x;
        before[1] = z;
    }
    return seen;
}

void goesOn()
{
    for (const double fast : { 12.0, 22.0 })
    {
        const Seen loop = flight(fast, true, true), old = flight(fast, true, false), straight = flight(fast, false, true);
        std::printf("%2.0f m/s: loop %.1f to %.1f, %.1f m off; from a server that does not say how fast %.1f to %.1f, %.1f m off; to an end %.1f m off, %.2f m at last\n", fast, loop.least,
                    loop.most, loop.off, old.least, old.most, old.off, straight.off, straight.after);
        check(loop.least > 0.7 * fast && loop.most < 1.35 * fast, "along a loop it goes on evenly");
        check(loop.off < 6.0, "it is where the server has it");
        check(old.least > 0.6 * fast && old.most < 1.6 * fast && old.off < 12.0, "so it is about with a server that does not say how fast it goes");
        check(straight.off < 13.0 && straight.after < 1.5, "at the end of its way it stands, and has not gone past it for long");
    }
}

void anotherPlace()
{
    motion::Track track;
    double x = 0.0, z = 0.0;
    const double stands[2] = { 0.0, 0.0 };
    motion::news(track, 100.0, 50.0, stands, 10.0);
    motion::where(track, 10.0, x, z);
    check(x == 100.0 && z == 50.0, "the first news is where it is");
    motion::news(track, 600.0, -400.0, stands, 10.5);
    motion::where(track, 10.5, x, z);
    check(x == 600.0 && z == -400.0, "a place far away is another place, and no way");
    const double goes[2] = { 20.0, 0.0 };
    motion::news(track, 610.0, -400.0, goes, 11.0);
    motion::where(track, 60.0, x, z);
    check(x > 620.0 && x < 640.0, "without news it does not fly on for ever");
}

void told()
{
    State state, back;
    state.speaks = true;
    ZoneState one;
    one.id = 41;
    one.x = 120;
    one.z = -36;
    one.radius = 150;
    one.left = 20;
    one.effect = "look";
    one.mode = "sweep";
    one.flies = true;
    one.goesX = -155;
    one.goesZ = 80;
    state.zones.push_back(one);
    one.id = 42;
    one.other = true;
    one.flies = false;
    one.effect = "blind";
    one.left = 0;
    state.zones.push_back(one);
    check(read(write(state), back) && back.zones.size() == 2, "both zones are told");
    check(back.zones[0].flies && back.zones[0].goesX == -155 && back.zones[0].goesZ == 80, "how fast its own craft goes, and where to");
    check(back.zones[1].other && !back.zones[1].flies && back.zones[1].left == 0, "nothing of that is told of the enemy, nor how long it lasts");
}
} // namespace

int main()
{
    goesOn();
    anotherPlace();
    told();
    std::printf(failures ? "%d not as it should be\n" : "zone_motion: as it should be\n", failures);
    return failures != 0;
}
