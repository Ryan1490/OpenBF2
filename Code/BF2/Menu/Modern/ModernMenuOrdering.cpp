// [CHOSEN, not recovered] See ModernMenuOrdering.h and docs/orders.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuOrdering.h"
#include "ModernMenuSquads.h"

#include "../BF2HudManager.h"
#include "../OwnWheel.h"
#include "../../Core/EventManager.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Game/Command/CommandEngine.h"
#include "../../Game/Command/DropVehicles.h"
#include "ModernMenuCommanding.h"
#include "ModernMenuRadio.h"
#include "../../Game/GameEvents/SquadRights.h"
#include "../../Game/GameLogic/SquadManager/ISquadInfo.h"
#include "../../Game/GameLogic/SquadManager/ISquadManager.h"
#include "../../Game/GameLogic/SquadManager/SquadOrder.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/Main/ViewNow.h"
#include "../../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "../../Game/Objects/IControlPoint.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"
#include "../../Game/Objects/VehicleHudCompTemplate.h"
#include "../../Game/Orders/OrderWheel.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../Game/Pages/PageContents.h"
#include "../../IO/Input/PlayerInput.h"
#include "../../IO/Network/INetworkable.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace dice {
namespace hfe {

extern IGameLogic*         gameLogic;
extern hud::BF2HudManager* hudManager;
extern IBase*              squadManager;

namespace modern {
namespace ordering {

namespace {

using pages::contents;                          // which slices the wheel has, and how far it reaches
const int   kSquads = 9;

// As contents.con has them.
void dress(orders::Wheel& wheel)
{
    std::vector<orders::Deed> deeds;
    std::vector<orders::Means> asks;
    for (const std::string& name : contents().list("wheel.orders"))
        for (int i = 0; i < orders::kDeeds; ++i)
            if (name == orders::nameOf(static_cast<orders::Deed>(i)))
                deeds.push_back(static_cast<orders::Deed>(i));
    for (const std::string& name : contents().list("wheel.asks"))
        for (int i = 0; i < orders::kMeans; ++i)
            if (name == orders::nameOf(static_cast<orders::Means>(i)))
                asks.push_back(static_cast<orders::Means>(i));
    wheel.has(deeds, asks);
}

struct Seat { int number, id; bool bot; };      // of the list beside the wheel: a soldier or a squad

struct State
{
    orders::Wheel wheel;
    orders::Aim   aim;
    std::string   vehicle;                      // the template of what he aims at
    int           flag = -1;                    // the number of the control point
    int           metres = 0;
    bool          held = false;                 // his key is still down since the last time
    int           up = 0;                       // steps without it
    bool          fire = true, second = true;   // as they were in the step before: what he holds down when it opens does nothing
    bool          numbers[10] = {};
    std::vector<Seat> seats;
} s;

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }
ISquadManager* manager() { return static_cast<ISquadManager*>(squadManager); }

float flat(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }
float apart(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

orders::Chair chairOf(world::IPlayer* player)
{
    if (!player || !player->getIsAlive() || player->getIsManDown())
        return orders::Member;
    return player->getIsCommander() ? orders::Commander : player->getIsSquadLeader() && player->getSquadId() ? orders::Leader : orders::Member;
}

world::IPlayer* leaderOf(int team, int squad) { return world::playerManager->getPlayerFromId(manager()->getSquadLeader(team, squad)); }

int sideOf(int team) { return !team ? 0 : self() && team == self()->getTeam() ? 1 : 2; }

// What the rose of the game would find; then the flag that stands there, or on which his view rests although it is far away.
void look(world::IPlayer& player)
{
    s.aim = orders::Aim();
    s.vehicle.clear();
    s.flag = -1;
    s.metres = 0;
    world::IObject* object = 0;
    Vec3 at = { 0.0f, 0.0f, 0.0f };
    const Vec3 from = player.getVehicle()->getAbsolutePosition();
    if (hudManager->findSpottedTarget(object, at, static_cast<float>(contents().number("wheel.reach")), false))
    {
        s.aim.kind = orders::Aim::Ground;
        world::IObject* const root = object ? world::getRootParent(object) : 0;
        const world::IObjectTemplate* const made = root ? root->getTemplate() : 0;
        world::IPlayerControlObject* const seat = root ? static_cast<world::IPlayerControlObject*>(root->queryInterface(world::IID_IPlayerControlObject)) : 0;
        const bool post = made && made->getClassID() == world::CID_RemoteControlledObjectTemplate;
        if (made && (post || (seat && made->getClassID() != world::CID_SoldierTemplate)))
        {
            s.aim.kind = post ? orders::Aim::Post : orders::Aim::Machine;
            s.aim.side = seat ? sideOf(seat->getTeam()) : 0;
            s.vehicle = made->getName();
            if (io::INetworkable* const known = root->getNetworkable())
                s.aim.object = known->m_networkableId;
            if (world::IArmorGLComp* const armor = static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(root)))
                s.aim.broken = armor->getHitPoints() < 0.98f * armor->getMaxHitPoints();
        }
    }
    const std::map<unsigned int, world::IObject*>* const points = gameLogic->getControlPointMap();
    const Mat4& camera = viewnow::sight().camera;
    float best = 1.0e9f;
    for (const auto& one : points ? *points : std::map<unsigned int, world::IObject*>())
    {
        world::IControlPoint* const point = one.second ? static_cast<world::IControlPoint*>(one.second->queryInterface(world::IID_IControlPoint)) : 0;
        if (!point || s.aim.kind == orders::Aim::Machine || s.aim.kind == orders::Aim::Post)
            continue;
        const Vec3 stands = one.second->getAbsolutePosition();
        const float away = apart(stands, from), dx = stands.x - camera.m[12], dy = stands.y + 4.0f - camera.m[13], dz = stands.z - camera.m[14];
        const float ahead = (dx * camera.m[8] + dy * camera.m[9] + dz * camera.m[10]) / (std::max)(1.0f, std::sqrt(dx * dx + dy * dy + dz * dz));
        const bool there = s.aim.kind == orders::Aim::Ground && flat(stands, at) < 35.0f, seen = away > 40.0f && ahead > 0.9988f;       // within 2.8 degrees
        if (!there && !seen)
            continue;
        const float worth = there ? flat(stands, at) : 100.0f + 1.0e5f * (1.0f - ahead);
        if (worth >= best)
            continue;
        best = worth;
        s.flag = static_cast<int>(one.first);
        s.aim.kind = orders::Aim::Flag;
        s.aim.side = sideOf(point->getTeam());
        if (seen && !there)
            at = stands;
    }
    s.aim.x = at.x;
    s.aim.y = at.y;
    s.aim.z = at.z;
    if (s.aim.kind != orders::Aim::Nothing)
        s.metres = static_cast<int>(apart(at, from) + 0.5f);
}

// Who has which number: soldiers from 2 on, for he himself is the first; squads have one of their own.
void seat(world::IPlayer& player)
{
    s.seats.clear();
    if (s.wheel.chair() == orders::Commander)
    {
        for (int squad = 1; squad <= kSquads; ++squad)
            if (world::playerManager->getNrOfPlayersInSquad(player.getTeam(), squad) > 0)
                s.seats.push_back(Seat{ squad, squad, false });
        return;
    }
    int number = 2;
    const std::list<world::IPlayer*>& members = world::playerManager->getPlayersInSquad(player.getTeam(), player.getSquadId());
    for (world::IPlayer* const one : std::vector<world::IPlayer*>(members.begin(), members.end()))
        if (one && one != &player)
            s.seats.push_back(Seat{ number++, one->getId(), one->getIsAIPlayer() });
}

void opens(world::IPlayer& player)
{
    dress(s.wheel);
    s.wheel.opens(chairOf(&player), static_cast<int>(command::drops::known().size()));      // docs/command-assets.md: one of them, or whichever the original has
    s.up = 0;
    s.fire = s.second = true;
    for (bool& one : s.numbers)
        one = true;
    look(player);
    seat(player);
}

// The one of his squads that is nearest to there: whom a commander means who has chosen none.
int nearestSquad(world::IPlayer& player, const orders::Aim& aim)
{
    int best = -1;
    float nearest = 1.0e9f;
    const Vec3 at = { aim.x, aim.y, aim.z };
    for (int squad = 1; squad <= kSquads; ++squad)
    {
        if (world::playerManager->getNrOfPlayersInSquad(player.getTeam(), squad) <= 0)
            continue;
        world::IPlayer* const leader = leaderOf(player.getTeam(), squad);
        world::IObject* const body = leader && leader->getIsAlive() ? leader->getVehicle() : 0;
        const float away = body ? flat(body->getAbsolutePosition(), at) : 1.0e8f;
        if (away < nearest)
        {
            nearest = away;
            best = squad;
        }
    }
    return best;
}

void meant(world::IPlayer& player, std::vector<int>& bots, std::vector<int>& squads)
{
    for (const Seat& one : s.seats)
        if (s.wheel.picked(one.number))
        {
            if (s.wheel.chair() == orders::Commander)
                squads.push_back(one.id);
            else if (one.bot)
                bots.push_back(one.id);
        }
    if (s.wheel.chair() == orders::Commander && squads.empty() && nearestSquad(player, s.aim) > 0)
        squads.push_back(nearestSquad(player, s.aim));
}

// The vehicle on which the wheel of the mouse stands; empty: whichever is ready.
std::string ridePicked()
{
    const int at = s.wheel.ride();
    return at < 0 || at >= static_cast<int>(command::drops::known().size()) ? std::string() : command::drops::known()[at].vehicle;
}

void send(world::IPlayer& player, const orders::Act& act, const orders::Aim& aim)
{
    const Vec3 there = { aim.x, aim.y, aim.z };
    world::IObject* const body = act.where == orders::Act::AtHimself ? player.getVehicle() : 0;
    if (act.where == orders::Act::AtHimself && !body)
        return;                                 // he waits to come in: there is no place where he is
    const Vec3 at = body ? body->getAbsolutePosition() : there;
    if (act.kind == orders::Act::ToSquad || act.kind == orders::Act::FromCommander || act.kind == orders::Act::Request)
    {
        SquadOrder order;
        std::memset(static_cast<void*>(&order), 0, sizeof order);
        order.orderId = act.order;
        order.points[0] = at;                   // as the rose of the game: a place, and no object
        order.flag2C = act.kind != orders::Act::FromCommander;
        if (!squadrights::isKnownOrder(act.kind == orders::Act::Request ? squadrights::kRequest : act.kind == orders::Act::ToSquad ? squadrights::kSquadOrder : squadrights::kCommanderOrder,
                                       act.order, false))
            return;                             // the server asks the same of others; here he may be the server himself
        if (act.kind == orders::Act::Request)
        {
            if (act.order == orders::AsksVehicle && !command::drops::known().empty() && command::state().speaks)       // the game has no word for which one
            {
                command::Order wish;
                wish.kind = command::OrderWish;
                wish.pick = ridePicked();
                command::send(wish);
            }
            static const char* const kAsked[4] = { "artillery", "drone", "vehicle", "crate" };         // by GameOrder
            if (act.order >= 0 && act.order < 4)
                radio::asked(kAsked[act.order], at);
            hudManager->requestAt(act.order, at);           // with what the game asks first: a commander, whether the place will do
            return;
        }
        if (act.kind == orders::Act::ToSquad)
        {
            manager()->issueSquadOrder(player.getTeam(), player.getSquadId(), order, false);
            return;
        }
        manager()->issueCommanderOrder(player.getTeam(), act.who, order, false);
        unsigned int told[3] = { static_cast<unsigned int>(act.who), 0xC57A0000u, 0u };          // BF2HudManager::sendOrder
        eventManager->postEvent(ECHud, 25, told, 0.0f);
        return;
    }
    if (act.kind == orders::Act::Use && act.job == command::AssetVehicle && !ridePicked().empty() && command::state().speaks)
    {
        commanding::pick(ridePicked());
        commanding::use(modernmenu::CommandAsset::Vehicle, at.x, at.z, std::vector<int>(), 0, -1, std::vector<std::pair<double, double>>());
        return;
    }
    if (act.kind == orders::Act::Use)           // as from the map of the game, so that every server knows it
    {
        static const int kOfGame[command::kAssets] = { 4, 1, 0, 3, 2 };
        hudManager->useAt(kOfGame[act.job], at);
        return;
    }
    command::Order order;
    order.kind = act.kind == orders::Act::Bot ? command::OrderToBot : command::OrderStance;
    order.who = act.who < 0 ? command::kEveryone : act.who;
    order.job = act.kind == orders::Act::Bot ? act.job : command::JobNone;
    order.stance = act.kind == orders::Act::Stance ? act.job : command::StanceFree;
    if (act.where != orders::Act::Nowhere)
    {
        order.hasPlace = true;
        order.x = at.x;
        order.y = at.y;
        order.z = at.z;
    }
    command::send(order);
}

// The slice on which the mouse is. true: something was sent.
bool gives()
{
    world::IPlayer* const player = self();
    const orders::Chair chair = s.wheel.chair();
    if (!player || chairOf(player) != chair || !manager())
        return false;
    std::vector<int> bots, squads;
    meant(*player, bots, squads);
    const int deed = s.wheel.deed(), means = s.wheel.means();
    const std::vector<orders::Act> acts = means >= 0 ? orders::actsOf(chair, static_cast<orders::Means>(means), s.aim)
        : deed >= 0 ? orders::actsOf(chair, static_cast<orders::Deed>(deed), s.aim, bots, squads) : std::vector<orders::Act>();
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    if (s_tells)
        std::fprintf(stderr, "Orders: %s, %d thing(s) sent, aim %d side %d at %.0f/%.0f/%.0f, %d m\n", means >= 0 ? orders::nameOf(static_cast<orders::Means>(means)) : deed >= 0 ? orders::nameOf(static_cast<orders::Deed>(deed)) : "nothing",
                     static_cast<int>(acts.size()), s.aim.kind, s.aim.side, s.aim.x, s.aim.y, s.aim.z, s.metres), std::fflush(stderr);
    if (means >= 0 && chair == orders::Leader)  // from here he says nothing of how he would like to have it
        commanding::wished(orders::nameOf(static_cast<orders::Means>(means)), std::vector<int>());
    for (const orders::Act& act : acts)
        send(*player, act, s.aim);
    return !acts.empty();
}

bool offered()
{
    static const int s_setting = graphics::settingNamed("field.wheel");
    return functions::on(functions::HudOrderWheel) && graphics::value(s_setting) != "original";
}

bool key(bool down)
{
    if (s.wheel.isOpen())
    {
        s.up = down ? 0 : s.up + 1;
        if (s.up > 1 || chairOf(self()) != s.wheel.chair())
            closes();
        return true;
    }
    if (!down)
        s.held = false;
    if (!down || s.held)
        return down;                            // the rose does not open behind a wheel that has just been used
    world::IPlayer* const player = self();
    if (!offered() || !gameLogic || !manager() || chairOf(player) == orders::Member || (hudManager->getMode() != 0 && hudManager->getMode() != 10))
        return false;
    s.held = true;
    opens(*player);
    return true;
}

void moves(long x, long y)
{
    if (s.wheel.isOpen())
    {
        const float counts = (std::max)(1.0f, static_cast<float>(contents().number("wheel.mouse")));       // from the middle to the rim
        s.wheel.moves(static_cast<float>(x) / counts, static_cast<float>(y) / counts);
    }
}

bool pressed(const io::PlayerInput& input, int which) { return (input.mappingFlags & (1ULL << which)) && input.inputs[which] != 0.0f; }

bool takes(io::PlayerInput& input)
{
    if (!s.wheel.isOpen())
        return false;
    const bool fire = pressed(input, io::PIFire), second = pressed(input, io::PIAltFire);
    const bool gave = fire && !s.fire, leaves = second && !s.second;
    s.fire = fire;
    s.second = second;
    for (int number = 1; number <= 9; ++number)
    {
        const bool down = pressed(input, io::PIWeaponSelect1 + number - 1);
        if (down && !s.numbers[number])
            for (const Seat& one : s.seats)
                if (one.number == number)
                    s.wheel.picks(number);
        s.numbers[number] = down;
    }
    if (pressed(input, io::PINextItem))
        s.wheel.rolls(1);
    if (pressed(input, io::PIPrevItem))
        s.wheel.rolls(-1);
    for (const int which : { static_cast<int>(io::PIMouseLookX), static_cast<int>(io::PIMouseLookY), static_cast<int>(io::PICameraX), static_cast<int>(io::PICameraY),
                             static_cast<int>(io::PIFire), static_cast<int>(io::PIAltFire), static_cast<int>(io::PINextItem), static_cast<int>(io::PIPrevItem) })
        input.setInput(static_cast<io::PlayerInputMap>(which), 0.0f);
    for (int number = 0; number < 9; ++number)
        input.setInput(static_cast<io::PlayerInputMap>(io::PIWeaponSelect1 + number), 0.0f);
    if (leaves || (gave && gives()))
        closes();
    return true;
}

} // anonymous namespace

void begins()
{
    hud::OwnWheel& hook = hud::ownWheel();
    hook.key = &key;
    hook.moves = &moves;
    hook.takes = &takes;
}

bool gives(const orders::Aim& aim, int deed, int means, int who)
{
    world::IPlayer* const player = self();
    // From his page a commander orders also while he waits to come in: every server takes that of him (0x53CD60 asks who has the post, and no more).
    const orders::Chair chair = player && player->getIsCommander() ? orders::Commander : chairOf(player);
    if (chair == orders::Member || !manager() || !hudManager)
        return false;
    std::vector<int> bots, squads;
    if (chair == orders::Leader && who >= 0)
        bots.push_back(who);
    if (chair == orders::Commander && (who > 0 || nearestSquad(*player, aim) > 0))
        squads.push_back(who > 0 ? who : nearestSquad(*player, aim));
    const std::vector<orders::Act> acts = means >= 0 ? orders::actsOf(chair, static_cast<orders::Means>(means), aim)
        : deed >= 0 ? orders::actsOf(chair, static_cast<orders::Deed>(deed), aim, bots, squads) : std::vector<orders::Act>();
    for (const orders::Act& act : acts)
        send(*player, act, aim);
    return !acts.empty();
}

// From the map of his squad: a leader sends all of it there, or some of its bots.
bool gives(double x, double z, int deed, int means, const std::vector<int>& bots, const modernmenu::MapCard* card)
{
    world::IPlayer* const player = self();
    if (chairOf(player) != orders::Leader || !manager() || !hudManager)
        return false;
    orders::Aim aim;
    aim.kind = orders::Aim::Ground;
    double nearest = 45.0, east = 0.0, north = 0.0;
    if (deed == orders::Mount && spawning::emptyNear(x, z, nearest, east, north))       // who presses on a vehicle means the vehicle
    {
        aim.kind = orders::Aim::Machine;
        aim.x = static_cast<float>(east);
        aim.z = static_cast<float>(north);
    }
    else if (card)
        for (const modernmenu::CardFlag& flag : card->flags)
            if (std::hypot(flag.told.x - x, flag.told.z - z) < nearest)     // whoever presses on a flag means the flag
            {
                nearest = std::hypot(flag.told.x - x, flag.told.z - z);
                aim.kind = orders::Aim::Flag;
                aim.side = sideOf(flag.team);
                aim.x = static_cast<float>(flag.told.x);
                aim.z = static_cast<float>(flag.told.z);
            }
    if (aim.kind == orders::Aim::Ground)
    {
        aim.x = static_cast<float>(x);
        aim.z = static_cast<float>(z);
    }
    aim.y = spawning::groundAt(aim.x, aim.z);
    const std::vector<orders::Act> acts = means >= 0 ? orders::actsOf(orders::Leader, static_cast<orders::Means>(means), aim)
        : deed >= 0 ? orders::actsOf(orders::Leader, static_cast<orders::Deed>(deed), aim, bots, std::vector<int>()) : std::vector<orders::Act>();
    for (const orders::Act& act : acts)
        send(*player, act, aim);
    return !acts.empty();
}

bool asks(int means)
{
    world::IPlayer* const player = self();
    if (chairOf(player) != orders::Leader || s.wheel.isOpen())
        return false;
    look(*player);
    return gives(s.aim, -1, means, -1);
}

std::string placeCalled(const std::string& told, const modernmenu::MapCard* card)
{
    const auto lower = [](std::string text) {
        for (char& one : text)
            one = static_cast<char>(one >= 'A' && one <= 'Z' ? one + 32 : one);
        return text;
    };
    const std::string all = lower(told);
    // What no flag is called after, for the page to say in his language: CommanderBrain.cpp.
    static const std::pair<const char*, const char*> kSaid[] = { { "his_leader", "@told.leader" }, { "his_place", "@told.here" }, { "where_he_is", "@told.here" },
                                                                 { "a_vehicle", "@told.vehicle" }, { "their_vehicle", "@told.theirs" } };
    for (const auto& one : kSaid)
        if (all == one.first)
            return one.second;
    if (all.compare(0, 5, "near_") == 0)            // a place that has none itself, by the flag beside it
    {
        const std::string flag = placeCalled(told.substr(5), card);
        return flag.empty() || flag[0] == '@' ? flag : "@told.near|" + flag;
    }
    for (const char* const side : { "our_", "their_" })
        for (int post = 0; post < command::kPosts; ++post)
            if (all == std::string(side) + command::postName(post))
                return std::string("@post.") + (side[0] == 'o' ? "our." : "their.") + command::postName(post);
    if (card)
        for (const modernmenu::CardFlag& flag : card->flags)
        {
            const std::string key = lower(flag.told.name);
            const std::size_t from = key.rfind('_');
            const std::string last = from == std::string::npos ? key : key.substr(from + 1);
            if (last.size() > 2 && all.find(last) != std::string::npos)
                return flag.name;
        }
    // an area of the bots where no flag stands: "CPNAME_DV_SP16_waterfall"
    return told.empty() || told == "-" ? std::string() : modernmenu::flagName(told, [](const std::string&, const std::string& otherwise) { return otherwise; });
}

bool open() { return s.wheel.isOpen(); }
void closes() { s.wheel.closes(); }

void frame()
{
    if (s.wheel.isOpen() && (!hudManager || !gameLogic || chairOf(self()) != s.wheel.chair()))
        closes();                               // he has died, or leads nobody any more
}

modernmenu::FieldWheel wheel(const std::shared_ptr<const modernmenu::MapCard>& card, const spawning::Help& help)
{
    modernmenu::FieldWheel shown;
    world::IPlayer* const player = self();
    if (!s.wheel.isOpen() || !player || !player->getVehicle())
        return shown;
    const orders::Chair chair = s.wheel.chair();
    shown.open = true;
    shown.commander = chair == orders::Commander;
    shown.deed = s.wheel.slice();
    shown.means = s.wheel.ask();
    shown.x = s.wheel.x();
    shown.y = s.wheel.y();
    for (const orders::Deed deed : s.wheel.deeds())
    {
        modernmenu::FieldSlice one;
        one.name = orders::nameOf(deed);
        one.off = !orders::makesSense(chair, deed, s.aim);
        if (deed == orders::Destroy && s.aim.side == 1 && (s.aim.kind == orders::Aim::Post || s.aim.kind == orders::Aim::Machine))
            one.name = "repair";
        shown.deeds.push_back(one);
    }
    static const int kAssets[orders::kMeans] = { command::AssetArtillery, command::AssetDrone, command::AssetCrate, command::AssetVehicle };
    const command::State& told = command::state();
    for (const orders::Means means : s.wheel.asks())
    {
        modernmenu::FieldSlice one;
        one.name = orders::nameOf(means);
        one.off = s.aim.kind == orders::Aim::Nothing;
        for (const command::TimerState& timer : told.timers)
            if (timer.asset == kAssets[means])
                one.left = command::secondsLeft(timer.left);
        shown.meansOf.push_back(one);
    }
    if (s.wheel.ride() >= 0)
    {
        std::vector<modernmenu::CommandRide> rides;
        commanding::ridesNow(rides, help);
        for (std::size_t i = 0; i < rides.size(); ++i)
        {
            modernmenu::FieldRide one;
            one.name = rides[i].name;
            one.icon = rides[i].icon;
            one.why = rides[i].why;
            one.left = rides[i].left;
            one.remain = rides[i].remain;
            one.on = s.wheel.ride() == static_cast<int>(i);
            shown.rides.push_back(one);
        }
    }
    if (s.aim.kind == orders::Aim::Flag && card)
        for (const modernmenu::CardFlag& flag : card->flags)
            if (flag.told.id == s.flag)
                shown.target = flag.name;
    std::string picture;
    if (!s.vehicle.empty())
        shown.target = spawning::vehicleCalled(s.vehicle, help, picture);
    shown.kind = s.aim.kind == orders::Aim::Nothing ? "nothing" : (s.aim.kind == orders::Aim::Flag ? "flag" : s.aim.kind == orders::Aim::Machine ? "machine"
               : s.aim.kind == orders::Aim::Post ? "post" : "ground") + (s.aim.kind == orders::Aim::Ground ? std::string() : std::to_string(s.aim.side));
    shown.metres = s.aim.kind == orders::Aim::Nothing ? -1 : s.metres;
    const int nearest = shown.commander && s.wheel.picks().empty() ? nearestSquad(*player, s.aim) : -1;
    for (const Seat& seat : s.seats)
    {
        modernmenu::FieldSeat one;
        one.number = seat.number;
        one.picked = s.wheel.picked(seat.number) || seat.id == nearest;
        if (shown.commander)
        {
            ISquadInfo* const info = manager()->getSquadInfo(player->getTeam(), seat.id);
            world::IPlayer* const leader = leaderOf(player->getTeam(), seat.id);
            one.name = info ? info->getSquadName() : std::string();
            one.men = world::playerManager->getNrOfPlayersInSquad(player->getTeam(), seat.id);
            one.about = leader ? std::string(leader->getName()) : std::string();
            one.away = !leader || !leader->getIsAlive();
        }
        else if (world::IPlayer* const mate = world::playerManager->getPlayerFromId(seat.id))
        {
            const modernmenu::SquadMan man = squading::man(*mate, help);
            one.name = man.name;
            one.about = man.kind;
            one.health = man.health;
            one.away = !mate->getIsAlive() || mate->getIsManDown();
            one.deaf = !seat.bot;               // an order to one alone reaches a bot; a player gets those of the squad
            if (world::IObject* const body = mate->getIsAlive() ? mate->getVehicle() : 0)
                one.metres = static_cast<int>(apart(body->getAbsolutePosition(), player->getVehicle()->getAbsolutePosition()) + 0.5f);
        }
        shown.seats.push_back(one);
    }
    ISquadInfo* const own = !shown.commander && player->getSquadId() ? manager()->getSquadInfo(player->getTeam(), player->getSquadId()) : 0;
    shown.title = own ? std::to_string(player->getSquadId()) + " " + own->getSquadName() : std::string();
    return shown;
}

} // namespace ordering
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
