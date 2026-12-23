// [CHOSEN, not recovered] docs/weather.md. The weather of a match without the engine: always the same for the same seed, no
// jumps, the server's state on a client, the climate file that is shipped.
#include "../BF2/Game/Weather/WeatherFile.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

using namespace dice::hfe::weather;

namespace {

int s_failed = 0;

#define CHECK(what) do { if (!(what)) { std::printf("FAILED line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)

Climate wet()
{
    Kinds kinds;
    File file;
    file.read("climate wet\nclear 2\novercast 2\nrain 2\nstorm 2\nhold 0.5 1\nfrom 90\nmap Some_Map wet\n", kinds);
    Climate climate;
    CHECK(file.climateOf("some_map", climate));
    return climate;
}

float largest(const Levels& a, const Levels& b)
{
    float most = std::fabs(a.cloud - b.cloud);
    most = std::max(most, std::fabs(a.rain - b.rain));
    most = std::max(most, std::fabs(a.snow - b.snow));
    most = std::max(most, std::fabs(a.storm - b.storm));
    most = std::max(most, std::fabs(a.fog - b.fog));
    most = std::max(most, std::fabs(a.sand - b.sand));
    most = std::max(most, std::fabs(a.lightning - b.lightning) / 4.0f);
    return std::max(most, std::fabs(a.wind - b.wind) / 14.0f);
}

void sameForAll()
{
    Weather a, b, c;
    a.begin(Dynamic, Clear, wet(), 4711);
    b.begin(Dynamic, Clear, wet(), 4711);
    c.begin(Dynamic, Clear, wet(), 4712);
    // Frames of any length: 144 and 30 a second, and one of a server that stood still.
    for (int i = 0; i < 144 * 1800; ++i)
        a.advance(1.0 / 144.0);
    for (int i = 0; i < 30 * 1790; ++i)
        b.advance(1.0 / 30.0);
    b.advance(10.0);
    CHECK(std::fabs(a.now() - b.now()) < 0.01);
    State one = a.state(), two = b.state();
    // The two sums of seconds may end on either side of one tick.
    while (one.clock < two.clock) { a.advance(0.05); one = a.state(); }
    while (two.clock < one.clock) { b.advance(0.05); two = b.state(); }
    CHECK(one == two);
    CHECK(one.orders > 10);
    for (int i = 0; i < 1800; ++i)
        c.advance(1.0);
    CHECK(!(c.state() == one));

    std::vector<Strike> first, second;
    Weather storm, other;
    storm.begin(Fixed, Storm, Climate(), 5);
    other.begin(Fixed, Storm, Climate(), 5);
    double last = storm.now();
    for (int i = 0; i < 36000; ++i)
    {
        storm.advance(1.0 / 60.0);
        storm.strikes(last, storm.now(), first);
        last = storm.now();
    }
    last = other.now();
    for (int i = 0; i < 2400; ++i)
    {
        other.advance(0.25);
        other.strikes(last, other.now(), second);
        last = other.now();
    }
    CHECK(first.size() == second.size() && first.size() > 15 && first.size() < 60);      // three and a half a minute
    for (size_t i = 0; i < std::min(first.size(), second.size()); ++i)
    {
        CHECK(first[i].number == second[i].number && first[i].x == second[i].x);
        CHECK(first[i].x * first[i].x + first[i].z * first[i].z <= 1.0001f);
    }
}

void original()
{
    Weather weather;
    weather.begin(Original, Storm, wet(), 1);
    weather.advance(1000.0);
    CHECK(!weather.active() && weather.state().clock == 0 && largest(weather.levels(), Levels()) == 0.0f);
    // A map that nobody described keeps its own.
    weather.begin(Dynamic, Clear, Climate(), 1);
    weather.advance(4000.0);
    CHECK(!weather.active() && largest(weather.levels(), Levels()) == 0.0f);

    // A storm that was called over the map's own weather, and sent away again: nothing of it stays.
    weather.begin(Original, Clear, Climate(), 1);
    weather.call(Storm, 60.0f);
    weather.advance(60.0);
    CHECK(weather.active() && weather.levels().storm == 1.0f && weather.wet() > 0.0f);
    weather.advance(60.0);
    CHECK(weather.wet() == 1.0f);
    weather.release(60.0f);
    weather.advance(61.0);
    CHECK(weather.active() && weather.levels().rain == 0.0f && weather.levels().cloud == 0.0f && weather.wet() > 0.3f);
    weather.advance(900.0);
    CHECK(!weather.active() && weather.wet() == 0.0f && weather.cover() == 0.0f);
}

void noJumps()
{
    Kinds kinds;
    File file;
    file.read("climate all\nclear 1\ncloudy 1\novercast 1\nlightRain 1\nrain 1\nstorm 1\nlightSnow 1\nsnow 1\nblizzard 1\nfog 1\nsandstorm 1\n"
              "hold 0.2 0.5\n", kinds);
    Climate climate;
    CHECK(file.climateNamed("ALL", climate));
    Weather weather;
    weather.begin(Dynamic, Clear, climate, 99);
    weather.setChangeTime(60.0f);
    Levels last = weather.levels();
    float lastWet = weather.wet(), lastCover = weather.cover(), worst = 0.0f, worstGround = 0.0f, rainWithoutCloud = 0.0f;
    float lastSpeed = 0.0f, lastFrom = 0.0f, worstWind = 0.0f, worstTurn = 0.0f;
    weather.windAt(weather.now(), lastSpeed, lastFrom);
    std::set<int> seen;
    std::srand(3);
    const float places[][2] = { { 0.0f, 0.0f }, { -60.0f, 20.0f }, { 8.0f, 9.0f } };
    Levels lastThere[3];
    Layer lastLayer[3];
    float worstThere = 0.0f, worstLayer = 0.0f;
    for (int i = 0; i < 60 * 3600; ++i)
    {
        weather.advance(1.0 / 60.0);
        // Orders in the middle of a change, and clients of the original game that come and go.
        if (i % 1500 == 700)
            weather.call(static_cast<Kind>(std::rand() % KindCount), 60.0f);
        if (i % 6000 == 3000)
            weather.release(kUsual);
        if (i % 9000 == 100)
            weather.setLimited((i / 9000) % 2 == 0);
        // The limit may leap only where it takes nothing away, neither far away nor of the clouds. An order in the middle of a change
        // starts from what the middle of the map has: far away that is a step, and not the limit's.
        const bool order = i % 1500 == 700 || i % 6000 == 3000;
        for (int k = 0; k < 3; ++k)
        {
            Levels there = weather.levelsAt(places[k][0], places[k][1]);
            if (k == 1)
                there.sand = 0.0f;                                  // its wall runs past there in two frames
            const Layer layer = weather.layerAt(places[k][0], places[k][1]);
            if (i > 0 && !order)
            {
                worstThere = std::max(worstThere, largest(there, lastThere[k]));
                worstLayer = std::max(worstLayer, std::max(std::fabs(layer.base - lastLayer[k].base), std::fabs(layer.deep - lastLayer[k].deep)));
            }
            lastThere[k] = there;
            lastLayer[k] = layer;
        }
        const Levels here = weather.levels();
        worst = std::max(worst, largest(here, last));
        worstGround = std::max(worstGround, std::max(std::fabs(weather.wet() - lastWet), std::fabs(weather.cover() - lastCover)));
        rainWithoutCloud = std::max(rainWithoutCloud, std::max(here.rain, here.snow) - here.cloud);
        float speed = 0.0f, from = 0.0f;
        weather.windAt(weather.now(), speed, from);
        worstWind = std::max(worstWind, std::fabs(speed - lastSpeed));
        float turn = std::fabs(from - lastFrom);
        turn = std::min(turn, 360.0f - turn);
        if (speed > 0.05f && lastSpeed > 0.05f)
            worstTurn = std::max(worstTurn, turn);
        lastSpeed = speed;
        lastFrom = from;
        last = here;
        lastWet = weather.wet();
        lastCover = weather.cover();
        seen.insert(weather.state().kind);
        CHECK(here.cloud >= 0.0f && here.cloud <= 1.0f && here.rain >= 0.0f && here.rain <= 1.0f);
    }
    std::printf("  each frame at most: levels %.4f, ground %.4f, wind %.3f m/s, direction %.2f degrees; rain without clouds %.2f; %d kinds\n",
                worst, worstGround, worstWind, worstTurn, rainWithoutCloud, static_cast<int>(seen.size()));
    std::printf("  elsewhere: levels %.4f, clouds %.1f m\n", worstThere, worstLayer);
    // A change of a minute goes over one place in 40 seconds, its shortest part 40 % of them with 1.5 times the mean speed; on top of
    // that the limit for a client of the original game, which comes and goes in half a minute.
    CHECK(worst < 0.003f && worstThere < 0.003f);
    CHECK(worstLayer < 20.0f);
    CHECK(worstGround < 0.01f);
    CHECK(worstWind < 0.1f);
    CHECK(worstTurn < 1.0f);
    CHECK(rainWithoutCloud < 0.25f);
    CHECK(seen.size() == KindCount);
}

void changeOrder()
{
    // The wind and the clouds first, then the rain; the rain ends before they go.
    Weather weather;
    weather.begin(Original, Clear, Climate(), 7);
    weather.call(Storm, 100.0f);
    CHECK(weather.state().last == Clear && weather.state().kind == Storm);
    weather.advance(42.0);
    CHECK(weather.levels().cloud > 0.4f && weather.levels().wind > 5.0f && weather.levels().rain == 0.0f);
    // It comes from one side, and the ground there is wet first.
    const float angle = weather.state().after.from * 3.14159265f / 180.0f, x = std::sin(angle), z = std::cos(angle);
    CHECK(weather.levelsAt(x, z).cloud > weather.levels().cloud + 0.1f && weather.levels().cloud > weather.levelsAt(-x, -z).cloud + 0.1f);
    CHECK(weather.levelsAt(20.0f * x, 20.0f * z).rain > 0.1f && weather.levelsAt(-20.0f * x, -20.0f * z).cloud < 0.1f);
    weather.advance(13.0);
    CHECK(weather.fallenAt(20.0f * x, 20.0f * z) == 1.0f && weather.fallenAt(-20.0f * x, -20.0f * z) == 0.0f);
    CHECK(weather.fallenAt(x, z) > weather.fallenAt(-x, -z) && weather.wet() > weather.state().wetBefore);
    weather.advance(45.0);
    CHECK(weather.levels().rain == 1.0f && weather.levels().storm == 1.0f && weather.change() == 1.0f);
    CHECK(largest(weather.levelsAt(99.0f * x, 99.0f * z), weather.levelsAt(-99.0f * x, -99.0f * z)) == 0.0f);
    CHECK(weather.fallenAt(-99.0f * x, -99.0f * z) == 1.0f);
    // The first sight of a change: nothing in the sky jumps.
    weather.call(Rain, 100.0f);
    CHECK(largest(weather.levelsAt(99.0f * x, 99.0f * z), weather.levels()) == 0.0f);
    weather.call(Storm, 1.0f);
    weather.advance(2.0);
    weather.call(Clear, 100.0f);
    weather.advance(60.0);
    CHECK(weather.levels().rain == 0.0f && weather.levels().cloud > 0.2f);

    // One to three minutes unless it was said.
    for (unsigned seed = 0; seed < 200; ++seed)
    {
        Weather one;
        one.begin(Original, Clear, Climate(), seed);
        one.call(Rain, kUsual);
        CHECK(one.state().lasts >= 600 && one.state().lasts <= 1800);
        one.setChangeTime(30.0f);
        one.call(Clear, kUsual);
        CHECK(one.state().lasts == 300);
    }

    // At once is at once, for who tries a map: the sky, the wind and the ground, as if the match had begun with it.
    Weather begun, now;
    begun.begin(Fixed, Blizzard, Climate(), 7);
    now.begin(Original, Clear, Climate(), 7);
    now.advance(5.0);
    now.call(Blizzard, 0.0f);
    CHECK(now.change() == 1.0f && now.levels().snow == begun.levels().snow && now.levels().cloud == begun.levels().cloud);
    CHECK(now.cover() == begun.cover() && now.cover() > 0.9f && now.wet() == 0.0f && now.levels().wind == begun.levels().wind);
    CHECK(now.levelsAt(90.0f, 90.0f).snow == now.levels().snow && now.called());
    now.advance(3.0);
    CHECK(now.cover() > 0.9f && now.levels().snow == begun.levels().snow);
    now.call(Storm, 0.0f);
    CHECK(now.cover() == 0.0f && now.wet() == 1.0f && now.levels().rain == 1.0f && now.levels().snow == 0.0f);
    now.release(0.0f);
    now.advance(0.2);
    CHECK(!now.active());
}

// What a map paints its weather with comes with it, mixes with what was there, and is the same on a client.
void colours()
{
    Kinds kinds;
    Kind kind = Clear;
    Levels red = kinds.levelsOf(Rain), blue = kinds.levelsOf(Snow);
    std::string trouble;
    CHECK(setPart(red, "hazeColor", "1/0/0", trouble) && setPart(red, "brightness", "0.5", trouble) && setPart(blue, "hazeColor", "0/0/1", trouble));
    CHECK(kinds.set("rain", red, kind) && kind == Rain && kinds.set("snow", blue, kind) && kind == Snow);
    Weather weather;
    weather.setKinds(kinds);
    weather.begin(Fixed, Rain, Climate(), 5);
    CHECK(partOf(weather.levels(), "hazeColor") == "1/0/0" && weather.levels().brightness == 0.5f && partOf(weather.levels(), "cloudColor") == "none");
    weather.call(Snow, 10.0f);
    float last = 1.0f;
    for (int i = 0; i < 110; ++i)
    {
        weather.advance(0.1);
        const Paint& haze = weather.levels().paints[OfHaze];
        CHECK(std::fabs(haze.share - 1.0f) < 0.0001f && std::fabs(haze.color[0] + haze.color[2] - 1.0f) < 0.0001f && haze.color[1] == 0.0f);
        CHECK(haze.color[0] <= last && haze.color[0] > last - 0.05f);
        last = haze.color[0];
        // The state as a client gets it, to the last bit, in the middle of a change that comes in the middle of another.
        if (i == 50)
            weather.call(Rain, 10.0f);
        if (i == 60)
            weather.call(Snow, 4.0f);
        State told;
        const std::vector<unsigned char> bytes = pack(weather.state(), weather.kinds());
        CHECK(unpack(&bytes[0], bytes.size(), weather.kinds(), told) && told == weather.state());
        last = i == 50 ? 1.0f : last;
        if (i == 50)
            break;
    }
    weather.advance(4.0);
    weather.call(Snow, 4.0f);
    State told;
    std::vector<unsigned char> bytes = pack(weather.state(), weather.kinds());
    CHECK(unpack(&bytes[0], bytes.size(), weather.kinds(), told) && told == weather.state());
    weather.advance(5.0);
    CHECK(partOf(weather.levels(), "hazeColor") == "0/0/1" && weather.levels().brightness == 1.0f);
    // A clear sky has no colour of its own: the blue goes without turning into another.
    weather.call(Clear, 10.0f);
    weather.advance(5.0);
    CHECK(weather.levels().paints[OfHaze].share > 0.1f && weather.levels().paints[OfHaze].share < 0.9f && weather.levels().paints[OfHaze].color[2] == 1.0f);
    weather.advance(6.0);
    CHECK(partOf(weather.levels(), "hazeColor") == "none");
    // No light at all, or too much of it, is nothing that a server says.
    const size_t brightness = 4 + 2 * 4 + 4 * 4 + 9 * 4 + 1;
    for (const int wrong : { 0, 24, 201, 255 })
    {
        bytes[brightness] = static_cast<unsigned char>(wrong);
        CHECK(!unpack(&bytes[0], bytes.size(), weather.kinds(), told));
    }
    bytes[brightness] = 100;
    CHECK(unpack(&bytes[0], bytes.size(), weather.kinds(), told));

    // The map is changed while it is played: its storm gets other levels. The wind keeps its way unless the map says where it comes from.
    Weather one;
    one.begin(Fixed, Storm, Climate(), 9);
    one.advance(20.0);
    const float from = one.state().after.from;
    Kinds more;
    Levels less = more.levelsOf(Storm);
    less.rain = 0.2f;
    CHECK(more.set("before", Levels(), kind) && more.set("storm", less, kind) && kind == Storm);
    one.setKinds(more);
    one.again(Fixed, Storm, Storm, 2.0f);
    CHECK(one.levels().rain == 1.0f);
    one.advance(2.1);
    CHECK(one.levels().rain == 0.2f && one.levels().storm == 1.0f && one.state().after.from == from && one.state().kind == Storm && !one.called());
    Climate west;
    west.from = 270.0f;
    one.setClimate(west);
    one.again(Fixed, Storm, Storm, 1.0f);
    CHECK(one.state().after.from == 270.0f);
    Weather other;
    other.begin(Fixed, Rain, west, 9);
    CHECK(other.state().after.from == 270.0f);
    // Nothing is there: nothing comes.
    Weather none;
    none.begin(Original, Clear, Climate(), 9);
    none.again(Original, Clear, Clear, 1.0f);
    CHECK(!none.active());
    // A map without a climate gets one while it is played: its weather begins, and changes from then on.
    Weather late;
    late.begin(Dynamic, Clear, Climate(), 9);
    late.advance(30.0);
    CHECK(!late.active());
    Climate wet;
    wet.weight[Rain] = 1.0f;
    wet.holdLow = wet.holdHigh = 60.0f;
    late.setClimate(wet);
    late.again(Dynamic, Clear, Clear, 2.0f);
    CHECK(late.active());
    for (int i = 0; i < 600 && late.state().kind != Rain; ++i)
        late.advance(1.0);
    CHECK(late.state().kind == Rain);
}

void sight()
{
    const Kinds& kinds = ownKinds();
    CHECK(sightIn(Levels()) == 0.0f && sightIn(kinds.levelsOf(Overcast)) == 0.0f);
    // What a client of the original game is spared must not hide anybody from the others.
    CHECK(sightIn(kinds.levelsOf(LightRain)) == 0.0f && sightIn(kinds.levelsOf(LightSnow)) > 4000.0f);
    CHECK(sightIn(kinds.levelsOf(Rain)) > 1500.0f && sightIn(kinds.levelsOf(Storm)) > 500.0f && sightIn(kinds.levelsOf(Storm)) < 700.0f);
    // The mist lies on the ground: a man in it, one on a roof, a helicopter, a plane. Who flies can still fly.
    const Levels fog = kinds.levelsOf(Fog), sand = kinds.levelsOf(Sandstorm);
    CHECK(sightIn(kinds.levelsOf(Blizzard)) < 250.0f && sightIn(fog) > 700.0f && sightIn(sand) == 0.0f);
    CHECK(sightAt(fog, 1.7f) < 110.0f && sightAt(fog, 1.7f) > 95.0f && sightAt(sand, 1.7f) < 65.0f && sightAt(sand, 1.7f) > 55.0f);
    CHECK(sightAt(fog, -5.0f) < 0.9f * sightAt(fog, 1.7f) && sightAt(fog, 15.0f) > 1.3f * sightAt(fog, 1.7f));
    CHECK(sightAt(fog, 40.0f) > 230.0f && sightAt(fog, 400.0f) > 550.0f && sightAt(fog, 400.0f) < sightIn(fog));
    CHECK(sightAt(fog, -50.0f) == sightAt(fog, -12.0f));
    CHECK(mistIn(kinds.levelsOf(Rain)).lost == 0.0f && sightAt(kinds.levelsOf(Rain), 0.0f) == sightIn(kinds.levelsOf(Rain)));
    // Along the ground, up out of it, and back again: the sum of small steps.
    const Mist mist = mistIn(fog);
    const float ways[][3] = { { 1.7f, 1.7f, 80.0f }, { 1.7f, 40.0f, 120.0f }, { 60.0f, 0.0f, 90.0f }, { -4.0f, 12.0f, 50.0f } };
    for (const float* way : ways)
    {
        double sum = 0.0;
        for (int i = 0; i < 2000; ++i)
            sum += mist.lost * std::exp(-(way[0] + (way[1] - way[0]) * (i + 0.5) / 2000.0) / mist.high) * way[2] / 2000.0;
        CHECK(std::fabs(mistOver(mist, way[0], way[1], way[2]) - sum) < 0.01 * sum + 0.0001);
    }
}

// A storm of sand comes as a wall: clear air on this side of it, nothing to be seen on the other.
void wallOfSand()
{
    for (int leaves = 0; leaves < 2; ++leaves)
        for (float degrees = 0.0f; degrees < 360.0f; degrees += 40.0f)
        {
            Climate climate;
            climate.from = degrees;
            Weather weather;
            weather.begin(Fixed, leaves ? Sandstorm : Clear, climate, 3);
            weather.call(leaves ? Clear : Sandstorm, 100.0f);
            const float way = weather.state().after.from * 3.14159265f / 180.0f, x = std::sin(way), z = std::cos(way);
            const auto share = [&](float along, float aside) {
                const float sand = weather.levelsAt(along * x + aside * z, along * z - aside * x).sand;
                return leaves ? 1.0f - sand * sand : sand * sand;
            };
            CHECK(share(1.5f, 0.0f) == 0.0f && share(-1.5f, 0.0f) == 0.0f);
            // The first place that it reaches lies where the wind comes from; it is as straight as a wall, and crosses the map in half of its time.
            float reached[3] = { -1.0f, -1.0f, -1.0f };
            for (int second = 0; second <= 100; ++second, weather.advance(1.0))
                for (int i = 0; i < 3; ++i)
                {
                    const float here = share(1.0f - i, 0.0f);
                    if (reached[i] < 0.0f && here >= 0.5f)
                        reached[i] = static_cast<float>(second);
                    CHECK(std::fabs(share(1.0f - i, 0.9f) - here) < 0.01f);
                    CHECK(here >= 0.0f && here <= 1.0f);
                }
            CHECK(reached[0] > 20.0f && reached[0] < 35.0f && std::fabs(reached[1] - 50.0f) <= 1.0f && reached[2] > 65.0f && reached[2] < 80.0f);
            // At its end it is everywhere, however far one looks.
            CHECK(share(1.5f, 0.0f) == 1.0f && share(-1.5f, 0.0f) == 1.0f && share(-60.0f, 3.0f) == 1.0f);
        }

    // On the way between two places counts what lies behind it: the sum of small steps.
    Climate climate;
    climate.from = 90.0f;
    Weather weather;
    weather.begin(Fixed, Clear, climate, 3);
    weather.call(Sandstorm, 100.0f);
    weather.advance(45.0);
    const float half = 1000.0f;
    const Weather::Place ways[][2] = { { { -0.5f, 0.0f, 1.7f }, { 0.0f, 0.1f, 1.7f } }, { { -0.2f, 0.0f, 1.7f }, { 0.6f, 0.0f, 1.7f } },
                                       { { 0.6f, 0.2f, 1.7f }, { -0.4f, 0.0f, 60.0f } }, { { 0.5f, 0.0f, 1.7f }, { 0.55f, 0.0f, 1.7f } },
                                       { { -0.3f, 0.0f, 400.0f }, { 0.9f, 0.0f, 1.7f } } };
    for (const Weather::Place* way : ways)
    {
        const float x = (way[1].x - way[0].x) * half, z = (way[1].z - way[0].z) * half, up = way[1].up - way[0].up, metres = std::sqrt(x * x + z * z + up * up);
        double sum = 0.0;
        for (int i = 0; i < 4000; ++i)
        {
            const float share = (i + 0.5f) / 4000.0f;
            const Mist sand = sandIn(weather.levelsAt(way[0].x + (way[1].x - way[0].x) * share, way[0].z + (way[1].z - way[0].z) * share));
            sum += sand.lost * std::exp(-(way[0].up + up * share) / sand.high) * metres / 4000.0;
        }
        const float lost = weather.mistBetween(way[0], way[1], metres);
        CHECK(std::fabs(lost - sum) < 0.06 * sum + 0.05);           // the wall is not quite a plane
        CHECK(std::fabs(lost - weather.mistBetween(way[1], way[0], metres)) < 0.001 * lost + 0.001);
    }
    CHECK(weather.mistBetween(ways[0][0], ways[0][1], 500.0f) == 0.0f && weather.mistBetween(ways[1][0], ways[1][1], 800.0f) > 10.0f);
    // Whoever cannot see it is spared it.
    weather.setLimited(true);
    weather.advance(200.0);
    CHECK(weather.levels().sand == 0.0f && weather.mistBetween(ways[1][0], ways[1][1], 800.0f) == 0.0f);
}

// A closed cover hangs where planes fly: they are lost in it, and above it the sun shines.
void clouds()
{
    const Kinds& kinds = ownKinds();
    const Kind closed[] = { Overcast, Rain, Storm, Snow, Blizzard };
    for (const Kind kind : closed)
    {
        const Layer layer = layerIn(kinds.levelsOf(kind), 1.0f);
        CHECK(layer.base > 350.0f && layer.base < 600.0f && layer.deep > 350.0f && layer.lost > 0.015f);
        const Layer kept = layerIn(kinds.levelsOf(kind), 0.0f);
        CHECK(kept.lost == 0.0f && kept.base > 600.0f);
    }
    CHECK(layerIn(kinds.levelsOf(Clear), 1.0f).lost == 0.0f && layerIn(kinds.levelsOf(Cloudy), 1.0f).lost == 0.0f);

    Weather weather;
    weather.begin(Fixed, Rain, Climate(), 7);
    const Layer layer = weather.layerAt(0.0f, 0.0f);
    const auto at = [](float x, float high) { const Weather::Place place = { x, 0.0f, high + 60.0f, high }; return place; };
    const float below = layer.base - 100.0f, inside = layer.base + 0.5f * layer.deep, above = layer.base + layer.deep + 50.0f;
    CHECK(weather.over(at(0.0f, below)) == 0.0f && weather.over(at(0.0f, above)) == 1.0f);
    CHECK(weather.levelsAt(at(0.0f, below)).rain == weather.levels().rain && weather.levels().rain > 0.5f);
    CHECK(weather.levelsAt(at(0.0f, inside)).rain == 0.0f && weather.levelsAt(at(0.0f, above)).cloud == 0.0f);
    float last = 2.0f;
    for (float high = below; high < above; high += 5.0f)
    {
        const float cloud = weather.levelsAt(at(0.0f, high)).cloud;
        CHECK(cloud <= last && last - cloud < 2.0f);
        last = cloud;
    }
    // Who is on the ground, and who flies under them, sees as without.
    CHECK(weather.mistBetween(at(0.0f, -20.0f), at(0.5f, 0.0f), 500.0f) == 0.0f && weather.mistBetween(at(0.0f, 0.0f), at(0.3f, below), 400.0f) == 0.0f);
    // Into them, out of them, through them, along them: the sum of small steps.
    const float ways[][3] = { { 0.0f, inside, 900.0f }, { inside, above, 400.0f }, { above, below, 700.0f }, { inside, inside, 300.0f }, { above, above, 900.0f } };
    for (const float* way : ways)
    {
        double sum = 0.0;
        for (int i = 0; i < 4000; ++i)
        {
            const float high = way[0] + (way[1] - way[0]) * (i + 0.5f) / 4000.0f;
            sum += (high > layer.base && high < layer.base + layer.deep ? layer.lost : 0.0f) * way[2] / 4000.0;
        }
        const float lost = weather.mistBetween(at(0.0f, way[0]), at(0.1f, way[1]), way[2]);
        CHECK(std::fabs(lost - sum) < 0.01 * sum + 0.001 && lost == weather.mistBetween(at(0.0f, way[1]), at(0.1f, way[0]), way[2]));
    }
    CHECK(weather.mistBetween(at(0.0f, inside), at(0.1f, inside), 150.0f) >= 2.9f);
    weather.setLimited(true);
    weather.advance(200.0);
    CHECK(weather.layerAt(0.0f, 0.0f).lost == 0.0f && weather.mistBetween(at(0.0f, 0.0f), at(0.1f, inside), 600.0f) == 0.0f);
    CHECK(weather.levelsAt(at(0.0f, above)).cloud == weather.levels().cloud);
}

void limited()
{
    Weather weather;
    weather.begin(Fixed, Storm, Climate(), 7);
    weather.setLimited(true);
    weather.advance(90.0);
    CHECK(weather.levels().rain <= 0.3501f && weather.levels().storm == 0.0f && weather.levels().snow == 0.0f);
    CHECK(weather.levels().lightning == 0.0f && sightIn(weather.levels()) == 0.0f);
    weather.call(Fog, 1.0f);
    weather.advance(5.0);
    CHECK(weather.levels().fog == 0.0f && weather.state().after.fog == 1.0f);
    weather.call(Storm, 1.0f);
    weather.setLimited(false);
    weather.advance(90.0);
    CHECK(weather.levels().rain == 1.0f && weather.levels().storm == 1.0f);

    // Who cannot see it is here before it comes: no more than light rain gets through, however fast it was called.
    for (const float seconds : { 0.0f, 5.0f, 30.0f, 120.0f })
        for (int before = 0; before < 2; ++before)
        {
            if (!before && seconds == 0.0f)
                continue;                                                       // he came after it: that is a storm that goes away
            Weather called;
            called.begin(Original, Clear, Climate(), 7);
            if (before)
                called.setLimited(true);
            called.call(Storm, seconds);
            called.setLimited(true);
            float most = 0.0f, tooMuch = 0.0f;
            for (int i = 0; i < 2000; ++i)
            {
                called.advance(0.1);
                const Levels here = called.levels();
                most = std::max(most, here.rain);
                tooMuch = std::max(tooMuch, std::max(std::max(here.storm, here.fog), std::max(here.rain - 0.3501f, here.cloud - 0.8001f)));
            }
            CHECK(most > 0.3f && tooMuch <= 0.0f);
        }
    // He comes in the middle of a storm: the others see it go away, in a minute.
    Weather late;
    late.begin(Fixed, Storm, Climate(), 7);
    late.setLimited(true);
    late.advance(1.0);
    CHECK(late.levels().storm > 0.9f);
    late.advance(29.0);
    CHECK(late.levels().storm > 0.1f && late.levels().storm < 0.9f);
}

void onAClient()
{
    Weather server, client;
    server.begin(Dynamic, Clear, wet(), 11);
    server.setChangeTime(20.0f);
    server.advance(500.0);
    // It joins in the middle, and is told again only every 20 seconds and on each step.
    State told;
    std::vector<unsigned char> bytes = pack(server.state(), server.kinds());
    CHECK(unpack(bytes.data(), bytes.size(), client.kinds(), told));
    CHECK(told == server.state());
    client.follow(told);
    std::printf("  a state takes %d bytes\n", static_cast<int>(bytes.size()));
    float worst = 0.0f, worstStep = 0.0f, worstWet = 0.0f;
    unsigned orders = server.state().orders;
    Levels last = client.levels();
    std::vector<unsigned char> way[4];          // a tenth of a second on the way
    for (int i = 0; i < 30 * 1200; ++i)
    {
        server.advance(1.0 / 30.0);
        client.advance(1.003 / 30.0);           // its clock is a little fast
        if (!way[0].empty() && unpack(way[0].data(), way[0].size(), client.kinds(), told))
            client.follow(told);
        for (int j = 0; j < 3; ++j)
            way[j] = way[j + 1];
        way[3].clear();
        if (server.state().orders != orders || i % 600 == 0)
        {
            orders = server.state().orders;
            way[3] = pack(server.state(), server.kinds());
        }
        worst = std::max(worst, largest(server.levels(), client.levels()));
        worstStep = std::max(worstStep, largest(last, client.levels()));
        worstWet = std::max(worstWet, std::fabs(server.wet() - client.wet()));
        last = client.levels();
    }
    std::printf("  client and server at most apart: levels %.4f, wet %.4f; the client's largest step %.4f; clocks %.2f s\n", worst, worstWet,
                worstStep, std::fabs(server.now() - client.now()));
    // What a change of 20 seconds does in the two tenths that a message is on its way and the clocks are apart.
    CHECK(worst < 0.075f && worstWet < 0.06f && worstStep < 0.03f);
    CHECK(std::fabs(server.now() - client.now()) < 0.4);

    // Another map: at once.
    server.begin(Fixed, Snow, Climate(), 12);
    bytes = pack(server.state(), server.kinds());
    CHECK(unpack(bytes.data(), bytes.size(), client.kinds(), told));
    client.follow(told);
    CHECK(largest(server.levels(), client.levels()) == 0.0f && client.cover() == server.cover());

    // What somebody made up.
    std::srand(1);
    int taken = 0;
    for (int i = 0; i < 200000; ++i)
    {
        std::vector<unsigned char> bad = pack(server.state(), server.kinds());
        const int changes = 1 + std::rand() % 6;
        for (int j = 0; j < changes; ++j)
            bad[std::rand() % bad.size()] = static_cast<unsigned char>(std::rand());
        State state;
        if (unpack(bad.data(), bad.size(), ownKinds(), state))
        {
            ++taken;
            Weather victim;
            victim.follow(state);
            victim.advance(0.5);
            const Levels here = victim.levels();
            CHECK(here.cloud >= 0.0f && here.cloud <= 1.0f && here.rain >= 0.0f && here.rain <= 1.0f && here.wind <= 100.0f);
        }
        bad.resize(std::rand() % bad.size());
        CHECK(!unpack(bad.data(), bad.size(), ownKinds(), state));
    }
    CHECK(taken > 0);
    State state;
    CHECK(!unpack(nullptr, 0, ownKinds(), state));
    std::vector<unsigned char> older = pack(server.state(), server.kinds());
    older[0] = 1;
    CHECK(!unpack(older.data(), older.size(), ownKinds(), state));
}

void climates(const char* path)
{
    std::ifstream file(path, std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    CHECK(!text.str().empty());
    Kinds kinds;
    File read;
    std::vector<std::string> complaints;
    read.read(text.str(), kinds, "", &complaints);
    for (const std::string& one : complaints)
        std::printf("  %s\n", one.c_str());
    CHECK(complaints.empty());
    std::istringstream lines(text.str());
    std::string line;
    int maps = 0;
    std::set<std::string> names;
    while (std::getline(lines, line))
    {
        std::istringstream words(line);
        std::string word, map, name;
        if (words >> word >> map >> name && word == "map")
        {
            ++maps;
            Climate climate;
            CHECK(read.climateOf(map, climate) && climate.known());
            CHECK(names.insert(map).second);
            // No snow in the desert, unless somebody asks for it.
            if (name == "desert")
                CHECK(climate.weight[LightSnow] == 0.0f && climate.weight[Snow] == 0.0f && climate.weight[Blizzard] == 0.0f);
        }
    }
    std::printf("  %d climates, %d maps\n", static_cast<int>(read.climates()), maps);
    CHECK(read.climates() >= 5 && maps >= 40 && kinds.size() == KindCount);
    Climate climate;
    CHECK(!read.climateOf("a_map_of_somebody", climate));

    File odd;
    complaints.clear();
    odd.read("\xEF\xBB\xBF# begun by nobody\r\nclear 3\r\nclimate one\r\nrain two\r\nclear 1 # often\r\nhold 3\r\nfoo 3\r\nmap x\r\nmap here one\r\nrain nan\r\n", kinds, "", &complaints);
    CHECK(complaints.size() == 5);
    CHECK(odd.climateOf("HERE", climate) && climate.weight[Clear] == 1.0f && climate.holdLow == 180.0f && climate.holdHigh == 180.0f);
}

void names()
{
    Kind kind = Clear;
    CHECK(kindOf("LIGHTrain", kind) && kind == LightRain);
    CHECK(kindOf("5", kind) && kind == Storm);
    CHECK(!kindOf("11", kind) && !kindOf("", kind) && !kindOf("-1", kind));
    Mode mode = Original;
    CHECK(modeOf("dynamic", mode) && mode == Dynamic);
    CHECK(std::string(nameOf(Blizzard)) == "blizzard" && std::string(nameOf(static_cast<Kind>(77))) == "?");
}

} // namespace

int main(int count, char** arguments)
{
    names();
    sameForAll();
    original();
    noJumps();
    changeOrder();
    colours();
    sight();
    wallOfSand();
    clouds();
    limited();
    onAClient();
    if (count > 1)
        climates(arguments[1]);
    std::printf(s_failed ? "%d FAILED\n" : "weather: all passed\n", s_failed);
    return s_failed ? 1 : 0;
}
