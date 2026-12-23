// [CHOSEN, not recovered] Console commands openbf2.command.* (docs/bot-commander.md): what a player can ask for without the
// pages, from his own console. The server judges each line, whoever types it. Not recovered Battlefield 2 1.50 commands.

#if !DEDICATED

#include "../../Core/ConsoleObjectMacro.h"

#include "CommandEngine.h"
#include "../Common/ClientVoteManager.h"
#include "../GameLogic/SquadManager/ISquadInfo.h"
#include "../GameLogic/SquadManager/ISquadManager.h"
#include "../Objects/IPlayer.h"
#include "../../Scene/Object/PlayerManager.h"

#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {

extern IBase* squadManager;

namespace command {

namespace {

const char* const kTag = "openbf2.command.console";

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }

std::string say(const std::string& line)
{
    Order order;
    if (!read(line, order))
        return "not an order: " + line;
    if (!state().speaks)
        return "this server has no commander that listens";
    send(order);
    return "sent: " + write(order);
}

// The buttons of the shipped squad menu.
std::string ask(const std::string& what)
{
    world::IPlayer* const player = self();
    if (!player || !squadManager)
        return "no match";
    ISquadManager* const squads = static_cast<ISquadManager*>(squadManager);
    const int team = player->getTeam(), id = player->getId(), squad = std::atoi(what.c_str());
    if (what == "post")
        squads->applyForCommander(team, id);
    else if (what == "resign")
        squads->resignCommander(team);
    else if (what == "mutiny")
        return ClientVoteManager::getInstance()->sendMutinyIssue() ? "asked: mutiny" : "no mutiny now";
    else if (what == "leave")
        squads->removeFromSquad(team, player->getSquadId(), id, true);
    else if (what == "new")
    {
        int empty = 1;
        while (empty < 10 && world::playerManager->getNrOfPlayersInSquad(team, empty) > 0)
            ++empty;
        if (empty == 10)
            return "nine squads are all that there can be";
        squads->addToSquad(team, empty, id);
    }
    else if (squad > 0 && squad < 10)
        squads->addToSquad(team, squad, id);
    else
        return "post, resign, mutiny, new, leave, or the number of a squad";
    return "asked: " + what;
}

} // namespace

// Access 1, so the typed in-game console can use them too.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.command.say "<order>": an order to a squad or to one bot, as the pages send it.
BF2_CONSOLE_METHOD_1_RET_STATIC_ACTIVE(command.say, say, std::string, true, std::string, kTag)
// openbf2.command.ask post|resign|mutiny|new|leave|<squad>: the post, or a place in a squad; new: in one of his own.
BF2_CONSOLE_METHOD_1_RET_STATIC_ACTIVE(command.ask, ask, std::string, true, std::string, kTag)
// openbf2.command.state: what the server has told this client.
BF2_CONSOLE_PROPERTY_READONLY(command.state, std::string, true, write(state()), kTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    return consoleBindingList(kTag);
}

} // namespace command
} // namespace hfe
} // namespace dice

#endif
