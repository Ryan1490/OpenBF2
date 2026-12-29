// [CHOSEN, not recovered] See ModernMenuCommanding.h and docs/commander.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuCommanding.h"
#include "ModernMenuArming.h"
#include "ModernMenuHeard.h"
#include "ModernMenuOrdering.h"
#include "ModernMenuPlayer.h"
#include "ModernMenuRadio.h"
#include "ModernMenuSquads.h"

#include "../BF2HudManager.h"
#include "../Bf2MenuMapNode.h"
#include "../MapContacts.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Game/Command/AssetEngine.h"
#include "../../Game/Command/DropVehicles.h"
#include "../../Game/Command/CommandEngine.h"
#include "../../Game/Command/Reach.h"
#include "../../Game/Common/ClientVoteManager.h"
#include "../../Game/GameLogic/SquadManager/ISquadInfo.h"
#include "../../Game/GameLogic/SquadManager/ISquadManager.h"
#include "../../Game/GameLogic/SquadManager/SquadOrder.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGame.h"
#include "../../Game/IGameLogic.h"
#include "../../IO/Network/INetworkable.h"
#include "../../Game/Kits/KitEngine.h"
#include "../../Game/Kits/SpawnCamera.h"
#include "../../Game/Main/ViewNow.h"
#include "../../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "../../Game/Objects/GameLogicComp/AbilityRadar.h"
#include "../../Game/Objects/GameLogicComp/AbilityRadarPolicy.h"
#include "../../Game/Objects/GameLogicComp/IAbilityGLComp.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/VehicleHudCompTemplate.h"
#include "../../Game/Command/Orbit.h"
#include "../../Game/Orders/OrderWheel.h"
#include "../../Game/Orders/PlanEngine.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../Game/Pages/PageContents.h"
#include "../../RendMisc/ShownThing.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Sound/BfSound.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <set>

namespace dice {
namespace hfe {

extern IGameLogic*         gameLogic;
extern hud::BF2HudManager* hudManager;
extern IBase*              squadManager;

namespace modern {
namespace commanding {

namespace {

const int kSquads = 9;
const int kPage = 3;
using pages::contents;                              // the keys of his page, and how far apart the shells of the original guns come down
// By the number of the request of the game; the last one is asked for by nobody.
const char* const kAssets[5] = { "artillery", "drone", "vehicle", "crate", "scan" };
const int kAssetOfLink[5] = { command::AssetArtillery, command::AssetDrone, command::AssetVehicle, command::AssetCrate, command::AssetScan };

struct State
{
    int page = 0;
    int    holds = -1;                              // CommandAsset::number of what he sets or aims with
    bool   broken = false;                          // cameraBroken
    double goesAt = -10.0, fliesAt = -1.0;          // when the server has last told how the drone looks, and since when the game has it in the air; below 0: it is not
    std::vector<meme::MapSeen> seen;                // the enemies that are known, looked for with every picture while a page with a map is there
    bool jams = false;                              // the enemy jams something of his, and that is heard
    std::vector<meme::MapFall> falls;               // and what falls out of the sky for his side
    std::vector<meme::MapShell> shells;             // likewise what flies there and is on the map: the shells of some mods
    struct Blow { int number; double x, z, at; };
    std::vector<Blow> blows;                        // where one of them has come down just now
    std::map<int, double> asked;                    // when a request was first seen: squad * 10 + type
    double since = 0.0;                             // of who commands: when he was first seen there
    bool   sky = false;
    double toldAt = 0.0;                            // when the server was told where he looks
    float  toldX = 1.0e9f, toldZ = 1.0e9f, above = 160.0f, nearest = 0.0f;
    int    chief = -1;
    bool   lived = false;                           // he has been in the match since the level or the round began
    bool   ship = false;                            // he looks from what flies for him:
    int    shipNumber = 0;                          // that one, and where it looks
    float  lookX = 0.0f, lookZ = 0.0f;
    double lookAt = 0.0;
} s;

double now() { return GetTickCount64() * 0.001; }
world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }
ISquadManager* manager() { return static_cast<ISquadManager*>(squadManager); }

std::string nameOf(int team, int squad)
{
    ISquadInfo* const info = manager()->getSquadInfo(team, squad);
    return info ? info->getSquadName() : std::string();
}

std::vector<world::IPlayer*> membersOf(int team, int squad)
{
    const std::list<world::IPlayer*>& all = world::playerManager->getPlayersInSquad(team, squad);
    return std::vector<world::IPlayer*>(all.begin(), all.end());
}

orders::Aim aimAt(double x, double z)
{
    orders::Aim aim;
    aim.kind = orders::Aim::Ground;
    aim.x = static_cast<float>(x);
    aim.z = static_cast<float>(z);
    return aim;
}

// A flag there is meant, and not the ground beside it: an attack on it is one, and the order lies where the flag stands.
orders::Aim aimAtFlag(double x, double z, const modernmenu::MapCard* card, int team)
{
    orders::Aim aim = aimAt(x, z);
    double nearest = 45.0;
    if (card)
        for (const modernmenu::CardFlag& flag : card->flags)
        {
            const double away = std::hypot(flag.told.x - x, flag.told.z - z);
            if (away >= nearest)
                continue;
            nearest = away;
            aim.kind = orders::Aim::Flag;
            aim.side = !flag.team ? 0 : flag.team == team ? 1 : 2;
            aim.x = static_cast<float>(flag.told.x);
            aim.z = static_cast<float>(flag.told.z);
        }
    return aim;
}

std::shared_ptr<const modernmenu::MapCard> s_card;

command::orbit::Orbit orbitOf(const command::ShipState& ship)
{
    command::orbit::Orbit on;
    on.x = static_cast<float>(ship.x);
    on.z = static_cast<float>(ship.z);
    on.high = static_cast<float>(ship.high);
    on.wide = static_cast<float>(ship.wide);
    on.speed = static_cast<float>(ship.speed);
    on.begins = 0.001f * static_cast<float>(ship.angle);
    return on;
}

void fillSquads(modernmenu::CommandScreen& now_, world::IPlayer& player, const modernmenu::MapCard* card, const spawning::Help& help)
{
    const int team = player.getTeam();
    const command::State& told = command::state();
    for (int number = 1; number <= kSquads; ++number)
    {
        const std::vector<world::IPlayer*> members = membersOf(team, number);
        ISquadInfo* const info = members.empty() ? 0 : manager()->getSquadInfo(team, number);
        if (!info)
            continue;
        modernmenu::CommandSquad one;
        one.number = number;
        one.name = info->getSquadName();
        one.own = player.getSquadId() == number;
        const int leader = manager()->getSquadLeader(team, number);
        world::IObject* from = 0;
        for (world::IPlayer* const member : members)
        {
            if (!member)
                continue;
            const modernmenu::SquadMan man = squading::man(*member, help);
            const bool leads = member->getId() == leader, there = member->getIsAlive() && !member->getIsManDown();
            const double health = !member->getIsAlive() ? -1.0 : member->getIsManDown() ? 0.0 : man.health;
            one.health.insert(leads ? one.health.begin() : one.health.end(), health);
            one.men.insert(leads ? one.men.begin() : one.men.end(), std::make_pair(member->getId(), man.name));
            one.soldiers.insert(leads ? one.soldiers.begin() : one.soldiers.end(), man);
            one.standing += there;
            if (!leads)
                continue;
            one.leader = man.name;
            one.vehicle = man.vehicle;
            one.there = there;
            one.x = man.x;
            one.z = man.z;
            from = there ? member->getVehicle() : 0;
        }
        one.duty = squading::duty(info->getCommanderOrders(), from, card);
        world::IPlayer* const leads = world::playerManager->getPlayerFromId(leader);
        if (one.duty.kind && leads && !leads->getIsAIPlayer() && leads != &player)
            one.answer = 1;
        if (!one.duty.kind)
            one.duty = squading::duty(info->getSquadOrders(), from, card);
        if (!one.answer && one.duty.kind && radio::agreed(number))
            one.answer = 2;
        for (const command::SquadState& state : told.squads)
            if (state.squad == number && state.job != command::JobNone)
            {
                one.job = command::jobName(state.job);
                one.place = ordering::placeCalled(state.target, card);
                one.progress = state.progress;
                one.seconds = command::secondsLeft(state.seconds);
            }
        now_.squads.push_back(one);
    }
    for (world::IPlayer* const one : world::playerManager->getPlayers())
        now_.loose += one && one->getTeam() == team && !one->getSquadId() && !one->getIsCommander();
}

// How that squad would like to have it, as far as it has said so.
std::vector<int> setBy(int squad, const std::string& what)
{
    for (const command::SetState& told : command::state().sets)
        if (told.squad == squad && told.what == what)
            return told.notches;
    return std::vector<int>();
}

void fillAsks(modernmenu::CommandScreen& now_, world::IPlayer& player, const modernmenu::MapCard* card)
{
    const int team = player.getTeam();
    std::map<int, double> still;
    for (int squad = 1; squad <= kSquads; ++squad)
    {
        ISquadInfo* const info = manager()->getSquadInfo(team, squad);
        for (int type = 0; info && type < 4; ++type)
        {
            const SquadOrder* const order = info->getIsAccepted(static_cast<SquadOrderType>(type), static_cast<OrderType>(2)) ? info->getRequest(static_cast<SquadOrderType>(type)) : 0;
            if (!order)
                continue;
            const auto known = s.asked.find(squad * 10 + type);
            const double since = known == s.asked.end() ? now() : known->second;
            still[squad * 10 + type] = since;
            const double x = order->points[0].x, z = order->points[0].z;
            const std::string name = std::to_string(squad) + " " + info->getSquadName();
            modernmenu::CommandAsk* same = 0;
            for (modernmenu::CommandAsk& one : now_.asks)
                if (one.type == type && std::hypot(one.x - x, one.z - z) < 60.0)
                    same = &one;
            std::string wish;
            for (const command::WishState& told : command::state().wishes)
                wish = type == modernmenu::CommandAsset::Vehicle && told.squad == squad ? told.vehicle : wish;
            const std::vector<int> set = setBy(squad, command::assetName(kAssetOfLink[type]));
            if (same)
            {
                same->who += ", " + name;
                same->squads.push_back(squad);
                same->wish = same->wish.empty() ? wish : same->wish;
                same->notches = same->notches.empty() ? set : same->notches;
                continue;
            }
            modernmenu::CommandAsk one;
            one.key = std::to_string(squad) + " " + std::to_string(type);
            one.type = type;
            one.name = kAssets[type];
            one.wish = wish;
            one.notches = set;
            one.who = name;
            one.squads.push_back(squad);
            one.x = x;
            one.y = order->points[0].y;
            one.z = z;
            one.seconds = static_cast<int>(now() - since);
            one.place = squading::placed(order->points[0], 0, card).place;
            now_.asks.push_back(one);
        }
    }
    // What the game has no request for, and the server keeps for him: a scan, and what the mod has added.
    for (const command::WantState& want : command::state().wants)
    {
        int number = want.what == command::assetName(command::AssetScan) ? static_cast<int>(modernmenu::CommandAsset::Scan) : -1;
        for (std::size_t place = command::kAssets; number < 0 && place < command::sheets().size(); ++place)
            number = command::sheets()[place].id == want.what ? static_cast<int>(place) : number;
        ISquadInfo* const info = number < 0 ? 0 : manager()->getSquadInfo(team, want.squad);
        if (!info)
            continue;
        const int known_ = want.squad * 1000 + number;
        const auto known = s.asked.find(known_);
        const double since = known == s.asked.end() ? now() : known->second;
        still[known_] = since;
        modernmenu::CommandAsk one;
        one.key = std::to_string(want.squad) + " " + want.what;
        one.type = number;
        one.what = want.what;
        one.name = "scan";
        if (number >= 5)
        {
            const command::AssetSheet& sheet = command::sheets()[number];
            one.name = kindCalled(sheet.kind);
            one.title = sheet.name;
            one.icon = sheet.icon;
        }
        one.who = std::to_string(want.squad) + " " + info->getSquadName();
        one.squads.push_back(want.squad);
        one.notches = setBy(want.squad, want.what);
        one.seconds = static_cast<int>(now() - since);
        one.placed = want.placed;
        if (want.placed)
        {
            one.x = want.x;
            one.z = want.z;
            one.y = spawning::groundAt(static_cast<float>(want.x), static_cast<float>(want.z));
            one.place = squading::placed(Vec3{ static_cast<float>(want.x), static_cast<float>(one.y), static_cast<float>(want.z) }, 0, card).place;
        }
        now_.asks.push_back(one);
    }
    s.asked.swap(still);
}

// docs/command-assets.md: what the mod has written of it, and how the server says that it stands. False: his side does not have it.
// `explains`: for one who is told nothing of it, a simple soldier, only what it is.
bool ownPart(int number, modernmenu::CommandAsset& one, bool explains)
{
    const std::vector<command::AssetSheet>& all = command::sheets();
    const std::size_t place = number < 5 ? kAssetOfLink[number] : number;
    if (place >= all.size())
    {
        one.follow = number == modernmenu::CommandAsset::Drone && command::state().speaks ? 1.5 : 0.0;
        return true;                            // the server has said nothing: the five are as they are
    }
    const command::AssetSheet& sheet = all[place];
    if (sheet.removed)
        return false;
    const command::OwnState* told = 0;
    for (const command::OwnState& state : command::state().owns)
        if (state.asset == static_cast<int>(place))
            told = &state;
    static const command::OwnState kNothing = command::OwnState();
    if (!told && explains)
    {
        world::IPlayer* const me = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
        if (sheet.team <= 0.0f || (me && me->getTeam() == static_cast<int>(sheet.team + 0.5f)))
            told = &kNothing;
    }
    if (!told)
        return false;
    if (number >= 5)
    {
        one.left = command::secondsLeft(told->left);
        one.whole = told->whole;
        one.cut = told->why == "flag";
        one.lost = one.cut || told->why == "destroyed";
        one.away = told->why == "far";
        for (const command::PostState& post : command::state().posts)
            if (one.cut && post.back > 0 && sheet.needs == command::postName(post.post))
                one.back = (std::max)(1, command::secondsLeft(post.back));
        one.title = sheet.name;
    }
    else if (sheet.name != sheet.id)
        one.title = sheet.name;
    for (const command::ShipState& ship : command::state().ships)
        if (sheet.kind == command::KindAircraft && ship.asset == static_cast<int>(place))
        {
            one.running = command::secondsLeft(ship.left);
            one.aims = ship.guns;
        }
    if (told->why == "few" || told->why == "empty" || told->why == "busy")
        one.why = told->why;
    if (one.why == "busy")
    {
        one.left = command::secondsLeft(told->left);
        one.whole = told->whole;
    }
    const bool flies = sheet.kind == command::KindRecon || sheet.kind == command::KindJam;
    one.falls = sheet.kind == command::KindStrike || sheet.kind == command::KindGuns;
    one.men = sheet.kind == command::KindReinforce;
    if (sheet.radius > 0.0f)
        one.radius = sheet.radius;
    else if (flies)
        one.radius = 100.0;
    else if (sheet.kind == command::KindStrike && sheet.shells > 1.0f)
        one.radius = 25.0;
    else if (one.men)
        one.radius = 25.0;
    one.follow = sheet.follow > 0.0f ? sheet.follow : 0.0;
    one.speed = !command::canRoute(sheet) ? 0.0 : sheet.speed > 0.0f ? sheet.speed : command::route::kSpeed;
    one.path = sheet.path;
    one.lasts = sheet.duration > 0.0f && (command::lastsOf(sheet) > 0.0f || sheet.kind == command::KindScan) ? sheet.duration
              : sheet.kind == command::KindScan && gameLogic ? gameLogic->getSatelliteScanActiveTime() : command::lastsOf(sheet);
    one.hint = sheet.hint;
    one.icon = sheet.icon;
    one.charges = told->charges;
    one.wait = sheet.reloadTime > 0.0f ? sheet.reloadTime : one.whole;
    one.runsFirst = sheet.reloadTime > 0.0f && (sheet.kind == command::KindDrone || sheet.kind == command::KindScan);
    for (const command::Dial& dial : sheet.dials)
    {
        modernmenu::CommandDial shown;
        shown.name = dial.name;
        shown.start = dial.start;
        for (const command::Notch& notch : dial.notches)
        {
            shown.notches.push_back(notch.name);
            shown.times.push_back(notch.factor);
        }
        if (command::goes(dial))
        {
            shown.least = dial.least;
            shown.most = dial.most;
            shown.step = dial.step;
            shown.low = dial.low;
            shown.high = dial.high;
            shown.own = dial.own > 0.0f ? dial.own : dial.name == "radius" ? one.radius : 0.0;
        }
        one.dials.push_back(shown);
    }
    return true;
}

// What he can use, by what the game counts for him. A server with our bots says it to the second, and why it takes longer.
void fillAssets(modernmenu::CommandScreen& now_, const spawning::Help& help, bool explains = false)
{
    const command::State& told = command::state();
    const auto standsOf = [&](int post, bool enabled, float health) {
        for (const command::PostState& one : told.posts)
            if (one.post == post)
                return !one.total ? -1 : one.standing > 0 ? 1 : 0;
        return enabled ? health > 0.0f ? 1 : 0 : -1;
    };
    for (int number = 0; number < 5; ++number)
    {
        modernmenu::CommandAsset one;
        one.number = number;
        one.name = kAssets[number];
        int stands = 1;
        switch (number)
        {
        case 0:
            stands = standsOf(command::PostGuns, hudManager->getArtilleryEnabled(), hudManager->getArtilleryAvailability());
            break;
        case 1:
            stands = standsOf(command::PostUav, hudManager->getUAVEnabled(), hudManager->getUAVAvailability());
            break;
        case 2:
            stands = hudManager->getVehicleDropAvailability() > 0.0f ? 1 : -1;
            if (told.speaks && !told.timers.empty())        // the server knows it better: it may have others than the map says, none at all, or some that are all out
                stands = std::any_of(told.timers.begin(), told.timers.end(), [](const command::TimerState& one) { return one.asset == command::AssetVehicle; }) ? 1 : -1;
            break;
        case 4:
            stands = standsOf(command::PostSatellite, hudManager->getSatelliteEnabled(), hudManager->getSatelliteAvailability());
            break;
        }
        if (stands < 0)
            continue;                           // there is none on this map: the page does not speak of it
        one.lost = !stands;
        one.falls = number == modernmenu::CommandAsset::Artillery;
        one.radius = one.falls ? contents().number("command.shellsWithin") : number == modernmenu::CommandAsset::Drone && gameLogic ? gameLogic->getUAVRadius() : 0.0;
        const int post = number == 0 ? command::PostGuns : number == 1 ? command::PostUav : number == 4 ? command::PostSatellite : -1;
        for (const command::PostState& state : told.posts)
            if (one.lost && state.post == post && state.cut > 0)
            {
                one.cut = true;
                one.back = state.back > 0 ? (std::max)(1, command::secondsLeft(state.back)) : 0;
            }
        const hud::BF2HudManager::AssetTimes times = hudManager->assetTimes(number);
        one.left = static_cast<int>(std::ceil(times.left));
        one.whole = static_cast<int>(times.whole);
        one.running = static_cast<int>(std::ceil(times.running));
        for (const command::TimerState& timer : told.timers)
            if (timer.asset == kAssetOfLink[number])
            {
                one.left = command::secondsLeft(timer.left);
                one.whole = timer.whole;
                one.damage = timer.damage;
            }
        if (number == modernmenu::CommandAsset::Vehicle)
            ridesNow(one.rides, help);
        if (ownPart(number, one, explains))
            now_.assets.push_back(one);
    }
    for (std::size_t place = command::kAssets; place < command::sheets().size(); ++place)
    {
        modernmenu::CommandAsset one;
        one.number = static_cast<int>(place);
        one.name = kindCalled(command::sheets()[place].kind);       // its picture, if the mod has none
        if (ownPart(static_cast<int>(place), one, explains))
            now_.assets.push_back(one);
    }
    const auto placeOf = [](const modernmenu::CommandAsset& one) {
        const std::vector<command::AssetSheet>& all = command::sheets();
        const std::size_t place = one.number < 5 ? kAssetOfLink[one.number] : one.number;
        return place < all.size() && all[place].order >= 0.0f ? all[place].order : 50.0f;
    };
    std::stable_sort(now_.assets.begin(), now_.assets.end(), [&](const modernmenu::CommandAsset& a, const modernmenu::CommandAsset& b) { return placeOf(a) < placeOf(b); });
}

void fillPosts(modernmenu::CommandScreen& now_)
{
    const command::State& told = command::state();
    if (!told.posts.empty())
    {
        for (const command::PostState& post : told.posts)
        {
            modernmenu::CommandPost one;
            one.number = post.post;
            one.name = command::postName(post.post);
            one.health = post.health;
            one.standing = post.standing;
            one.total = post.total;
            one.cut = post.cut;
            one.flag = post.flag;
            one.back = post.cut && post.back > 0 ? (std::max)(1, command::secondsLeft(post.back)) : 0;
            for (const command::RepairState& repair : told.repairs)
                if (repair.post == post.post)
                    if (world::IPlayer* const who = world::playerManager->getPlayerFromId(repair.player))
                    {
                        one.who = who->getName();
                        one.seconds = command::secondsLeft(repair.seconds);
                    }
            if (post.total)
                now_.posts.push_back(one);
        }
        return;
    }
    if (!now_.commands)
        return;                                 // a server of the game tells it to the commander alone
    const struct { bool there; float health; int post; } known[] = {
        { hudManager->getSatelliteEnabled(), hudManager->getSatelliteAvailability(), command::PostSatellite },
        { hudManager->getUAVEnabled(), hudManager->getUAVAvailability(), command::PostUav },
        { hudManager->getArtilleryEnabled(), hudManager->getArtilleryAvailability(), command::PostGuns } };
    for (const auto& one : known)
        if (one.there)
        {
            modernmenu::CommandPost post;
            post.number = one.post;
            post.name = command::postName(one.post);
            post.health = static_cast<int>(100.0f * (std::max)(0.0f, (std::min)(1.0f, one.health)) + 0.5f);
            post.standing = one.health > 0.0f;
            post.total = 1;
            now_.posts.push_back(post);
        }
}

// For a mark that nobody can tell from the next one: it does not glide to where another one is seen.
std::string nobody()
{
    static unsigned int s_number = 0;
    return "?" + std::to_string(++s_number);
}

// The sign of its class, as BF2HudManager::getVehicleTypeIcon has it; empty: he is on foot.
std::string pictureOf(int kind, const spawning::Help& help)
{
    using namespace world;
    const char* const name = kind == radar::Tank || kind == radar::Artillery ? "mini_Tank" : kind == radar::LightVehicle ? "mini_Jeep" : kind == radar::APC ? "mini_APC"
        : kind == radar::Aircraft || kind == radar::Drone ? "mini_Jet" : kind == radar::MobileAA ? "mini_AAVehicle" : kind == radar::Boat || kind == radar::Ship ? "mini_rib"
        : kind == radar::Helicopter ? "mini_attack_Heli" : 0;
    return name ? help.picture(std::string("Ingame/Vehicles/Icons/Minimap/") + name + ".tga") : std::string();
}

// Likewise of one who was told of and is not there for this computer: the numbers are those of BF2HudManager::getVehicleTypeIcon.
std::string pictureTold(int type, const spawning::Help& help)
{
    const char* const name = type == 0 ? "mini_Tank" : type == 1 ? "mini_Jeep" : type == 3 ? "mini_APC" : type == 5 ? "mini_Jet" : type == 20 ? "mini_AAVehicle" : type == 21 ? "mini_rib"
        : type == 22 || type == 23 ? "mini_attack_Heli" : 0;
    return name ? help.picture(std::string("Ingame/Vehicles/Icons/Minimap/") + name + ".tga") : std::string();
}

} // anonymous namespace

// An asset of the mod by what it does, as its picture and the lists of the pages have it.
const char* kindCalled(int kind)
{
    switch (kind)
    {
    case command::KindScan: return "scan";
    case command::KindDrone:
    case command::KindRecon: return "drone";
    case command::KindCrate:
    case command::KindDrop: return "crate";
    case command::KindVehicle: return "vehicle";
    case command::KindJam: return "jam";
    case command::KindReinforce: return "land";
    case command::KindAircraft: return "ship";
    default: return "artillery";
    }
}

// With OPENBF2_MENU_TRACE, where the server runs on this computer: a mark whose picture is not that of what stands there.
static void checkMarks(const std::vector<modernmenu::CardPerson>& all, const spawning::Help& help)
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    static std::map<std::string, double> s_said;
    world::IPlayer* const me = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!s_tells || !me || !gameLogic || !gameLogic->isServer())
        return;
    for (const modernmenu::CardPerson& one : all)
    {
        double nearest = 25.0;
        std::string there = "nobody", picture;
        for (world::IPlayer* const player : world::playerManager->getPlayers())
        {
            world::IObject* const seat = player && player->getTeam() != me->getTeam() && player->getIsAlive() ? player->getVehicle() : 0;
            world::IObject* const root = seat ? world::getRootParent(seat) : 0;
            if (!root)
                continue;
            const double away = std::hypot(root->getAbsolutePosition().x - one.x, root->getAbsolutePosition().z - one.z);
            if (away >= nearest)
                continue;
            nearest = away;
            picture.clear();
            const bool foot = seat == player->getDefaultVehicle() && root == seat;
            there = foot ? "a soldier" : root->getTemplate()->getName();
            if (!foot)
                spawning::vehicleCalled(root->getTemplate()->getName(), help, picture);
        }
        const bool rides = one.kind == modernmenu::CardPerson::EnemyRide;
        static std::set<std::string> s_pairs;   // each once: the reader sees whether a jet has been drawn as a jet
        if (there != "nobody" && rides && nearest < 6.0 && one.icon != picture && s_pairs.insert(one.icon + there).second)
            std::fprintf(stderr, "Map marks: %s stands for %s, whose own is %s\n", one.icon.empty() ? "nothing" : one.icon.c_str(), there.c_str(), picture.empty() ? "nothing" : picture.c_str());
        if (there != "nobody" && rides == !picture.empty())
            continue;
        double& said = s_said[one.key + there];
        if (now() - said < 5.0 && now() >= said)
            continue;
        said = now();
        std::fprintf(stderr, "Map marks: %s is a %s (%s) at %.0f/%.0f, and there is %s, %.0f m away\n", one.key.c_str(), rides ? "vehicle" : "soldier", one.icon.c_str(), one.x, one.z,
                     there.c_str(), there == "nobody" ? 0.0 : nearest);
    }
}

// Whom the map of the game shows him now of the other side: on every page with a map.
std::vector<modernmenu::CardPerson> enemies(const spawning::Help& help)
{
    std::vector<modernmenu::CardPerson> all;
    for (const meme::MapSeen& seen : s.seen)
    {
        modernmenu::CardPerson one(seen.at.x, seen.at.z, std::string(), modernmenu::CardPerson::Enemy);
        world::IObject* const root = seen.object ? world::getRootParent(seen.object) : 0;
        one.key = root ? "e" + std::to_string(root->getObjectId()) : nobody();
        const world::IObjectTemplate* const made = root ? root->getTemplate() : 0;
        if (made && made->getClassID() != world::CID_SoldierTemplate && made->getClassID() != world::CID_LadderContainerTemplate)       // he climbs: that is no vehicle
        {
            one.kind = modernmenu::CardPerson::EnemyRide;
            one.name = spawning::vehicleCalled(made->getName(), help, one.icon);
            one.id = "e" + std::to_string(root->getObjectId());
            one.turns = true;                   // as on the map of the game, which does not tell it of a soldier who has been seen
        }
        one.thing = root ? static_cast<unsigned int>(root->getObjectId()) : 0;
        one.turns = seen.looks;
        one.alpha = seen.alpha;
        if (!root)
        {
            one.icon = pictureTold(seen.type, help);
            one.kind = one.icon.empty() ? modernmenu::CardPerson::Enemy : modernmenu::CardPerson::EnemyRide;
        }
        if (seen.still)                         // the scan has found him there, and its mark stays there
        {
            one.kind = modernmenu::CardPerson::Enemy;
            one.key = "s" + std::to_string(root->getObjectId());
            one.id.clear();
            one.icon.clear();
            one.thing = 0;
        }
        all.push_back(one);
    }
    for (const contacts::Shown& seen : contacts::shown())       // what the server has measured for him: a mark has a number, and nobody's name
    {
        modernmenu::CardPerson one(seen.x, seen.z, std::string(), modernmenu::CardPerson::Enemy);
        one.key = "m" + std::to_string(seen.key);
        one.contact = seen.key;
        one.turns = seen.looks;
        one.icon = pictureOf(seen.kind, help);
        if (!one.icon.empty())
            one.kind = modernmenu::CardPerson::EnemyRide;
        all.push_back(one);
    }
    checkMarks(all, help);
    return all;
}

double seenAlpha(unsigned int thing)
{
    for (const meme::MapSeen& seen : s.seen)
        if (seen.object && world::getRootParent(seen.object)->getObjectId() == thing)
            return seen.alpha;
    return 1.0;
}

bool beamAt(int zone, double& degrees)
{
    if (zone > 0)
        return contacts::beam(zone, degrees);
    float at = 0.0f;
    const meme::Bf2MenuMapNode* const map = hudManager ? hudManager->getMap() : 0;
    if (!map || !zone || !(zone == kMapBeam ? map->beamTurn(at) : map->droneTurn(at)))
        return false;
    degrees = at;
    return true;
}

bool swingAt(int zone, double& degrees) { return zone > 0 && contacts::swing(zone, degrees); }
bool pulseAt(int zone, double& way, double& rest) { return zone > 0 && contacts::pulse(zone, way, rest); }

bool scanLine(modernmenu::ScanShow& now)
{
    command::scan::Line line;
    now = modernmenu::ScanShow();
    if (contacts::scan(line, now.at, now.returns))
    {
        now.south = line.south;
        now.strip = line.high < 1.0e8;
        now.low = line.low;
        now.high = line.high;
        return true;
    }
    const meme::Bf2MenuMapNode* const map = hudManager ? hudManager->getMap() : 0;
    float at = 0.0f;
    if (!map || !map->scanLine(at))
        return false;
    now.at = at;
    return true;
}

std::vector<modernmenu::CardPerson> falls(const spawning::Help& help)
{
    static const char* const kIcons[] = { "images/order_artillery.png", "images/order_crate.png", "images/order_vehicle.png" };
    std::vector<modernmenu::CardPerson> all;
    for (const meme::MapFall& fall : s.falls)
    {
        modernmenu::CardPerson one(fall.at.x, fall.at.z, std::string(), modernmenu::CardPerson::Fall);
        one.icon = kIcons[fall.kind];
        one.key = "f" + std::to_string(fall.kind) + "/" + std::to_string(fall.id);
        all.push_back(one);
    }
    for (const meme::MapShell& shell : s.shells)
    {
        modernmenu::CardPerson one(shell.at.x, shell.at.z, std::string(), modernmenu::CardPerson::Landmark);
        one.icon = help.picture(shell.icon);
        if (one.icon.empty())
            continue;
        one.key = "b" + std::to_string(shell.id);
        one.thing = shell.id;
        one.turns = true;
        one.turn = shell.heading - 90.0;        // as fillLandmarks has it
        all.push_back(one);
    }
    return all;
}

namespace {

void fillMap(modernmenu::CommandScreen& now_, world::IPlayer& player, const spawning::Help& help)
{
    now_.people = spawning::people(help);
    const std::vector<modernmenu::CardPerson> known = enemies(help);
    now_.people.insert(now_.people.end(), known.begin(), known.end());
    const command::State& told = command::state();
    now_.jammed = told.jam.map;
    airNow(now_.rings);
    for (const command::ShipState& ship : told.ships)
    {
        const command::orbit::Place there = command::orbit::placeAt(orbitOf(ship), static_cast<float>(command::stateAge()));
        modernmenu::CardRing ring;
        ring.x = ship.x;
        ring.z = ship.z;
        ring.metres = command::orbit::kReach * static_cast<float>(ship.wide);
        ring.tone = "ship";
        ring.seconds = command::secondsLeft(ship.left);
        ring.key = std::to_string(ship.id);
        now_.rings.push_back(ring);
        if (ship.aims)
        {
            ring.x = ship.aimX;
            ring.z = ship.aimZ;
            ring.metres = 12.0;
            ring.tone = "fire";
            ring.key = "ship";
            now_.rings.push_back(ring);
        }
        modernmenu::CardPerson one(there.x, there.z, std::string(), modernmenu::CardPerson::Ride);
        one.icon = "images/order_ship.png";
        one.key = "ship" + std::to_string(ship.id);
        const command::orbit::Place next = command::orbit::placeAt(orbitOf(ship), static_cast<float>(command::stateAge()) + 0.1f);
        one.turns = true;
        one.turn = 57.2957795 * std::atan2(next.x - there.x, next.z - there.z);
        now_.people.push_back(one);
    }
    world::IObject* const body = player.getIsAlive() && !player.getIsManDown() ? player.getVehicle() : 0;
    now_.there = body != 0;
    if (body)
    {
        now_.x = body->getAbsolutePosition().x;
        now_.z = body->getAbsolutePosition().z;
    }
}

// How much of the level the camera of the mod shows its commander: ours never shows less, for then he would see more than he does there.
double nearest()
{
    float above = 160.0f, field = 1.0f;
    hudManager->commanderSees(above, field);
    s.above = above > 10.0f && above < 2000.0f ? above : 160.0f;
    const double seen = field > 0.05f && field < 3.0f ? 2.0 * s.above * std::tan(0.5 * field) : 200.0;
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    static bool s_told = false;
    if (s_tells && !s_told)
        std::fprintf(stderr, "Command: the camera of the mod is %.0f m above the ground, %.2f radians: %.0f m from edge to edge\n", above, field, seen), std::fflush(stderr);
    s_told = true;
    return (std::max)(80.0, (std::min)(seen, 1500.0));
}

} // anonymous namespace

// The vehicles that can fall for his side, as the server tells them; none where there is only that of the original.
void ridesNow(std::vector<modernmenu::CommandRide>& rides, const spawning::Help& help)
{
    rides.clear();
    const command::State& told = command::state();
    for (std::size_t i = 0; i < command::drops::known().size(); ++i)
    {
        const command::drops::Choice& known = command::drops::known()[i];
        modernmenu::CommandRide one;
        one.vehicle = known.vehicle;
        const std::string called = spawning::vehicleCalled(known.vehicle, help, one.icon), own = known.name.empty() ? std::string() : help.text(known.name, known.name);
        one.name = own.empty() ? called : own;
        for (const command::DropState& state : told.drops)
            if (state.place == static_cast<int>(i))
            {
                one.left = command::secondsLeft(state.left);
                one.whole = state.whole;
                one.remain = state.remain;
                one.there = state.there;
                one.why = state.why;
            }
        if (one.why == "cooldown" && one.left <= 0)
            one.why.clear();                    // it is over by now: the server says it again in a moment
        rides.push_back(one);
    }
}

// The vehicles of his side that have a radar and somebody in them: how far it reaches. Whom it sees is for its crew, as in the original game, or for whom the mod
// says (radarShare). Its beam turns only for those: over a circle that never shows him anybody it would look as if there was nobody.
static void vehicleRadars(std::vector<modernmenu::CardRing>& rings)
{
    world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!player || !gameLogic)
        return;
    const std::list<world::IPlayer*>& mates = world::playerManager->getPlayers(player->getTeam());
    std::set<unsigned int> told;
    for (std::list<world::IPlayer*>::const_iterator it = mates.begin(); it != mates.end(); ++it)
    {
        world::IObject* const seat = *it && (*it)->getIsAlive() ? (*it)->getVehicle() : 0;
        world::IObject* const vehicle = seat ? world::getRootParent(seat) : 0;
        if (!vehicle || seat == (*it)->getDefaultVehicle() || told.count(vehicle->getObjectId()))
            continue;
        world::IAbilityGLComp* const ability = static_cast<world::IAbilityGLComp*>(world::object_detail::LayoutAccess::abilityGLComponent(vehicle));
        if (!ability || ability->getGLInfo()->radarRadius <= 0)
            continue;
        told.insert(vehicle->getObjectId());
        modernmenu::CardRing ring;
        ring.x = vehicle->getAbsolutePosition().x;
        ring.z = vehicle->getAbsolutePosition().z;
        ring.metres = ability->getGLInfo()->radarRadius;
        ring.tone = "radar";
        ring.zone = world::radar::tells(vehicle, player) ? kMapBeam : 0;
        ring.key = std::to_string(vehicle->getObjectId());
        ring.thing = static_cast<unsigned int>(vehicle->getObjectId());
        rings.push_back(ring);
    }
}

std::vector<modernmenu::CommandAsset> explained(const spawning::Help& help)
{
    modernmenu::CommandScreen his;
    fillAssets(his, help, true);
    return his.assets;
}

std::vector<modernmenu::SquadMeans> meansNow(const spawning::Help& help)
{
    std::vector<modernmenu::SquadMeans> all;
    const command::State& told = command::state();
    modernmenu::CommandScreen his;              // what the commander has on his own page
    fillAssets(his, help);
    const std::map<std::string, orders::AskTold> asks = radio::asks();
    for (const modernmenu::CommandAsset& asset : his.assets)
    {
        const bool game = asset.number < 5;
        if (!told.speaks && (!game || asset.number == modernmenu::CommandAsset::Scan))
            continue;                           // the game has a request for the other four alone
        modernmenu::SquadMeans one;
        one.id = game ? std::string() : command::sheets()[asset.number].id;
        one.name = asset.title.empty() ? "order." + asset.name : asset.title;
        one.icon = asset.icon;
        one.kind = asset.name;
        one.seconds = asset.left;
        one.whole = asset.whole;
        one.running = asset.running;
        one.gone = asset.lost || asset.why == "empty" || asset.why == "few";
        one.cut = asset.cut;
        one.known = told.speaks;
        one.placed = asset.number != modernmenu::CommandAsset::Scan;
        one.why = asset.why;
        one.charges = asset.charges;
        one.asset = asset;
        if (!told.speaks)                       // nobody there would read how he wants it
            one.asset.dials.clear();
        for (const modernmenu::CommandRide& ride : asset.rides)
            if (ride.why.empty())
                one.rides.push_back(ride.name);
        const std::string what = game ? asset.name : one.id;
        const std::map<std::string, orders::AskTold>::const_iterator ask = asks.find(what);
        if (ask != asks.end())
        {
            one.answer = ask->second.stand;
            one.since = static_cast<int>(ask->second.since);
            one.place = ask->second.place;
            one.reason = orders::whyText(what, ask->second.why);
        }
        all.push_back(one);
    }
    return all;
}

// Whether the commander has used that in the last seconds, as far as the server tells its times.
bool usedLately(const std::string& what)
{
    for (const command::TimerState& timer : command::state().timers)
        if (what == command::assetName(timer.asset))
            return timer.whole > 0 && timer.left > 0 && timer.whole - command::secondsLeft(timer.left) < 8;
    return false;
}

// What is in the air over a place for his side, or against him: the same for the map of a commander and for those of his men. The server tells each what he may know.
void airNow(std::vector<modernmenu::CardRing>& rings)
{
    const command::State& told = command::state();
    bool goes = false;                          // the drone goes along with a squad: its circle is no longer where it began
    for (const command::ZoneState& zone : told.zones)
    {
        if (zone.effect == "scan")              // a line, and no circle: scanLine()
            continue;
        modernmenu::CardRing ring;
        ring.x = zone.x;
        ring.z = zone.z;
        ring.metres = zone.radius;
        ring.tone = zone.other ? "foe" : zone.effect == "look" ? "drone" : "jam";
        ring.what = zone.effect == "look" ? zone.mode : zone.effect;
        ring.turn = zone.heading;
        ring.squad = zone.squad;
        ring.seconds = zone.left > 0 && !zone.other ? command::secondsLeft(zone.left) : 0;
        ring.key = !zone.other && zone.id == command::kDroneZone ? "own" : std::to_string(zone.id);
        ring.zone = !zone.other && zone.effect == "look" ? zone.id : 0;
        double at[2] = { 0.0, 0.0 };
        if (!zone.other && command::zoneNow(zone.id, at[0], at[1]))
        {
            ring.flies = zone.id;
            ring.x = at[0];
            ring.z = at[1];
        }
        for (const command::route::Place& place : zone.way)
            ring.way.push_back(std::make_pair(place.x, place.z));
        ring.end = zone.end;
        if (!zone.look.empty())                 // "snow,#b28cff,1,12"
        {
            std::istringstream parts(zone.look);
            std::string look, colour, frames, rate;
            std::getline(parts, look, ',');
            std::getline(parts, colour, ',');
            std::getline(parts, frames, ',');
            std::getline(parts, rate, ',');
            ring.look = look == "-" ? std::string() : look;
            ring.colour = colour == "-" ? std::string() : colour;
            ring.frames = (std::max)(1, std::atoi(frames.c_str()));
            ring.rate = std::atof(rate.c_str());
        }
        rings.push_back(ring);
        goes = goes || (!zone.other && zone.effect == "look" && zone.id == command::kDroneZone);
    }
    for (const command::LandingState& land : told.landings)
    {
        modernmenu::CardRing ring;
        ring.x = land.x;
        ring.z = land.z;
        ring.metres = land.radius;
        ring.tone = "land";
        ring.squad = land.squad;
        ring.room = land.places;
        ring.seconds = command::secondsLeft(land.left);
        ring.key = std::to_string(land.group);
        rings.push_back(ring);
    }
    vehicleRadars(rings);
    for (const radio::Spot& spot : radio::spots())
    {
        modernmenu::CardRing ring;
        ring.x = spot.x;
        ring.z = spot.z;
        ring.tone = "spot";
        ring.key = std::to_string(spot.number);
        rings.push_back(ring);
    }
    for (const State::Blow& blow : s.blows)
    {
        modernmenu::CardRing ring;
        ring.x = blow.x;
        ring.z = blow.z;
        ring.tone = "impact";
        ring.key = std::to_string(blow.number);
        rings.push_back(ring);
    }
    Vec3 drone = { 0.0f, 0.0f, 0.0f };
    float metres = 0.0f, left = 0.0f;
    // The game tells of its drone as well, a little earlier and a little longer than the server says how it looks: one circle after the other would come and go there.
    const bool flies = hudManager->droneNow(drone, metres, left);
    const double time = now();
    s.goesAt = goes ? time : s.goesAt;
    s.fliesAt = !flies ? -1.0 : s.fliesAt < 0.0 || s.fliesAt > time ? time : s.fliesAt;
    if (!goes && flies && (time - s.goesAt > 3.0 || time < s.goesAt) && (!told.speaks || time - s.fliesAt > 0.4))
    {
        modernmenu::CardRing ring;
        ring.x = drone.x;
        ring.z = drone.z;
        ring.metres = metres;
        ring.tone = "drone";
        ring.key = "own";
        ring.zone = kGameDrone;
        ring.seconds = static_cast<int>(std::ceil(left));
        rings.push_back(ring);
    }
}

bool offered() { return functions::on(functions::PagesCommand); }

bool replaces()
{
    static const int s_setting = graphics::settingNamed("command.page");
    return offered() && graphics::value(s_setting) != "original";
}

bool open() { return s.page == kPage && offered(); }
void turnTo(int page) { s.page = page; }

std::string keyMeant(const std::string& deed)
{
    static std::string s_voice[6];              // he talks with the page open as well, and moves the map with the keys that he walks with: these do nothing else
    static double s_asked = -10.0;
    if (now() - s_asked > 2.0 || now() < s_asked)
    {
        s_voice[0] = player::keyOf("pushToTalk");
        s_voice[1] = player::keyOf("leaderChannel");
        s_voice[2] = player::keyOf("forward");
        s_voice[3] = player::keyOf("backward");
        s_voice[4] = player::keyOf("strafeLeft");
        s_voice[5] = player::keyOf("strafeRight");
        s_asked = now();
    }
    for (const std::string& meant : contents().list("command." + deed + ".keys"))         // the first one that is free on his keyboard
        if (std::find(s_voice, s_voice + 6, meant) == s_voice + 6)
            return meant;
    return std::string();
}

void leadersKey()
{
    world::IPlayer* const own = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    const int wanted = own && own->getIsCommander() && offered() ? kPage : squading::offered() ? 1 : 0;
    // The key that opens a page closes it: in the match nothing is left there then, who has flown about does so again, and who waits to come in is back on the page of the
    // spawn.
    const bool there = own && (wanted == kPage ? open() : wanted == 1 && squading::open());
    if (there && own->getIsAlive() && !own->getIsManDown())
    {
        spawning::dismiss();
        return;
    }
    if (there && squading::flew())
    {
        spawning::roam();
        return;
    }
    const int next = there ? 0 : wanted;
    squading::turnTo(next);
    arming::turnTo(next);
    turnTo(next);
}

// The camera of the game goes along, so that a server sends what is there; the soldier stays where he is, as with the screen of the mod.
void sky(bool on, double x, double z, double wide, double high)
{
    world::IPlayer* const player = self();
    on = on && player && player->getIsCommander() && player->getIsAlive() && manager() && hudManager;
    spawncamera::Sky now_;
    now_.on = on;
    now_.x = static_cast<float>(x);
    now_.z = static_cast<float>(z);
    now_.wide = static_cast<float>(wide);
    now_.high = static_cast<float>(high);
    now_.above = s.above;
    spawncamera::sky(now_);
    if (on || !s.ship)
        world::ObjectManager::setRoundsFrom(on ? 2.0f * s.above + 200.0f : 0.0f);
    if (on != s.sky && player && manager())
    {
        s.sky = on;
        s.toldX = 1.0e9f;
        if (on)
            manager()->setCommanderToOverheadCamMode(player->getId());
        else
            manager()->setCommanderToSoldierMode(player->getId());
    }
    if (!on || now() - s.toldAt < 0.2 || std::fabs(now_.x - s.toldX) + std::fabs(now_.z - s.toldZ) < 4.0f)
        return;
    s.toldAt = now();
    s.toldX = now_.x;
    s.toldZ = now_.z;
    hudManager->setCommanderCameraPosition(Vec2{ now_.x, now_.z });
}

// As above: a server sends what is where he looks. The picture goes over to where he has aimed; how the ship shakes is not in it.
bool ship(bool on)
{
    world::IPlayer* const player = self();
    const command::ShipState* mine = 0;
    for (const command::ShipState& one : command::state().ships)
        if (on && one.guns && command::secondsLeft(one.left) > 0 && player && player->getIsCommander() && player->getIsAlive() && manager() && hudManager)
            mine = &one;
    spawncamera::Ship now_;
    const double time = now();
    if (mine)
    {
        const command::orbit::Place at = command::orbit::placeAt(orbitOf(*mine), static_cast<float>(command::stateAge()));
        const float toX = static_cast<float>(mine->aims ? mine->aimX : s.ship ? s.lookX : mine->x), toZ = static_cast<float>(mine->aims ? mine->aimZ : s.ship ? s.lookZ : mine->z);
        const bool anew = !s.ship || s.shipNumber != mine->id;
        const float part = anew ? 1.0f : 1.0f - std::exp(-4.0f * static_cast<float>((std::max)(0.0, (std::min)(0.2, time - s.lookAt))));
        s.shipNumber = mine->id;
        s.lookAt = time;
        s.lookX = anew ? toX : s.lookX + (toX - s.lookX) * part;
        s.lookZ = anew ? toZ : s.lookZ + (toZ - s.lookZ) * part;
        now_.on = true;
        now_.x = at.x;
        now_.z = at.z;
        now_.y = spawncamera::groundAt(static_cast<float>(mine->x), static_cast<float>(mine->z)) + static_cast<float>(mine->high);
        now_.toX = s.lookX;
        now_.toZ = s.lookZ;
        now_.toY = spawncamera::groundAt(s.lookX, s.lookZ) + 1.0f;
    }
    spawncamera::ship(now_);
    if (now_.on || !s.sky)
        world::ObjectManager::setRoundsFrom(now_.on ? 1500.0f : 0.0f);
    if (now_.on != s.ship && player && manager())
    {
        s.ship = now_.on;
        s.toldX = 1.0e9f;
        if (now_.on)
            manager()->setCommanderToOverheadCamMode(player->getId());
        else
            manager()->setCommanderToSoldierMode(player->getId());
    }
    if (now_.on && time - s.toldAt >= 0.2 && std::fabs(now_.toX - s.toldX) + std::fabs(now_.toZ - s.toldZ) >= 4.0f)
    {
        s.toldAt = time;
        s.toldX = now_.toX;
        s.toldZ = now_.toZ;
        hudManager->setCommanderCameraPosition(Vec2{ now_.toX, now_.toZ });
    }
    return now_.on;
}

// How much the camera of a man suffers with him, 0 to 1: from half of his life on, in fits that come the more often the worse it is with him. When he lies there it is far worse than
// anything before, without a pause, and when he is killed it breaks. In a vehicle it is the life of that.
static float wornNow(int mate, bool& broken)
{
    world::IPlayer* const man = mate >= 0 && world::playerManager ? world::playerManager->getPlayerFromId(mate) : 0;
    broken = man && !man->getIsAlive();
    if (!man || broken)
        return broken ? 1.0f : 0.0f;
    world::IObject* const body = man->getVehicle() ? world::getRootParent(man->getVehicle()) : 0;
    world::IArmorGLComp* const armour = body ? static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(body)) : 0;
    const float life = armour && armour->getMaxHitPoints() > 0.0f ? armour->getHitPoints() / armour->getMaxHitPoints() : 1.0f;
    const double time = now(), wave = 0.5 + 0.5 * std::sin(time * 2.3) * std::sin(time * 0.9 + 1.7) + 0.12 * std::sin(time * 11.0);
    if (man->getIsManDown())
        return wave > 0.6 ? 1.0f : 0.68f;
    const float much = 0.6f * (std::max)(0.0f, (std::min)(1.0f, (0.5f - life) / 0.5f));
    return much <= 0.0f ? 0.0f : much * (wave > 0.95 - 0.9 * much ? 0.9f : 0.3f);
}

bool cameraBroken() { return s.broken; }

// How much of it a player wants is his own; what a damaged dish does to the picture is not, and is the same for everybody.
Backdrop feedNow()
{
    Backdrop back;
    const int mate = spawncamera::mate();
    s.broken = false;
    if (!s.sky && !s.ship && mate < 0)
        return back;
    static const int s_strength = graphics::settingNamed("camera.look"), s_filter = graphics::settingNamed("camera.filter");
    const std::string strength = graphics::value(s_strength), filter = s.sky ? graphics::value(s_filter) : std::string("day");
    const float much = strength == "none" ? 0.0f : strength == "low" ? 0.45f : 1.0f;
    const float torn = command::torn(command::state());
    Feed& feed = back.feed;
    feed.time = static_cast<float>(std::fmod(now(), 3600.0));
    feed.lens = mate >= 0 ? 0.13f * much : 0.0f;
    feed.fringe = mate >= 0 ? 0.0035f * much : 0.0f;
    feed.corners = (mate >= 0 ? 0.24f : 0.0f) * much;
    feed.grey = (mate >= 0 ? 0.22f : 0.35f) * much;
    feed.grain = (mate >= 0 ? 0.075f : 0.055f) * much;
    feed.lines = (mate >= 0 ? 0.09f : 0.12f) * much;
    if (s.ship)                                 // the picture of a gun camera has no colours, whatever he has chosen
    {
        feed.grey = 1.0f;
        feed.light = 1.12f;
        feed.corners = (std::max)(feed.corners, 0.2f);
        feed.grain = (std::max)(feed.grain, 0.05f);
        feed.lines = (std::max)(feed.lines, 0.08f);
        back.feeds = true;
        return back;                            // it is not the dish that brings it
    }
    if (filter == "night")
    {
        const float green[4] = { 0.35f, 1.0f, 0.45f, 0.92f };
        std::copy(green, green + 4, feed.tint);
        feed.light = 1.55f;
        feed.grain = (std::max)(feed.grain, 0.06f);
    }
    if (filter == "false")
    {
        const float amber[4] = { 1.0f, 0.62f, 0.25f, 0.8f };
        std::copy(amber, amber + 4, feed.tint);
        feed.light = 1.15f;
    }
    if (torn > 0.0f)
    {
        feed.torn = torn;
        feed.grain = (std::max)(feed.grain, torn < 1.0f ? 0.12f : 0.22f);
    }
    if (const float worn = !s.sky ? wornNow(mate, s.broken) : 0.0f)
    {
        feed.torn = (std::max)(feed.torn, worn);
        feed.fringe += 0.010f * worn;
        feed.grain = (std::max)(feed.grain, 0.10f + 0.40f * worn);
        feed.grey = (std::max)(feed.grey, worn);
    }
    if (command::state().jam.camera)            // docs/command-assets.md: he looks at a place that the enemy jams, or through somebody who stands in one
    {
        feed.grain = 0.85f;
        feed.grey = 1.0f;
    }
    back.feeds = much > 0.0f || feed.torn > 0.0f || feed.tint[3] > 0.0f;
    return back;
}

void levelEnds()
{
    if (s.jams)
        heard::end(contents().word("sounds.jam"));
    world::ObjectManager::setRoundsFrom(0.0f);
    s = State();
}

// Along the view through that point until it meets something: the ground, or what a man could stand on.
bool pointAt(double across, double down, double& x, double& z)
{
    const viewnow::Sight& seen = viewnow::sight();
    if (!seen.known || (spawncamera::mate() < 0 && !s.ship) || !world::objectManager || !(seen.across > 0.01f) || !(seen.down > 0.01f))
        return false;
    const float* const m = seen.camera.m;
    const float right = static_cast<float>(2.0 * across - 1.0) / seen.across, up = static_cast<float>(1.0 - 2.0 * down) / seen.down;
    Vec3 way = { m[8] + right * m[0] + up * m[4], m[9] + right * m[1] + up * m[5], m[10] + right * m[2] + up * m[6] };
    const float length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
    const float far_ = s.ship ? 3000.0f : 1000.0f, step = 2.0f;
    const Vec3 from = { m[12] + way.x / length, m[13] + way.y / length, m[14] + way.z / length };       // a metre ahead: not himself
    float meets = far_;
    for (float gone = 0.0f; gone < far_; gone += step)
        if (from.y + way.y / length * gone < spawncamera::groundAt(from.x + way.x / length * gone, from.z + way.z / length * gone))
        {
            meets = gone;
            break;
        }
    const Vec3 reach = { way.x / length * meets, way.y / length * meets, way.z / length * meets };
    world::IObject* object = 0;
    Vec3 point = { 0.0f, 0.0f, 0.0f }, normal = { 0.0f, 0.0f, 0.0f };
    int part = 0;
    world::ObjectFlagPredicatorEx solid(0x1000100u, 8u);        // as OrderMarker asks for what an order lies on
    if (world::objectManager->intersectLine(object, point, normal, part, from, reach, &solid, true, false, false, true, 0))
    {
        x = point.x;
        z = point.z;
        return true;
    }
    x = from.x + reach.x;
    z = from.z + reach.z;
    return meets < far_;
}

// The enemy jams his map, his weapons or his camera: it is heard when that begins, for as long as it lasts, and when it ends.
static void hearJam(bool now_)
{
    if (now_ == s.jams)
        return;
    s.jams = now_;
    heard::play(contents().word(now_ ? "sounds.jamOn" : "sounds.jamOff"), contents().number("sounds.jam.volume") * 1.6);
    if (now_)
        heard::begin(contents().word("sounds.jam"), contents().number("sounds.jam.volume"));
    else
        heard::end(contents().word("sounds.jam"));
}

// While he looks at his page and moves the pointer the bots leave him what he has (docs/bot-commander.md, "Beside a player at the post"): the server hears of what he does, and
// of a look it would hear nothing.
static void lookedAt(bool moves)
{
    static double s_told = 0.0;
    static int s_held = 0;
    const double time = now();
    const int held = s.holds < 0 ? 0 : 1 + static_cast<int>(s.holds < 5 ? kAssetOfLink[s.holds] : s.holds);
    if (held == s_held && time >= s_told && time - s_told < (held ? 5.0 : 8.0))
        return;
    if (!self() || !self()->getIsCommander() || !command::state().speaks || (held == s_held && !held && !moves))
        return;
    s_told = time;
    s_held = held;
    command::Order order;
    order.kind = command::OrderHere;
    order.number = held;
    command::send(order);
}

void holds(int number) { s.holds = number; }

// While a line of the server goes over the level, the commander hears at his map what the map of the original plays for its own line.
static void hearScan(bool now_)
{
    static bool s_hears = false;
    if (now_ == s_hears || !g_bfSound)
        return;
    s_hears = now_;
    if (now_)
        g_bfSound->playSound(std::string("HUD_Satellite_scan"));
    else
        g_bfSound->stopSound(std::string("HUD_Satellite_scan"));
}

void frame(bool there, bool maps, bool moves)
{
    if (!there)
        s.holds = -1;
    lookedAt(there && moves);
    const command::JamState& jam = command::state().jam;
    world::IPlayer* const listens = self();
    hearJam(((jam.map || jam.lock || jam.camera) && listens && listens->getIsAlive()) || s.broken);
    command::scan::Line line;
    double lineAt = 0.0;
    bool returns = false;
    hearScan(there && listens && listens->getIsCommander() && contacts::scan(line, lineAt, returns));
    if (!there && s.sky)
        sky(false, 0.0, 0.0, 0.0, 0.0);
    if (!there && s.ship)
        ship(false);
    s.seen.clear();
    s.falls.clear();
    meme::Bf2MenuMapNode* const map = maps && hudManager ? hudManager->getMap() : 0;
    std::vector<meme::MapShell> before;
    before.swap(s.shells);
    if (map && self())
    {
        map->seen(s.seen);
        map->falls(s.falls);
        meme::Bf2MenuMapNode::shells(s.shells);
        // One that is there no more since the last picture has come down where it was.
        static int s_number = 0;
        for (const meme::MapShell& shell : before)
            if (std::none_of(s.shells.begin(), s.shells.end(), [&shell](const meme::MapShell& one) { return one.id == shell.id; }))
                s.blows.push_back({ ++s_number, shell.at.x, shell.at.z, now() });
    }
    s.blows.erase(std::remove_if(s.blows.begin(), s.blows.end(), [](const State::Blow& one) { return now() - one.at > 1.0 || now() < one.at; }), s.blows.end());
}

modernmenu::CommandScreen screen(const std::shared_ptr<const modernmenu::MapCard>& card, const spawning::Help& help)
{
    modernmenu::CommandScreen now_;
    world::IPlayer* const player = self();
    if (!player || !manager() || !gameLogic || !hudManager)
        return now_;
    s_card = card;
    const int team = player->getTeam(), chief = manager()->getCommander(team);
    const command::State& told = command::state();
    now_.side = team;
    now_.alive = player->getIsAlive() && !player->getIsManDown();
    s.lived = s.lived || now_.alive;
    now_.lived = s.lived;
    now_.commands = player->getIsCommander();
    now_.speaks = told.speaks;
    now_.assist = told.speaks ? told.assist : -1;
    if (chief != s.chief)
    {
        s.chief = chief;
        s.since = now();
    }
    if (world::IPlayer* const who = chief >= 0 ? world::playerManager->getPlayerFromId(chief) : 0)
    {
        now_.commander = who->getName();
        now_.bot = who->getIsAIPlayer();
    }
    now_.mayApply = !now_.commands && (chief < 0 || now_.bot);
    now_.mayVote = !now_.commands && chief >= 0 && !now_.bot && !player->getVotingStatus();
    fillSquads(now_, *player, card.get(), help);
    if (now_.commands)
    {
        fillAsks(now_, *player, card.get());
        fillAssets(now_, help);
        for (const command::AdviceState& one : told.advice)
        {
            modernmenu::CommandAdvice advice;
            advice.number = one.number;
            advice.squad = one.squad;
            advice.name = std::to_string(one.squad) + " " + nameOf(team, one.squad);
            advice.job = command::jobName(one.job);
            advice.why = one.why;
            advice.place = ordering::placeCalled(one.target, card.get());
            advice.left = command::secondsLeft(one.left);
            now_.advice.push_back(advice);
        }
    }
    fillPosts(now_);
    bool dish = false, gone = false, cut = false, back = false;     // the picture comes over the dish: without one on this map there is none
    for (const modernmenu::CommandPost& one : now_.posts)
        if (one.number == command::PostSatellite)
        {
            (one.standing ? dish : gone) = true;
            cut = !one.standing && one.cut > 0;
            back = cut && one.back > 0;
        }
    if (now_.commands && functions::on(functions::CommandSky))
    {
        now_.sky = dish && now_.alive ? nearest() : 0.0;
        now_.skyLost = !dish && gone ? cut ? back ? "back" : "flag" : "dish" : dish && !now_.alive ? "dead" : "";
    }
    fillMap(now_, *player, help);
    // The mod has a line for each, and the server the last word. One of the original game keeps no orders for later; the eyes of his men are for this computer to look through.
    now_.plans = now_.commands && plan::shown().served && (gameLogic->isServer() ? functions::on(functions::CommandPlans) : functions::has(functions::CommandPlans));
    if (now_.plans)
        for (const plan::Part& part : plan::shown().then)
        {
            modernmenu::CommandNext next;
            next.squad = part.squad;
            next.holds = part.tool == plan::Position;
            next.x = part.goal().x;
            next.z = part.goal().z;
            now_.then.push_back(next);
        }
    now_.looks = now_.commands && kits::sideView() && (!told.speaks || told.looks);
    now_.eyes = now_.looks && now_.alive && (told.speaks ? told.cameras : dish);
    if (now_.commands && told.reach.post > 0)
    {
        modernmenu::CommandScreen::Near& reach = now_.reach;
        reach.level = told.reach.level;
        reach.post = told.reach.post;
        reach.link = told.reach.link;
        reach.seconds = command::secondsLeft(told.reach.seconds);
        reach.stands = told.reach.stands;
        reach.x = told.reach.x;
        reach.z = told.reach.z;
        if (now_.there && reach.stands)
            reach.metres = static_cast<int>(std::hypot(now_.x - reach.x, now_.z - reach.z) + 0.5);
        const command::Reach level = static_cast<command::Reach>(reach.level);
        for (modernmenu::CommandAsset& one : now_.assets)
            one.away = !command::reaches(level, kAssetOfLink[one.number]);
        if (now_.sky > 0.0 && !command::reaches(level, command::AssetScan))
        {
            now_.sky = 0.0;
            now_.skyLost = "far";
        }
    }
    return now_;
}

bool order(const std::vector<int>& squads, int deed, double x, double z)
{
    world::IPlayer* const player = self();
    if (!player || !player->getIsCommander() || !manager())
        return false;
    bool sent = false;
    for (const int squad : squads)
    {
        orders::Aim aim = aimAtFlag(x, z, s_card.get(), player->getTeam());
        int what = deed;
        if (deed == modernmenu::kDeedRepair)                        // of the wheel it is the same slice as to destroy, on what is ours
        {
            aim = aimAt(x, z);
            aim.kind = orders::Aim::Post;
            aim.side = 1;
            aim.broken = true;
            what = orders::Destroy;
        }
        if (deed == orders::Hold || deed == orders::Regroup)        // where its leader is: the game has no such order
        {
            world::IPlayer* const leader = world::playerManager->getPlayerFromId(manager()->getSquadLeader(player->getTeam(), squad));
            world::IObject* const body = leader && leader->getIsAlive() ? leader->getVehicle() : 0;
            if (!body)
                continue;
            aim = aimAt(body->getAbsolutePosition().x, body->getAbsolutePosition().z);
            what = deed == orders::Hold ? orders::Cover : orders::Go;
        }
        aim.y = spawning::groundAt(aim.x, aim.z);
        if (!ordering::gives(aim, what, -1, squad))
            continue;
        sent = true;
        radio::sent(squad);
        plan::thenNothing(squad);
    }
    return sent;
}

bool then(const std::vector<int>& squads, bool holds, double x, double z)
{
    world::IPlayer* const player = self();
    if (!player || !player->getIsCommander() || !manager())
        return false;
    bool sent = false;
    for (const int number : squads)
    {
        plan::Part next, lies;
        const auto put = [number](plan::Part& part, bool stays, double east, double north) {
            plan::Point at;
            at.x = static_cast<float>(east);
            at.z = static_cast<float>(north);
            part.squad = number;
            part.tool = stays ? plan::Position : plan::Arrow;
            part.path.assign(1, at);
        };
        put(next, holds, x, z);
        world::IObject* const nowhere = 0;
        ISquadInfo* const info = manager()->getSquadInfo(player->getTeam(), number);
        modernmenu::SquadDuty duty = info ? squading::duty(info->getCommanderOrders(), nowhere, s_card.get()) : modernmenu::SquadDuty();
        if (info && !duty.kind)
            duty = squading::duty(info->getSquadOrders(), nowhere, s_card.get());
        const bool has = duty.kind != 0;
        if (has)
            put(lies, duty.kind == 6, duty.x, duty.z);
        plan::then(next, has ? &lies : 0);
        sent = true;
    }
    return sent;
}

static std::string s_pick;                          // which vehicle falls next

void pick(const std::string& vehicle) { s_pick = vehicle; }

void use(int asset, double x, double z, const std::vector<int>& notches, int squad, int heading, const std::vector<std::pair<double, double>>& way)
{
    if (!hudManager || !self() || !self()->getIsCommander() || asset < 0)
        return;
    const std::string picked = asset == modernmenu::CommandAsset::Vehicle ? s_pick : std::string();
    s_pick.clear();
    if ((!command::sheets().empty() || squad > 0 || !picked.empty()) && command::state().speaks)       // a server that has such a list takes it with the notches, and says why not
    {
        const std::size_t place = asset < 5 ? kAssetOfLink[asset] : asset;
        if (asset >= 5 && place >= command::sheets().size())
            return;
        command::Order order;
        order.kind = command::OrderAsset;
        order.asset = asset < 5 ? kAssetOfLink[asset] : -1;
        order.own = asset < 5 ? std::string() : command::sheets()[place].id;
        order.follows = squad;
        const bool men = asset >= 5 && command::sheets()[place].kind == command::KindReinforce;         // for that squad, but there
        // The scan is of the whole level, but for a strip of it.
        order.hasPlace = order.asset != command::AssetScan ? squad <= 0 || men
                       : !command::sheets().empty() && command::wordOf(command::sheets()[command::AssetScan], notches, "mode", "pass") == "strip";
        order.x = static_cast<float>(x);
        order.y = order.hasPlace ? spawning::groundAt(static_cast<float>(x), static_cast<float>(z)) : 0.0f;
        order.z = static_cast<float>(z);
        order.notches = notches;
        order.pick = picked;
        order.heading = heading;
        for (const std::pair<double, double>& place : way)
        {
            command::route::Place one;
            one.x = static_cast<float>(place.first);
            one.z = static_cast<float>(place.second);
            order.way.push_back(one);
        }
        command::send(order);
        return;
    }
    if (asset < 5)
        hudManager->useAt(asset, Vec3{ static_cast<float>(x), spawning::groundAt(static_cast<float>(x), static_cast<float>(z)), static_cast<float>(z) });
}

// The numbers of world::VehicleType that the rose of the game sends (HudElementsSpottedComm.con, BF2HudManager::getVehicleTypeIcon).
struct Sort { const char* name; int type; const char* sign; };
const Sort kSorts[] = { { "soldier", 25, 0 }, { "sniper", 24, 0 }, { "tank", 0, "mini_Tank" }, { "jeep", 1, "mini_Jeep" }, { "apc", 3, "mini_APC" }, { "aa", 20, "mini_AAVehicle" },
                        { "jet", 5, "mini_Jet" }, { "heli", 23, "mini_attack_Heli" }, { "boat", 21, "mini_rib" } };

std::string signOf(const std::string& what, const spawning::Help& help)
{
    for (const Sort& one : kSorts)
        if (what == one.name && one.sign)
            return help.picture(std::string("Ingame/Vehicles/Icons/Minimap/") + one.sign + ".tga");
    return std::string();
}

// As Radio.sendSpottedMessage of the map of the game: with an enemy whom his map shows there it is he who is told of, else that place and what stands there. The server
// asks for no rank, only for the side; and the guard of the game against too many of them is the same.
void mark(const std::string& what, double x, double z)
{
    world::IPlayer* const player = self();
    if (!player || !player->getIsCommander() || !game || player->getIsThisASpam(false))
        return;
    unsigned short target = 0;
    double nearest = 25.0;
    for (const meme::MapSeen& seen : s.seen)
    {
        io::INetworkable* const known = seen.object && !seen.still ? world::getRootParent(seen.object)->getNetworkable() : 0;
        const double far_ = std::hypot(seen.at.x - x, seen.at.z - z);
        if (!known || far_ >= nearest)
            continue;
        nearest = far_;
        target = static_cast<unsigned short>(known->m_networkableId);
    }
    for (const Sort& one : kSorts)
        if (what == one.name)
        {
            game->sendSpottedMessage(player, target, Vec2{ static_cast<float>(x), static_cast<float>(z) }, static_cast<world::VehicleType>(one.type));
            if (target)
                game->radioMessage(TCTeam, game->getSpottedMessage(target), player, 0, true, false);
        }
}

// Nothing is above him: from the sky he is seen.
static bool inTheOpen(world::IObject& root)
{
    const Vec3 at = root.getAbsolutePosition(), from = { at.x, at.y + 120.0f, at.z }, down = { 0.0f, -114.0f, 0.0f };
    world::IObject* object = 0;
    Vec3 point = { 0.0f, 0.0f, 0.0f }, normal = { 0.0f, 0.0f, 0.0f };
    int part = 0;
    world::ObjectFlagPredicatorEx solid(0x1000100u, 8u);        // as underGround has it for a press
    return !world::objectManager || !world::objectManager->intersectLine(object, point, normal, part, from, down, &solid, true, false, false, true, 0)
        || (object && world::getRootParent(object) == &root) || point.y < at.y + 3.0f;
}

// He looks at the level itself from above, or at the map. There whoever stands in the open is in the picture, here only those are whom the map shows him; and what the press
// means is what is there, and not what he picks from a list while it drives on.
int spots(double x, double z, double within, double& atX, double& atZ, bool tells)
{
    world::IPlayer* const player = self();
    if (!player || !player->getIsCommander() || !game || !world::playerManager || (tells && player->getIsThisASpam(false)))
        return 0;
    world::IObject* best = 0;
    double nearest = within;
    const auto near_ = [&](world::IObject* root) {
        if (!root)
            return;
        const Vec3 at = root->getAbsolutePosition();
        const double away = std::hypot(at.x - x, at.z - z);
        if (away >= nearest || (s.sky && !inTheOpen(*root)))
            return;
        nearest = away;
        best = root;
    };
    for (const meme::MapSeen& seen : s.seen)
        if (seen.object && !seen.still)
            near_(world::getRootParent(seen.object));
    if (s.sky)
        for (world::IPlayer* const enemy : world::playerManager->getPlayers(3 - player->getTeam()))
            if (enemy && enemy->getIsAlive() && !enemy->getIsManDown() && enemy->getVehicle())
                near_(world::getRootParent(enemy->getVehicle()));
    int type = 25;
    unsigned short target = 0;
    if (best)
    {
        const Vec3 at = best->getAbsolutePosition();
        atX = at.x;
        atZ = at.z;
        if (io::INetworkable* const known = best->getNetworkable())
            target = static_cast<unsigned short>(known->m_networkableId);
        world::IObjectTemplate* const made = const_cast<world::IObjectTemplate*>(best->getTemplate());
        world::VehicleHudCompTemplate* const hud = made && made->getClassID() != world::CID_SoldierTemplate
                                                       ? static_cast<world::VehicleHudCompTemplate*>(made->queryComponent(world::IID_IVehicleHudCompTemplate)) : 0;
        static const int kTypes[] = { 0, 3, 23, 1, 5, 20, 21 };        // of VehicleHudCompTemplate::getVehicleType(), as the rose of the game counts them
        type = hud && hud->getVehicleType() >= 0 && hud->getVehicleType() < 7 ? kTypes[hud->getVehicleType()] : 25;
    }
    else                                        // what the server has measured has a place and a class, and nobody's number
        for (const contacts::Shown& seen : contacts::shown())
        {
            const double away = std::hypot(seen.x - x, seen.z - z);
            if (away >= nearest || seen.alpha <= 0.0)
                continue;
            nearest = away;
            atX = seen.x;
            atZ = seen.z;
            using namespace world;
            type = seen.kind == radar::Tank || seen.kind == radar::Artillery ? 0 : seen.kind == radar::LightVehicle ? 1 : seen.kind == radar::APC ? 3 : seen.kind == radar::Aircraft || seen.kind == radar::Drone ? 5
                 : seen.kind == radar::MobileAA ? 20 : seen.kind == radar::Boat || seen.kind == radar::Ship ? 21 : seen.kind == radar::Helicopter ? 23 : 25;
        }
    if (!best && nearest >= within)
        return 0;
    if (tells)
    {
        game->sendSpottedMessage(player, target, Vec2{ static_cast<float>(atX), static_cast<float>(atZ) }, static_cast<world::VehicleType>(type));
        if (target)
            game->radioMessage(TCTeam, game->getSpottedMessage(target), player, 0, true, false);
    }
    return type == 25 ? 1 : 2;
}

// As CommanderMenu.sendRadioMessage (HudElementsCommanderRadio.con): every client of the game says it, and ours lets a leader ask for what is offered with one key.
void say(const std::string& what, const std::vector<int>& squads)
{
    static const struct { const char* name; const char* message; TargetChannel to; } kWords[] = {
        { "artillery", "COMMSL_COMRADIO_artilleryavailable", TCSquadLeader }, { "drone", "COMMSL_COMRADIO_uavavailable", TCSquadLeader },
        { "crate", "COMMSL_COMRADIO_supplydropavailable", TCSquadLeader }, { "vehicle", "COMMSL_COMRADIO_vehicledropavailable", TCSquadLeader },
        { "follow", "COMMSL_COMRADIO_followorders", TCSquadLeader }, { "danger", "COMMSL_COMRADIO_artilleryheadsup", TCSquadLeader },
        { "commend", "COMMSL_COMRADIO_commend", TCSquadId }, { "rebuke", "COMMSL_COMRADIO_rebuke", TCSquadId }, { "divide", "COMMSL_COMRADIO_divide", TCSquadId },
        { "sorry", "COMMSL_COMRADIO_sorry", TCSquadId } };
    world::IPlayer* const player = self();
    if (!player || !player->getIsCommander() || !game)
        return;
    bool first = true;
    for (const auto& word : kWords)
        for (int squad = 1; what == word.name && squad <= kSquads; ++squad)
            if (world::playerManager->getNrOfPlayersInSquad(player->getTeam(), squad) > 0 && (squads.empty() || std::find(squads.begin(), squads.end(), squad) != squads.end()))
            {
                game->radioMessage(word.to, word.message, player, static_cast<unsigned int>(squad), first, false);
                first = false;
            }
}

void answer(const std::string& ask, bool yes)
{
    modernmenu::CommandScreen now_;
    world::IPlayer* const player = self();
    if (!player || !player->getIsCommander() || !manager() || !hudManager)
        return;
    fillAsks(now_, *player, s_card.get());
    for (const modernmenu::CommandAsk& one : now_.asks)
        if (one.key == ask && !one.what.empty())
        {
            if (yes)                            // the server tells the squad, and closes it
                use(one.type, one.x, one.z, one.notches, 0, -1, std::vector<std::pair<double, double>>());
            else
            {
                command::Order order;
                order.kind = command::OrderDeny;
                order.who = one.squads.front();
                order.asset = one.type == modernmenu::CommandAsset::Scan ? static_cast<int>(command::AssetScan) : -1;
                order.own = one.type == modernmenu::CommandAsset::Scan ? std::string() : one.what;
                command::send(order);
            }
        }
        else if (one.key == ask && yes && (!one.wish.empty() || !one.notches.empty()))         // the message of the game says neither which one nor how: the server closes the request with it
        {
            pick(one.wish);
            use(one.type, one.x, one.z, one.notches, 0, -1, std::vector<std::pair<double, double>>());
        }
        else if (one.key == ask)
            hudManager->answerRequest(yes, one.squads, one.type, Vec3{ static_cast<float>(one.x), static_cast<float>(one.y), static_cast<float>(one.z) });
}

void wished(const std::string& what, const std::vector<int>& notches)
{
    if (!command::state().speaks)
        return;
    command::Order order;
    order.kind = command::OrderSet;
    order.asset = -1;
    for (int number = 0; number < 5; ++number)                          // "artillery", "drone" ...: the server has the same names for them
        order.asset = what == kAssets[number] ? kAssetOfLink[number] : order.asset;
    order.own = order.asset < 0 ? what : std::string();
    order.notches = notches;
    command::send(order);
}

void advise(int number, bool yes)
{
    command::Order order;
    order.kind = command::OrderAdvice;
    order.number = number;
    order.yes = yes;
    command::send(order);
}

void repair(int post)
{
    command::Order order;
    order.kind = command::OrderFirst;
    order.post = post;
    command::send(order);
}

void post(bool takes)
{
    world::IPlayer* const player = self();
    if (!player || !manager())
        return;
    if (takes)
        manager()->applyForCommander(player->getTeam(), player->getId());
    else if (player->getIsCommander())
        manager()->resignCommander(player->getTeam());
}

void vote()
{
    if (self())
        ClientVoteManager::getInstance()->sendMutinyIssue();
}

} // namespace commanding
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
