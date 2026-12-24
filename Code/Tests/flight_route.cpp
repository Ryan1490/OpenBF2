// The way of a drone, docs/command-assets.md: Game/Command/Route.h. No engine.
#include "../BF2/Game/Command/Route.h"
#include <algorithm>
#include <cstdio>

using namespace dice::hfe::command::route;

namespace {
int s_failed = 0;
void check(bool right, const std::string& what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what.c_str());
}
Place at(float x, float z) { Place one; one.x = x; one.z = z; return one; }
bool near(const Place& a, float x, float z, float loose = 0.01f) { return std::fabs(a.x - x) <= loose && std::fabs(a.z - z) <= loose; }
bool near(float a, float b, float loose = 0.01f) { return std::fabs(a - b) <= loose; }
}

int main()
{
    // An L: 300 metres to the east, then 400 to the north.
    const std::vector<Place> way = { at(100, 50), at(400, 50), at(400, 450) }, bend = legs(way, Once, 0.0f), ring = legs(way, Loop, 0.0f);
    check(near(lengthOf(bend), 700.0f) && near(lengthOf(legs(way, Back, 0.0f)), 700.0f) && near(lengthOf(ring), 1200.0f), "how long it is, and with the way home of a loop");
    check(near(after(bend, Once, 0).at, 100, 50) && near(after(bend, Once, 0).heading, 90.0f), "it begins at the first place, and looks to the east");
    check(near(after(bend, Once, 150).at, 250, 50) && near(after(bend, Once, 300).at, 400, 50), "along the first leg");
    check(near(after(bend, Once, 500).at, 400, 250) && near(after(bend, Once, 500).heading, 0.0f) && after(bend, Once, 500).moves, "around the corner, to the north");
    check(near(after(bend, Once, 9000).at, 400, 450) && !after(bend, Once, 9000).moves && near(after(bend, Once, 9000).heading, 0.0f), "it stays at the last place, and looks where it has gone");
    check(near(after(bend, Back, 700).at, 400, 450) && near(after(bend, Back, 900).at, 400, 250) && near(after(bend, Back, 900).heading, 180.0f), "or turns back there");
    check(near(after(bend, Back, 1250).at, 250, 50) && near(after(bend, Back, 1250).heading, 270.0f) && near(after(bend, Back, 1400).at, 100, 50), "back to where it began");
    check(near(after(bend, Back, 1400 + 150).at, 250, 50) && near(after(bend, Back, 1550).heading, 90.0f), "and out again");
    check(near(after(ring, Loop, 700).at, 400, 450) && near(after(ring, Loop, 950).at, 250, 250) && near(after(ring, Loop, 1200).at, 100, 50, 0.1f) && near(after(ring, Loop, 1350).at, 250, 50),
          "a loop goes home the short way, and around again");
    check(after(ring, Loop, 5.0e5f).moves && after(bend, Back, 5.0e5f).moves, "for as long as it has time");
    check(near(after(std::vector<Place>(1, at(7, 8)), Back, 50).at, 7, 8) && !after(std::vector<Place>(1, at(7, 8)), Back, 50).moves, "one place alone: it stays there");
    check(near(after({ at(5, 5), at(5, 5) }, Loop, 50).at, 5, 5) && near(after(std::vector<Place>(), Once, 50).at, 0, 0), "and nothing at all does no harm");

    // Nowhere does it jump.
    for (const float round : { 0.0f, kRound })
        for (const int end : { Once, Back, Loop })
        {
            const std::vector<Place> line = legs(way, end, round);
            Place last = after(line, end, 0).at;
            for (float metres = 1.0f; metres < 4000.0f; metres += 1.0f)
            {
                const Place now = after(line, end, metres).at;
                check(apart(last, now) <= 1.05f, "it never jumps, " + std::to_string(end) + " at " + std::to_string(metres));
                last = now;
            }
        }

    // Around the corners in a curve.
    const std::vector<Place> soft = legs(way, Once), softRing = legs(way, Loop);
    check(near(soft.front(), 100, 50) && near(soft.back(), 400, 450) && lengthOf(soft) < 700.0f && lengthOf(soft) > 660.0f, "it begins and ends where it did, and is a little shorter: " + std::to_string(lengthOf(soft)));
    float nearest = 1.0e9f, last = after(soft, Once, 0).heading, widest = 0.0f;
    for (float metres = 0.0f; metres < lengthOf(soft); metres += 1.0f)
    {
        const Stand now = after(soft, Once, metres);
        nearest = std::min(nearest, apart(now.at, at(400, 50)));
        widest = std::max(widest, std::fabs(std::remainder(now.heading - last, 360.0f)));
        last = now.heading;
    }
    check(nearest > 10.0f && nearest < 40.0f, "it cuts the corner, and not by much: " + std::to_string(nearest));
    check(widest < 16.0f && near(last, 0.0f, 1.0f), "and turns by and by: " + std::to_string(widest));
    check(near(softRing.front(), softRing.back().x, softRing.back().z) && apart(softRing.front(), at(100, 50)) < 80.0f, "a loop has no corner at all");
    for (const Place& one : legs({ at(0, 0), at(10, 0), at(10, 10), at(10, 10), at(0, 0) }, Loop))
        check(std::fabs(one.x) < 20.0f && std::fabs(one.z) < 20.0f, "short legs, and a place twice, do no harm");
    check(legs(std::vector<Place>(), Loop).empty() && legs({ at(1, 2) }, Loop).size() == 1 && legs({ at(1, 2), at(3, 4) }, Loop).size() == 3, "nor do two places, one or none");
    check(near(along(bend, at(250, 60)), 150.0f) && near(along(bend, at(390, 250)), 500.0f) && near(along(bend, at(0, 0)), 0.0f) && near(along(std::vector<Place>(), at(1, 1)), 0.0f), "how far along it somebody is");

    // What it has the time for.
    std::vector<Place> flown, never;
    split(bend, 500, flown, never);
    check(flown.size() == 3 && near(flown[2], 400, 250) && never.size() == 2 && near(never[0], 400, 250) && near(never[1], 400, 450), "500 of 700 metres: the rest it never comes to");
    split(bend, 700, flown, never);
    check(flown.size() == 3 && near(flown[2], 400, 450) && never.empty(), "all of it");
    split(ring, 5000, flown, never);
    check(flown.size() == 4 && near(flown[3], 100, 50) && never.empty(), "a loop closes");
    split(bend, 100, flown, never);
    check(flown.size() == 2 && near(flown[1], 200, 50) && never.size() == 3 && near(never[2], 400, 450), "not even the first corner");
    split(std::vector<Place>(), 100, flown, never);
    check(flown.empty() && never.empty(), "nothing of nothing");

    // Drawn by a hand that trembles.
    std::vector<Place> drawn;
    for (int i = 0; i <= 60; ++i)
        drawn.push_back(at(100.0f + 5.0f * i, 50.0f + (i % 2 ? 3.0f : -3.0f)));
    for (int i = 1; i <= 80; ++i)
        drawn.push_back(at(400.0f + (i % 3 ? 2.0f : -4.0f), 50.0f + 5.0f * i));
    const std::vector<Place> corners = plain(drawn);
    check(corners.size() == 3 && near(corners[0], 100, 47) && near(corners[1], 400, 50, 9.0f) && near(corners[2], 402, 450, 7.0f), "an L drawn by hand has three places: " + std::to_string(corners.size()));
    drawn.clear();
    for (int i = 0; i < 400; ++i)
        drawn.push_back(at(300.0f * std::cos(0.3f * i) + 2.0f * i, 300.0f * std::sin(0.3f * i)));
    check(plain(drawn).size() == kPlaces && near(plain(drawn).front(), drawn.front().x, drawn.front().z) && near(plain(drawn).back(), drawn.back().x, drawn.back().z),
          "a scribble has as many as the server takes, and keeps its ends");
    check(plain({ at(3, 3), at(3.2f, 3.1f) }).size() == 1 && plain(std::vector<Place>()).empty(), "a press without a way is one place");

    // As it is sent.
    std::vector<Place> read_;
    check(write(way) == "w100/50/400/50/400/450" && read(write(way), read_) && read_.size() == 3 && near(read_[2], 400, 450), "it comes back as it went");
    check(write({ at(-12.4f, 0.6f), at(-12.6f, -0.6f) }) == "w-12/1/-13/-1", "in whole metres");
    for (const char* const bad : { "", "w", "w1", "w1/2", "w1/2/3", "w1/2/3/", "w1/2/3/4/", "w1//3/4", "wa/b/c/d", "1/2/3/4", "w1/2/3/4x", "w1/2/99999/4", "w1/2 /3/4/", "w1.5/2/3/4" })
        check(!read(bad, read_) && read_.empty(), std::string("no way: ") + bad);
    std::string most = "w0/0", over;
    for (std::size_t i = 1; i < kPlaces; ++i)
        most += "/" + std::to_string(i) + "/0";
    over = most + "/99/0";
    check(read(most, read_) && read_.size() == kPlaces && !read(over, read_), "as many places as there may be, and not one more");
    check(endOf("once") == Once && endOf("back") == Back && endOf("loop") == Loop && endOf("still") == Still && endOf("") == Still, "what the dial says");

    if (s_failed == 0)
        std::printf("flight route: all checks passed\n");
    return s_failed ? 1 : 0;
}
