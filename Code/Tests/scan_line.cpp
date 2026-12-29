// [CHOSEN, not recovered] docs/command-assets.md, "The scan": where the line of a satellite is, and that everybody whom it goes over is found once for each time that it does.
// Without the engine and without files of the game.
#include "../BF2/Game/Command/ScanLine.h"

#include <cstdio>

using namespace dice::hfe::command::scan;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}
bool near(double a, double b) { return std::fabs(a - b) < 0.001; }

// How often somebody who stands there is found, by a server that measures so many times a second.
int found(const Line& line, double east, double north, double rate, double* first = nullptr)
{
    int times = 0;
    double before = -1.0;
    for (int i = 0; i / rate < line.takes + 1.0; ++i)
    {
        const double now = i / rate;
        if (passes(line, east, north, before, now))
        {
            if (!times && first)
                *first = now;
            ++times;
        }
        before = now;
    }
    return times;
}

void words()
{
    Way way = Strip;
    bool south = true;
    check(wayOf("pass", way) && way == Pass && wayOf("back", way) && way == Back && wayOf("strip", way) && way == Strip && !wayOf("sweep", way), "the ways");
    check(sideOf("east", south) && !south && sideOf("south", south) && south && !sideOf("north", south), "the two directions");
}

void whole()
{
    const Line line = lineOf(Pass, false, 2048.0, 11.0, 100.0, 300.0, 300.0, 50.0);
    double at = 0.0;
    bool returns = true;
    check(line.on && near(line.takes, 11.0) && isAt(line, 0.0, at, returns) && near(at, -1024.0) && !returns, "it sets out in the west");
    check(isAt(line, 5.5, at, returns) && near(at, 0.0) && isAt(line, 11.0, at, returns) && near(at, 1024.0), "and is in the east after the seconds of the game");
    check(!isAt(line, 11.1, at, returns) && !isAt(line, -0.1, at, returns), "then it is over");
    double first = 0.0;
    check(found(line, 0.0, 900.0, 10.0, &first) == 1 && first >= 5.5 && first < 5.61, "whom it goes over is found once, when it is there");
    check(found(line, -1024.0, 0.0, 10.0) == 1 && found(line, 1024.0, 0.0, 10.0) == 1, "at the edges as well");
    check(found(line, 1100.0, 0.0, 10.0) == 0, "not beside the level");
    for (double rate : { 3.0, 10.0, 30.0, 144.0 })
        for (double x = -1000.0; x <= 1000.0; x += 37.0)
            if (found(line, x, -x, rate) != 1)
                check(false, "once, however often the server measures");
}

void both()
{
    const Line line = lineOf(Back, false, 2048.0, 11.0, 100.0, 0.0, 0.0, 0.0);
    double at = 0.0;
    bool returns = false;
    check(near(line.takes, 22.0) && isAt(line, 11.0, at, returns) && near(at, 1024.0) && isAt(line, 16.5, at, returns) && near(at, 0.0) && returns, "there and back in twice the time");
    check(found(line, 512.0, 0.0, 10.0) == 2 && found(line, -512.0, 77.0, 10.0) == 2, "whoever is there is found on both ways");
}

void strips()
{
    const Line east = lineOf(Strip, false, 2048.0, 11.0, 100.0, 500.0, -200.0, 100.0), south = lineOf(Strip, true, 2048.0, 11.0, 100.0, 500.0, -200.0, 100.0);
    check(near(east.takes, 5.5) && found(east, 900.0, -290.0, 10.0) == 1 && found(east, 900.0, -310.0, 10.0) == 0, "a strip to the east: only what lies in it, and sooner");
    check(found(south, 590.0, 900.0, 10.0) == 1 && found(south, 610.0, 900.0, 10.0) == 0 && found(south, 410.0, -900.0, 10.0) == 1, "a strip to the south goes over the other way");
    double at = 0.0;
    bool returns = false;
    check(isAt(south, 0.0, at, returns) && near(at, 1024.0) && south.south && !east.south, "and sets out in the north");
}

void paces()
{
    check(near(lineOf(Pass, false, 2048.0, 11.0, 200.0, 0, 0, 0).takes, 5.5) && near(lineOf(Pass, false, 2048.0, 11.0, 50.0, 0, 0, 0).takes, 22.0), "twice as fast, half as fast");
    check(!lineOf(Pass, false, 0.0, 11.0, 100.0, 0, 0, 0).on && !lineOf(Pass, false, 2048.0, 11.0, 0.0, 0, 0, 0).on, "without a level or a pace there is none");
    const Line none;
    double at = 0.0;
    bool returns = false;
    check(!isAt(none, 1.0, at, returns) && !passes(none, 0.0, 0.0, -1.0, 1.0), "none is nowhere and finds nobody");
}

} // anonymous namespace

int main()
{
    words();
    whole();
    both();
    strips();
    paces();
    std::printf(s_failed ? "scan line: %d check(s) failed\n" : "scan line: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
