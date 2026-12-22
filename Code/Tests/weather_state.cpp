// [CHOSEN, not recovered] docs/weather.md. The weather of a match without the engine: always the same for the same seed, no
// jumps, the server's state on a client, the climate file that is shipped.
#include "../BF2/Game/Weather/Weather.h"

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
    Climates climates;
    climates.read("climate wet\nclear 2\novercast 2\nrain 2\nstorm 2\nhold 0.5 1\nfrom 90\nmap Some_Map wet\n");
    Climate climate;
    CHECK(climates.of("some_map", climate));
    return climate;
}

float largest(const Levels& a, const Levels& b)
{
    float most = std::fabs(a.cloud - b.cloud);
    most = std::max(most, std::fabs(a.rain - b.rain));
    most = std::max(most, std::fabs(a.snow - b.snow));
    most = std::max(most, std::fabs(a.storm - b.storm));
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
    for (int i = 0; i < 6000; ++i)
    {
        storm.advance(1.0 / 60.0);
        storm.strikes(last, storm.now(), first);
        last = storm.now();
    }
    last = other.now();
    for (int i = 0; i < 400; ++i)
    {
        other.advance(0.25);
        other.strikes(last, other.now(), second);
        last = other.now();
    }
    CHECK(first.size() == second.size() && first.size() > 5 && first.size() < 40);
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
    Climates climates;
    climates.read("climate all\nclear 1\ncloudy 1\novercast 1\nlightRain 1\nrain 1\nstorm 1\nlightSnow 1\nsnow 1\nblizzard 1\nhold 0.2 0.5\n");
    Climate climate;
    CHECK(climates.named("ALL", climate));
    Weather weather;
    weather.begin(Dynamic, Clear, climate, 99);
    weather.setChangeTime(60.0f);
    Levels last = weather.levels();
    float lastWet = weather.wet(), lastCover = weather.cover(), worst = 0.0f, worstGround = 0.0f, rainWithoutCloud = 0.0f;
    float lastSpeed = 0.0f, lastFrom = 0.0f, worstWind = 0.0f, worstTurn = 0.0f;
    weather.windAt(weather.now(), lastSpeed, lastFrom);
    std::set<int> seen;
    std::srand(3);
    for (int i = 0; i < 60 * 3600; ++i)
    {
        weather.advance(1.0 / 60.0);
        // Orders in the middle of a change, and clients of the original game that come and go.
        if (i % 1500 == 700)
            weather.call(static_cast<Kind>(std::rand() % KindCount), 60.0f);
        if (i % 6000 == 3000)
            weather.release(0.0f);
        if (i % 9000 == 100)
            weather.setLimited((i / 9000) % 2 == 0);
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
    // A change of a minute, its shortest part 40 % of it with 1.5 times the mean speed.
    CHECK(worst < 0.002f);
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
    weather.advance(35.0);
    CHECK(weather.levels().cloud > 0.4f && weather.levels().wind > 5.0f && weather.levels().rain == 0.0f);
    CHECK(weather.front() > 0.4f && weather.front() < 0.6f);
    weather.advance(65.0);
    CHECK(weather.levels().rain == 1.0f && weather.levels().storm == 1.0f && weather.change() == 1.0f);
    weather.call(Clear, 100.0f);
    weather.advance(60.0);
    CHECK(weather.levels().rain == 0.0f && weather.levels().cloud > 0.2f);

    // One to three minutes unless it was said.
    for (unsigned seed = 0; seed < 200; ++seed)
    {
        Weather one;
        one.begin(Original, Clear, Climate(), seed);
        one.call(Rain, 0.0f);
        CHECK(one.state().lasts >= 600 && one.state().lasts <= 1800);
        one.setChangeTime(30.0f);
        one.call(Clear, 0.0f);
        CHECK(one.state().lasts == 300);
    }
}

void limited()
{
    Weather weather;
    weather.begin(Fixed, Storm, Climate(), 7);
    weather.setLimited(true);
    weather.advance(90.0);
    CHECK(weather.levels().rain <= 0.3501f && weather.levels().storm == 0.0f && weather.levels().snow == 0.0f);
    weather.setLimited(false);
    weather.advance(90.0);
    CHECK(weather.levels().rain == 1.0f && weather.levels().storm == 1.0f);
}

void onAClient()
{
    Weather server, client;
    server.begin(Dynamic, Clear, wet(), 11);
    server.setChangeTime(20.0f);
    server.advance(500.0);
    // It joins in the middle, and is told again only every 20 seconds and on each step.
    State told;
    std::vector<unsigned char> bytes = pack(server.state());
    CHECK(unpack(bytes.data(), bytes.size(), told));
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
        if (!way[0].empty() && unpack(way[0].data(), way[0].size(), told))
            client.follow(told);
        for (int j = 0; j < 3; ++j)
            way[j] = way[j + 1];
        way[3].clear();
        if (server.state().orders != orders || i % 600 == 0)
        {
            orders = server.state().orders;
            way[3] = pack(server.state());
        }
        worst = std::max(worst, largest(server.levels(), client.levels()));
        worstStep = std::max(worstStep, largest(last, client.levels()));
        worstWet = std::max(worstWet, std::fabs(server.wet() - client.wet()));
        last = client.levels();
    }
    std::printf("  client and server at most apart: levels %.4f, wet %.4f; the client's largest step %.4f; clocks %.2f s\n", worst, worstWet,
                worstStep, std::fabs(server.now() - client.now()));
    // What a change of 20 seconds does in the two tenths that a message is on its way and the clocks are apart.
    CHECK(worst < 0.05f && worstWet < 0.06f && worstStep < 0.03f);
    CHECK(std::fabs(server.now() - client.now()) < 0.4);

    // Another map: at once.
    server.begin(Fixed, Snow, Climate(), 12);
    CHECK(unpack(pack(server.state()).data(), pack(server.state()).size(), told));
    client.follow(told);
    CHECK(largest(server.levels(), client.levels()) == 0.0f && client.cover() == server.cover());

    // What somebody made up.
    std::srand(1);
    int taken = 0;
    for (int i = 0; i < 200000; ++i)
    {
        std::vector<unsigned char> bad = pack(server.state());
        const int changes = 1 + std::rand() % 6;
        for (int j = 0; j < changes; ++j)
            bad[std::rand() % bad.size()] = static_cast<unsigned char>(std::rand());
        State state;
        if (unpack(bad.data(), bad.size(), state))
        {
            ++taken;
            Weather victim;
            victim.follow(state);
            victim.advance(0.5);
            const Levels here = victim.levels();
            CHECK(here.cloud >= 0.0f && here.cloud <= 1.0f && here.rain >= 0.0f && here.rain <= 1.0f && here.wind <= 100.0f);
        }
        bad.resize(std::rand() % bad.size());
        CHECK(!unpack(bad.data(), bad.size(), state));
    }
    CHECK(taken > 0);
    State state;
    CHECK(!unpack(nullptr, 0, state));
}

void climates(const char* path)
{
    std::ifstream file(path, std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    CHECK(!text.str().empty());
    Climates read;
    std::vector<std::string> complaints;
    read.read(text.str(), &complaints);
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
            CHECK(read.of(map, climate) && climate.known());
            CHECK(names.insert(map).second);
            // No snow in the desert, unless somebody asks for it.
            if (name == "desert")
                CHECK(climate.weight[LightSnow] == 0.0f && climate.weight[Snow] == 0.0f && climate.weight[Blizzard] == 0.0f);
        }
    }
    std::printf("  %d climates, %d maps\n", static_cast<int>(read.size()), maps);
    CHECK(read.size() >= 5 && maps >= 40);
    Climate climate;
    CHECK(!read.of("a_map_of_somebody", climate));

    Climates odd;
    complaints.clear();
    odd.read("\xEF\xBB\xBF# begun by nobody\r\nclear 3\r\nclimate one\r\nrain two\r\nclear 1 # often\r\nhold 3\r\nfoo 3\r\nmap x\r\nmap here one\r\nrain nan\r\n", &complaints);
    CHECK(complaints.size() == 5);
    CHECK(odd.of("HERE", climate) && climate.weight[Clear] == 1.0f && climate.holdLow == 180.0f && climate.holdHigh == 180.0f);
}

void names()
{
    Kind kind = Clear;
    CHECK(kindOf("LIGHTrain", kind) && kind == LightRain);
    CHECK(kindOf("5", kind) && kind == Storm);
    CHECK(!kindOf("9", kind) && !kindOf("", kind) && !kindOf("-1", kind));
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
    limited();
    onAClient();
    if (count > 1)
        climates(arguments[1]);
    std::printf(s_failed ? "%d FAILED\n" : "weather: all passed\n", s_failed);
    return s_failed ? 1 : 0;
}
