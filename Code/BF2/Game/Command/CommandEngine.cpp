// [CHOSEN, not recovered] docs/bot-commander.md. See CommandEngine.h.

#include "CommandEngine.h"

#include "AssetEngine.h"
#include "CommandServer.h"
#include "ZoneMotion.h"
#include "../GameClient/GameClient.h"
#include "../IGame.h"
#include "../../Core/System.h"
#include "../IGameLogic.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>

namespace dice {
namespace hfe {
namespace command {

namespace {

// BF2_COMMAND_LOG=<file>: what goes to the server and what comes from it, to see what a page has to go by.
void trace(const char* way, const std::string& text)
{
    static const char* const path = std::getenv("BF2_COMMAND_LOG");
    if (!path)
        return;
    std::ofstream out(path, std::ios::app);
    out << way << ' ' << (g_system ? g_system->getExactTime() : 0.0) << '\n' << text << '\n';
}

State s_state;
unsigned int s_number = 0;
double s_heard = 0.0;
std::map<int, motion::Track> s_tracks;          // of the zones that fly

bool isHost() { return gameLogic && gameLogic->isServer(); }

void toServer(const std::string& text)
{
#if !DEDICATED
    trace("to the server", text);
    if (isHost())
    {
        desk()->order(255, 0, text);
        return;
    }
    if (game)
        static_cast<GameClient*>(game)->sendBlock(kOrderBlock, text.data(), static_cast<int>(text.size()));
#else
    (void)text;
#endif
}

} // namespace

const State& state() { return s_state; }
unsigned int stateNumber() { return s_number; }
int secondsLeft(int told)
{
    const double since = g_system ? g_system->getExactTime() - s_heard : 0.0;
    return told > 0 ? (std::max)(1, told - static_cast<int>((std::max)(0.0, (std::min)(since, 1.0e6)))) : told;
}

double stateAge() { return g_system ? (std::max)(0.0, g_system->getExactTime() - s_heard) : 0.0; }

// Those that fly now; a server of before does not say so, but such a zone has a way or a squad.
static bool flies(const ZoneState& zone) { return !zone.other && (zone.flies || zone.squad > 0 || !zone.way.empty()); }
static void followZones()
{
    std::map<int, motion::Track> now;
    for (std::size_t i = 0; i < s_state.zones.size(); ++i)
    {
        const ZoneState& zone = s_state.zones[i];
        if (!flies(zone))
            continue;
        const double goes[2] = {zone.goesX / 10.0, zone.goesZ / 10.0};
        motion::Track track = s_tracks[zone.id];
        motion::news(track, zone.x, zone.z, zone.flies ? goes : 0, s_heard);
        now[zone.id] = track;
    }
    s_tracks.swap(now);
}

bool zoneNow(int id, double& x, double& z)
{
    const std::map<int, motion::Track>::const_iterator track = s_tracks.find(id);
    if (track == s_tracks.end() || !g_system)
        return false;
    motion::where(track->second, g_system->getExactTime(), x, z);
    return true;
}

bool droneNow(float& x, float& z, float& metres)
{
    if (!droneCircle(s_state.zones, x, z, metres))
        return false;
    double at[2] = {0.0, 0.0};
    for (std::size_t i = 0; i < s_state.zones.size(); ++i)
        if (s_state.zones[i].id == kDroneZone && !s_state.zones[i].other && zoneNow(kDroneZone, at[0], at[1]))
        {
            x += static_cast<float>(at[0] - s_state.zones[i].x);
            z += static_cast<float>(at[1] - s_state.zones[i].z);
        }
    return true;
}

void send(const Order& order)
{
    if (s_state.speaks && order.kind != OrderNothing)
        toServer(write(order));
}

void received(const std::string& text)
{
    trace("from the server", text);
    const bool first = !s_state.speaks;
    if (!read(text, s_state))
        return;
    ++s_number;
    s_heard = g_system ? g_system->getExactTime() : 0.0;
    followZones();
    // Now it goes on. An empty one is the first word: a server that has begun again has forgotten who listens.
    if ((first || (s_state.posts.empty() && s_state.timers.empty() && s_state.squads.empty())) && !isHost())
        toServer("hello");
}

void leaves()
{
    if (s_state.speaks)
        ++s_number;
    s_state = State();
    s_tracks.clear();
    bookLeaves();
}

namespace {
float s_map[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
double s_mapAt = -10.0;
}

void mapDrawn(float x, float y, float wide, float high)
{
    s_map[0] = x;
    s_map[1] = y;
    s_map[2] = wide;
    s_map[3] = high;
    s_mapAt = g_system ? g_system->getExactTime() : 0.0;
}

static std::wstring s_word;
const std::wstring& mapWord() { return s_word; }
void setMapWord(const std::wstring& word) { s_word = word; }

bool mapDrawnAt(float& x, float& y, float& wide, float& high)
{
    const double since = (g_system ? g_system->getExactTime() : 0.0) - s_mapAt;
    x = s_map[0];
    y = s_map[1];
    wide = s_map[2];
    high = s_map[3];
    return since >= 0.0 && since < 0.5 && wide > 0.0f && high > 0.0f;
}

} // namespace command
} // namespace hfe
} // namespace dice
