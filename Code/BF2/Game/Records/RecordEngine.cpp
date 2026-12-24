// [CHOSEN, not recovered] See RecordEngine.h.
#include "RecordEngine.h"

#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Scene/Object/PlayerScoreData.h"
#include "../Combat/CombatEngine.h"
#if !DEDICATED
#include "../GameClient/GameClient.h"
#endif
#include "../GameServer/GameServer.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../Kits/WeaponVariants.h"
#include "../Objects/ControlPointTemplate.h"
#include "../Objects/Game/Soldier.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/IControlPoint.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IWeaponObject.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../Functions/FunctionEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

namespace dice {
namespace hfe {
namespace records {

namespace {

const double kLook = 0.5, kSheet = 1.0;         // seconds between two looks at everybody, and between two sheets to one player
const double kAsked = 5.0;                      // he has to ask again within so many
const float  kNear = 150.0f;                    // metres: a flag that far from where he came in gives the place its name

struct Ask { int at = -1; double until = 0.0, next = 0.0; };

struct Server
{
    Book   book;
    double looked = 0.0;
    std::map<int, bool> alive;
    std::map<unsigned int, int> flags;
    std::map<int, Ask> asks;                    // who looks, and at whom
    std::set<int> greeted;
} s;

struct Here
{
    bool   served = false;
    int    at = -1;
    double asked = 0.0;
    Sheet  sheet;
    unsigned int number = 0;
} s_here;

double clock() { return g_system ? g_system->getExactTime() : 0.0; }
bool   hosts() { return gameLogic && gameLogic->isServer() && world::playerManager; }
bool   on() { return functions::on(functions::SquadsRecords); }
GameServer* serverOf() { return game ? static_cast<GameServer*>(static_cast<IGameServer*>(game->queryInterface(IID_IGameServer))) : 0; }

bool isLocal(int player)
{
#if !DEDICATED
    world::IPlayer* const self = world::playerManager->getLocalHumanPlayer();
    return self && self->getId() == player;
#else
    (void)player;
    return false;
#endif
}

float flat(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }

// Himself; the leader of a squad his squad; a commander his side. Nobody an enemy.
bool may(const world::IPlayer& who, const world::IPlayer& at)
{
    if (&who == &at)
        return true;
    if (who.getTeam() != at.getTeam() || (who.getTeam() != 1 && who.getTeam() != 2))
        return false;
    return who.getIsCommander() || (who.getIsSquadLeader() && who.getSquadId() > 0 && who.getSquadId() == at.getSquadId());
}

std::string called(world::IObject& flag)        // the key of the game's words for it
{
    return flag.getTemplate() ? const_cast<world::ControlPointTemplate*>(static_cast<const world::ControlPointTemplate*>(flag.getTemplate()))->getControlPointName() : std::string();
}

void looks(double now)
{
    const std::map<unsigned int, world::IObject*>* const points = gameLogic->getControlPointMap();
    std::map<unsigned int, int> flags;
    for (const auto& each : points ? *points : std::map<unsigned int, world::IObject*>())
    {
        world::IControlPoint* const flag = each.second ? static_cast<world::IControlPoint*>(each.second->queryInterface(world::IID_IControlPoint)) : 0;
        if (!flag)
            continue;
        const int team = flag->getTeam();
        flags[each.first] = team;
        const auto before = s.flags.find(each.first);
        if (before == s.flags.end() || before->second == team || (team != 1 && team != 2))
            continue;
        const Vec3 at = each.second->getAbsolutePosition();
        const float reach = (std::max)(5.0f, static_cast<const world::ControlPointTemplate*>(each.second->getTemplate())->getRadius());
        for (world::IPlayer* const player : world::playerManager->getPlayers())
            if (player && player->getTeam() == team && player->getIsAlive() && !player->getIsManDown() && player->getVehicle()
                && flat(player->getVehicle()->getAbsolutePosition(), at) <= reach)
                s.book.did(player->getId(), Took, Moment::Flag, now, called(*each.second));
    }
    s.flags = flags;
    for (world::IPlayer* const player : world::playerManager->getPlayers())
    {
        if (!player)
            continue;
        const bool alive = player->getIsAlive() && player->getVehicle();
        bool& before = s.alive[player->getId()];
        if (alive && !before)
        {
            const Vec3 at = player->getVehicle()->getAbsolutePosition();
            float nearest = kNear;
            std::string where;
            for (const auto& each : points ? *points : std::map<unsigned int, world::IObject*>())
                if (each.second && each.second->queryInterface(world::IID_IControlPoint) && flat(each.second->getAbsolutePosition(), at) < nearest)
                    nearest = flat(each.second->getAbsolutePosition(), at), where = called(*each.second);
            s.book.spawns(player->getId(), now, where);
        }
        else if (!alive && before)
            s.book.dies(player->getId(), now);
        before = alive;
    }
}

std::map<std::string, std::pair<int, int>> firedBy(const world::PlayerScoreData& score)
{
    std::map<std::string, std::pair<int, int>> fired;
    const auto name = [](unsigned int id) {
        const world::IObjectTemplate* const made = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(id) : 0;
        return made ? kits::whatIs(made).weapon : std::string();
    };
    for (const auto& one : score.m_bulletsFired)
        if (!name(one.first).empty())
            fired[name(one.first)].first += one.second;
    for (const auto& one : score.m_bulletsGivingDamage)
        if (!name(one.first).empty())
            fired[name(one.first)].second += one.second;
    return fired;
}

Sheet sheetOf(world::IPlayer& player, double now)
{
    std::vector<int> side;
    double points = 0.0;
    for (world::IPlayer* const one : world::playerManager->getPlayers())
        if (one && one->getTeam() == player.getTeam())
        {
            side.push_back(one->getId());
            points += one->getScoreData() ? one->getScoreData()->m_score : 0;
        }
    if (player.getScoreData())
        s.book.shots(player.getId(), firedBy(*player.getScoreData()));
    Sheet sheet = s.book.of(player.getId(), side, now);
    sheet.points = player.getScoreData() ? player.getScoreData()->m_score : 0;
    sheet.usualPoints = side.empty() ? 0 : static_cast<int>(points / side.size() + 0.5);
    world::IObject* const body = player.getDefaultVehicle();
    if (!body || !player.getIsAlive() || !body->getTemplate() || body->getTemplate()->getClassID() != world::CID_SoldierTemplate)
        return sheet;
    if (world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(body)))
        if (armor->getMaxHitPoints() > 0.0f)
            sheet.health = (std::max)(0, (std::min)(100, static_cast<int>(std::ceil(100.0f * armor->getHitPoints() / armor->getMaxHitPoints()))));
    world::Soldier& soldier = *static_cast<world::Soldier*>(body);
    sheet.breath = (std::max)(0, (std::min)(100, static_cast<int>(100.0f * soldier.getSprintStamina() + 0.5f)));
    const std::vector<world::IObject*>* const weapons = static_cast<const std::vector<world::IObject*>*>(soldier.getWeapons());
    for (world::IObject* const one : weapons ? *weapons : std::vector<world::IObject*>())
    {
        world::IWeaponObject* const weapon = one ? static_cast<world::IWeaponObject*>(one->queryInterface(world::IID_IWeaponObject)) : 0;
        const int size = weapon ? weapon->getMagSize() : 0;
        if (!weapon || size <= 0 || sheet.loads.size() >= 8)
            continue;                               // a knife
        Load load;
        load.name = combat::nameOf(one, 0);
        const int mags = (std::max)(0, weapon->getCurrentNrOfMags());
        load.rounds = (std::max)(0, weapon->getAmmoInMag(0));
        load.more = size > 1 ? (std::max)(0, mags - 1) : (std::max)(0, mags - 1);
        load.whole = (std::max)(1, weapon->getMaxNrOfMags());
        sheet.loads.push_back(load);
    }
    return sheet;
}

void hears(const Sheet& sheet)
{
    s_here.served = true;
    if (sheet.player < 0)
        return;
    s_here.sheet = sheet;
    ++s_here.number;
}

} // anonymous namespace

void hit(const world::IPlayer& by, const std::vector<world::IPlayer*>& inside, const std::string& weapon, double damage, double metres, bool kills)
{
    if (!on())
        return;
    const double now = clock();
    for (world::IPlayer* const one : inside)
        if (one)
            s.book.hit(by.getId(), one->getId(), now, damage, weapon, metres, kills, one->getTeam() != by.getTeam(), by.getName(), one->getName());
}

void wrecks(const world::IPlayer& by, const world::IObject& machine, const std::string& weapon, double metres)
{
    const world::IObject* const whole = world::getRootParent(&machine);
    if (on() && whole && whole->getTemplate())
        s.book.wrecks(by.getId(), clock(), whole->getTemplate()->getName(), weapon, metres);
}

void did(const world::IPlayer& by, Deed deed, Moment::What what, const world::IPlayer* whom)
{
    if (on())
        s.book.did(by.getId(), deed, what, clock(), whom ? whom->getName() : std::string());
}

void step()
{
    if (!hosts() || !on())
        return;
    const double now = clock();
    if (now - s.looked < kLook && now >= s.looked)
        return;
    s.looked = now;
    looks(now);
    GameServer* const server = serverOf();
    for (world::IPlayer* const player : world::playerManager->getPlayers())     // whoever hears of us may ask
    {
        if (!player || player->getIsAIPlayer() || !s.greeted.insert(player->getId()).second)
            continue;
        const std::string hello = write(Sheet());
        if (isLocal(player->getId()))
            hears(Sheet());
        else if (server && server->getClient(player->getId()) && server->knowsKits(player->getId()))
            server->sendDataBlock(player->getId(), kSheetBlock, hello.data(), static_cast<unsigned int>(hello.size()), true);
        else
            s.greeted.erase(player->getId());       // not yet, or never
    }
    for (auto it = s.asks.begin(); it != s.asks.end();)
    {
        Ask& ask = it->second;
        world::IPlayer* const who = world::playerManager->getPlayerFromId(it->first);
        world::IPlayer* const at = who ? world::playerManager->getPlayerFromId(ask.at) : 0;
        if (!at || now > ask.until || !may(*who, *at))
        {
            it = s.asks.erase(it);
            continue;
        }
        if (now >= ask.next)
        {
            ask.next = now + kSheet;
            const Sheet sheet = sheetOf(*at, now);
            if (isLocal(it->first))
                hears(sheet);
            else if (server && server->getClient(it->first) && server->knowsKits(it->first))
            {
                const std::string text = write(sheet);
                server->sendDataBlock(it->first, kSheetBlock, text.data(), static_cast<unsigned int>(text.size()), true);
            }
        }
        ++it;
    }
}

void roundBegins()
{
    s.book.clear();
    s.alive.clear();
    s.flags.clear();
}

void playerLeft(int player)
{
    s.book.leaves(player);
    s.alive.erase(player);
    s.asks.erase(player);
    s.greeted.erase(player);
}

void askReceived(world::IPlayer* player, const void* data, unsigned int size)
{
    if (!player || !data || size == 0 || size > 32 || !on())
        return;
    const std::string text(static_cast<const char*>(data), size);
    char* end = 0;
    const long at = text.compare(0, 5, "look ") == 0 ? std::strtol(text.c_str() + 5, &end, 10) : -1;
    if (at < 0 || at > 255 || (end && *end && *end != '\n'))
    {
        s.asks.erase(player->getId());
        return;
    }
    Ask& ask = s.asks[player->getId()];
    if (ask.at != at)
        ask.next = (std::max)(clock(), ask.next - 0.5 * kSheet);        // the next man comes a little sooner, and not as fast as one can click
    ask.at = static_cast<int>(at);
    ask.until = clock() + kAsked;
}

bool served() { return s_here.served; }
const Sheet& sheet() { return s_here.sheet; }
unsigned int number() { return s_here.number; }

void look(int player)
{
#if !DEDICATED
    world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    const double now = clock();
    if (!self || !s_here.served || (player == s_here.at && (player < 0 || (now - s_here.asked < 0.4 * kAsked && now >= s_here.asked))))
        return;
    if (player != s_here.at)
        s_here.sheet = Sheet(), ++s_here.number;
    s_here.at = player;
    s_here.asked = now;
    const std::string text = "look " + std::to_string(player);
    if (hosts())
        askReceived(self, text.data(), static_cast<unsigned int>(text.size()));
    else if (game)
        static_cast<GameClient*>(game)->sendBlock(kAskBlock, text.data(), static_cast<int>(text.size()));
#else
    (void)player;
#endif
}

void sheetReceived(const void* data, unsigned int size)
{
    Sheet sheet;
    if (data && size && read(std::string(static_cast<const char*>(data), size), sheet))
        hears(sheet);
}

void joins()
{
    const unsigned int number = s_here.number + 1;
    s_here = Here();
    s_here.number = number;
}

} // namespace records
} // namespace hfe
} // namespace dice
