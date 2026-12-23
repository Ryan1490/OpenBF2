// [CHOSEN, not recovered] docs/bot-commander.md. See CommandEngine.h.

#include "CommandEngine.h"

#include "CommandServer.h"
#include "../GameClient/GameClient.h"
#include "../IGame.h"
#include "../IGameLogic.h"

namespace dice {
namespace hfe {
namespace command {

namespace {

State s_state;
unsigned int s_number = 0;

bool isHost() { return gameLogic && gameLogic->isServer(); }

void toServer(const std::string& text)
{
#if !DEDICATED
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
