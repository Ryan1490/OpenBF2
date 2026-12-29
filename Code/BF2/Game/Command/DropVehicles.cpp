// [CHOSEN, not recovered] docs/command-assets.md, "Vehicles". See DropVehicles.h.

#include "DropVehicles.h"
#include "AssetEngine.h"
#include "../Functions/ModLog.h"

#include "../GameServer/ServerSettings.h"
#include "../IGameLogic.h"
#include "../MatchRulesEngine.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../../Core/System.h"
#include "../../Core/WeakPtr.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <set>
#include <sstream>

namespace dice {
namespace hfe {
namespace command {
namespace drops {

namespace {

struct Fallen { std::string vehicle; WeakPtr<world::IObject> object; };

List s_list;                                        // of the map
OfMatch s_match;
bool s_listens = false, s_applies = false;
int  s_before[2] = { -1, -1 };                      // gameLogic.setNumDropVehiclesForTeam, where a match has another number: it is not a thing of the level
bool s_numbered[2] = { false, false };              // somebody has said that number, which stays from one level to the next like the number itself
std::vector<Choice> s_all[2];
unsigned int s_seen = 0, s_stamp = 1;
bool s_old = true;
std::map<std::string, Use> s_uses[2];
std::vector<Fallen> s_fallen[2];
std::set<std::string> s_missed;                     // that this mod does not have: said once
std::string s_wanted[2];
int s_falls[2] = { -1, -1 };

std::vector<Choice> s_known;
unsigned int s_number = 0;

bool isTeam(int team) { return team == 1 || team == 2; }
double now() { return g_system ? g_system->getExactTime() : 0.0; }
const world::IObjectTemplate* madeOf(const std::string& vehicle) { return world::objectTemplateManager ? world::objectTemplateManager->getTemplate(vehicle) : 0; }

std::string key(const std::string& vehicle)
{
    std::string low = vehicle;
    for (char& c : low)
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    return low;
}

std::string about(const Choice& one)
{
    std::ostringstream out;
    out << one.vehicle;
    if (one.reload >= 0.0f)
        out << ", " << one.reload << " s from one to the next";
    if (one.first > 0.0f)
        out << ", not before " << one.first << " s";
    if (one.limit > 0)
        out << ", " << one.limit << " in a round";
    if (one.atOnce > 0)
        out << ", " << one.atOnce << " at a time";
    if (one.players > 0)
        out << ", with " << one.players << " players";
    return out.str();
}

void look()
{
    if (!s_old && s_seen == s_list.stamp())
        return;
    s_old = false;
    s_seen = s_list.stamp();
    ++s_stamp;
    const bool none = (serverSettings && serverSettings->getNoVehicles()) || (gameLogic && gameLogic->getNoVehiclesMode());
    for (int team = 1; team <= 2; ++team)
    {
        std::vector<Choice>& all = s_all[team - 1];
        all.clear();
        for (const Choice& one : none ? std::vector<Choice>() : together(s_list, s_match, team))
        {
            const world::IObjectTemplate* const made = madeOf(one.vehicle);
            if (!made && s_missed.insert(key(one.vehicle)).second)
                modlog::wrong("Vehicles: side %d: there is no \"%s\" in this mod", team, one.vehicle.c_str());
            if (made && !matchrules::removesRide(one.vehicle, made))
                all.push_back(one);
        }
    }
}

} // anonymous namespace

void cleared()
{
    for (int side = 0; side < 2; ++side)
    {
        if (s_before[side] >= 0 && gameLogic)
            gameLogic->setNumDropVehiclesForTeam(side + 1, s_before[side]);
        s_before[side] = s_falls[side] = -1;
        s_uses[side].clear();
        s_fallen[side].clear();
        s_wanted[side].clear();
    }
    s_missed.clear();
    s_list.clear(0);
    s_match = OfMatch();
    s_listens = false;
    s_old = true;
}

void levelBegins() { s_listens = true; }

void original(int team, const std::string& vehicle)
{
    if (!s_applies)
        s_list.first(team, vehicle);
}

void hear(const std::string& what, const std::vector<std::string>& with)
{
    static const bool s_tests = std::getenv("OPENBF2_CONSOLE_LINES") != 0;         // for trials of the engine itself, as for Game/Functions
    std::string why, all;
    for (const std::string& one : with)
        all += " " + one;
    if (!s_listens && !s_tests)
        why = "this is for the Init.con of a map, or for the page where a match is made";
    else
        line(s_list, "gameLogic." + what, with, why);
    if (!why.empty())
        modlog::wrong("Vehicles: gameLogic.%s%s: %s", what.c_str(), all.c_str(), why.c_str());
}

void levelRan(const std::string& ofMatch)
{
    s_listens = false;
    s_match = matchOf(ofMatch);
    s_old = true;
    if (!gameLogic || !gameLogic->isServer())
        return;
    s_applies = true;
    for (int team = 1; team <= 2; ++team)
        if (s_match.own[team - 1])
        {
            if (s_match.total[team - 1] >= 0)
            {
                s_before[team - 1] = gameLogic->getNumDropVehiclesForTeam(team);
                gameLogic->setNumDropVehiclesForTeam(team, s_match.total[team - 1]);
            }
            gameLogic->setTeamDropVehicle(team, of(team).empty() ? std::string() : of(team)[0].vehicle);        // what the rest of the game goes by
        }
    s_applies = false;
    for (int team = 1; team <= 2; ++team)
        for (const Choice& one : plain(team) ? std::vector<Choice>() : of(team))
            std::fprintf(stderr, "Vehicles: side %d%s: %s\n", team, s_match.own[team - 1] ? ", of the match" : "", about(one).c_str());
}

void preCache()
{
    for (int team = 1; team <= 2; ++team)
        for (const Choice& one : together(s_list, s_match, team))
            if (const world::IObjectTemplate* const made = plain(team) ? 0 : madeOf(one.vehicle))
                made->preCache();
}

const std::vector<Choice>& of(int team)
{
    static const std::vector<Choice> s_none;
    look();
    return isTeam(team) ? s_all[team - 1] : s_none;
}

bool plain(int team)
{
    const std::vector<Choice>& all = of(team);
    return all.empty() ? !isTeam(team) || !s_match.own[team - 1] : all.size() == 1 && all[0].name.empty() && all[0].reload < 0.0f && !(all[0].first > 0.0f) && all[0].limit <= 0 && all[0].atOnce <= 0 && all[0].players <= 0;
}

void roundBegins()
{
    for (int side = 0; side < 2; ++side)
    {
        s_uses[side].clear();
        s_fallen[side].clear();
        s_wanted[side].clear();
        s_falls[side] = -1;
    }
    s_old = true;                                   // the rules of the match may be others
}

int there(int team, int place)
{
    if (place < 0 || place >= static_cast<int>(of(team).size()))
        return 0;
    std::vector<Fallen>& all = s_fallen[team - 1];
    int count = 0;
    for (std::size_t i = 0; i < all.size();)
    {
        world::IObject* const object = all[i].object.get();
        world::IArmorGLComp* const armour = object ? static_cast<world::IArmorGLComp*>(object->getArmorComponent()) : 0;
        if (!object || (armour && (armour->isDestroyed() || !(armour->getHitPoints() > 0.0f))))
        {
            all.erase(all.begin() + i);
            continue;
        }
        count += alike(all[i].vehicle, of(team)[place].vehicle) ? 1 : 0;
        ++i;
    }
    return count;
}

int most(int team)
{
    const int number = isTeam(team) && gameLogic ? gameLogic->getNumDropVehiclesForTeam(team) : 0;
    // The two of the original are two falls of one. Where one fall can be of several, they are still two falls.
    return number <= 0 || s_numbered[team - 1] || s_before[team - 1] >= 0 ? number : number * severalAtMost(AssetVehicle);
}

void numbered(int team)
{
    if (isTeam(team))
        s_numbered[team - 1] = true;
}

Answer answerOf(int team, int place)
{
    Answer answer;
    answer.why = "none";
    if (place < 0 || place >= static_cast<int>(of(team).size()))
        return answer;
    const Choice& one = of(team)[place];
    const std::map<std::string, Use>::const_iterator found = s_uses[team - 1].find(key(one.vehicle));
    Use use = found == s_uses[team - 1].end() ? Use() : found->second;
    use.there = there(team, place);
    Case now_;
    now_.now = now();
    now_.round = roundBegan();
    now_.players = world::playerManager ? static_cast<int>(world::playerManager->getPlayers().size()) : 0;
    return judge(one, use, now_);
}

int nearest(int team, Answer& answer)
{
    int best = -1;
    answer = Answer();
    answer.why = "none";
    for (int i = 0; i < static_cast<int>(of(team).size()); ++i)
    {
        const Answer one = answerOf(team, i);
        const bool waits = std::string(one.why) == "cooldown", waited = std::string(answer.why) == "cooldown";
        if (best < 0 || one.ready || (waits && (!waited || one.left < answer.left)))
        {
            best = i;
            answer = one;
        }
        if (one.ready)
            break;
    }
    return best;
}

void wants(int team, const std::string& vehicle)
{
    if (isTeam(team))
        s_wanted[team - 1] = vehicle;
}

int takes(int team)
{
    if (!isTeam(team))
        return -1;
    Answer answer;
    const int place = s_wanted[team - 1].empty() ? nearest(team, answer) : placeOf(of(team), s_wanted[team - 1]);
    if (place >= 0 && !s_wanted[team - 1].empty())
        answer = answerOf(team, place);
    return s_falls[team - 1] = place >= 0 && answer.ready ? place : -1;
}

int falls(int team) { return isTeam(team) ? s_falls[team - 1] : -1; }

bool another(int team)
{
    const int place = falls(team);
    if (place < 0 || place >= static_cast<int>(of(team).size()))
        return false;
    const Choice& one = of(team)[place];
    return (one.limit <= 0 || s_uses[team - 1][key(one.vehicle)].used < one.limit) && (one.atOnce <= 0 || there(team, place) < one.atOnce);
}

void fell(int team, world::IObject* vehicle)
{
    const int place = falls(team);
    if (!vehicle || place < 0 || place >= static_cast<int>(of(team).size()))
        return;
    const Choice& one = of(team)[place];
    Use& use = s_uses[team - 1][key(one.vehicle)];
    ++use.used;
    use.ready = now() + (one.reload > 0.0f ? one.reload : 0.0f);
    Fallen fallen;
    fallen.vehicle = one.vehicle;
    fallen.object = vehicle->getWeakPtr();
    s_fallen[team - 1].push_back(fallen);
    if (!plain(team))
        std::fprintf(stderr, "Vehicles: side %d lets %s fall, the %d. of the round\n", team, one.vehicle.c_str(), use.used);
}

std::string told(int team)
{
    if (plain(team))
        return std::string();
    std::string text = "v 1\n";
    for (const Choice& one : of(team))
        text += tell(one) + "\n";
    return text;
}

unsigned int stamp()
{
    look();
    return s_stamp;
}

const std::vector<Choice>& known() { return s_known; }
unsigned int knownNumber() { return s_number; }

void received(const std::string& text)
{
    std::istringstream in(text);
    std::string one;
    if (!std::getline(in, one) || one.compare(0, 2, "v ") != 0)
        return;
    std::vector<Choice> all;
    while (std::getline(in, one) && all.size() < kMost)
    {
        Choice next;
        if (heard(one, next))
            all.push_back(next);
    }
    s_known.swap(all);
    ++s_number;
    if (gameLogic && !gameLogic->isServer())        // those of a match, which its map does not name
        for (const Choice& next : s_known)
            if (const world::IObjectTemplate* const made = madeOf(next.vehicle))
                made->preCache();
}

void leaves()
{
    if (!s_known.empty())
        ++s_number;
    s_known.clear();
}

} // namespace drops
} // namespace command
} // namespace hfe
} // namespace dice
