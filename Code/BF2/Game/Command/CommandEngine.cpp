// [CHOSEN, not recovered] docs/bot-commander.md. See CommandEngine.h.

#include "CommandEngine.h"

#include "CommandServer.h"
#include "../GameClient/GameClient.h"
#include "../IGame.h"
#include "../../Core/System.h"
#include "../IGameLogic.h"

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
    if (first && !isHost())
        toServer("hello");                  // now it goes on
}

void leaves()
{
    if (s_state.speaks)
        ++s_number;
    s_state = State();
}

} // namespace command
} // namespace hfe
} // namespace dice
