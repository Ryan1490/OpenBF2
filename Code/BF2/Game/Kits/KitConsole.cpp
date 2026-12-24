// [CHOSEN, not recovered] Console commands openbf2.kits.* (docs/kits.md). Not recovered Battlefield 2 1.50 commands. Both images:
// a dedicated server takes them from its settings, its own console, Python and remote administration.

#include "../../Core/ConsoleObjectMacro.h"

#include "KitEngine.h"
#include "../Command/CommandServer.h"
#include "../Command/Flights.h"
#include "../Command/Landings.h"
#include "../Command/PostFlags.h"
#include "../Orders/PlanEngine.h"
#include "SpawnCamera.h"
#include "../Objects/IPlayer.h"
#include "../../Scene/Object/PlayerManager.h"

#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {
namespace kits {

namespace {

const char* const kTag = "openbf2.kits.console";

void setCommandRange(float metres) { command::setReachRule(metres, command::reachRule().link); }
void setCommandLinkRange(float metres) { command::setReachRule(command::reachRule().post, metres); }

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }

// "5 3:usrif_m4": the class, 0 to 6, and what goes where.
void toWish(const std::string& text)
{
    if (world::IPlayer* const player = self())
        choose(player->getTeam(), std::atoi(text.c_str()), choicesOf(text));
}

std::string wishNow()
{
    world::IPlayer* const player = self();
    return player ? std::to_string(player->getKit()) + " " + textOf(chosen(player->getTeam(), player->getKit())) : std::string();
}

std::string offersNow()
{
    world::IPlayer* const player = self();
    std::string text;
    if (player)
        for (const Offer& offer : offersFor(player->getTeam(), player->getKit()))
            text += (text.empty() ? "" : " ") + std::to_string(offer.slot) + ":" + offer.item + (offer.own ? "*" : "");
    return text;
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.kits.mixing 0|1|2|3: what may be exchanged in a kit that has no file of the mod: nothing (the default), things of the same
// class of both armies, of the same army, or of both.
BF2_CONSOLE_PROPERTY_FN_NAMED("kits.mixing", int, true, mixing(), setMixing, kTag)
// openbf2.kits.unlockAll 0|1: on this server everybody has what the mod unlocks, or only who has earned it (the default).
BF2_CONSOLE_PROPERTY_FN_NAMED("kits.unlockAll", bool, true, unlockAll(), setUnlockAll, kTag)
// openbf2.kits.unlocks 0|1|2: the same with a third choice, in which the player of this computer has what his career has opened, and the others all.
BF2_CONSOLE_PROPERTY_FN_NAMED("kits.unlocks", int, true, unlocks(), setUnlocks, kTag)
// openbf2.kits.waitAfterDown 0|1: on this server the wait for the next life begins with the death, or when he fell (the default, retail).
BF2_CONSOLE_PROPERTY_FN_NAMED("kits.waitAfterDown", bool, true, waitAfterDown(), setWaitAfterDown, kTag)
// openbf2.kits.accessories 0|1: on this server, weapons may have what the mod offers for them in Menu/Accessories (the default).
BF2_CONSOLE_PROPERTY_FN_NAMED("kits.accessories", bool, true, accessories(), setAccessories, kTag)
// openbf2.kits.bots 0|1: bots choose among the guns that may go into their kits (the default), or keep those of the mod.
BF2_CONSOLE_PROPERTY_FN_NAMED("kits.bots", bool, true, botsChoose(), setBotsChoose, kTag)
// openbf2.command.plans 0|1: on this server a commander can let a plan of several steps run (the default). docs/battle-plan.md
BF2_CONSOLE_PROPERTY_FN_NAMED("command.lostFlag", bool, true, command::lostFlagServes(), command::setLostFlagServes, kTag)      // docs/commander.md
BF2_CONSOLE_PROPERTY_FN_NAMED("command.range", float, true, command::reachRule().post, setCommandRange, kTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("command.linkRange", float, true, command::reachRule().link, setCommandLinkRange, kTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("command.cameras", int, true, command::cameras(), command::setCameras, kTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("command.paradrop", int, true, command::paradropRule(), command::setParadropRule, kTag)            // likewise
BF2_CONSOLE_PROPERTY_FN_NAMED("command.jammer", int, true, command::jammerRule(), command::setJammerRule, kTag)                // docs/command-assets.md
BF2_CONSOLE_PROPERTY_FN_NAMED("command.plans", bool, true, plan::isOn(), plan::setOn, kTag)
// openbf2.kits.squadView 0|1: on this server, who waits to come in may look over the shoulder of a mate (the default).
BF2_CONSOLE_PROPERTY_FN_NAMED("kits.squadView", bool, true, squadView(), setSquadView, kTag)
#if !DEDICATED
// openbf2.kits.enterSeconds: how long the view takes from the page of the spawn into the soldier (0.75).
BF2_CONSOLE_PROPERTY_FN_NAMED("kits.enterSeconds", float, true, spawncamera::enterSeconds(), spawncamera::setEnterSeconds, kTag)
#endif
// openbf2.kits.wish "<class> <place>:<thing> ...": the player of this computer would like that in his next kit of this class.
BF2_CONSOLE_PROPERTY_FN_NAMED("kits.wish", std::string, true, wishNow(), toWish, kTag)
// openbf2.kits.offers: what may go into the kit of his class; * is what it has anyway.
BF2_CONSOLE_PROPERTY_READONLY(kits.offers, std::string, true, offersNow(), kTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    return consoleBindingList(kTag);
}

} // namespace kits
} // namespace hfe
} // namespace dice
