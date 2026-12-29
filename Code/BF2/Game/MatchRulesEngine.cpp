// [CHOSEN, not recovered] docs/match-rules.md
#include "MatchRulesEngine.h"

#include "Functions/FunctionEngine.h"
#include "Functions/ModLog.h"
#include "GameServer/ServerInfo.h"
#include "GameServer/ServerSettings.h"
#include "GeneralSettings.h"
#include "IGameLogic.h"
#include "Kits/KitEngine.h"
#include "MapList.h"
#include "MapPlan.h"
#include "Objects/IObjectTemplate.h"
#include "Objects/VehicleHudCompTemplate.h"
#include "../Core/ClassManager.h"
#include "../Core/Ids.h"
#include "../Core/SettingsRepostitory.h"
#include "../Core/StringUtil.h"
#include "../IO/Console/Console.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace matchrules {

namespace {

struct Match
{
    bool  on = false, bots = false, open = false, spoken = false;       // spoken: console lines of it may still be in force
    bool  closed = false;       // the server has the password
    int   count = 0;
    int   leftOut = 0;          // vehicles of this level
    int   delays = 0;           // that were told
    Rules rules;
    std::vector<Planned> maps;
    int   at = -1;              // in maps
    std::string password, before;       // of a match that is not open; what the server's own file says
    std::vector<std::string> left;      // to be undone for the bots, who are not there just now: the next level with bots
};
Match s_match;
std::string (*s_lineOf)(const std::string& rule) = 0;

const Planned* plannedNow()
{
    return s_match.on && s_match.at >= 0 && s_match.at < static_cast<int>(s_match.maps.size()) ? &s_match.maps[s_match.at] : 0;
}

// What the server's own file says of the values below, to be put back: a match does not change that file.
struct Server
{
    bool  kept = false;
    int   startDelay = 0;
    float downTime = 10.0f;
    bool  balance = false;
    bool  freeCamera = true, outside = true, nose = true, hits = true;
} s_server;

// Twenty letters that Windows draws; std::random_device is its generator for keys.
std::string anyPassword()
{
    std::random_device chance;
    std::string word;
    while (word.size() < 20)
        word += static_cast<char>('a' + chance() % 26);
    return word;
}

void run(const std::vector<std::string>& lines, std::vector<std::string>* left = 0)
{
    if (!io::mainConsole)
        return;
    for (const std::string& line : lines)
    {
        std::string answer;
        io::mainConsole->executeLine(line + "\n", answer, false, false, false, false, true);
        if (left && line.compare(0, 11, "aiSettings.") == 0 && answer.compare(0, 14, "Unknown object") == 0)
        {
            left->push_back(line);
            continue;
        }
        if (!answer.empty())
        {
            if (answer[answer.size() - 1] == '!')           // the console's own words when a line did nothing
                modlog::wrong("MatchRules: %s: %s", line.c_str(), answer.c_str());
            else
                std::fprintf(stderr, "MatchRules: %s: %s\n", line.c_str(), answer.c_str());
        }
    }
}

void toServer()
{
    if (!serverSettings)
        return;
    const bool real = s_match.rules[Realistic] != 0;
    if (!s_server.kept)
    {
        s_server.kept = true;
        s_server.downTime = serverSettings->m_manDownTime;
        s_server.balance = serverSettings->m_autoBalanceTeam;
        s_server.startDelay = serverSettings->m_startDelay;
        s_server.freeCamera = serverSettings->m_allowFreeCam;
        s_server.outside = serverSettings->m_allowExternalViews;
        s_server.nose = serverSettings->m_allowNoseCam;
        s_server.hits = serverSettings->m_hitIndicator;
    }
    for (const Wanted& one : functionsOf(s_match.rules))
        if (functions::has(one.id))             // a level can bring some of them: this is done again when its scripts have run
            functions::host(one.id, one.value);
    kits::openUnlocks();
    if (s_match.rules[StartDelay] >= 0)
        serverSettings->m_startDelay = s_match.rules[StartDelay];
    if (s_match.rules[DownTime] >= 0)
        serverSettings->m_manDownTime = static_cast<float>(s_match.rules[DownTime]);
    if (s_match.bots && s_match.rules[Share] != 50)
        serverSettings->m_autoBalanceTeam = false;      // else players are moved to where the bots are fewer
    serverSettings->setAllowFreeCam(!real && s_match.rules[FreeCamera] != 0);
    if (real)
    {
        serverSettings->setAllowExternalViews(false);
        serverSettings->setAllowNoseCam(false);
        serverSettings->setHitIndicator(false);
    }
}

void putBack()
{
    serverSettings->m_startDelay = s_server.startDelay;
    serverSettings->m_manDownTime = s_server.downTime;
    serverSettings->m_autoBalanceTeam = s_server.balance;
    serverSettings->setAllowFreeCam(s_server.freeCamera);
    serverSettings->setAllowExternalViews(s_server.outside);
    serverSettings->setAllowNoseCam(s_server.nose);
    serverSettings->setHitIndicator(s_server.hits);
    functions::hostIsGone();
}

// What the menu told the server for the first map, for this one. The fields themselves: sv.noVehicles refuses while a server
// runs, and the level that it would harm is gone.
void serverFor(const Planned& one)
{
    if (!serverSettings)
        return;
    const Rules& rules = one.rules;
    const bool onFoot = rules[Vehicles] == OnFoot;
    serverSettings->m_ticketRatio = one.tickets;
    serverSettings->m_timeLimit = one.minutes * 60;
    serverSettings->m_roundsPerMap = rules[Rounds] ? rules[Rounds] : 99;
    serverSettings->m_spawnTime = static_cast<float>(rules[SpawnTime]);
    serverSettings->m_soldierFriendlyFire = rules[HurtSoldiers] ? 100 : 0;
    serverSettings->m_vehicleFriendlyFire = rules[HurtVehicles] ? 100 : 0;
    serverSettings->m_soldierSplashFriendlyFire = rules[BlastSoldiers] ? 100 : 0;
    serverSettings->m_vehicleSplashFriendlyFire = rules[BlastVehicles] ? 100 : 0;
    serverSettings->m_friendlyFireWithMines = rules[Mines] != 0;
    serverSettings->m_noVehicles = onFoot;
    serverSettings->setCoopBotCount(one.count < 0 ? one.size : one.count);
    if (gameLogic)
        gameLogic->setNoVehiclesMode(onFoot);
    if (serverInfo)                             // for the other computers, and the player's own client
    {
        serverInfo->m_block.noVehicles = onFoot;
        serverInfo->setDirty(true);
    }
    if (s_server.kept)
        putBack();
    toServer();
}

// Where the server's map is in the plan; -1: nowhere.
int placeInPlan()
{
    const MapList::Entry* const entry = s_match.on && !s_match.maps.empty() && mapList && mapList->validateIndex(mapList->getCurrentMap())
        ? mapList->getEntry(mapList->getCurrentMap()) : 0;
    if (!entry)
        return -1;
    const int count = static_cast<int>(s_match.maps.size()), from = (std::max)(0, mapList->getCurrentMap());
    for (int i = 0; i < count; ++i)             // the same place first: a layout can be in the list twice
    {
        const Planned& one = s_match.maps[(from + i) % count];
        if (compareIgnoreCase(one.level, entry->name) == 0 && compareIgnoreCase(one.mode, entry->gameMode) == 0 && one.size == entry->mapSize)
            return (from + i) % count;
    }
    return -1;
}

// The server has gone on to another map of the list, or begins the same one again.
void nextOfList()
{
    const int place = placeInPlan();
    if (place < 0)
        return;
    const Planned& one = s_match.maps[place];
    s_match.at = place;
    s_match.rules = one.rules;
    s_match.count = one.count;
    s_match.bots = one.bots;
    serverFor(one);
#if !DEDICATED
    if (IGeneralSettings* const general = static_cast<IGeneralSettings*>(classManager->getSingleton(std::string("GeneralSettings"))))
    {
        general->setUseBots(one.bots);
        general->setMaxBots(one.count < 0 ? one.size : one.count);          // where neither the map nor the player says it
        if (one.rules[LevelOne] >= 0)
            general->setBotSkill(one.rules[LevelOne] / 4.0f);
    }
#endif
    std::fprintf(stderr, "MatchRules: map %d of %d of the list, %s, %s, tickets %d %%, %d min, %d rounds\n", place + 1,
                 static_cast<int>(s_match.maps.size()), one.level.c_str(), one.bots ? "with bots" : "without bots", one.tickets, one.minutes,
                 one.rules[Rounds]);
}

std::string kindOf(const std::string& vehicle, const world::IObjectTemplate* objectTemplate)
{
    int type = -1;
    if (objectTemplate)
        if (world::VehicleHudCompTemplate* const hud = static_cast<world::VehicleHudCompTemplate*>(
                const_cast<world::IObjectTemplate*>(objectTemplate)->queryComponent(world::IID_IVehicleHudCompTemplate)))
            type = hud->getVehicleType();
    return mapinfo::kindOf(vehicle, mapinfo::kindOfType(type));
}

} // anonymous namespace

void choose(const Rules& rules, bool bots, int count, bool open)
{
    forget();
    s_match.on = true;
    s_match.bots = bots;
    s_match.count = count;
    s_match.open = open;
    s_match.rules = rules;
    s_match.password = open ? std::string() : anyPassword();
    toServer();
}

// The server has read its own file again since choose(), password and all.
void serverStarts()
{
    if (!s_match.on || s_match.open || !serverSettings)
        return;
    if (!s_match.closed)
        s_match.before = serverSettings->m_password;
    s_match.closed = true;
    serverSettings->m_password = s_match.password;      // the field itself: setPassword refuses while a server runs
}

bool closed() { return s_match.on && !s_match.open; }

// GameServer::loadPath gives a map bots when the one before was co-operative or had some. In a list each has what it was set to.
void mapBegins()
{
    const int place = placeInPlan();
    if (place < 0)
        return;
    const Planned& one = s_match.maps[place];
    settings->stringSet("GSGameMode", one.mode);
    settings->boolSet("UseAI", one.bots);
}

int serverStandard(Rule rule)
{
    if (!serverSettings || (rule != DownTime && rule != StartDelay))
        return -1;
    const float seconds = rule == DownTime ? (s_server.kept ? s_server.downTime : serverSettings->m_manDownTime)
                                           : static_cast<float>(s_server.kept ? s_server.startDelay : serverSettings->m_startDelay);
    return static_cast<int>(seconds + 0.5f);
}

void plan(const std::vector<Planned>& maps)
{
    s_match.maps = maps;
    s_match.at = -1;
}

int planned() { return s_match.on && s_match.maps.size() > 1 ? s_match.at : -1; }

void forget()
{
    s_match.on = false;
    s_match.maps.clear();
    if (s_match.closed && serverSettings)
        serverSettings->m_password = s_match.before;
    s_match.closed = false;
    if (!s_server.kept || !serverSettings)
        return;
    s_server.kept = false;
    putBack();
}

const Rules* chosen() { return s_match.on ? &s_match.rules : 0; }

void levelBegins(bool server)
{
    if (!server)
        forget();
    std::vector<std::string> undo = s_match.spoken ? linesToUndo() : std::vector<std::string>();
    if (!s_match.spoken)
        undo.swap(s_match.left);
    s_match.left.clear();
    run(undo, &s_match.left);
    nextOfList();
    s_match.spoken = false;
    s_match.leftOut = s_match.delays = 0;
}

void levelScriptsRan()
{
    if (!s_match.on)
        return;
    toServer();
    const Planned* const now = plannedNow();
    std::vector<std::string> lines = linesOf(s_match.rules, s_match.bots, s_match.count, s_match.open, now ? now->mod : Defaults());
    for (const std::pair<const std::string, int>& own : s_match.rules.own)
    {
        std::string line = s_lineOf ? s_lineOf(own.first) : std::string();
        if (line.empty())
            continue;                           // of another mod
        for (std::size_t at = 0; (at = line.find('#', at)) != std::string::npos; at += std::to_string(own.second).size())
            line.replace(at, 1, std::to_string(own.second));
        lines.push_back(line);
    }
    run(lines);
    s_match.spoken = true;
    std::fprintf(stderr, "MatchRules: %d bots, %s to others, %s, %d lines, %d vehicles left out\n", s_match.bots ? s_match.count : 0,
                 s_match.closed ? "closed" : "open", textOf(s_match.rules).c_str(),
                 static_cast<int>(lines.size()), s_match.leftOut);
}

std::string withoutOfMatch() { return plannedNow() ? plannedNow()->without : std::string(); }
void setOwnLines(std::string (*lineOf)(const std::string& rule)) { s_lineOf = lineOf; }

void weightSides(float& one, float& two)
{
    if (s_match.on)
        weightsOf(s_match.rules, one, two);
}

bool leavesOut(const std::string& vehicle, const world::IObjectTemplate* objectTemplate)
{
    const bool out = s_match.on && s_match.rules[Vehicles] != EveryVehicle && removes(s_match.rules[Vehicles], kindOf(vehicle, objectTemplate));
    s_match.leftOut += out;
    return out;
}

std::string kindOfRide(const std::string& vehicle, const world::IObjectTemplate* objectTemplate) { return kindOf(vehicle, objectTemplate); }

bool removesRide(const std::string& vehicle, const world::IObjectTemplate* objectTemplate)
{
    return s_match.on && s_match.rules[Vehicles] != EveryVehicle && removes(s_match.rules[Vehicles], kindOf(vehicle, objectTemplate));
}

std::string dropsOfMatch()
{
    return s_match.on && s_match.at >= 0 && s_match.at < static_cast<int>(s_match.maps.size()) ? s_match.maps[s_match.at].drops : std::string();
}

float rangeShare() { return s_match.on ? s_match.rules[Range] / 100.0f : 1.0f; }

float delayShare(const std::string& vehicle, const world::IObjectTemplate* objectTemplate)
{
    if (!s_match.on || s_match.rules[VehicleDelay] == 100 || kindOf(vehicle, objectTemplate).empty())
        return 1.0f;
    if (s_match.delays++ < 3)
        std::fprintf(stderr, "MatchRules: %s is back after %d %% of its time\n", vehicle.c_str(), s_match.rules[VehicleDelay]);
    return s_match.rules[VehicleDelay] / 100.0f;
}

} // namespace matchrules
} // namespace hfe
} // namespace dice
