// [CHOSEN, not recovered] docs/bot-commander.md. See CommandEngine.h.

#include "CommandEngine.h"

#include "AssetEngine.h"
#include "CommandServer.h"
#include "../GameClient/GameClient.h"
#include "../IGame.h"
#include "../../Core/System.h"
#include "../IGameLogic.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>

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
    // Now it goes on. An empty one is the first word: a server that has begun again has forgotten who listens.
    if ((first || (s_state.posts.empty() && s_state.timers.empty() && s_state.squads.empty())) && !isHost())
        toServer("hello");
}

void leaves()
{
    if (s_state.speaks)
        ++s_number;
    s_state = State();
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
