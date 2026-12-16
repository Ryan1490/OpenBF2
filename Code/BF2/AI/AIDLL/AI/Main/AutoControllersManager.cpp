// [CHOSEN, not recovered] AIX build: BF2142's autoController manager, rebuilt from BF2142 1.51
// AIDLL.dll and BF2142.exe (addresses below). BF2 1.50 has no autoControllers.
//
// BF2142: the engine registers each seat whose template names an autoController (BF2142.exe
// 0x4A98C0 -> manager +0x8). Each AI tick the manager (0x1004DC80) activates the entries
// (0x1004D8E0): it asks the game for a seat-only player (IAIGameEffector +0x20 -> IGameServer
// +0xD8, id = 0x100 + count), makes a bot for it (BotManager +0x7C, 0x100C8D20, "Activating
// autoController ..."), flags the bot (+0x278) and gives it the template (+0x284), then seats the
// player (IGame::enterVehicle with isAutoController) and sets the bot's side. A seat with no team
// waits (pending list). The bot then fights with the ordinary bot code, with the template's
// variants (vision, memory, plans, steering, scan) in the bot's branches.
//
// Not reproduced: BF2142 sets the bot's +0x5D byte to operatesAlone (+0xC8); in BF2 1.50 that
// byte is BotMain::m_deactivated, so it is left alone here [UNRESOLVED meaning in BF2142].

#include "AutoControllersManager.h"

#include "AIMain.h"
#include "BotManager.h"
#include "CommonSingletonServer.h"
#include "AISettingsInterfaces.h"
#include "../AIBot/BotMain.h"
#include "../../../../IO/Input/PlayerInput.h"   // [CHOSEN] AIX: stand-by releases the inputs
#include "../../../AIInterface/AutoControllerTemplate.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../../Core/ClassManager.h"

#include <cstdarg>
#include <cstdio>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {

int AutoControllersManager::s_max = 256;   // BF2142 AIDefault.ai: setMaxNAutoControllers 256

AutoControllersManager::AutoControllersManager(AIMain* main)
    : m_main(main), m_count(0)
{
    if (classManager && !classManager->getSimpleSingleton(autoControllersManagerName()))
        classManager->registerSimpleSingleton(autoControllersManagerName(), this);
}

AutoControllersManager::~AutoControllersManager()
{
    if (classManager && classManager->getSimpleSingleton(autoControllersManagerName()) == this)
        classManager->unregisterSimpleSingleton(autoControllersManagerName());
}

void AutoControllersManager::setMaxNAutoControllers(int n)
{
    // [CHOSEN] AIX: at most the bot ids AISettings reserves (kAutoControllerBotSlots, 256).
    s_max = n < 0 ? 0 : (n > 256 ? 256 : n);
}

void AutoControllersManager::log(const char* format, ...)
{
    char line[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->autoControllerLog(line);
}

void AutoControllersManager::clear()
{
    if (!m_entries.empty() || !m_free.empty())
        log("clear: %u seats, %u free players", static_cast<unsigned>(m_entries.size()),
            static_cast<unsigned>(m_free.size()));
    m_entries.clear();
    m_free.clear();
    m_count = 0;
}

void AutoControllersManager::registerAutoController(const std::string& templateName, unsigned int seatId)
{
    Entry& entry = m_entries[seatId];
    entry.templateName = templateName;
    log("seat %u registered with controller %s", seatId, templateName.c_str());
}

// [CHOSEN, not recovered] AIX: a round restart (admin.restartMap) takes the autoControllers out of
// their seats before GameLogic::reset checks that no seat is occupied. The seat is dropped as in
// activate's "seat gone" branch, synchronously; the seats still in the world register again after
// the reset and take a pooled player back.
void AutoControllersManager::unregisterAutoController(unsigned int seatId)
{
    std::map<unsigned int, Entry>::iterator it = m_entries.find(seatId);
    if (it == m_entries.end())
        return;
    const int playerId = it->second.playerId;
    log("seat %u unregistered (player %d)", seatId, playerId);
    if (playerId >= 0)
    {
        if (Bot* const bot = m_main->getBotManager()->getBotFromPlayerId(playerId))
        {
            bot->setAsDeactivated(true);
            if (io::PlayerInput* const input = bot->getInput())
                for (unsigned int i = 0; i != 64; ++i)
                    input->inputs[i] = 0.0f;
        }
        m_free.push_back(playerId);
    }
    m_entries.erase(it);
}

void AutoControllersManager::update()
{
    for (std::map<unsigned int, Entry>::iterator it = m_entries.begin(); it != m_entries.end();)
    {
        if (!activate(it->first, it->second))
            m_entries.erase(it++);
        else
            ++it;
    }
}

// BF2142 0x1004D8E0. Returns false once the seat is gone.
bool AutoControllersManager::activate(unsigned int seatId, Entry& entry)
{
    IAIGameEffector* const effector =
        static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector);
    const world::AutoControllerTemplate* const tpl =
        effector->getAutoControllerTemplate(entry.templateName);

    int team = 0;
    bool occupied = false, crewPresent = false;
    float health = 1.0f;
    if (!effector->getAutoControllerSeat(seatId, team, occupied, crewPresent, health))
    {
        // [CHOSEN, not recovered] AIX: the bot keeps its autoController flag and sleeps; clearing the
        // flag made it an ordinary bot with neither soldier nor seat (the game froze). The player
        // and the bot go to the pool for the next seat.
        log("seat %u gone (player %d)", seatId, entry.playerId);
        if (entry.playerId >= 0)
        {
            if (Bot* const bot = m_main->getBotManager()->getBotFromPlayerId(entry.playerId))
                bot->setAsDeactivated(true);
            m_free.push_back(entry.playerId);
        }
        return false;
    }
    if (!tpl)
    {
        if (entry.waitLogged != 1)
            log("seat %u: no template named %s", seatId, entry.templateName.c_str());
        entry.waitLogged = 1;
        return true;
    }

    // 1. the seat-only player and its bot.
    if (entry.playerId < 0 && !m_free.empty())
    {
        // [CHOSEN, not recovered] AIX: reuse a pooled player and its sleeping bot.
        const int id = m_free.back();
        Bot* const bot = m_main->getBotManager()->getBotFromPlayerId(id);
        m_free.pop_back();
        if (bot)
        {
            bot->setAutoController(true, tpl);
            bot->setAsDeactivated(true);
            entry.playerId = id;
            entry.seated = false;
            entry.side = 0;
            log("Reusing autoController %s playerId : %d (seat %u)", tpl->name.c_str(), id, seatId);
        }
    }
    if (entry.playerId < 0)
    {
        if (m_count >= s_max)
            return true;
        log("seat %u: creating player", seatId);
        const int id = effector->createAutoControllerPlayer();
        log("seat %u: player %d", seatId, id);
        if (id < 0)
            return true;
        ++m_count;
        const IAISettings* const settings =
            static_cast<const IAISettings*>(CommonSingletonServer::m_iaiSettings);
        Bot* const bot = m_main->addAutoControllerBot(id, 2, settings->getStandardPersonality(2));
        log("seat %u: bot %p", seatId, static_cast<void*>(bot));
        if (!bot)
            return true;
        bot->setAutoController(true, tpl);
        // The bot sleeps until its player sits in the seat: an unseated autoController player has
        // neither soldier nor vehicle, which the bot code cannot handle.
        bot->setAsDeactivated(true);
        entry.playerId = id;
        log("Activating autoController %s playerId : %d (seat %u)", tpl->name.c_str(), id, seatId);
    }

    // 2. a human in the seat: the autoController stands by (BF2142 tests the seat, +0x18).
    if (occupied)
    {
        if (entry.seated)
            if (Bot* const bot = m_main->getBotManager()->getBotFromPlayerId(entry.playerId))
                bot->setAsDeactivated(true);
        entry.seated = false;
        return true;
    }

    // 3. the team: the seat's own, or for a helper the crew's (operatesAlone 0).
    if (!tpl->operatesAlone && !crewPresent)
        team = 0;
    if (team <= 0)
    {
        // [CHOSEN, not recovered] AIX: a seated bot stands by while its seat has no team (a
        // neutralised control point); it went on firing with its old side before.
        if (entry.seated)
            if (Bot* const idle = m_main->getBotManager()->getBotFromPlayerId(entry.playerId))
                if (!idle->isDeactivated())
                {
                    idle->setAsDeactivated(true);
                    // A deactivated bot writes no more inputs, and the seat kept applying its last
                    // ones (the turret went on turning and firing): release them all.
                    if (io::PlayerInput* const input = idle->getInput())
                        for (unsigned int i = 0; i != 64; ++i)
                            input->inputs[i] = 0.0f;
                    entry.side = 0;
                    log("seat %u: no team, bot stands by", seatId);
                }
        if (entry.waitLogged != 2)
            log("seat %u: waiting for a team (seat team %d, crew %d)", seatId, team,
                crewPresent ? 1 : 0);
        entry.waitLogged = 2;
        return true;   // BF2142 pending list
    }
    entry.waitLogged = 0;

    Bot* const bot = m_main->getBotManager()->getBotFromPlayerId(entry.playerId);
    IAIPlayerFactory* const factory =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory);
    IAIPlayer* const player = factory ? factory->getPlayerFromId(entry.playerId) : 0;
    if (!bot || !player)
        return true;
    bot->setAutoControllerHealth(health);   // flipOutAtHealth, from the seat's armour

    // 4. seat the player, then the side (BF2142 enterVehicle, then Bot::setSide).
    if (!entry.seated)
    {
        log("seat %u: entering", seatId);
        if (!effector->enterAutoControllerSeat(player, seatId, team))
        {
            log("seat %u: enter refused", seatId);
            return true;
        }
        entry.seated = true;
        log("autoController %s seated (seat %u, team %d)", tpl->name.c_str(), seatId, team);
    }
    bool rebuild = false;
    if (entry.side != team)
    {
        // BF2142 0x1004C2A0: player's AI side (IAIPlayer +0x6C), the game player's team, Bot::setSide
        // (+0xBC), then Bot slot 0x50 [UNRESOLVED]; then reloadOnTeamChange.
        const bool residing = entry.side != 0;
        bot->setSide(team);
        entry.side = team;
        // [CHOSEN] AIX: the seat's information is per side; after a side change the bot's
        // equipment handle points at the old side's and the bot lost its seat (equipment 0).
        rebuild = residing && !bot->isDeactivated();
        // BF2142 0x1004C2A0: reloadOnTeamChange (+0x38) -> Bot vt +0x2F0(true), +0x2F8.
        if (tpl->reloadOnTeamChange)
            bot->startAutoControllerReloadDelay();
    }
    if (rebuild)
    {
        bot->updateBotVehicle(0);
        bot->updateBot();
        bot->invalidatePlan();
        log("seat %u: bot rebuilt for side %d", seatId, team);
    }
    if (bot->isDeactivated())
    {
        bot->setAsDeactivated(false);
        // The vehicle-change refresh (BotManager::setBotChangedVehicle) ran while the bot slept and
        // returned early; rebuild the bot for its seat now (equipment, behaviours, plan).
        bot->updateBotVehicle(0);
        bot->updateBot();
        bot->invalidatePlan();
        log("seat %u: bot active (side %d)", seatId, team);
    }
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
