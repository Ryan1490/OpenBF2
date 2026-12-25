// [CHOSEN, not recovered] See HudValues.h.
#include "../../Platform/NumericPolicyCheck.h"

#include "HudValues.h"
#if !DEDICATED
#include "HudBook.h"
#include "HudRide.h"
#include "../BF2HudManager.h"

#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Core/StringUtil.h"
#include "../../Game/Combat/CombatEngine.h"
#include "../HudQuestionManager.h"
#include "../OwnWheel.h"
#include "../../Game/Command/CommandEngine.h"
#include "../../Game/Cameras/CameraEngine.h"
#include "../../Game/Objects/GameLogicComp/AbilityRadarDisplay.h"
#include "../../Game/SingletonServer.h"
#include "../../Game/Squads/SquadEngine.h"
#include "../../Game/Vision/VisionEngine.h"
#include "../../Game/GameClient/GunTurn.h"
#include "../../Game/HudInformationLayer.h"
#include "../../Scene/Object/PlayerScoreData.h"
#include "../../Game/GameLogic/ScoreSystem/ScoreManager.h"
#include "../../Game/GameLogic/ScoreSystem/TeamScore.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/IGame.h"
#include "../../Game/IGameClient.h"
#include "../../Game/Kits/SpawnCamera.h"
#include "../../Game/Main/ViewNow.h"
#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "../../Game/Objects/IControlPoint.h"
#include "../../Game/Objects/IControlPointTemplate.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/ISoldier.h"
#include "../../Game/Objects/IWeaponObject.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"
#include "../../Game/Objects/WeaponHudCompTemplate.h"
#include "../../Game/Objects/Game/Soldier.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Core/ClassManager.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../Core/SmartItf.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Geom/XpLightManager.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <memory>

namespace dice {
namespace hfe {
namespace world { extern IBase* scoreManager; }   // Core/Globals.cpp
namespace hud {
namespace extended {

namespace {

const int kMates = 5, kSeats = 8, kWeapons = 9, kFlags = 16, kContacts = 8, kMarks = 8, kVisions = 9, kKills = 6;

// name, type, what it is
#define BF2_HUD_NEW(ONE)                                                                                                             \
    ONE(int, PlayerStance, "0 standing, 1 crouching, 2 lying")                                                                       \
    ONE(bool, PlayerSprinting, "he runs")                                                                                            \
    ONE(bool, PlayerSwimming, "he swims")                                                                                            \
    ONE(bool, PlayerOnLadder, "he is on a ladder")                                                                                   \
    ONE(bool, PlayerDown, "he lies there and can be helped")                                                                         \
    ONE(bool, PlayerAlive, "he is in the game")                                                                                      \
    ONE(float, PlayerSpeed, "metres per second, on foot or in a vehicle")                                                            \
    ONE(float, PlayerAltitude, "metres above the sea")                                                                               \
    ONE(float, PlayerClimb, "metres per second that he rises; below 0 he falls")                                                     \
    ONE(float, PlayerLost, "health that the last hit has cost, 0 to 1")                                                              \
    ONE(float, SpawnTime, "seconds until he can come in")                                                                            \
    ONE(int, PlayerPing, "milliseconds to the server")                                                                               \
    ONE(int, WeaponRounds, "rounds in the magazine; -1: it has none")                                                                \
    ONE(int, WeaponMagazine, "rounds that a full one holds")                                                                         \
    ONE(int, WeaponMagazines, "magazines besides the one in it")                                                                     \
    ONE(int, WeaponFireRate, "0 single, 1 burst, 2 automatic")                                                                       \
    ONE(bool, WeaponReloading, "he reloads")                                                                                         \
    ONE(float, WeaponReloadPart, "how far that has come, 0 to 1")                                                                    \
    ONE(float, WeaponDeviation, "how far its shots can go astray now, in degrees")                                                   \
    ONE(float, WeaponSpread, "the same from its least, 0, to its most, 1")                                                           \
    ONE(bool, WeaponZoomed, "he looks through its sight")                                                                            \
    ONE(bool, InVehicle, "he sits in a vehicle")                                                                                     \
    ONE(float, VehicleSpeed, "its metres per second: times 3.6 for km/h")                                                            \
    ONE(float, VehicleAltitude, "its metres above the sea")                                                                          \
    ONE(float, VehicleClimb, "metres per second that it rises")                                                                      \
    ONE(float, VehicleHeading, "degrees from north, clockwise")                                                                      \
    ONE(float, VehiclePitch, "degrees that its nose is up")                                                                          \
    ONE(float, VehicleRoll, "degrees that it leans to the right")                                                                    \
    ONE(float, GunHeading, "degrees from its nose to where the gun of his seat points, clockwise")                                   \
    ONE(bool, MissileComing, "a missile follows his vehicle: openbf2.combat.missiles")                                               \
    ONE(float, MissileDistance, "metres to it")                                                                                      \
    ONE(float, MissileBearing, "degrees to it: 0 before him, 90 to the right")                                                       \
    ONE(float, MissileNear, "0 at 1500 m, 1 when it is there")                                                                       \
    ONE(float, MissileSeconds, "until it is there")                                                                                  \
    ONE(bool, GunTurning, "the gun of his seat goes to a contact by itself now")                                                     \
    ONE(int, ContactCount, "contacts of the radar of his vehicle")                                                                   \
    ONE(int, MarkCount, "marks of his squad: openbf2.squads.marks")                                                                  \
    ONE(int, VehicleSeat, "the seat that he has, from 1")                                                                            \
    ONE(int, VehicleSeats, "how many there are")                                                                                     \
    ONE(int, VehicleCrew, "how many of them are taken")                                                                              \
    ONE(int, FriendlyTickets, "tickets of his side")                                                                                 \
    ONE(int, EnemyTickets, "and of the other")                                                                                       \
    ONE(float, TimeLeft, "seconds until the round ends, when it has a limit")                                                        \
    ONE(int, MatesNear, "men of his squad within 50 m")                                                                              \
    ONE(float, FramesPerSecond, "pictures in a second")                                                                              \
    ONE(float, Time, "seconds since the HUD is there")                                                                               \
    ONE(bool, MapJammed, "a jammer of the other side blinds his map")                                                                \
    ONE(bool, LockJammed, "and keeps his weapons from locking on")                                                                   \
    ONE(bool, CameraJammed, "and the picture of the camera that he looks through")                                                   \
    ONE(float, JamLevel, "how strongly a jammer of the other side disturbs him now, 0 to 100")                                       \
    ONE(float, SatelliteLink, "how well the satellite dish of his side works, 0 to 100; 100 where there is none")                    \
    ONE(float, DroneLink, "the same of what steers its drones")                                                                      \
    ONE(float, GunsLink, "and of its artillery")                                                                                     \
    ONE(float, RadioLink, "how well he hears his side: 100, less while a jammer disturbs him")                                       \
    ONE(float, SkyLight, "how light it is outside: 0 a dark night, 1 the sun at noon")                                               \
    ONE(float, LookAway, "degrees between where he looks and where his vehicle points: for a HUD in his helmet beside the one on the glass") \
    ONE(bool, Watching, "he looks through the eyes of somebody else: what the new variables say of a player, a vehicle and a weapon is of that one") \
    ONE(bool, VisionShow, "his weapon or his seat has more than one way to see: docs/visions.md")                                    \
    ONE(int, VisionMode, "how he sees now: 0 as ever, 1 night, 2 thermal, 3 thermal with warm black, 4 both at once")                \
    ONE(float, VisionBattery, "what is left for it, 0 to 100")                                                                       \
    ONE(int, VisionCount, "how many ways to see it has: for a list Visions")                                                         \
    ONE(bool, VisionWheel, "he holds the key of the next vision: the wheel is open, and the mouse chooses. Only for a HUD that reads this")    \
    ONE(int, VisionPointed, "which of them he points at, from 1; 0: none")                                                           \
    ONE(float, VisionRange, "metres as far as it shows warmth")                                                                      \
    ONE(bool, ScreenShow, "a screen of the world is before him and live: docs/screens.md")                                           \
    ONE(float, ScreenSignal, "how well it gets the picture of its camera, 0: lost, to 100")                                          \
    ONE(int, ScreenNumber, "which of its cameras it shows, from 1")                                                                  \
    ONE(int, ScreenCount, "how many it has")                                                                                         \
    ONE(int, HudPage, "which page of the HUD the player has chosen, from 1: hudBuilder.setHudPages")                                 \
    ONE(bool, QuestionShow, "the game asks him something in the list of messages: whether he wants to lead, whether somebody may join")    \
    ONE(int, KillsMade, "how many of the other side he has killed since he came into the game")                                      \
    ONE(bool, KillHead, "the last one of them was hit in the head: only where the server tells him of his hits")                     \
    ONE(int, FlagSide, "whose the flag is where he stands: 0 nobody's, 1 his side's, 2 the other's; -1: he stands at none")           \
    ONE(int, FlagMen, "men of his side, himself too, at the flag where he stands; 0 elsewhere")                                      \
    ONE(bool, RideShow, "he stands at a vehicle with a free seat that he can take, or looks at one within 40 m: setNodeAnchorTo Ride")    \
    ONE(bool, RideReady, "he is near enough to get in")                                                                              \
    ONE(int, RideFree, "its free seats")                                                                                             \
    ONE(float, RideDistance, "metres to it")                                                                                         \
    ONE(float, RideWidth, "how wide it is on the screen, in units of the HUD")                                                       \
    ONE(float, RideHeight, "and how high")                                                                                           \
    ONE(int, ScoreNow, "his points in this round")                                                                                   \
    ONE(int, ScoreGain, "the last ones that he got; what comes within a second is one")                                              \
    ONE(bool, WorldSignsShow, "he has the flags, orders and names that the game draws into the world turned on")                      \
    ONE(bool, AlertShow, "there is a warning of addAlert")                                                                           \
    ONE(int, AlertGravity, "how grave the one is that is shown")                                                                     \
    ONE(int, AlertColor, "its colour, for setNodeValue Color")                                                                       \
    ONE(int, AlertCount, "how many are true at once")

struct New
{
#define BF2_HUD_ONE(type, name, about) type name = type();
    BF2_HUD_NEW(BF2_HUD_ONE)
#undef BF2_HUD_ONE
    std::string keptAlert, keptCamera, keptWatched;
    std::string keptLanguage = "english";
    const char* WatchedName = "";
    const char* KillName = "";
    const char* FlagLetter = "";
    const wchar_t* FlagName = L"";
    const wchar_t* RideName = L"";
    std::wstring   keptRide;
    std::string    keptRideKey;
    const char* Language = "english";
    const char* AlertText = "";
    const char* ScreenCamera = "";
    struct Mate
    {
        bool        there = false, alive = false, down = false;
        float       distance = 0.0f, bearing = 0.0f, health = 0.0f;
        int         id = -1;
        std::string kept;
        const char* name = "";
    } mate[kMates];
    struct Seat
    {
        bool        there = false, taken = false, mine = false;
        std::string kept;
        const char* name = "";
    } seat[kSeats];
    struct Weapon
    {
        bool           there = false, held = false;
        int            rounds = -1, magazines = 0;
        world::IObject* of = nullptr;               // only to see that it is another one
        std::wstring   keptName;
        std::string    keptIcon, keptKey;
        const wchar_t* name = L"";
        const char*    icon = "";
        const char*    key = "";
    } weapon[kWeapons];
    struct Flag
    {
        bool           there = false, here = false;
        int            side = 0;
        float          distance = 0.0f, bearing = 0.0f;
        world::IObject* of = nullptr;
        std::wstring   kept;
        const wchar_t* name = L"";
        const char*    letter = "";
    } flag[kFlags];
    struct Contact
    {
        bool     there = false;
        int      kind = 0;
        float    distance = 0.0f, bearing = 0.0f, age = 0.0f;
        unsigned key = 0;
        Vec3     at = Vec3{ 0.0f, 0.0f, 0.0f };
    } contact[kContacts];
    struct Mark
    {
        bool        there = false;
        int         kind = 0, id = 0;
        float       distance = 0.0f, bearing = 0.0f, age = 0.0f;
        Vec3        at = Vec3{ 0.0f, 0.0f, 0.0f };
        std::string kept;
        const char* name = "";
    } mark[kMarks];
    struct Vision
    {
        bool        there = false, on = false, pointed = false;
        int         kind = 0;
        const char* key = "";
    } vision[kVisions];
    struct Kill
    {
        bool           there = false, whoFriend = false, whomFriend = false, mine = false, me = false, vehicle = false;
        float          age = 0.0f;
        const char*    who = "";
        const char*    whom = "";
        const char*    icon = "";
        const wchar_t* weapon = L"";
    } kill[kKills];
    Vec3 missile = Vec3{ 0.0f, 0.0f, 0.0f }, nose = Vec3{ 0.0f, 0.0f, 0.0f }, way = Vec3{ 0.0f, 0.0f, 0.0f }, gun = Vec3{ 0.0f, 0.0f, 0.0f };     // the last three: directions, 0 without one
} s_new;

struct Own                                      // a variable of the mod
{
    std::string                 name;
    char                        type = 'f';
    bool                        flag = false;
    int                         whole = 0;
    float                       number = 0.0f;
    std::string                 words;
    const char*                 text = "";
    std::unique_ptr<Expression> from;
    std::unique_ptr<Template>   fromWords;
};

struct Held
{
    Value       value;
    double      number = 0.0;
    bool        ours = false;               // a string of OpenBF2 or of the mod: nobody throws it away
    std::string words, before;              // of a string, and what it was

    const char*& at() const { return *const_cast<const char**>(static_cast<const char* const*>(value.at)); }
    // Words of the game's own are its to throw away: whoever has them gives them back to the heap when he has others. So he gets a copy that is his; what was there is
    // left alone, a few letters for each change while somebody tries the HUD out.
    void put(const std::string& text) const
    {
        const char*& there = at();
        if (ours)
            there = text.c_str();
        else if (!there || text != there)
        {
            char* const copy = static_cast<char*>(::operator new(text.size() + 1));
            std::memcpy(copy, text.c_str(), text.size() + 1);
            there = copy;
        }
    }
};

std::vector<std::unique_ptr<Own>>  s_own;
std::map<std::string, std::string> s_about;     // of the new ones, by name
std::map<std::string, std::unique_ptr<Held>> s_held;
HudInformationLayer*               s_layer = nullptr;

struct Last                                     // what the picture before has shown, to see what has happened
{
    bool               known = false, alive = false, reloading = false, zoomed = false, inVehicle = false, flag = false, supplies = false, lock = false;
    int                rounds = -1, seat = 0, status = -1, score = 0;
    double             scored = -10.0;
    float              health = 0.0f, armour = 0.0f, hit = 0.0f, flags = 0.0f;
    const void*        weapon = nullptr;
    const void*        vehicle = nullptr;
    unsigned           broken = 0;
} s_last;

bool s_wheel = false;                           // a line of the mod reads VisionWheel

struct ToldKill                                 // the newest first
{
    double       at = 0.0;
    int          whoTeam = 0, whomTeam = 0;
    bool         mine = false, me = false, vehicle = false;
    std::string  who, whom, icon;
    std::wstring weapon;
};
std::deque<ToldKill> s_kills;
double               s_killClock = 0.0;         // the time of the HUD when it was last read
double               s_killAt = -100.0;         // his last one
int                  s_killsMade = 0, s_killsSaid = 0;      // of him since he came in; how many of them the event has told
std::string          s_killName;

struct Told                                     // what the server has said before, of his side: it goes on when he is dead
{
    bool     known = false, satellite = true, drone = true, guns = true, jammed = false;
    unsigned order = 0;
    int      vision = 0;
} s_told;

const float* floatNamed(const char* name) { return s_layer ? s_layer->getFloatByName(name) : nullptr; }
bool         is(const char* name)
{
    const bool* const value = s_layer ? s_layer->getBoolByName(name) : nullptr;
    return value && *value;
}
float of(const char* name)
{
    const float* const value = floatNamed(name);
    return value ? *value : 0.0f;
}

double length(const Vec3& v) { return std::sqrt(static_cast<double>(v.x) * v.x + static_cast<double>(v.y) * v.y + static_cast<double>(v.z) * v.z); }

world::IPlayerControlObject* seatOf(world::IObject* object)
{
    for (; object; object = object->getParent())
        if (world::IPlayerControlObject* const seat = static_cast<world::IPlayerControlObject*>(object->queryInterface(world::IID_IPlayerControlObject)))
            return seat;
    return nullptr;
}

// Metres to a place, and in which direction against where he looks: 0 before him, 90 to the right.
void wayTo(const Vec3& there, const Vec3& here, float& distance, float& bearing)
{
    const Vec3 way = { there.x - here.x, there.y - here.y, there.z - here.z };
    distance = static_cast<float>(length(way));
    const double turn = std::atan2(static_cast<double>(way.x), static_cast<double>(way.z)) * 57.29577951308232 - of("PlayerAngle") * 57.29577951308232;
    bearing = static_cast<float>(std::fmod(turn + 540.0, 360.0) - 180.0);
}

// The game puts a space before the name of whoever has no clan.
std::string plainName(const world::IPlayer& player)
{
    const std::string            name = player.getName();
    const std::string::size_type from = name.find_first_not_of(' ');
    return from == std::string::npos ? std::string() : name.substr(from);
}

void readMates(world::IPlayer& self, world::IObject* from)
{
    int count = 0;
    s_new.MatesNear = 0;
    if (self.getSquadId() > 0 && world::playerManager)
        for (world::IPlayer* const one : world::playerManager->getPlayers())
        {
            if (!one || one == &self || one->getTeam() != self.getTeam() || one->getSquadId() != self.getSquadId())
                continue;
            if (count >= kMates)
                break;
            New::Mate& mate = s_new.mate[count++];
            mate.there = true;
            mate.id = one->getId();
            mate.alive = one->getIsAlive();
            mate.down = one->getIsManDown();
            if (mate.kept != plainName(*one))
                mate.kept = plainName(*one);
            mate.name = mate.kept.c_str();
            mate.distance = mate.bearing = mate.health = 0.0f;
            world::IObject* const seat = one->getVehicle();
            world::IObject* const body = mate.alive && seat ? world::getRootParent(seat) : nullptr;
            if (!body || !from)
                continue;
            wayTo(body->getAbsolutePosition(), from->getAbsolutePosition(), mate.distance, mate.bearing);
            if (mate.distance <= 50.0f)
                ++s_new.MatesNear;
            if (world::IObject* const man = one->getDefaultVehicle())
                if (world::IArmorGLComp* const armour = static_cast<world::IArmorGLComp*>(world::object_detail::LayoutAccess::armorComponent(man)))
                    mate.health = armour->getMaxHitPoints() > 0.0f ? (std::max)(0.0f, (std::min)(1.0f, armour->getHitPoints() / armour->getMaxHitPoints())) : 0.0f;
        }
    for (; count < kMates; ++count)
    {
        New::Mate& mate = s_new.mate[count];
        mate.there = mate.alive = mate.down = false;
        mate.distance = mate.bearing = mate.health = 0.0f;
        mate.name = "";
    }
}

// "#PLAYERNAME1# [\xA71Teamkills\xA70] #PLAYERNAME2#": Teamkills, without the marks of its colours, "\xA71" and "\xA7C1001".
std::wstring inBrackets(const std::wstring& text)
{
    const std::size_t from = text.find(L'['), to = from == std::wstring::npos ? from : text.find(L']', from);
    std::wstring      word;
    for (std::size_t i = to == std::wstring::npos ? 0 : from + 1; to != std::wstring::npos && i < to; ++i)
        if (text[i] != 0xA7)
            word += text[i];
        else
            i += i + 1 < to && (text[i + 1] == L'C' || text[i + 1] == L'c') ? 5 : 1;
    return word;
}

std::wstring translated(const std::string& key)
{
    return key.empty() ? std::wstring() : hudManager ? hudManager->getLocalizedString(key) : std::wstring(key.begin(), key.end());
}

// Asked for in each picture: what has been found once is kept as long as this HUD; what has a key of the player in it, as #PIUse#, for a second.
std::map<std::string, std::string> s_spoken, s_keyed;
double                             s_keyedAt = 0.0;
std::string narrowed(const std::wstring& words)
{
    const wchar_t* const at = words.c_str();
    Source               source;
    source.kind = Source::WideText;
    source.at = &at;
    return wordsOf(source);
}

// #PIUse# is the key that the player has for that, as in the texts of the game.
std::string withKeys(std::string text)
{
    for (size_t from = text.find('#'); from != std::string::npos && hudManager; from = text.find('#', from))
    {
        const size_t      to = text.find('#', from + 1);
        const std::string token = to == std::string::npos ? std::string() : text.substr(from, to - from + 1);
        if (token.compare(0, 3, "#PI") != 0 && token.compare(0, 3, "#GI") != 0)
        {
            ++from;
            continue;
        }
        const std::string key = narrowed(hudManager->replaceWideInputKeys(std::wstring(token.begin(), token.end())));
        text.replace(from, token.size(), key);
        from += key.size();
    }
    return text;
}

std::string inHisLanguage(const std::string& name)
{
    for (const auto* const all : { &s_spoken, &s_keyed })
    {
        const auto there = all->find(name);
        if (there != all->end())
            return there->second;
    }
    const std::string found = isTextName(name) ? narrowed(translated(name)) : name;
    const bool        keys = hasKeys(found);
    std::map<std::string, std::string>& all = keys ? s_keyed : s_spoken;
    if (all.size() > 500)                               // a mod that writes numbers into its names
        all.clear();
    return all[name] = keys ? withKeys(found) : found;
}

// What he carries, or what his seat fires: in the order of the keys.
void readWeapons(world::IPlayerControlObject* control)
{
    const std::vector<world::IObject*>* const all = control ? static_cast<const std::vector<world::IObject*>*>(control->getWeapons(0)) : nullptr;
    world::IObject* const held = control ? control->getActiveWeapon(0) : nullptr;
    struct Carried { world::IObject* of; world::IWeaponObject* weapon; int key; };
    std::vector<Carried> carried;                           // the kit has them in the order of its files
    for (size_t i = 0; all && i < all->size(); ++i)
        if (world::IWeaponObject* const weapon = (*all)[i] ? static_cast<world::IWeaponObject*>((*all)[i]->queryInterface(world::IID_IWeaponObject)) : nullptr)
            carried.push_back({ (*all)[i], weapon, weapon->getItemIndex() });
    std::stable_sort(carried.begin(), carried.end(), [](const Carried& a, const Carried& b) { return (a.key > 0 ? a.key : 100) < (b.key > 0 ? b.key : 100); });
    int count = 0;
    for (const Carried& some : carried)
    {
        if (count >= kWeapons)
            break;
        world::IObject* const       one = some.of;
        world::IWeaponObject* const weapon = some.weapon;
        New::Weapon& now = s_new.weapon[count++];
        now.keptKey = some.key > 0 && some.key < 10 ? inHisLanguage("#PIWeaponSelect" + std::to_string(some.key) + "#") : std::string();
        now.key = now.keptKey.c_str();
        if (now.of != one || !now.there)
        {
            now.of = one;
            world::WeaponHudCompTemplate* const hud = static_cast<world::WeaponHudCompTemplate*>(const_cast<world::IObjectTemplate*>(one->getTemplate())->queryComponent(world::IID_IWeaponHudCompTemplate));
            now.keptName = hud ? translated(hud->getHudName()) : std::wstring();
            now.keptIcon = hud ? (hud->getWeaponIcon().empty() ? hud->getSelectIcon() : hud->getWeaponIcon()) : std::string();
            now.name = now.keptName.c_str();
            now.icon = now.keptIcon.c_str();
        }
        now.there = true;
        now.held = one == held;
        now.rounds = weapon->getMagSize() >= 0 ? weapon->getMag0Size() : -1;
        now.magazines = (std::max)(0, weapon->getCurrentNrOfMags() - 1);
    }
    for (; count < kWeapons; ++count)
    {
        s_new.weapon[count].there = s_new.weapon[count].held = false;
        s_new.weapon[count].of = nullptr;
    }
}

// Of one side, within the circle of a flag. Only ever asked about his own.
int menAt(world::IObject& flag, int team)
{
    world::IControlPointTemplate* const made = static_cast<world::IControlPointTemplate*>(flag.getTemplate()->queryInterface(world::IID_IControlPointTemplate));
    const float                         round = made ? made->getRadius() : 0.0f;
    const Vec3&                         at = flag.getAbsolutePosition();
    int                                 out = 0;
    if (world::playerManager)
        for (world::IPlayer* const one : world::playerManager->getPlayers())
            if (world::IObject* const seat = one && one->getTeam() == team && one->getIsAlive() && !one->getIsManDown() ? one->getVehicle() : nullptr)
            {
                const Vec3& there = seat->getAbsolutePosition();
                out += (there.x - at.x) * (there.x - at.x) + (there.y - at.y) * (there.y - at.y) + (there.z - at.z) * (there.z - at.z) <= round * round ? 1 : 0;
            }
    return out;
}

// The flags of the level in its own order, with what everybody sees on the map: where they are and whose.
void readFlags(world::IPlayer* self, world::IObject* from)
{
    static const char* const kLetters[kFlags] = { "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P" };
    const std::map<unsigned int, world::IObject*>* const points = gameLogic ? gameLogic->getControlPointMap() : nullptr;
    world::IObject* const here = s_layer ? s_layer->controlPointHere() : nullptr;
    int count = 0;
    s_new.FlagLetter = "";
    s_new.FlagName = L"";
    s_new.FlagMen = 0;
    s_new.FlagSide = -1;
    if (points && self)
        for (const auto& one : *points)
        {
            world::IControlPoint* const point = one.second ? static_cast<world::IControlPoint*>(one.second->queryInterface(world::IID_IControlPoint)) : nullptr;
            if (!point || count >= kFlags || !point->getShowOnMinimap())
                continue;
            New::Flag& flag = s_new.flag[count++];
            if (flag.of != one.second || !flag.there)
            {
                flag.of = one.second;
                world::IControlPointTemplate* const made = static_cast<world::IControlPointTemplate*>(one.second->getTemplate()->queryInterface(world::IID_IControlPointTemplate));
                flag.kept = made ? translated(made->getControlPointName()) : std::wstring();
                flag.name = flag.kept.c_str();
            }
            flag.there = true;
            flag.here = one.second == here;
            flag.letter = kLetters[count - 1];
            const int team = point->getTeam();
            flag.side = team != 1 && team != 2 ? 0 : team == self->getTeam() ? 1 : 2;
            if (flag.here)
            {
                s_new.FlagLetter = flag.letter;
                s_new.FlagName = flag.name;
                s_new.FlagMen = menAt(*one.second, self->getTeam());
                s_new.FlagSide = flag.side;
            }
            if (from)
                wayTo(one.second->getAbsolutePosition(), from->getAbsolutePosition(), flag.distance, flag.bearing);
        }
    for (; count < kFlags; ++count)
    {
        s_new.flag[count].there = s_new.flag[count].here = false;
        s_new.flag[count].of = nullptr;
    }
}

// Each keeps its place in the list for as long as it is seen: what stands on it does not jump.
void readContacts(world::IObject* from)
{
    const world::radar::Display& shown = world::radar::display();
    static std::vector<world::radar::Mark> s_marks;
    const int slot = shown.select("auto");
    if (slot >= 0 && from)
        shown.subset(slot, false, "all", s_marks);
    else
        s_marks.clear();
    for (New::Contact& one : s_new.contact)
        one.there = one.there && std::any_of(s_marks.begin(), s_marks.end(), [&](const world::radar::Mark& mark) { return mark.key == one.key; });
    for (const world::radar::Mark& mark : s_marks)
    {
        New::Contact* to = nullptr;
        for (New::Contact& one : s_new.contact)
            if (one.there && one.key == mark.key)
                to = &one;
        for (New::Contact& one : s_new.contact)
            if (!to && !one.there)
                to = &one;
        if (!to)
            continue;
        to->there = true;
        to->key = mark.key;
        to->kind = static_cast<int>(mark.kind);
        to->age = static_cast<float>((std::max)(0.0, shown.now - mark.measured));
        to->at = Vec3{ mark.pos.x, mark.pos.y, mark.pos.z };
        wayTo(to->at, from->getAbsolutePosition(), to->distance, to->bearing);
    }
    s_new.ContactCount = static_cast<int>(s_marks.size());
}

void readKills(double now, int team)
{
    s_killClock = now;
    while (!s_kills.empty() && now - s_kills.back().at > 30.0)      // after that nobody shows it any more; before the words are read, which are its own
        s_kills.pop_back();
    for (int i = 0; i < kKills; ++i)
    {
        New::Kill& kill = s_new.kill[i];
        kill = New::Kill();
        if (i >= static_cast<int>(s_kills.size()))
            continue;
        const ToldKill& one = s_kills[static_cast<size_t>(i)];      // a deque: the words of one stay where they are while others come in at its front
        kill.there = true;
        kill.age = static_cast<float>((std::max)(0.0, now - one.at));
        kill.whoFriend = team > 0 && one.whoTeam == team;
        kill.whomFriend = team > 0 && one.whomTeam == team;
        kill.mine = one.mine;
        kill.me = one.me;
        kill.vehicle = one.vehicle;
        kill.who = one.who.c_str();
        kill.whom = one.whom.c_str();
        kill.icon = one.icon.c_str();
        kill.weapon = one.weapon.c_str();
    }
    s_new.KillsMade = s_killsMade;
    const combat::Fell& fell = combat::fell();              // it comes a little before or after the news of the death
    s_new.KillHead = s_killsMade > 0 && fell.head && std::fabs((combat::now() - fell.at) - (now - s_killAt)) < 1.0;
    s_new.KillName = s_killName.c_str();
}

void readMarks(world::IObject* from)
{
    const squads::Lead lead = squads::lead();
    s_new.MarkCount = 0;
    for (int i = 0; i < kMarks; ++i)
    {
        New::Mark&  mark = s_new.mark[i];
        const bool  there = i < static_cast<int>(lead.seen.size()) && lead.seen[static_cast<size_t>(i)].age < lead.marks;
        mark.there = there;
        if (!there)
        {
            mark.name = "";
            mark.id = 0;
            continue;
        }
        const squads::Mark& one = lead.seen[static_cast<size_t>(i)];
        ++s_new.MarkCount;
        mark.kind = one.kind;
        mark.id = one.id;
        mark.age = one.age;
        mark.at = Vec3{ one.x, one.y, one.z };
        world::IPlayer* const who = world::playerManager ? world::playerManager->getPlayerFromId(one.player) : nullptr;
        const std::string     name = who ? who->getName() : std::string();
        if (mark.kept != name)
            mark.kept = name;
        mark.name = mark.kept.c_str();
        if (from)
            wayTo(mark.at, from->getAbsolutePosition(), mark.distance, mark.bearing);
    }
}

// How his vehicle lies, where it goes and where the gun of his seat points; and the missile that follows it.
void readAttitude(world::IObject* root, world::IObject* seat, const Vec3& speed)
{
    s_new.nose = s_new.way = s_new.gun = Vec3{ 0.0f, 0.0f, 0.0f };
    s_new.VehicleHeading = s_new.VehiclePitch = s_new.VehicleRoll = s_new.GunHeading = 0.0f;
    if (root)
    {
        const Mat4& lies = root->getAbsoluteTransformation();
        s_new.nose = Vec3{ lies.m[8], lies.m[9], lies.m[10] };
        const double heading = std::atan2(static_cast<double>(lies.m[8]), static_cast<double>(lies.m[10])) * 57.29577951308232;
        s_new.VehicleHeading = static_cast<float>(std::fmod(heading + 360.0, 360.0));
        s_new.VehiclePitch = static_cast<float>(std::asin((std::max)(-1.0, (std::min)(1.0, static_cast<double>(lies.m[9])))) * 57.29577951308232);
        s_new.VehicleRoll = static_cast<float>(std::atan2(-static_cast<double>(lies.m[1]), static_cast<double>(lies.m[5])) * 57.29577951308232);
        const double fast = length(speed);
        if (fast > 2.0)
            s_new.way = Vec3{ static_cast<float>(speed.x / fast), static_cast<float>(speed.y / fast), static_cast<float>(speed.z / fast) };
        world::IPlayerControlObject* const control = seatOf(seat);
        if (world::IObject* const gun = control ? control->getActiveWeapon(0) : nullptr)
        {
            const Mat4& aims = gun->getAbsoluteTransformation();
            s_new.gun = Vec3{ aims.m[8], aims.m[9], aims.m[10] };
            const double turned = std::atan2(static_cast<double>(aims.m[8]), static_cast<double>(aims.m[10])) * 57.29577951308232 - heading;
            s_new.GunHeading = static_cast<float>(std::fmod(turned + 900.0, 360.0) - 180.0);
        }
    }
    const combat::Missile missile = root ? combat::missile() : combat::Missile();
    s_new.MissileComing = missile.there;
    s_new.MissileDistance = s_new.MissileBearing = s_new.MissileNear = s_new.MissileSeconds = 0.0f;
    if (!missile.there)
        return;
    s_new.missile = Vec3{ missile.x, missile.y, missile.z };
    const Vec3 at = root->getAbsolutePosition();
    wayTo(s_new.missile, at, s_new.MissileDistance, s_new.MissileBearing);
    s_new.MissileNear = (std::max)(0.0f, (std::min)(1.0f, 1.0f - s_new.MissileDistance / 1500.0f));
    const double far = (std::max)(1.0f, s_new.MissileDistance);
    const double closes = ((missile.vx - speed.x) * (at.x - missile.x) + (missile.vy - speed.y) * (at.y - missile.y) + (missile.vz - speed.z) * (at.z - missile.z)) / far;
    s_new.MissileSeconds = static_cast<float>(closes > 1.0 ? (std::min)(99.0, far / closes) : 99.0);
}

void readSeats(world::IPlayer& self, world::IPlayerControlObject* root)
{
    int count = 0;
    s_new.VehicleSeat = s_new.VehicleSeats = s_new.VehicleCrew = 0;
    if (root && root->getPcos())
        for (const auto& one : *root->getPcos())
        {
            if (!one.second)
                continue;
            world::IPlayer* const who = one.second->getOccupingPlayer();
            ++s_new.VehicleSeats;
            s_new.VehicleCrew += who ? 1 : 0;
            if (who == &self)
                s_new.VehicleSeat = s_new.VehicleSeats;
            if (count >= kSeats)
                continue;
            New::Seat& seat = s_new.seat[count++];
            seat.there = true;
            seat.taken = who != nullptr;
            seat.mine = who == &self;
            // Whoever sits in his vehicle is of his side; and if not, his name is nobody's business.
            const std::string name = who && who->getTeam() == self.getTeam() ? plainName(*who) : std::string();
            if (seat.kept != name)
                seat.kept = name;
            seat.name = seat.kept.c_str();
        }
    for (; count < kSeats; ++count)
    {
        New::Seat& seat = s_new.seat[count];
        seat.there = seat.taken = seat.mine = false;
        seat.name = "";
    }
}

// The vehicle that he could take. He has to be on foot and to look through his own eyes.
void readRide(world::IPlayer* onFoot, double now)
{
    const Ride& ride = rideOf(onFoot, now);
    s_new.RideShow = ride.there;
    s_new.RideReady = ride.ready;
    s_new.RideFree = ride.free;
    s_new.RideDistance = ride.distance;
    if (s_new.keptRideKey != ride.name)
    {
        s_new.keptRideKey = ride.name;
        s_new.keptRide = translated(ride.name);
        s_new.RideName = s_new.keptRide.c_str();
    }
    float x = 0.0f, y = 0.0f;
    if (!ride.there || !rideAt(x, y, s_new.RideWidth, s_new.RideHeight))
        s_new.RideWidth = s_new.RideHeight = 0.0f;
}

} // anonymous namespace

void beginValues(HudInformationLayer& layer)
{
    if (s_layer == &layer)
        return;
    s_layer = &layer;
    readWith(&inHisLanguage);
    const auto put = [&](const std::string& name, const std::string& about) { s_about[name] = about; };
    const auto one = [&](const std::string& name, bool* at, const std::string& about) { layer.registerBool(name, at); put(name, about); };
    const auto two = [&](const std::string& name, int* at, const std::string& about) { layer.registerInt(name, at); put(name, about); };
    const auto three = [&](const std::string& name, float* at, const std::string& about) { layer.registerFloat(name, at); put(name, about); };
    const auto four = [&](const std::string& name, const char** at, const std::string& about) { layer.registerString(name, at); put(name, about); };
    const auto five = [&](const std::string& name, const wchar_t** at, const std::string& about) { layer.registerWideString(name, at); put(name, about); };
    struct Any
    {
        decltype(one)& a;
        decltype(two)& b;
        decltype(three)& c;
        void operator()(const char* name, bool* at, const char* about) const { a(name, at, about); }
        void operator()(const char* name, int* at, const char* about) const { b(name, at, about); }
        void operator()(const char* name, float* at, const char* about) const { c(name, at, about); }
    } any = { one, two, three };
#define BF2_HUD_ONE(type, name, about) any(#name, &s_new.name, about);
    BF2_HUD_NEW(BF2_HUD_ONE)
#undef BF2_HUD_ONE
    four("AlertText", &s_new.AlertText, "its words");
    four("ScreenCamera", &s_new.ScreenCamera, "the camera that the screen before him shows");
    four("WatchedName", &s_new.WatchedName, "the name of the one through whose eyes he looks");
    four("KillName", &s_new.KillName, "whom he has killed last");
    four("FlagLetter", &s_new.FlagLetter, "the letter of the flag where he stands; nothing elsewhere");
    five("FlagName", &s_new.FlagName, "its name");
    five("RideName", &s_new.RideName, "the name of the vehicle that he can take");
    four("Language", &s_new.Language, "the language of the player in small letters, english or french for example: for words that a HUD has itself");
    for (int i = 0; i < kMates; ++i)
    {
        const std::string name = "Mate" + std::to_string(i + 1);
        New::Mate&        mate = s_new.mate[i];
        one(name + "Show", &mate.there, "there is a man number " + std::to_string(i + 1) + " in his squad besides him");
        one(name + "Alive", &mate.alive, "he is in the game");
        one(name + "Down", &mate.down, "he lies there and can be helped");
        three(name + "Distance", &mate.distance, "metres to him");
        three(name + "Bearing", &mate.bearing, "degrees to him: 0 before you, 90 to the right");
        three(name + "Health", &mate.health, "0 to 1");
        four(name + "Name", &mate.name, "his name");
    }
    for (int i = 0; i < kSeats; ++i)
    {
        const std::string name = "Seat" + std::to_string(i + 1);
        New::Seat&        seat = s_new.seat[i];
        one(name + "Show", &seat.there, "his vehicle has a seat number " + std::to_string(i + 1));
        one(name + "Taken", &seat.taken, "somebody sits there");
        one(name + "Mine", &seat.mine, "it is he himself");
        four(name + "Name", &seat.name, "who sits there");
    }
    for (int i = 0; i < kWeapons; ++i)
    {
        const std::string name = "Weapon" + std::to_string(i + 1);
        New::Weapon&      weapon = s_new.weapon[i];
        one(name + "Show", &weapon.there, "he has a weapon number " + std::to_string(i + 1) + ", or his seat");
        one(name + "Held", &weapon.held, "it is the one in his hands");
        two(name + "Rounds", &weapon.rounds, "rounds in its magazine; -1: it has none");
        two(name + "Magazines", &weapon.magazines, "magazines besides that one");
        five(name + "Name", &weapon.name, "its name");
        four(name + "Icon", &weapon.icon, "the file of its picture");
        four(name + "Key", &weapon.key, "the key of the player that takes it");
    }
    for (int i = 0; i < kContacts; ++i)
    {
        const std::string name = "Contact" + std::to_string(i + 1);
        New::Contact&     contact = s_new.contact[i];
        one(name + "Show", &contact.there, "the radar of his vehicle has a contact number " + std::to_string(i + 1));
        two(name + "Kind", &contact.kind, "what it is, as RadarTargetClass");
        three(name + "Distance", &contact.distance, "metres to where it was measured");
        three(name + "Bearing", &contact.bearing, "degrees to there: 0 before him, 90 to the right");
        three(name + "Age", &contact.age, "seconds since it was measured");
    }
    for (int i = 0; i < kMarks; ++i)
    {
        const std::string name = "Mark" + std::to_string(i + 1);
        New::Mark&        mark = s_new.mark[i];
        one(name + "Show", &mark.there, "a mate points at something, number " + std::to_string(i + 1));
        two(name + "Kind", &mark.kind, "0 look there, 1 danger");
        three(name + "Distance", &mark.distance, "metres to it");
        three(name + "Bearing", &mark.bearing, "degrees to it: 0 before him, 90 to the right");
        three(name + "Age", &mark.age, "seconds that it is there");
        four(name + "Name", &mark.name, "who points at it");
    }
    for (int i = 0; i < kVisions; ++i)
    {
        const std::string name = "Vision" + std::to_string(i + 1);
        New::Vision&      vision = s_new.vision[i];
        one(name + "Show", &vision.there, "there is a way to see of that number " + std::to_string(i + 1));
        two(name + "Kind", &vision.kind, "0 as ever, 1 night, 2 thermal, 3 thermal with warm black, 4 both");
        one(name + "On", &vision.on, "he sees by it");
        one(name + "Pointed", &vision.pointed, "he points at it on the wheel");
        four(name + "Key", &vision.key, "the key that the player has chosen for it, or nothing");
    }
    for (int i = 0; i < kKills; ++i)
    {
        const std::string name = "Kill" + std::to_string(i + 1);
        New::Kill&        kill = s_new.kill[i];
        one(name + "Show", &kill.there, "somebody was killed; 1 is the last one");
        four(name + "Who", &kill.who, "who has done it; nothing for the guns of a commander");
        four(name + "Whom", &kill.whom, "who was killed");
        one(name + "WhoFriend", &kill.whoFriend, "the one who has done it is of his side");
        one(name + "WhomFriend", &kill.whomFriend, "who was killed is of his side");
        one(name + "Mine", &kill.mine, "he himself has done it");
        one(name + "Me", &kill.me, "he himself was killed");
        five(name + "Weapon", &kill.weapon, "with what");
        four(name + "Icon", &kill.icon, "the file of its picture");
        one(name + "Vehicle", &kill.vehicle, "that is the small mark of a vehicle, as high as it is wide");
        three(name + "Age", &kill.age, "seconds since then");
    }
    for (int i = 0; i < kFlags; ++i)
    {
        const std::string name = "Flag" + std::to_string(i + 1);
        New::Flag&        flag = s_new.flag[i];
        one(name + "Show", &flag.there, "the level has a flag number " + std::to_string(i + 1));
        two(name + "Side", &flag.side, "0 nobody's, 1 his side's, 2 the other's");
        three(name + "Distance", &flag.distance, "metres to it");
        three(name + "Bearing", &flag.bearing, "degrees to it: 0 before you, 90 to the right");
        five(name + "Name", &flag.name, "its name");
        four(name + "Letter", &flag.letter, "A, B, C, in the order of the level");
        one(name + "Here", &flag.here, "he stands at it");
    }
}

void showPage(int page) { s_new.HudPage = page; }

void showAlert(bool there, const std::string& words, int gravity, int colour, int count)
{
    s_new.AlertShow = there;
    s_new.AlertGravity = gravity;
    s_new.AlertColor = colour;
    s_new.AlertCount = count;
    if (s_new.keptAlert != words)
        s_new.keptAlert = words;
    s_new.AlertText = s_new.keptAlert.c_str();
}

bool placeSaid(char what, int index, const Vec3& eye, const Vec3& ahead, Vec3& out)
{
    const auto towards = [&](const Vec3& way) {
        out = Vec3{ eye.x + way.x * 2000.0f, eye.y + way.y * 2000.0f, eye.z + way.z * 2000.0f };
        return way.x != 0.0f || way.y != 0.0f || way.z != 0.0f;
    };
    switch (what)
    {
    case 'c': return index >= 0 && index < kContacts && s_new.contact[index].there && (out = s_new.contact[index].at, true);
    case 'm': return index >= 0 && index < kMarks && s_new.mark[index].there && (out = s_new.mark[index].at, true);
    case 'r': return s_new.MissileComing && (out = s_new.missile, true);
    case 'n': return towards(s_new.nose);
    case 'w': return towards(s_new.way);
    case 'g': return towards(s_new.gun);
    case 'h':
    {
        const float flat = std::sqrt(ahead.x * ahead.x + ahead.z * ahead.z);
        return flat > 0.01f && towards(Vec3{ ahead.x / flat, 0.0f, ahead.z / flat });
    }
    default: return false;
    }
}

bool hasWheel() { return s_wheel; }

bool isNewValue(const void* at) { return at >= static_cast<const void*>(&s_new) && at < static_cast<const void*>(&s_new + 1); }

static void forgetKills();

void endValues()
{
    s_layer = nullptr;
    readWith(nullptr);
    s_spoken.clear();
    s_keyed.clear();
    forgetKills();
    forgetRide();
    s_new.keptRideKey.clear();
    s_new.keptRide.clear();
    s_new.RideName = L"";
    s_wheel = false;
    for (const auto& one : s_held)
        if (one.second->ours)
            one.second->at() = "";
    s_own.clear();
    s_held.clear();
    s_about.clear();
    s_last = Last();
    s_told = Told();
}

world::IObject* flagAt(int index) { return index >= 0 && index < kFlags && s_new.flag[index].there ? s_new.flag[index].of : nullptr; }

world::IPlayer* mateAt(int index)
{
    return index >= 0 && index < kMates && s_new.mate[index].there && world::playerManager ? world::playerManager->getPlayerFromId(s_new.mate[index].id) : nullptr;
}

world::IObject* heldWeapon(world::IPlayer* self)
{
    world::IPlayerControlObject* const control = self && self->getIsAlive() ? seatOf(self->getVehicle()) : nullptr;
    return control ? control->getActiveWeapon(0) : nullptr;
}

static void forgetKills()
{
    for (New::Kill& one : s_new.kill)
        one = New::Kill();
    s_kills.clear();
    s_killsMade = s_killsSaid = 0;
    s_killName.clear();
    s_new.KillName = "";
}

void killTold(world::IPlayer* killer, world::IPlayer& victim, const std::string& weapon, const std::string& picture, bool vehicle)
{
    if (!s_layer)
        return;
    world::IPlayer* const own = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
    ToldKill              one;
    one.at = s_killClock;
    one.whom = plainName(victim);
    one.whomTeam = victim.getTeam();
    one.me = own == &victim;
    one.weapon = translated(weapon);
    if (one.weapon.empty() && killer && killer != &victim)      // the game says in its place what happened: "Killed", "Teamkills"
        one.weapon = inBrackets(translated(killer->getTeam() == victim.getTeam() ? "HUD_HUD_KILLEDBY_TEAMKILLS" : "HUD_HUD_KILLEDBY_KILLED"));
    one.icon = picture;
    one.vehicle = vehicle;
    if (killer && killer != &victim)
    {
        one.who = plainName(*killer);
        one.whoTeam = killer->getTeam();
        one.mine = own == killer;
        if (one.mine && one.whoTeam != one.whomTeam)
        {
            ++s_killsMade;
            s_killAt = s_killClock;
            s_killName = one.whom;
            s_new.KillName = s_killName.c_str();
        }
    }
    s_kills.push_front(one);
    if (s_kills.size() > 40)
        s_kills.pop_back();
}

void forgetValues()
{
    forgetKills();
    s_last = Last();
    s_told = Told();
    for (const std::unique_ptr<Own>& own : s_own)
    {
        if (own->from)
            own->from->forget();
        if (own->fromWords)
            own->fromWords->forget();
    }
}

static int newestMark()
{
    int out = 0;
    for (const New::Mark& mark : s_new.mark)
        out = (std::max)(out, mark.there ? mark.id : 0);
    return out;
}

// Through whose eyes the player of this computer looks: a mate while he is dead, the man of a recorded match. Null: his own.
world::IPlayer* watched(world::IPlayer* self)
{
    if (!world::playerManager)
        return nullptr;
    const int       mate = spawncamera::mate();
    world::IPlayer* other = mate >= 0 ? world::playerManager->getPlayerFromId(mate) : nullptr;
    if (!other && game)
    {
        IGameClient* const client = static_cast<IGameClient*>(game->queryInterface(IID_IGameClient));
        const int          shown = client && !client->demoIsFreeFlying() ? client->demoGetCurrentPlayerId() : -1;
        other = shown >= 0 ? world::playerManager->getPlayerFromId(shown) : nullptr;
    }
    return other && other != self && other->getIsAlive() ? other : nullptr;
}

void readLight(double now)
{
    static double s_read = -1.0;
    if (s_read >= 0.0 && now >= s_read && now - s_read < 0.5)
        return;
    s_read = now;
    geom::LightManager* const lights = classManager ? geom::asLightManager(classManager->getSingleton(std::string("LightManager"))) : nullptr;
    const auto of = [](const Vec3& colour) { return 0.30f * colour.x + 0.59f * colour.y + 0.11f * colour.z; };
    if (lights)
        s_new.SkyLight = (std::max)(0.0f, (std::min)(1.0f, 0.65f * of(lights->getSunColor()) + 0.55f * of(lights->getSkyColor())));
}

// That of our pages when he has chosen one for them, else that of the game.
void readLanguage(double now)
{
    static double s_read = -1.0;
    if (s_read >= 0.0 && now >= s_read && now - s_read < 2.0)
        return;
    s_read = now;
    static const int s_setting = graphics::settingNamed("page.language");
    std::string      language = s_setting < 0 ? std::string("game") : graphics::value(s_setting);
    if (language == "game" || language.empty())
        language = hfe::settings ? hfe::settings->stringGet("GSLanguage", "English") : std::string("English");
    for (char& letter : language)
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    if (language != s_new.keptLanguage)
        s_new.keptLanguage = language;
    s_new.Language = s_new.keptLanguage.c_str();
}

void readValues(float delta, const Clock& clock, Events& events)
{
    if (!s_layer)
        return;
    const auto raise = [&](const char* name) { events.raise(name, clock.now); };
    {
        world::IPlayer* const own = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
        readKills(clock.now, own ? own->getTeam() : 0);
        if (s_killsMade > s_killsSaid)
            raise("KillMade");
        s_killsSaid = s_killsMade;
    }
    s_new.QuestionShow = false;
    const bool elsewhere = ownWheel().lists && ownWheel().lists();          // hud.radioList shows them
    if (HudQuestionManager* const questions = hudManager && !elsewhere ? hudManager->getQuestionManager() : nullptr)
        for (int i = 0; i < 6; ++i)
            s_new.QuestionShow = s_new.QuestionShow || !questions->questions(i).empty();
    if (delta > 0.0f)
        s_new.FramesPerSecond += (1.0f / delta - s_new.FramesPerSecond) * (std::min)(1.0f, delta * 4.0f);
    world::IPlayer*       self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
    world::IPlayer* const other = watched(self);
    s_new.Watching = other != nullptr;
    if (other && s_new.keptWatched != other->getName())
        s_new.keptWatched = other->getName();
    s_new.WatchedName = other ? s_new.keptWatched.c_str() : "";
    if (other)
        self = other;
    readLight(clock.now);
    readLanguage(clock.now);
    const int status = gameLogic ? gameLogic->getGameStatus() : -1;
    if (s_last.status != status)
    {
        if (status == 1 && s_last.status >= 0)
            raise("RoundBegan");
        else if (status == 2)
            raise("RoundEnded");
        s_last.status = status;
    }
    s_new.Time = static_cast<float>(clock.now);
    s_new.MapJammed = command::state().jam.map;
    s_new.LockJammed = command::state().jam.lock;
    s_new.GunTurning = gunturn::turns();
    s_new.CameraJammed = command::state().jam.camera;
    {
        const command::State& told = command::state();
        const bool            jammed = told.jam.map || told.jam.lock || told.jam.camera;
        const vision::Seen& sees = vision::seen();
        s_new.VisionShow = sees.has;
        s_new.VisionMode = sees.kind;
        s_new.VisionBattery = sees.battery;
        s_new.VisionRange = sees.range;
        s_new.VisionCount = static_cast<int>(sees.ways.size());
        s_new.VisionWheel = sees.wheel;
        s_new.VisionPointed = sees.pointed + 1;
        for (int i = 0; i < kVisions; ++i)
        {
            New::Vision& one = s_new.vision[i];
            one.there = i < s_new.VisionCount;
            const vision::Seen::Way* const way = one.there ? &sees.ways[static_cast<std::size_t>(i)] : nullptr;
            one.kind = way ? way->kind : 0;
            one.on = way && way->on;
            one.pointed = way && sees.pointed == i;
            one.key = way ? way->key.c_str() : "";
        }
        if (s_told.known && s_told.vision != s_new.VisionMode)
            raise("VisionChanged");
        cameras::Front front;
        s_new.ScreenShow = cameras::front(front);
        s_new.ScreenSignal = 100.0f * front.strength;
        s_new.ScreenNumber = front.number;
        s_new.ScreenCount = front.count;
        if (s_new.keptCamera != front.camera)
            s_new.keptCamera = front.camera;
        s_new.ScreenCamera = s_new.keptCamera.c_str();
        s_new.SatelliteLink = static_cast<float>(command::serves(told, command::PostSatellite));
        s_new.DroneLink = static_cast<float>(command::serves(told, command::PostUav));
        s_new.GunsLink = static_cast<float>(command::serves(told, command::PostGuns));
        s_new.JamLevel += ((jammed ? 100.0f : 0.0f) - s_new.JamLevel) * (std::min)(1.0f, delta * 6.0f);
        if (std::fabs(s_new.JamLevel - (jammed ? 100.0f : 0.0f)) < 0.5f)
            s_new.JamLevel = jammed ? 100.0f : 0.0f;
        s_new.RadioLink = 100.0f - s_new.JamLevel;
        Told now;
        now.known = true;
        now.satellite = s_new.SatelliteLink > 0.0f;
        now.drone = s_new.DroneLink > 0.0f;
        now.guns = s_new.GunsLink > 0.0f;
        now.jammed = jammed;
        now.order = orderNow();
        now.vision = s_new.VisionMode;
        if (s_told.known)
        {
            const auto turned = [&](bool was, bool is, const char* yes, const char* no) { if (was != is) raise(is ? yes : no); };
            turned(s_told.satellite, now.satellite, "SatelliteBack", "SatelliteLost");
            turned(s_told.drone, now.drone, "DroneBack", "DroneLost");
            turned(s_told.guns, now.guns, "GunsBack", "GunsLost");
            turned(s_told.jammed, now.jammed, "JamBegan", "JamEnded");
            if (now.order && now.order != s_told.order)
                raise("OrderGot");
        }
        s_told = now;
    }
    s_new.TimeLeft = gameLogic ? (std::max)(0.0f, gameLogic->getTimeToNextStateChange()) : 0.0f;
    if (!self)
        return;

    const bool alive = self->getIsAlive();
    s_new.PlayerAlive = alive;
    s_new.PlayerDown = self->getIsManDown();
    s_new.SpawnTime = alive ? 0.0f : (std::max)(0.0f, self->getTimeToSpawn());
    if (clock.now - s_keyedAt > 1.0 || clock.now < s_keyedAt)       // he can have changed them
    {
        s_keyed.clear();
        s_keyedAt = clock.now;
    }
    s_new.PlayerPing = static_cast<int>(self->getPing());
    const world::PlayerScoreData* const points = self->getScoreData();
    s_new.ScoreNow = points ? points->m_score : 0;
    s_new.WorldSignsShow = SingletonServer::m_iNametagManager && SingletonServer::m_iNametagManager->get3dMapOn();
    if (world::scoreManager)
    {
        world::IScoreManager* const scores = static_cast<world::IScoreManager*>(world::scoreManager);
        const int team = self->getTeam();
        if (team == 1 || team == 2)
        {
            s_new.FriendlyTickets = scores->getTeamScore(team)->m_tickets;
            s_new.EnemyTickets = scores->getTeamScore(3 - team)->m_tickets;
        }
    }

    world::IObject* const seat = self->getVehicle();
    world::IObject* const man = self->getDefaultVehicle();
    world::IObject* const root = seat ? world::getRootParent(seat) : nullptr;
    const bool            rides = alive && root && root != man;
    s_new.InVehicle = rides;
    world::ISoldier* const soldier = man ? static_cast<world::ISoldier*>(man->queryInterface(world::IID_ISoldier)) : nullptr;
    s_new.PlayerStance = soldier ? (std::max)(0, (std::min)(2, static_cast<int>(soldier->getPose()))) : 0;
    s_new.PlayerOnLadder = alive && soldier && soldier->getLadderId() != 0;
    const world::Soldier* const body = alive && soldier ? static_cast<const world::Soldier*>(man) : nullptr;
    s_new.PlayerSprinting = body && !rides && body->getIsSprinting();
    s_new.PlayerSwimming = body && !rides && body->getIsSwimming();
    s_new.PlayerSpeed = s_new.VehicleSpeed = s_new.VehicleClimb = s_new.PlayerClimb = 0.0f;
    if (alive && root)
    {
        world::IPhysicsNode* const moves = static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(root));
        const Vec3 speed = moves ? moves->getPositionalSpeed() : Vec3{ 0.0f, 0.0f, 0.0f };
        // On foot the way over the ground: standing still, the pull of the earth is in it too.
        s_new.PlayerSpeed = static_cast<float>(rides ? length(speed) : std::sqrt(static_cast<double>(speed.x) * speed.x + static_cast<double>(speed.z) * speed.z));
        s_new.PlayerAltitude = root->getAbsolutePosition().y;
        s_new.PlayerClimb = speed.y;
        if (rides)
        {
            s_new.VehicleSpeed = s_new.PlayerSpeed;
            s_new.VehicleClimb = speed.y;
            s_new.VehicleAltitude = s_new.PlayerAltitude;
        }
    }
    {
        world::IPhysicsNode* const moves = rides ? static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(root)) : nullptr;
        const bool                 followed = s_new.MissileComing;
        const int                  newest = s_new.mark[0].id > 0 || s_new.MarkCount ? newestMark() : 0;
        readAttitude(rides ? root : nullptr, seat, moves ? moves->getPositionalSpeed() : Vec3{ 0.0f, 0.0f, 0.0f });
        const float* const sight = viewnow::sight().camera.m;
        const double       ahead = static_cast<double>(sight[8]) * s_new.nose.x + static_cast<double>(sight[9]) * s_new.nose.y + static_cast<double>(sight[10]) * s_new.nose.z;
        s_new.LookAway = rides && viewnow::sight().known ? static_cast<float>(std::acos((std::max)(-1.0, (std::min)(1.0, ahead))) * 57.29577951308232) : 0.0f;
        readContacts(rides ? root : nullptr);
        readMarks(root ? root : man);
        if (s_new.MissileComing != followed)
            raise(s_new.MissileComing ? "MissileBegan" : "MissileGone");
        if (newestMark() > newest)
            raise("MarkSet");
    }
    readSeats(*self, rides ? seatOf(root) : nullptr);
    readMates(*self, root);
    readFlags(self, root);
    readRide(alive && !rides && self == world::playerManager->getLocalHumanPlayer() ? self : nullptr, clock.now);
    readWeapons(alive ? seatOf(seat) : nullptr);

    // the weapon
    world::IObject* const              held = heldWeapon(self);
    world::IWeaponObject* const        weapon = held ? static_cast<world::IWeaponObject*>(held->queryInterface(world::IID_IWeaponObject)) : nullptr;
    s_new.WeaponRounds = weapon && weapon->getMagSize() >= 0 ? weapon->getMag0Size() : -1;
    s_new.WeaponMagazine = weapon ? (std::max)(0, weapon->getMagSize()) : 0;
    s_new.WeaponMagazines = weapon ? (std::max)(0, weapon->getCurrentNrOfMags() - 1) : 0;
    s_new.WeaponFireRate = weapon ? static_cast<int>(weapon->getFireRate()) : 0;
    s_new.WeaponReloading = weapon && weapon->isReloading();
    s_new.WeaponReloadPart = s_new.WeaponReloading ? (std::max)(0.0f, (std::min)(1.0f, 1.0f - weapon->getTotalReloadTimeLeftInPercent())) : weapon ? 1.0f : 0.0f;
    s_new.WeaponZoomed = weapon && weapon->getZoom() != 0;
    s_new.WeaponDeviation = weapon ? weapon->getDeviation() : 0.0f;
    if (weapon)
    {
        const float least = weapon->getMinDeviation(), most = weapon->getMaxDeviation();
        s_new.WeaponSpread = most > least ? (std::max)(0.0f, (std::min)(1.0f, (s_new.WeaponDeviation - least) / (most - least))) : 0.0f;
    }
    else
        s_new.WeaponSpread = 0.0f;

    // what has happened since the last picture
    const float health = of("PlayerHealth"), armour = of("VehicleArmor"), hit = is("HitIndicatorIconShow") ? of("HitIndicatorIconAlpha") : 0.0f, flags = of("FriendlyCPs");
    const bool  flag = is("CloseToFlag"), supplies = is("CloseToAmmo") || is("CloseToMedic") || is("CloseToRepair"), lock = is("WarningIconShow");
    unsigned    broken = 0;
    for (int i = 0; i < 8; ++i)
        broken |= is(("VehiclePart" + std::to_string(i + 1) + "Broken").c_str()) ? 1u << i : 0u;
    if (s_last.known)
    {
        if (alive && !s_last.alive)
        {
            raise("Spawned");
            s_killsMade = s_killsSaid = 0;
        }
        if (!alive && s_last.alive)
            raise("Died");
        if (alive && s_last.alive)
        {
            if (health < s_last.health - 0.001f)
            {
                s_new.PlayerLost = s_last.health - health;
                raise("Hurt");
            }
            else if (health > s_last.health + 0.001f)
                raise("Healed");
            if (rides != s_last.inVehicle)
                raise(rides ? "VehicleEntered" : "VehicleLeft");
            else if (rides && root == s_last.vehicle)
            {
                if (s_new.VehicleSeat != s_last.seat)
                    raise("SeatChanged");
                if (armour < s_last.armour - 0.001f)
                    raise("VehicleHurt");
                if (broken & ~s_last.broken)
                    raise("PartBroken");
            }
            if (held == s_last.weapon && weapon)
            {
                if (s_new.WeaponRounds >= 0 && s_new.WeaponRounds < s_last.rounds)
                    raise(s_new.WeaponRounds ? "Fired" : "Emptied");
                if (s_new.WeaponReloading && !s_last.reloading)
                    raise("ReloadBegan");
                else if (!s_new.WeaponReloading && s_last.reloading)
                    raise("Reloaded");
                if (s_new.WeaponZoomed != s_last.zoomed)
                    raise(s_new.WeaponZoomed ? "ZoomedIn" : "ZoomedOut");
            }
            else if (held && s_last.weapon)
                raise("WeaponChanged");
            if (lock && !s_last.lock)
                raise("LockWarning");
            if (flag && !s_last.flag)
                raise("FlagNear");
            if (supplies && !s_last.supplies)
                raise("SuppliesNear");
        }
        if (hit > s_last.hit + 0.05f)
            raise("Hit");
        if (s_new.ScoreNow > s_last.score)
        {
            s_new.ScoreGain = s_new.ScoreNow - s_last.score + (clock.now - s_last.scored < 1.0 && clock.now >= s_last.scored ? s_new.ScoreGain : 0);
            s_last.scored = clock.now;
            raise("Scored");
        }
        if (flags > s_last.flags)
            raise("FlagTaken");
        else if (flags < s_last.flags)
            raise("FlagLost");
    }
    s_last.known = true;
    s_last.alive = alive;
    s_last.score = s_new.ScoreNow;
    s_last.health = health;
    s_last.armour = armour;
    s_last.hit = hit;
    s_last.flags = flags;
    s_last.inVehicle = rides;
    s_last.vehicle = root;
    s_last.seat = s_new.VehicleSeat;
    s_last.weapon = held;
    s_last.rounds = s_new.WeaponRounds;
    s_last.reloading = s_new.WeaponReloading;
    s_last.zoomed = s_new.WeaponZoomed;
    s_last.flag = flag;
    s_last.supplies = supplies;
    s_last.lock = lock;
    s_last.broken = broken;
}

bool makeValue(const std::string& name, char type, const std::string& begin)
{
    if (!s_layer)
        return false;
    for (const std::unique_ptr<Own>& own : s_own)
        if (own->name == name)
            return own->type == type;                       // said twice, or the files are read again
    Value there;
    if (valueNamed(name, there))
        return false;
    std::unique_ptr<Own> own(new Own);
    own->name = name;
    own->type = type;
    double value = 0.0;
    number(begin, value);
    own->flag = value != 0.0;
    own->whole = static_cast<int>(value);
    own->number = static_cast<float>(value);
    own->words = type == 's' ? begin : std::string();
    own->text = own->words.c_str();
    switch (type)
    {
    case 'b': s_layer->registerBool(name, &own->flag); break;
    case 'i': s_layer->registerInt(name, &own->whole); break;
    case 's': s_layer->registerString(name, &own->text); break;
    default: s_layer->registerFloat(name, &own->number); break;
    }
    s_own.push_back(std::move(own));
    return true;
}

bool feedValue(const std::string& name, std::unique_ptr<Expression> number, std::unique_ptr<Template> words)
{
    for (const std::unique_ptr<Own>& own : s_own)
        if (own->name == name)
        {
            if ((own->type == 's') != (words != nullptr))
                return false;
            own->from = std::move(number);
            own->fromWords = std::move(words);
            return true;
        }
    return false;
}

void workValues(const Clock& clock)
{
    for (const std::unique_ptr<Own>& own : s_own)
    {
        if (s_held.count(own->name))                        // hudBuilder.hold
            continue;
        if (own->from)
        {
            const double value = own->from->value(clock);
            own->flag = value != 0.0;
            own->whole = static_cast<int>(std::lround((std::max)(-2.0e9, (std::min)(2.0e9, value))));
            own->number = static_cast<float>(value);
        }
        else if (own->fromWords)
        {
            const std::string& now = own->fromWords->words(clock);
            if (now != own->words)
                own->words = now;
            own->text = own->words.c_str();
        }
    }
}

std::vector<Value> values()
{
    std::vector<Value> out;
    if (!s_layer)
        return out;
    for (const auto& one : s_layer->names())
    {
        Value value;
        value.name = one.first;
        if (const void* const at = s_layer->getBoolById(one.second))
            value.type = 'b', value.at = at;
        else if (const void* const whole = s_layer->getIntById(one.second))
            value.type = 'i', value.at = whole;
        else if (const void* const real = s_layer->getFloatById(one.second))
            value.type = 'f', value.at = real;
        else if (const void* const text = s_layer->getStringById(one.second))
            value.type = 's', value.at = text;
        else if (const void* const wide = s_layer->getWideStringById(one.second))
            value.type = 'w', value.at = wide;
        const auto about = s_about.find(value.name);
        if (about != s_about.end())
        {
            value.from = 'n';
            value.about = about->second;
        }
        else if (std::any_of(s_own.begin(), s_own.end(), [&](const std::unique_ptr<Own>& own) { return own->name == value.name; }))
            value.from = 'm';
        out.push_back(value);
    }
    return out;
}

bool valueNamed(const std::string& name, Value& out)
{
    if (!s_layer)
        return false;
    const auto& names = s_layer->names();
    auto        there = names.find(name);
    if (there == names.end())
    {
        const auto low = [](std::string text) { for (char& one : text) one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one; return text; };
        const std::string wanted = low(name);
        for (there = names.begin(); there != names.end() && low(there->first) != wanted; ++there) {}
        if (there == names.end())
            return false;
    }
    s_wheel = s_wheel || there->first == "VisionWheel";
    out.name = there->first;
    const int id = there->second;
    if ((out.at = s_layer->getBoolById(id)) != nullptr)
        out.type = 'b';
    else if ((out.at = s_layer->getIntById(id)) != nullptr)
        out.type = 'i';
    else if ((out.at = s_layer->getFloatById(id)) != nullptr)
        out.type = 'f';
    else if ((out.at = s_layer->getStringById(id)) != nullptr)
        out.type = 's';
    else if ((out.at = s_layer->getWideStringById(id)) != nullptr)
        out.type = 'w';
    return out.at != nullptr;
}

std::string plain(const Value& value)
{
    Source source;
    source.at = value.at;
    switch (value.type)
    {
    case 'b': return *static_cast<const bool*>(value.at) ? "1" : "0";
    case 'i': return std::to_string(*static_cast<const int*>(value.at));
    case 'f': return formatted(*static_cast<const float*>(value.at), 'f', 0, 3, false, false);
    case 's': source.kind = Source::Text; return wordsOf(source);
    default: source.kind = Source::WideText; return wordsOf(source);
    }
}

std::string shown(const Value& value) { return value.type == 's' || value.type == 'w' ? "\"" + plain(value) + "\"" : plain(value); }

bool holdValue(const std::string& name, const std::string& value)
{
    std::unique_ptr<Held> held(new Held);
    if (!valueNamed(name, held->value) || held->value.type == 'w')
        return false;
    if (held->value.type == 's')
    {
        held->words = value;
        held->ours = isNewValue(held->value.at);
        for (const std::unique_ptr<Own>& own : s_own)
            held->ours = held->ours || static_cast<const void*>(&own->text) == held->value.at;
        const auto        old = s_held.find(held->value.name);
        const char* const now = held->at();
        held->before = old != s_held.end() ? old->second->before : now ? now : "";
        held->put(held->words);                             // at once: the words that were held until now go with this
    }
    else if (!number(value, held->number))
        return false;
    const std::string key = held->value.name;
    s_held[key] = std::move(held);
    return true;
}

// A string that nobody holds any longer: the game's is as it was, one of ours is empty until the next picture has it, one of the mod's what the mod has said.
void letGo(const Held& held)
{
    if (held.value.type != 's')
        return;
    if (!held.ours)
        return held.put(held.before);
    held.at() = "";
    for (const std::unique_ptr<Own>& own : s_own)
        if (static_cast<const void*>(&own->text) == held.value.at)
            own->text = own->words.c_str();
}

void releaseValue(const std::string& name)
{
    for (auto one = s_held.begin(); one != s_held.end();)
        if (name.empty() || one->first == name)
        {
            letGo(*one->second);
            one = s_held.erase(one);
        }
        else
            ++one;
}

void applyHeld()
{
    for (const auto& one : s_held)
    {
        const Held& held = *one.second;
        switch (held.value.type)
        {
        case 'b': *const_cast<bool*>(static_cast<const bool*>(held.value.at)) = held.number != 0.0; break;
        case 'i': *const_cast<int*>(static_cast<const int*>(held.value.at)) = static_cast<int>(std::lround(held.number)); break;
        case 'f': *const_cast<float*>(static_cast<const float*>(held.value.at)) = static_cast<float>(held.number); break;
        default: held.put(held.words); break;
        }
    }
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
