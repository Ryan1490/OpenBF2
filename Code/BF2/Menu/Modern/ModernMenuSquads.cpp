// [CHOSEN, not recovered] See ModernMenuSquads.h and docs/squads.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuSquads.h"
#include "ModernMenuArming.h"
#include "ModernMenuCommanding.h"
#include "ModernMenuOrdering.h"
#include "ModernMenuRadio.h"

#include "../BF2HudManager.h"
#include "../HudQuestionManager.h"
#include "../MapContacts.h"
#include "../OwnSpawnPage.h"
#include "../HudExtended/HudExtended.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Game/Command/CommandEngine.h"
#include "../../Game/GameEvents/VoipPlayerMuteEvent.h"
#include "../../Game/GameLogic/SquadManager/ISquadInfo.h"
#include "../../Game/GameLogic/SquadManager/ISquadManager.h"
#include "../../Game/GameLogic/SquadManager/SquadOrder.h"
#include "../../Game/GameClient/InputComfort.h"
#include "../../Game/GameClient/ViewField.h"
#include "../../Game/GameServer/ServerInfo.h"
#include "../../Game/GameServer/ServerSettings.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGame.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/Kits/KitEngine.h"
#include "../../Game/Kits/WeaponVariants.h"
#include "../../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/ISoldier.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"
#include "../../Game/Objects/VehicleHudCompTemplate.h"
#include "../../Game/Objects/WeaponHudCompTemplate.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../Game/Pages/PageContents.h"
#include "../../Game/Squads/SquadEngine.h"
#include "../../Game/VoipClient/BF2VoipClient.h"
#include "../../IO/Network/NetworkManager.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <map>

namespace dice {
namespace hfe {

extern IGameLogic*         gameLogic;
extern hud::BF2HudManager* hudManager;
extern IBase*              squadManager;

namespace modern {
namespace squading {

namespace {

const int kSquads = 9;
using pages::contents;                          // which kit has the defibrillator, how long a call for a medic stands
int s_page = 0;
std::pair<int, int> s_stays(0, 0);              // the side and the squad whose lead he does not want
double s_namedAt = 0.0;                         // when he has given it to somebody else; 0: he has not

struct Call { int what; double at; };
std::map<int, Call> s_calls;                    // by the number of the player
squads::Falls       s_falls;

// Of the HUD: the match itself, the roses of the orders and of the radio, the choice of a weapon, what he writes. Not its maps and its lists.
bool inMatch(int mode) { return mode == 0 || (mode >= 7 && mode <= 10) || mode == 12; }

double seconds() { return g_system ? g_system->getWallClockTime() : 0.0; }
int callOf(int player)
{
    const std::map<int, Call>::const_iterator call = s_calls.find(player);
    return call != s_calls.end() && std::fabs(seconds() - call->second.at) < contents().number("squad.callSeconds") ? call->second.what : 0;
}

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }
ISquadManager* manager() { return static_cast<ISquadManager*>(squadManager); }
bool there(world::IPlayer& player) { return player.getIsAlive() || player.getIsManDown(); }

double apart(const Vec3& a, const Vec3& b)
{
    const double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

// `mine`: the leader sees what they hold; everybody sees how they are.
modernmenu::SquadMan manOf(world::IPlayer& player, world::IObject* from, bool mine, const spawning::Help& help)
{
    modernmenu::SquadMan man;
    man.player = player.getId();
    man.name = player.getName();
    man.kind = spawning::classOf(player, help, man.icon);
    man.leader = player.getIsSquadLeader();
    man.bot = player.getIsAIPlayer();
    man.talks = player.getIsTalking();
    man.muted = player.getIsMuted();

    squads::Mate mate;
    mate.alive = player.getIsAlive();
    mate.down = player.getIsManDown();
    const int left = s_falls.left(man.player, mate.down, squads::lead().lies, seconds());
    man.left = mate.down && gameLogic->isServer() ? (std::max)(0, static_cast<int>(std::ceil(player.getManDownTimeLeft()))) : left;      // who hosts the match knows it
    man.asks = mate.alive && !mate.down ? callOf(man.player) : 0;
    mate.asks = man.asks != 0;
    world::IObject* const body = there(player) ? player.getDefaultVehicle() : 0;
    if (body)
    {
        if (world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(body)))
            mate.health = armor->getMaxHitPoints() > 0.0f ? (std::max)(0.0f, (std::min)(1.0f, armor->getHitPoints() / armor->getMaxHitPoints())) : 0.0f;
        world::IObject* const seat = player.getVehicle();
        world::IObject* const vehicle = seat && seat != body ? world::getRootParent(seat) : 0;
        const Vec3& at = (vehicle ? vehicle : body)->getAbsolutePosition();
        man.x = at.x;
        man.z = at.z;
        if (from)
            man.metres = static_cast<int>(apart(at, from->getAbsolutePosition()) + 0.5);
        if (vehicle && vehicle != body)
        {
            world::IObjectTemplate* const kind = const_cast<world::IObjectTemplate*>(vehicle->getTemplate());
            world::VehicleHudCompTemplate* const hud = kind ? static_cast<world::VehicleHudCompTemplate*>(kind->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0;
            man.vehicle = hud ? modernmenu::vehicleName(hud->getHudSid(), help.text) : std::string();
            man.ride = static_cast<unsigned int>(vehicle->getObjectId());
            if (man.vehicle.empty() && kind)
                man.vehicle = spawning::plainName(kind->getName());
        }
        else if (mine)
        {
            world::ISoldier* const soldier = static_cast<world::ISoldier*>(body->queryInterface(world::IID_ISoldier));
            world::IObject* const weapon = soldier ? soldier->getActiveWeapon(0) : 0;
            const world::IObjectTemplate* const kind = weapon ? kits::baseOf(weapon->getTemplate()) : 0;
            if (kind)
                man.weapon = spawning::weaponName(kind->getName(), help);
        }
    }
    man.health = mate.health;
    man.state = static_cast<int>(squads::stateOf(mate));
    return man;
}

// The place gets the name of the flag that it is at.
modernmenu::SquadDuty placedAt(const Vec3& at, world::IObject* from, const modernmenu::MapCard* card)
{
    modernmenu::SquadDuty duty;
    duty.x = at.x;
    duty.z = at.z;
    if (from)
        duty.metres = static_cast<int>(apart(at, from->getAbsolutePosition()) + 0.5);
    double nearest = contents().number("squad.flagWithin");
    if (card)
        for (const modernmenu::CardFlag& flag : card->flags)
        {
            const double x = (flag.x - card->across(at.x)) * card->metres, z = (flag.y - card->down(at.z)) * card->metres;
            const double far = std::sqrt(x * x + z * z);
            if (far < nearest)
            {
                nearest = far;
                duty.place = flag.name;
            }
        }
    return duty;
}

// An order lies on a place, or on an object.
modernmenu::SquadDuty dutyOf(SquadOrder* order, world::IObject* from, const modernmenu::MapCard* card)
{
    modernmenu::SquadDuty duty;
    if (!order || order->orderId < 4 || order->orderId > 10)
        return duty;
    Vec3 at = order->points[0];
    if (order->targetNetId)
        if (world::IObject* const target = io::networkManager->getObject(order->targetNetId))
            at = target->getAbsolutePosition();
    if (at.x <= -3999.0f)                       // the game's word for "nowhere"
        return duty;
    duty = placedAt(at, from, card);
    duty.kind = order->orderId;
    return duty;
}

std::vector<world::IPlayer*> membersOf(int team, int squad)     // the list of the game is one that it writes anew each time
{
    const std::list<world::IPlayer*>& all = world::playerManager->getPlayersInSquad(team, squad);
    return std::vector<world::IPlayer*>(all.begin(), all.end());
}

// The squad beside him, who needs something first. `chief`: its leader, when that is one of them.
std::vector<modernmenu::SquadMan> menOf(world::IPlayer& player, world::IObject* from, bool mine, const spawning::Help& help, world::IPlayer*& chief)
{
    std::vector<modernmenu::SquadMan> men, sorted;
    std::vector<squads::Mate> mates;
    std::vector<world::IPlayer*> members = membersOf(player.getTeam(), player.getSquadId());
    members.erase(std::remove(members.begin(), members.end(), static_cast<world::IPlayer*>(0)), members.end());
    // By the numbers that the page gives them (numbersOf): the game has them in the order in which they came in last.
    std::sort(members.begin(), members.end(), [](world::IPlayer* a, world::IPlayer* b) { return a->getId() < b->getId(); });
    for (world::IPlayer* const one : members)
    {
        if (one == &player)
            continue;
        chief = one->getIsSquadLeader() ? one : chief;
        men.push_back(manOf(*one, from, mine, help));
        squads::Mate mate;
        mate.alive = one->getIsAlive();
        mate.down = one->getIsManDown();
        mate.asks = men.back().asks != 0;
        mate.health = static_cast<float>(men.back().health);
        mates.push_back(mate);
    }
    for (const std::size_t place : squads::byNeed(mates))
        sorted.push_back(men[place]);
    return sorted;
}

} // anonymous namespace

modernmenu::SquadMan man(world::IPlayer& player, const spawning::Help& help) { return manOf(player, 0, false, help); }

// Those are asked for whom a page shows already; here is only where they are when this picture is drawn, as the map of the game has it.
void whereNow(std::vector<modernmenu::CardStand>& all)
{
    if (!world::playerManager || !world::objectManager)
        return;
    const std::map<unsigned int, world::IObject*>& objects = world::objectManager->getAllRegisteredObjects();
    for (modernmenu::CardStand& one : all)
    {
        if (one.contact)
        {
            const contacts::Shown* const known = contacts::of(one.contact);
            one.there = true;                   // who is there no longer goes with the next look at the list
            one.alpha = known ? known->alpha : 0.0;
            if (known)
            {
                one.x = known->x;
                one.z = known->z;
                one.turn = known->turn;
            }
            continue;
        }
        if (one.zone)
        {
            one.there = command::zoneNow(one.zone, one.x, one.z);
            continue;
        }
        world::IObject* object = 0;
        if (one.thing)
        {
            const std::map<unsigned int, world::IObject*>::const_iterator known = objects.find(one.thing);
            object = known == objects.end() ? 0 : known->second;
            one.alpha = commanding::seenAlpha(one.thing);
        }
        else if (world::IPlayer* const player = one.player == modernmenu::CardStand::kSelf ? self() : one.player >= 0 ? world::playerManager->getPlayerFromId(one.player) : 0)
        {
            world::IObject* const body = there(*player) ? player->getDefaultVehicle() : 0;
            world::IObject* const seat = body ? player->getVehicle() : 0;
            object = seat && seat != body ? world::getRootParent(seat) : body;
            if (!object && one.player == modernmenu::CardStand::kSelf && flew())
                object = player->getFreeCamera();
        }
        one.there = object != 0;
        if (!object)
            continue;
        const Mat4& stands = object->getAbsoluteTransformation();
        one.x = stands.m[12];
        one.z = stands.m[14];
        one.turn = 57.2957795 * std::atan2(stands.m[8], stands.m[10]);      // as Bf2MenuMapNode::projectObject
    }
}

bool offered() { return functions::on(functions::PagesSquad); }
static bool s_flew = false;

bool open() { return s_page == 1 && offered(); }
void turnTo(int page)
{
    s_page = page;
    s_flew = false;                             // to another page by himself: from there on it is as after any death
}

bool standsIn()
{
    if (!offered() || !self())
        return false;
    const bool flies = roams();
    turnTo(1);
    arming::turnTo(1);
    commanding::turnTo(1);
    s_flew = flies;
    return true;
}

bool flew()
{
    world::IPlayer* const player = self();
    return s_flew && player && !player->getIsAlive() && serverInfo && serverInfo->m_block.allowFreeCam;
}

bool watches()
{
    world::IPlayer* const player = self();
    return player && player->getIsAlive() && hudManager && inMatch(hudManager->getMode());
}

bool plays()
{
    world::IPlayer* const player = self();
    return watches() && player->getSquadId() && !player->getIsCommander();
}

modernmenu::SquadDuty duty(SquadOrder* order, world::IObject* from, const modernmenu::MapCard* card) { return dutyOf(order, from, card); }
modernmenu::SquadDuty placed(const Vec3& at, world::IObject* from, const modernmenu::MapCard* card) { return placedAt(at, from, card); }

bool roams()
{
    world::IPlayer* const player = self();
    return player && !player->getIsAlive() && hudManager && hudManager->getMode() == 0 && hud::ownSpawnPage().roams;
}

bool lies()
{
    world::IPlayer* const player = self();
    return player && player->getIsAlive() && player->getIsManDown() && hudManager && hudManager->getMode() == 0 && functions::on(functions::HudDownScreen);
}

// He waits for a medic: how long he still can, and who is near.
static void fillDown(modernmenu::FieldScreen& now, world::IPlayer& player)
{
    const int all = serverSettings && gameLogic->isServer() ? static_cast<int>(serverSettings->getManDownTime() + 0.5f) : squads::lead().lies;
    now.down = true;
    now.left = gameLogic->isServer() ? (std::max)(0, static_cast<int>(std::ceil(player.getManDownTimeLeft()))) : s_falls.left(player.getId(), true, all, seconds());
    now.part = all > 0 && now.left >= 0 ? (std::min)(1.0, static_cast<double>(now.left) / all) : 0.0;
    now.gives = input_comfort::givesUp();
    world::IObject* const body = player.getDefaultVehicle();
    double nearest = contents().number("squad.medicWithin");
    if (!body || !world::playerManager)
        return;
    for (world::IPlayer* const one : world::playerManager->getPlayers())
    {
        world::IObject* const other = one && one != &player && one->getTeam() == player.getTeam() && one->getIsAlive() && !one->getIsManDown() && one->getKit() == contents().whole("squad.medicKit")
            ? one->getVehicle() : 0;
        const double far = other ? apart(other->getAbsolutePosition(), body->getAbsolutePosition()) : nearest;
        if (far >= nearest)
            continue;
        nearest = far;
        now.medic = one->getName();
        now.metres = static_cast<int>(far + 0.5);
    }
}

modernmenu::FieldScreen field(const spawning::Help& help)
{
    modernmenu::FieldScreen now;
    static const int kLevel = graphics::settingNamed("field.level"), kSquad = graphics::settingNamed("field.squad");
    now.level = static_cast<int>(squads::levelNamed(graphics::value(kLevel)));
    now.list = static_cast<int>(squads::showNamed(graphics::value(kSquad)));
    now.shown = plays() && spawning::interfaceDrawn() && dice::hfe::functions::on(dice::hfe::functions::HudSquadList);      // the page may be there for the damage numbers alone
    world::IPlayer* const player = self();
    now.roams = roams();
    now.pace = viewfield::flown();
    now.glides = viewfield::glides();
    now.bare = hud::extended::hides();
    if (lies())
        fillDown(now, *player);
    else if (player && player->getIsAlive() && !player->getIsManDown())
        s_falls.left(player->getId(), false, 0, seconds());         // who has not been seen standing has not been seen to fall: on a server he was told no seconds
    const command::JamState& jam = command::state().jam;            // docs/command-assets.md
    if ((jam.map || jam.lock) && player && player->getIsAlive() && spawning::interfaceDrawn())
    {
        float x = 0.0f, y = 0.0f, wide = 0.0f, high = 0.0f;
        now.jamMap = jam.map && command::mapDrawnAt(x, y, wide, high);
        now.jamLock = jam.lock;
        now.mapX = x + 0.5 * wide;
        now.mapY = y + 0.5 * high;
    }
    if (!now.shown)
        return now;
    now.says = !player->getIsTalking() ? 0 : bf2VoipClient && bf2VoipClient->getUsingLeaderChannel() ? 2 : 1;
    world::IPlayer* chief = 0;
    if (now.list != static_cast<int>(squads::Show::Never))
        now.men = menOf(*player, player->getVehicle(), false, help, chief);
    return now;
}

modernmenu::SquadScreen screen(const std::shared_ptr<const modernmenu::MapCard>& card, const spawning::Help& help)
{
    modernmenu::SquadScreen now;
    world::IPlayer* const player = self();
    if (!player || !manager() || !gameLogic)
        return now;
    const int team = player->getTeam(), number = player->getSquadId();
    now.flies = flew();
    world::IObject* const from = player->getIsAlive() && !player->getIsManDown() ? player->getVehicle() : now.flies ? player->getFreeCamera() : 0;
    now.alive = player->getIsAlive() && !player->getIsManDown();
    if (from)
    {
        now.x = from->getAbsolutePosition().x;
        now.z = from->getAbsolutePosition().z;
    }
    now.side = team;
    now.commands = player->getIsCommander();
    now.squadless = !number && !now.commands;
    now.views = kits::squadView();
    now.viewsAlive = kits::squadViewAlive();
    now.blind = now.views && !command::state().cameras;
    now.voices = !gameLogic->isServer() && serverInfo && serverInfo->m_block.voipEnabled;

    now.self = manOf(*player, 0, true, help);

    // A leader with room left asks whom he likes; a bot whose leader is another player stays where he is (Game/Squads/SquadEngine.cpp).
    const bool calls = number && player->getIsSquadLeader() && membersOf(team, number).size() < 6;
    const bool rooms = command::state().speaks;                 // there, a bot gives his place to a player
    for (int id = 0; id <= kSquads; ++id)
    {
        if (id && id == number)
            continue;
        const std::vector<world::IPlayer*> members = membersOf(team, id);
        ISquadInfo* const info = !id || members.empty() ? 0 : manager()->getSquadInfo(team, id);
        if (id && !info)
            continue;
        modernmenu::SquadOther other;
        other.id = id;
        other.name = info ? info->getSquadName() : std::string();
        other.asks = info && info->getIsPrivate();
        bool led = false, bots = false;
        for (world::IPlayer* const one : members)
            led = led || (one && one->getIsSquadLeader() && !one->getIsAIPlayer());
        for (world::IPlayer* const one : members)
            if (one && (id || (one != player && !one->getIsCommander())))
            {
                other.men.push_back(manOf(*one, 0, false, help));
                other.men.back().calls = calls && (!one->getIsAIPlayer() || !led);
                bots = bots || one->getIsAIPlayer();
            }
        std::stable_sort(other.men.begin(), other.men.end(), [](const modernmenu::SquadMan& a, const modernmenu::SquadMan& b) { return a.leader && !b.leader; });
        other.open = other.men.size() < 6 || (rooms && bots);
        if (!other.men.empty())
            now.others.push_back(other);
    }
    if (!now.others.empty() && !now.others.front().id)          // whoever has none comes last
        std::rotate(now.others.begin(), now.others.begin() + 1, now.others.end());
    ISquadInfo* const own = number ? manager()->getSquadInfo(team, number) : 0;
    if (!own)
        return now;

    now.number = number;
    now.name = own->getSquadName();
    now.locked = own->getIsPrivate();
    now.leads = player->getIsSquadLeader();
    world::IPlayer* chief = 0;
    now.men = menOf(*player, from, now.leads, help, chief);
    if (chief)
        now.leader = chief->getName();

    const squads::Lead lead = squads::lead();
    now.speaks = lead.names;
    now.botsLead = rooms;
    if (s_namedAt > 0.0 && !now.leads)          // he has made somebody else the leader: nobody asks him whether he wants to be it
    {
        s_stays = seconds() - s_namedAt < 10.0 ? std::make_pair(team, number) : s_stays;
        s_namedAt = 0.0;
    }
    if (s_stays.second && (s_stays.first != team || s_stays.second != number))      // of another squad he has not said it
        s_stays = std::make_pair(0, 0);
    now.stays = s_stays.second != 0;
    now.idle = lead.speaks && (lead.idle || (chief && chief->getIsAIPlayer()));
    now.untilNamed = chief && chief->getIsAIPlayer() ? 0 : lead.change;
    now.untilSpawn = lead.spawn;
    now.fromLeader = dutyOf(own->getSquadOrders(), from, card.get());
    now.fromCommander = dutyOf(own->getCommanderOrders(), from, card.get());
    now.fromCommander.asks = now.leads && now.fromCommander.kind != 0;
    static double s_ordered = 0.0;              // since when he has the order of the commander
    static std::pair<int, std::string> s_order;
    const std::pair<int, std::string> order_(now.fromCommander.kind, now.fromCommander.place);
    if (order_ != s_order || seconds() < s_ordered)
        s_ordered = seconds();
    s_order = order_;
    now.ordered = static_cast<int>(seconds() - s_ordered);
    static double s_since[4] = { -1.0, -1.0, -1.0, -1.0 };
    static const char* const kAsked[4] = { "artillery", "drone", "vehicle", "crate" };
    for (int type = 0; type < 4; ++type)
    {
        const SquadOrder* const order = own->getIsAccepted(static_cast<SquadOrderType>(type), static_cast<OrderType>(2)) ? own->getRequest(static_cast<SquadOrderType>(type)) : 0;
        s_since[type] = !order ? -1.0 : s_since[type] < 0.0 || s_since[type] > seconds() ? seconds() : s_since[type];
        if (now.leads)
            radio::stands(kAsked[type], order != 0, commanding::usedLately(kAsked[type]));
        if (!order)
            continue;
        modernmenu::SquadAsk one;
        one.name = kAsked[type];
        one.x = order->points[0].x;
        one.z = order->points[0].z;
        one.seconds = static_cast<int>(seconds() - s_since[type]);
        now.asks.push_back(one);
    }
    if (now.leads)
    {
        now.means = commanding::meansNow(help);
        now.log = radio::log();
        for (const modernmenu::SquadMeans& means : now.means)          // for those of a mod the game has no request that his map would show
            if (!means.id.empty() && means.placed && (means.answer == orders::AskWaits || means.answer == orders::AskPromised))
            {
                const std::map<std::string, orders::AskTold> all = radio::asks();
                const std::map<std::string, orders::AskTold>::const_iterator told = all.find(means.id);
                if (told == all.end())
                    continue;
                modernmenu::SquadAsk one;
                one.name = means.kind;
                one.title = means.name;
                one.x = told->second.x;
                one.z = told->second.z;
                one.seconds = static_cast<int>(told->second.since);
                now.asks.push_back(one);
            }
    }
    const command::State& told = command::state();
    static const std::pair<command::Job, int> kOrders[] = { { command::JobMove, 4 }, { command::JobTake, 5 }, { command::JobHold, 6 }, { command::JobRepair, 7 }, { command::JobDestroy, 8 } };
    for (const command::SquadState& state : told.squads)
        for (const auto& order : kOrders)
            if (state.squad == number && state.job == order.first && !now.fromLeader.kind && card)
            {
                const std::string place = ordering::placeCalled(state.target, card.get());
                for (const modernmenu::CardFlag& flag : card->flags)
                    if (flag.name == place)
                    {
                        Vec3 at = { static_cast<float>(flag.told.x), 0.0f, static_cast<float>(flag.told.z) };
                        at.y = spawning::groundAt(at.x, at.z);
                        now.mission = placedAt(at, from, card.get());
                        now.mission.kind = order.second;
                        now.mission.place = place;
                    }
            }
    for (modernmenu::SquadMan& one : now.men)
        for (const command::BotState& state : told.bots)
            if (state.player == one.player && state.job != command::JobNone)
            {
                one.job = command::jobName(state.job);
                one.place = ordering::placeCalled(state.target, card.get());
                one.why = state.why;
                one.progress = state.progress;
                one.away = state.metres;
                one.told = state.own;
            }
    // A player is told alone as a bot is: he sees it, and so does his leader.
    for (const command::PersonalState& state : told.personal)
    {
        Vec3 at = { static_cast<float>(state.x), 0.0f, static_cast<float>(state.z) };
        const bool follows = state.job == command::JobFollow;
        for (modernmenu::SquadMan& one : now.men)
            if (state.player == one.player)
            {
                const double x = one.x - state.x, z = one.z - state.z;
                one.job = command::jobName(state.job);
                one.place = follows ? std::string() : placedAt(at, 0, card.get()).place;
                one.away = follows ? 0 : static_cast<int>(std::sqrt(x * x + z * z) + 0.5);
                one.told = true;
            }
        if (state.player != player->getId())
            continue;
        if (follows && chief && there(*chief))
            at = (chief->getVehicle() ? chief->getVehicle() : chief->getDefaultVehicle())->getAbsolutePosition();
        at.y = spawning::groundAt(at.x, at.z);
        now.mine = placedAt(at, from, card.get());
        now.mine.kind = 4;
        for (const auto& order : kOrders)
            now.mine.kind = order.first == state.job ? order.second : now.mine.kind;
        now.mine.place = follows ? now.leader : now.mine.place;
        now.mine.job = command::jobName(state.job);
    }
    return now;
}

void calls(int event, unsigned short object)
{
    world::IObject* const body = io::networkManager ? io::networkManager->getObject(object) : 0;
    world::ISoldier* const soldier = body ? static_cast<world::ISoldier*>(body->queryInterface(world::IID_ISoldier)) : 0;
    world::IPlayer* const player = soldier ? soldier->getOccupingPlayer() : 0;
    if (!player || event == 50)                 // 50: whoever goes down says so by himself, and that is seen
        return;
    const Call call = { event == 47 ? 2 : event == 48 ? 3 : 1, seconds() };
    s_calls[player->getId()] = call;
}

void lead(int player)
{
    s_namedAt = seconds();
    squads::ask(squads::wishToName(player));
}

bool stayed()
{
    world::IPlayer* const player = self();
    return player && s_stays.second && s_stays.first == player->getTeam() && s_stays.second == player->getSquadId() && !player->getIsSquadLeader();
}

void stays()
{
    if (world::IPlayer* const player = self())
        s_stays = std::make_pair(player->getTeam(), player->getSquadId());
    if (hudManager && hudManager->getQuestionManager())
        hudManager->getQuestionManager()->removeQuestions(4, -1, true, 0.0f);      // he has answered the question of the game as well
}

void frees(int player)
{
    command::Order order;
    order.kind = command::OrderToBot;
    order.who = player;
    order.job = command::JobNone;
    command::send(order);
}

void take()
{
    world::IPlayer* const player = self();
    if (!player || !player->getSquadId() || !manager())
        return;
    s_stays = std::make_pair(0, 0);
    world::IPlayer* const chief = world::playerManager->getPlayerFromId(manager()->getSquadLeader(player->getTeam(), player->getSquadId()));
    if (chief && chief->getIsAIPlayer())        // as the question of the game itself (HudQuestionManager, 4)
        manager()->setSquadLeader(player->getTeam(), player->getSquadId(), player->getId(), false);
    else
        squads::ask(squads::wishToTake());
}

void remove(int player)
{
    world::IPlayer* const me = self();
    if (me && me->getIsSquadLeader() && manager() && player != me->getId())
        manager()->removeFromSquad(me->getTeam(), me->getSquadId(), player, true);
}

void invite(int player)
{
    world::IPlayer* const me = self();
    if (me && me->getIsSquadLeader() && manager())
        manager()->inviteToSquad(me->getTeam(), me->getSquadId(), player, true, false);
}

void mute(int player, bool on)
{
    world::IPlayer* const me = self();
    world::IPlayer* const other = me ? world::playerManager->getPlayerFromId(player) : 0;
    if (!other || other == me || !game || other->getIsMuted() == on)
        return;
    other->setIsMuted(on);                      // as the board of the scores does
    game->sendGameEvent(static_cast<unsigned int>(player), new VoipPlayerMuteEvent(on, me->getId(), player));
}

// As HudQuestionManager answers the same question: the order of the commander becomes that of the squad, or goes.
void answer(bool yes)
{
    world::IPlayer* const me = self();
    ISquadInfo* const squad = me && me->getIsSquadLeader() && manager() ? manager()->getSquadInfo(me->getTeam(), me->getSquadId()) : 0;
    SquadOrder* const order = squad ? squad->getCommanderOrders() : 0;
    if (!order || !hudManager)
        return;
    const int team = me->getTeam(), number = me->getSquadId();
    if (yes)
    {
        order->flag2C = true;
        manager()->issueSquadOrder(team, number, *order, false);
    }
    if (game)
    {
        const std::string message(yes ? "roger_that" : "negative");
        game->radioMessage(static_cast<TargetChannel>(14), message, me, manager()->getCommander(team), true, false);
    }
    hudManager->sendRequestEvent(team, number, static_cast<RequestEvent::RequestTypes>(yes ? 2 : 3));
    manager()->setIsAccepted(team, number, false, static_cast<OrderType>(1), static_cast<SquadOrderType>(5), false);
    if (hudManager->getQuestionManager())
        hudManager->getQuestionManager()->removeQuestions(2, -1, true, 0.0f);
}

} // namespace squading
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
