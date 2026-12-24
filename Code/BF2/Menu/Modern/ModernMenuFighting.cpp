// [CHOSEN, not recovered] See ModernMenuFighting.h and docs/combat.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuFighting.h"

#include "../BF2HudManager.h"
#include "../HealthLoss.h"
#include "../OwnSpawnPage.h"
#include "../../Core/Ids.h"
#include "../../Game/Combat/CombatEngine.h"
#include "../../Game/GameLogic/SquadManager/ISquadInfo.h"
#include "../../Game/GameLogic/SquadManager/ISquadManager.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/Kits/KitEngine.h"
#include "../../Game/Kits/SpawnCamera.h"
#include "../../Game/Kits/WeaponVariants.h"
#include "../../Game/Main/ViewNow.h"
#include "../../Game/Objects/Game/Soldier.h"
#include "../../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../Game/Records/RecordEngine.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {

extern IGameLogic*         gameLogic;
extern hud::BF2HudManager* hudManager;
extern IBase*              squadManager;

namespace modern {
namespace fighting {

namespace {

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }

std::string chosen(int setting) { return graphics::value(setting); }

std::string keyChosen()
{
    static const int s_key = graphics::settingNamed("field.killerKey");
    const std::string key = chosen(s_key);
    return key.empty() ? "X" : key;
}

// He is dead or lies there, and no page has the screen.
bool fallen()
{
    world::IPlayer* const player = self();
    return player && hudManager && hudManager->getMode() == 0 && (!player->getIsAlive() || player->getIsManDown()) && !hud::ownSpawnPage().roams;
}

// The things in his hands: "SCAR-H, ACOG". `name`: Game/Combat/CombatEngine.cpp, nameOf.
std::string calls(const std::string& name, const spawning::Help& help, std::string& picture)
{
    picture.clear();
    if (name.compare(0, 2, "v:") == 0)
    {
        return spawning::vehicleCalled(name.substr(2), help, picture);
    }
    std::string told, rest = name;
    while (!rest.empty())
    {
        const std::size_t end = rest.find('+');
        const std::string one = rest.substr(0, end);
        rest = end == std::string::npos ? std::string() : rest.substr(end + 1);
        if (told.empty())
            told = spawning::weaponName(one, help), picture = spawning::weaponPicture(one, help);
        else if (const kits::Accessory* const accessory = kits::accessoryOf(kits::rack(), one))
            told += ", " + (accessory->title.empty() ? spawning::plainName(one) : accessory->title);
    }
    return told;
}

modernmenu::FieldFight fightOf(const combat::Fight& fight, const spawning::Help& help)
{
    modernmenu::FieldFight shown;
    shown.damage = static_cast<int>(fight.damage + 0.5f);
    shown.hits = fight.hits;
    shown.heads = fight.heads;
    shown.shots = fight.shots;
    shown.seconds = fight.last - fight.first;
    shown.metres = static_cast<int>(fight.metres + 0.5f);
    shown.weapon = fight.hits ? calls(fight.weapon, help, shown.picture) : std::string();
    return shown;
}

} // anonymous namespace

modernmenu::RecordScreen record(const spawning::Help& help)
{
    modernmenu::RecordScreen shown;
    const records::Sheet& sheet = records::sheet();
    shown.there = records::served() && sheet.player >= 0;
    if (!shown.there)
        return shown;
    std::string picture;
    shown.player = sheet.player;
    shown.lives = sheet.lives;
    shown.health = sheet.health;
    shown.breath = sheet.breath;
    shown.underFire = sheet.underFire;
    modernmenu::RecordDeed points;
    points.name = "points";
    points.count = sheet.points;
    points.usual = sheet.usualPoints;
    shown.deeds.push_back(points);
    for (int i = 0; i < records::kDeeds; ++i)
    {
        modernmenu::RecordDeed one;
        one.name = records::deedName(i);
        one.count = sheet.deeds[i];
        one.usual = sheet.usual[i];
        if (one.count || one.usual > 0.05)              // what nobody does on this map is not worth a line
            shown.deeds.push_back(one);
    }
    for (const records::Weapon& weapon : sheet.weapons)
    {
        modernmenu::RecordWeapon one;
        one.name = calls(weapon.name, help, picture);
        one.shots = weapon.shots;
        one.hits = weapon.hits;
        one.kills = weapon.kills;
        one.metres = weapon.metres;
        if (!one.name.empty())
            shown.weapons.push_back(one);
    }
    for (const records::Load& load : sheet.loads)
    {
        modernmenu::RecordLoad one;
        one.name = calls(load.name, help, picture);
        one.rounds = load.rounds;
        one.more = load.more;
        one.whole = load.whole;
        shown.loads.push_back(one);
    }
    for (const records::Moment& moment : sheet.moments)
    {
        modernmenu::RecordMoment one;
        one.ago = moment.ago;
        one.what = records::whatName(moment.what);
        one.who = moment.what == records::Moment::Wreck ? spawning::vehicleCalled(moment.who, help, picture)
                : moment.what == records::Moment::Flag || moment.what == records::Moment::Spawn ? help.text(moment.who, spawning::plainName(moment.who)) : moment.who;
        one.with = moment.with.empty() ? std::string() : calls(moment.with, help, picture);
        one.amount = moment.amount;
        shown.moments.push_back(one);
    }
    return shown;
}

bool covers() { return fallen() && combat::killer().shows(combat::now()); }
bool holds() { return combat::killer().holds(combat::now()); }
int  watches() { return fallen() && combat::killer().watches() ? combat::death().by : -1; }
void skips() { combat::killer().skip(); }

bool shows()
{
    return !combat::numbers().empty() || combat::loss().lost(combat::now()) > 0.0f || covers();
}

bool key(const std::string& name) { return !name.empty() && name == keyChosen() && covers() && combat::killer().press(combat::now()); }

modernmenu::FieldKiller killer(const spawning::Help& help)
{
    modernmenu::FieldKiller shown;
    if (!covers())
        return shown;
    const combat::Death& death = combat::death();
    world::IPlayer* const other = world::playerManager->getPlayerFromId(death.by);
    if (!other)
        return shown;                           // he has left
    shown.shown = true;
    shown.may = combat::killer().may();
    shown.card = combat::panel();
    shown.watches = spawncamera::watches();
    const double left = combat::killer().left(combat::now());
    shown.left = left < 0.0 ? -1 : static_cast<int>(std::ceil(left));
    shown.name = other->getName();
    std::string picture;
    shown.kit = spawning::classOf(*other, help, picture);
    ISquadManager* const squads = static_cast<ISquadManager*>(squadManager);
    ISquadInfo* const info = squads && other->getSquadId() ? squads->getSquadInfo(other->getTeam(), other->getSquadId()) : 0;
    shown.squad = info ? info->getSquadName() : std::string();
    shown.mate = self() && other->getTeam() == self()->getTeam();
    shown.life = death.life;
    shown.got = fightOf(death.got, help);
    shown.gave = fightOf(death.gave, help);
    shown.key = keyChosen();
    return shown;
}

modernmenu::FieldMoves moves()
{
    static const int s_hits = graphics::settingNamed("field.hits"), s_head = graphics::settingNamed("field.hitHead"), s_hurt = graphics::settingNamed("field.hurt");
    modernmenu::FieldMoves now;
    const double clock = combat::now();
    world::IPlayer* const player = self();
    const bool stands = player && player->getIsAlive() && !player->getIsManDown();
    if (stands && !combat::numbers().empty() && chosen(s_hits) != "never")
    {
        const bool colours = chosen(s_head) != "0";
        for (const combat::Number& number : combat::numbers())
        {
            modernmenu::FieldNumber one;
            float x = 0.5f, y = 0.5f;
            if (number.placed && !viewnow::place(Vec3{ number.x, number.y, number.z }, x, y))
                continue;                       // he has turned away
            if (x < -0.05f || x > 1.05f || y < -0.05f || y > 1.05f)
                continue;
            one.x = x;
            one.y = y;
            one.free = !number.placed;
            one.amount = number.amount;
            one.above = number.above;
            one.age = clock - number.begun;
            one.grows = number.last > number.begun && clock - number.last < 0.09;
            one.seen = combat::Numbers::seen(number, clock);
            one.head = colours && (number.flags & combat::Head);
            one.kill = (number.flags & combat::Kills) != 0;
            now.numbers.push_back(one);
        }
    }
    const float lost = combat::loss().lost(clock);
    if (stands && lost > 0.0f && functions::on(functions::HudHealthLoss) && chosen(s_hurt) == "full")
    {
        world::IObject* const body = player->getDefaultVehicle();
        world::IArmorGLComp* const armor = body ? static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(body)) : 0;
        const float whole = armor && armor->getMaxHitPoints() > 0.0f ? armor->getMaxHitPoints() : 100.0f;
        now.lost = (std::max)(1, static_cast<int>(lost * whole + 0.5f));
        now.lostSeen = combat::loss().seen(clock);
        const hud::HealthLoss& bar = hud::healthLoss();
        now.barKnown = bar.known;
        now.barLeft = bar.left;
        now.barTop = bar.top;
        now.barRight = bar.right;
        now.barBottom = bar.bottom;
    }
    world::IPlayer* const other = watches() >= 0 && spawncamera::watches() ? world::playerManager->getPlayerFromId(watches()) : 0;
    world::IObject* const body = other && other->getIsAlive() ? other->getVehicle() : 0;
    if (body && body->getTemplate())
    {
        const bool foot = body->getTemplate()->getClassID() == world::CID_SoldierTemplate;
        world::IObject* const thing = foot ? body : world::getRootParent(body);
        const Vec3 at = thing->getAbsolutePosition();
        float high = 1.9f, low = -0.1f, half = 0.55f;
        if (foot)
        {
            const Vec3 head = static_cast<world::Soldier*>(body)->getSkeletonRayTestPoint(world::Soldier::SkeletonRayTestPointHead);
            high = std::fabs(head.y - at.y) < 2.5f && std::fabs(head.x - at.x) < 2.5f ? (std::max)(0.4f, head.y - at.y + 0.28f) : high;
            half = high < 1.0f ? 1.0f : half;
        }
        else
        {
            half = 0.75f * thing->getPhysicBoundingRadius();
            high = half;
            low = -0.3f * half;
        }
        const Mat4& camera = viewnow::sight().camera;
        float left = 0.0f, top = 0.0f, right = 0.0f, foot0 = 0.0f, unused = 0.0f;
        const Vec3 up = { at.x, at.y + high, at.z }, down = { at.x, at.y + low, at.z };
        const Vec3 aside = { at.x + half * camera.m[0], at.y + half * camera.m[1], at.z + half * camera.m[2] };
        const Vec3 other0 = { at.x - half * camera.m[0], at.y - half * camera.m[1], at.z - half * camera.m[2] };
        now.framed = viewnow::place(up, unused, top) && viewnow::place(down, unused, foot0) && viewnow::place(aside, right, unused) && viewnow::place(other0, left, unused);
        now.left = left;
        now.top = top;
        now.width = right - left;
        now.height = foot0 - top;
    }
    return now;
}

} // namespace fighting
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
