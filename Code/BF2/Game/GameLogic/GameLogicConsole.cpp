// One translation unit owns this original console list; registration follows ELF instance addresses.
// Console bindings for authored combat boundaries and their active-area cursor.
// ELF console helpers belong to ModuleGameLogic.cpp; current filename [INFERRED].
// create/active select the area modified by subsequent properties; registration order is retained.
#include "../Command/DropVehicles.h"            // [CHOSEN, not recovered] docs/command-assets.md
#include "../../Core/BuildConfig.h"
#include "../Objects/GameLogicComp/ArmorRegen.h"
#include "BotAutoVoice.h"   // [CHOSEN, not recovered] automatic voices

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Math/Vec3.h"                 // Vec2 and its stream operators
#include "CombatArea.h"
#include "CombatAreaManager.h"
#include "../Objects/IPlayerControlObjectTemplate.h" // VehicleCategory token reader

#include <string>

namespace dice {
namespace hfe {
namespace {

const char* const kCombatAreaConsoleTag = "hfe.gameLogic";

// `CAM_acc_active`. The manager singleton, then its authoring cursor.
// TWO null checks are NOT the same thing: this returns 0 when there is no manager and also when
// the manager has no active area, and the eight property rows below guard on the combined result.
// ELF 0x085258F0, ModuleGameLogic.cpp: the global-keyed anonymous namespace shares gameLogic.
CombatArea* CAM_acc_active()
{
    CombatAreaManager* manager = CombatAreaManager::getInstance();   // ds:0x8AAC96C
    return manager ? manager->m_activeArea : 0;
}

// The four authoring verbs guard on the manager alone (their isObjectActive bodies are a bare
// `MEMORY[0x8AAC96C] != 0`), because `create` is what produces an active area in the first place.
CombatAreaManager* combatAreaManager()
{
    return CombatAreaManager::getInstance();
}

void combatAreaCreate(const std::string& name)        { combatAreaManager()->createCombatArea(name); }
void combatAreaSetActive(const std::string& name)     { combatAreaManager()->setActiveCombatArea(name); }
void combatAreaDeleteActive()                         { combatAreaManager()->deleteActiveCombatArea(); }
std::string combatAreaActiveName()                    { return combatAreaManager()->getActiveCombatAreaName(); }

// `min` and `max` are each ONE console property over TWO adjacent floats, not a stored Vec2:
// the executors do `*(area+4) = v.x; *(area+8) = v.y` and `*(area+12) = v.x; *(area+16) = v.y`.
Vec2 combatAreaGetMin()
{
    CombatArea* a = CAM_acc_active();
    Vec2 v; v.x = a->m_minX; v.y = a->m_minZ; return v;
}
void combatAreaSetMin(const Vec2& v)   { CombatArea* a = CAM_acc_active(); a->m_minX = v.x; a->m_minZ = v.y; }
Vec2 combatAreaGetMax()
{
    CombatArea* a = CAM_acc_active();
    Vec2 v; v.x = a->m_maxX; v.y = a->m_maxZ; return v;
}
void combatAreaSetMax(const Vec2& v)   { CombatArea* a = CAM_acc_active(); a->m_maxX = v.x; a->m_maxZ = v.y; }

// Adding a third point permanently marks the area as a polygon; polygon tests ignore rectangle bounds.
void combatAreaAddAreaPoint(const Vec2& point)
{
    CombatArea* area = CAM_acc_active();
    area->m_points.push_back(point);
    if (area->m_points.size() > 2)
        area->m_isPolygon = 1;
}

// The manager rows. `use` writes the byte at +0x10 directly; the two defaults are written directly
// on the set path but read back through THE getters with a null object, which is the arm of each
// getter that returns exactly that field. Both getters null-guard, so the get path is safe.
void combatAreaManagerSetUse(bool use)                 { combatAreaManager()->m_useCombatAreas = use; }
float combatAreaManagerGetDamage()                     { return combatAreaManager()->getDamage(0); }
void combatAreaManagerSetDamage(float v)               { combatAreaManager()->m_defaultDamage = v; }
float combatAreaManagerGetTimeAllowedOutside()         { return combatAreaManager()->getTimeAllowedOutside(0); }
void combatAreaManagerSetTimeAllowedOutside(float v)   { combatAreaManager()->m_defaultTimeAllowedOutside = v; }
// ELF 0x0854F8C0: the first argument uses the VehicleCategory stream reader.
void combatAreaManagerAddVehicleDamage(world::VehicleCategory category, float damage)  { combatAreaManager()->addVehicleDamage(category, damage); }
// ELF 0x0854FE20: the same category reader, forwarding the grace period.
void combatAreaManagerAddVehicleTimer(world::VehicleCategory category, float seconds)  { combatAreaManager()->addVehicleTimer(category, seconds); }

} // namespace

// `CombatArea` - ConsoleClass294..311, bases ds:0x8ACF580..0x8ACFDC0. Defaults at 0x8529B3F.


// `CombatAreaManager` - ConsoleClass314..318, bases ds:0x8ACFE80..0x8AD0180. Defaults at 0x8528DCB.
// Every row here guards on the manager, never on the cursor.


std::list<ConsoleObject*>& combatAreaConsoleObjects()
{
    return consoleBindingList(kCombatAreaConsoleTag);
}

} // namespace hfe
} // namespace dice


// GameLogic console bindings used by level scripts. The object name is normalized
// to gameLogic by console registration. These helpers share the original list
// with the combat-area and ban-list bindings.
// togglePause uses access level 1; the following setters use access level 2.
#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/SettingsRepostitory.h"   // settings->boolGet("GSIsServer") - the getters' gate
#include "../IGameLogic.h"
#include "GameLogic.h"            // the messages.* bindings reach the concrete class
#include "ModuleGameLogic.h"
#include "ServerGameLogic.h"      // ServerGameLogic::createObject - the gameLogic.createObject receiver
#include <utility>
#include "VoiceMessages.h"
#include "Player.h"
#include "../GameServer/ServerSettings.h"
#include "../Objects/Game/KitTemplate.h"
#include "SquadManager/SquadManager.h"
#include "../../Scene/Object/PlayerManager.h"   // world::playerManager - player.kit's receiver
#include "../Objects/IPlayer.h"                 // world::IPlayer - player.kit's active player
#include "../../Math/Vec3.h"      // Vec4 - the fogStartEndAndBase property's complete type
#include <string>

namespace dice {
namespace hfe {

extern IBase* squadManager;

// ELF 0x08526470, ModuleGameLogic.cpp. Values 7..12 and values outside 0..13 emit nothing.
std::ostream& operator<<(std::ostream& out, KitType type)
{
    switch (static_cast<int>(type))
    {
    case 0: out << "KTSpecops"; break;
    case 1: out << "KTSniper"; break;
    case 2: out << "KTAssault"; break;
    case 3: out << "KTSupport"; break;
    case 4: out << "KTEngineer"; break;
    case 5: out << "KTMedic"; break;
    case 6: out << "KTAT"; break;
    case 13: out << "KTNoKit"; break;
    default: break;
    }
    return out;
}

// ELF 0x085264F0: NoKit's numeric spelling is 7, while its stored value is 13.
std::istream& operator>>(std::istream& in, KitType& type)
{
    std::string token;
    in >> token;
    if (token == "KTSpecops" || token == "Specops" || token == "0")
        type = static_cast<KitType>(0);
    else if (token == "KTSniper" || token == "Sniper" || token == "1")
        type = static_cast<KitType>(1);
    else if (token == "KTAssault" || token == "Assault" || token == "2")
        type = static_cast<KitType>(2);
    else if (token == "KTSupport" || token == "Support" || token == "3")
        type = static_cast<KitType>(3);
    else if (token == "KTEngineer" || token == "Engineer" || token == "4")
        type = static_cast<KitType>(4);
    else if (token == "KTMedic" || token == "Medic" || token == "5")
        type = static_cast<KitType>(5);
    else if (token == "KTAT" || token == "AT" || token == "6")
        type = static_cast<KitType>(6);
    else if (token == "KTNoKit" || token == "NoKit" || token == "7")
        type = static_cast<KitType>(13);
    else
        type = static_cast<KitType>(13);
    return in;
}

// ELF 0x08525DA0, ModuleGameLogic.cpp. Unknown values emit no token.
std::ostream& operator<<(std::ostream& out, world::Medal medal)
{
    switch (static_cast<int>(medal))
    {
    case 0: out << "MKillingSpree"; break;
    case 1: out << "MTankBuster"; break;
    case 2: out << "MTankGunner"; break;
    case 3: out << "MFighterPilot"; break;
    case 4: out << "MFighterStrafing"; break;
    case 5: out << "MFighterBomber"; break;
    case 6: out << "MMedic"; break;
    case 7: out << "MEngineer"; break;
    case 8: out << "MEagleEye"; break;
    case 9: out << "MMachineGunner"; break;
    case 10: out << "MGrenadier"; break;
    case 11: out << "MBuggyStuntman"; break;
    case 12: out << "MHelicopterPilot"; break;
    case 13: out << "MHelicopterGunner"; break;
    case 14: out << "MPurpleHeart"; break;
    case 15: out << "MBazooka"; break;
    case 16: out << "MButcher"; break;
    case 17: out << "MCommanderWinning"; break;
    case 18: out << "MCommanderSurviving"; break;
    case 19: out << "MCommanderKills"; break;
    case 20: out << "MCommanderAssasin"; break;
    case 21: out << "MMiddleEastWins"; break;
    case 22: out << "MAsiaWins"; break;
    case 23: out << "MEuropeWins"; break;
    case 24: out << "MAirService"; break;
    default: break;
    }
    return out;
}

// ELF 0x08525EC0: case-sensitive names, without numeric aliases or a synthetic stream error.
std::istream& operator>>(std::istream& in, world::Medal& medal)
{
    std::string token;
    in >> token;
    if (token == "MKillingSpree" || token == "KillingSpree")
        medal = static_cast<world::Medal>(0);
    else if (token == "MTankBuster" || token == "TankBuster")
        medal = static_cast<world::Medal>(1);
    else if (token == "MTankGunner" || token == "TankGunner")
        medal = static_cast<world::Medal>(2);
    else if (token == "MFighterPilot" || token == "FighterPilot")
        medal = static_cast<world::Medal>(3);
    else if (token == "MFighterStrafing" || token == "FighterStrafing")
        medal = static_cast<world::Medal>(4);
    else if (token == "MFighterBomber" || token == "FighterBomber")
        medal = static_cast<world::Medal>(5);
    else if (token == "MMedic" || token == "Medic")
        medal = static_cast<world::Medal>(6);
    else if (token == "MEngineer" || token == "Engineer")
        medal = static_cast<world::Medal>(7);
    else if (token == "MEagleEye" || token == "EagleEye")
        medal = static_cast<world::Medal>(8);
    else if (token == "MMachineGunner" || token == "MachineGunner")
        medal = static_cast<world::Medal>(9);
    else if (token == "MGrenadier" || token == "Grenadier")
        medal = static_cast<world::Medal>(10);
    else if (token == "MBuggyStuntman" || token == "BuggyStuntman")
        medal = static_cast<world::Medal>(11);
    else if (token == "MHelicopterPilot" || token == "HelicopterPilot")
        medal = static_cast<world::Medal>(12);
    else if (token == "MHelicopterGunner" || token == "HelicopterGunner")
        medal = static_cast<world::Medal>(13);
    else if (token == "MPurpleHeart" || token == "PurpleHeart")
        medal = static_cast<world::Medal>(14);
    else if (token == "MBazooka" || token == "Bazooka")
        medal = static_cast<world::Medal>(15);
    else if (token == "MButcher" || token == "Butcher")
        medal = static_cast<world::Medal>(16);
    else if (token == "MCommanderWinning" || token == "CommanderWinning")
        medal = static_cast<world::Medal>(17);
    else if (token == "MCommanderSurviving" || token == "CommanderSurviving")
        medal = static_cast<world::Medal>(18);
    else if (token == "MCommanderKills" || token == "CommanderKills")
        medal = static_cast<world::Medal>(19);
    else if (token == "MCommanderAssasin" || token == "CommanderAssasin")
        medal = static_cast<world::Medal>(20);
    else if (token == "MMiddleEastWins" || token == "MiddleEastWins")
        medal = static_cast<world::Medal>(21);
    else if (token == "MAsiaWins" || token == "AsiaWins")
        medal = static_cast<world::Medal>(22);
    else if (token == "MEuropeWins" || token == "EuropeWins")
        medal = static_cast<world::Medal>(23);
    else if (token == "MAirService" || token == "AirService")
        medal = static_cast<world::Medal>(24);
    else
        medal = static_cast<world::Medal>(25);
    return in;
}

namespace {

// Stands in for the original's file-scope list. ModuleGame::init registers it - see
// Core/ModuleRegistry.cpp.
const char* const kGameLogicConsoleTag = "hfe.gameLogic";

typedef unsigned int U32;

// The receiver. ConsoleClass179::isObjectActive (0x853C760) is `gameLogic != 0` and nothing more -
// eleven bytes, no interface query, unlike the sv object's client/server fork.
void gameLogicSetKit(int team, KitType kit,
                     const std::string& kitTemplate,
                     const std::string& soldierTemplate)
{
    gameLogic->setKit(team, static_cast<int>(kit), kitTemplate, soldierTemplate); // IGameLogic +0x140
}

// Stock server/Init.con files set all three flag templates through this command before control
// points are precached. PE executor 0x415780 takes exactly (int, std::string) and dispatches
// GameLogic +0x200; its availability test is the same live gameLogic-pointer check as setKit.
void gameLogicSetTeamFlag(int team, const std::string& flagTemplate)
{
    gameLogic->setTeamFlag(team, flagTemplate);
}

void gameLogicSetTeamName(int team, const std::string& name)
{
    gameLogic->setTeamName(team, name);
}

// BF2.exe executors 0x437DFB / 0x438086; both use the live gameLogic gate 0x4390AB.
const std::string& gameLogicGetTeamLanguage(int team) { return gameLogic->getTeamLanguage(team); }
const std::string& gameLogicGetTeamName(int team) { return gameLogic->getTeamName(team); }

// PE ctor 0x414E20, executor 0x414F50, shared gate 0x416B40 (`dword_83BF50 != 0`, i.e. gameLogic).
// argc exactly 2; dispatches IGameLogic +0x1F8 GameLogic::setTeamLanguage(int, const std::string&).
void gameLogicSetTeamLanguage(int team, const std::string& language)
{
    gameLogic->setTeamLanguage(team, language);
}

// Pre-spawn free-camera transform. Linux64 server ELF 0x87D9A0 (ConsoleClass199) and win32 client
// 0x43B055 both read two Vec3 arguments and call GameLogic::setBeforeSpawnCamera directly.
void gameLogicSetBeforeSpawnCamera(Vec3 position, Vec3 direction)
{
    static_cast<GameLogic*>(gameLogic)->setBeforeSpawnCamera(position, direction);
}

ServerGameLogic* serverGameLogic();

// ConsoleClass195 (PE ctor 0x419620, executor 0x419710, gate 0x418D60). The executor re-derives the
// server gameLogic behind the GSIsServer gate and calls the concrete class's createObject. The same
// single body is present in the client PE (ctor 0x43AA9A, executor 0x43AB0B, target 0x4DCB40): the
// receiver is always ServerGameLogic because the gate requires GSIsServer, and when GSIsServer is
// set BF2Engine::startGame calls setGameLogic(CID_ServerGameLogic) (the client's non-server path
// uses CID_ClientGameLogic = 121006). One std::string, no return value.
void gameLogicCreateObject(std::string name)
{
    static_cast<ServerGameLogic*>(serverGameLogic())->createObject(std::move(name));
}

// The shared `GSIsServer && gameLogic` gate: returns the published gameLogic only while the
// process is a server, else null. The two camera getters, the createObject method and its
// property bindings all select their receiver through it (PE executors 0x88F7C0/0x88F620 and
// gate 0x418D60).
ServerGameLogic* serverGameLogic()
{
    if (!settings->boolGet(std::string("GSIsServer"), false))
        return 0;
    return static_cast<ServerGameLogic*>(gameLogic);
}

// BF2.exe 0x00437AFA.
IGameLogic* authoritativeGameLogic()
{
    IGameLogic* const logic = gameLogic;
    return logic && logic->isServer() ? logic : 0;
}

// ELF ConsoleClass217/218 (0x08546930 / 0x08546FA0) and BF2.exe 0x43C072:
// evaluate the server receiver on both arms; writes have no effect, reads return zero.
float gameLogicOutsideWorldValue()
{
    serverGameLogic();
    return 0.0f;
}
void gameLogicSetOutsideWorldValue(float)
{
    serverGameLogic();
}

void gameLogicTeleportTo(Vec3 position)
{
    static_cast<ServerGameLogic*>(serverGameLogic())->moveLocalHumanPlayerToPoint(position);
}

void gameLogicTeleportCameraTo(Vec3 position)
{
    static_cast<ServerGameLogic*>(serverGameLogic())->moveLocalHumanCameraToPoint(position);
}

U32 gameLogicGetNumberOfTickets(U32 team)
{
    return static_cast<ServerGameLogic*>(serverGameLogic())->getNumberOfTickets(team);
}

// BF2.exe 0x437460; dedicated PE 0x413A10. A missing setting defaults to false.
// ELF 0x08525860, ModuleGameLogic.cpp: settings receiver +0x50, then squadManager.
SquadManager* getServerSquadManager()
{
    if (!settings->boolGet(std::string("GSIsServer"), false))
        return 0;
    return static_cast<SquadManager*>(static_cast<ISquadManager*>(squadManager));
}

Vec3 gameLogicGetBeforeSpawnCameraPosition()
{
    return serverGameLogic()->getBeforeSpawnCameraPosition();
}

Vec3 gameLogicGetBeforeSpawnCameraDirection()
{
    return serverGameLogic()->getBeforeSpawnCameraDirection();
}

// Stock GameLogicInit.con and level Init.con ticket policy. PE constructors/executors:
// default tickets Ex 0x41A5E0/0x41A820 (U32,U32,U32 -> +0x9C), end loss
// /0x41B290 (float -> +0xAC), ordinary loss 0x41B380/0x41B550
// (U32,float -> +0xB4). Each is access bit 2, static, and active iff gameLogic is live.
void gameLogicSetDefaultNumberOfTickets(U32 team, U32 tickets)
{
    gameLogic->setDefaultNumberOfTickets(team, tickets);
}
void gameLogicSetDefaultNumberOfTicketsEx(U32 maxPlayers, U32 team, U32 tickets)
{
    gameLogic->setDefaultNumberOfTicketsEx(maxPlayers, team, tickets);
}

U32 gameLogicGetDefaultNumberOfTicketsEx(U32 maxPlayers, U32 team)
{
    return gameLogic->getDefaultNumberOfTicketsEx(maxPlayers, team);
}
void gameLogicSetTicketLossPerMin(U32 team, float rate)
{
    gameLogic->setTicketLossPerMin(team, rate);
}
void gameLogicSetTicketLossAtEndPerMin(float rate)
{
    gameLogic->setTicketLossAtEndPerMin(rate);
}
float gameLogicGetTicketLossAtEndPerMin()
{
    return gameLogic->getTicketLossAtEndPerMin();
}

// Commander-support console bindings require a live gameLogic instance.
void gameLogicAddInvalidDropVehicleObject(const std::string& name, bool invalid)
{
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x438F5F / dedicated PE 0x416D8B select the receiver before the by-value copy.
    auto* receiver = gameLogic;
    std::string argument(name);
    receiver->AddInvalidDropVehicleObject(std::move(argument), invalid);
#else
    // ELF 0x8538410 copies the by-value string before loading the receiver at 0x8538419.
    std::string argument(name);
    gameLogic->AddInvalidDropVehicleObject(std::move(argument), invalid);
#endif
}

void gameLogicSetDropVehicleDeviationRadius(int minRadius, int radius)
{
    gameLogic->setDropVehicleDeviationRadius(minRadius, radius);
}

void gameLogicSetNumDropVehiclesForTeam(int team, int count)
{
    gameLogic->setNumDropVehiclesForTeam(team, count);
    command::drops::numbered(team);             // [CHOSEN, not recovered] docs/command-assets.md: somebody means that number
}

const std::string& gameLogicGetTeamDropVehicle(int team)
{
    return gameLogic->getTeamDropVehicle(team);
}

void gameLogicSetTeamDropVehicle(int team, const std::string& name)
{
    gameLogic->setTeamDropVehicle(team, name);
}

// [CHOSEN, not recovered] docs/command-assets.md, "Vehicles": more than one vehicle for a side, and how often each. Heard while the scripts of a level run, and never later.
void hearDropLine(const char* what, int team, const std::string& vehicle, const std::string& value)
{
    command::drops::hear(what, { std::to_string(team), vehicle, value });
}
void addTeamDropVehicle(int team, const std::string& vehicle) { command::drops::hear("addTeamDropVehicle", { std::to_string(team), vehicle }); }
void clearTeamDropVehicles(int team) { command::drops::hear("clearTeamDropVehicles", { std::to_string(team) }); }
void setDropVehicleReload(int team, const std::string& vehicle, const std::string& seconds) { hearDropLine("setDropVehicleReload", team, vehicle, seconds); }
void setDropVehicleFirst(int team, const std::string& vehicle, const std::string& seconds) { hearDropLine("setDropVehicleFirst", team, vehicle, seconds); }
void setDropVehicleLimit(int team, const std::string& vehicle, const std::string& count) { hearDropLine("setDropVehicleLimit", team, vehicle, count); }
void setDropVehicleAtOnce(int team, const std::string& vehicle, const std::string& count) { hearDropLine("setDropVehicleAtOnce", team, vehicle, count); }
void setDropVehiclePlayers(int team, const std::string& vehicle, const std::string& count) { hearDropLine("setDropVehiclePlayers", team, vehicle, count); }
void setDropVehicleName(int team, const std::string& vehicle, const std::string& name) { hearDropLine("setDropVehicleName", team, vehicle, name); }

// The no-vehicles omit list. Takes the name BY value because the virtual does - the executor
// (PE 0x416F70) copy-constructs a std::string from its argument slot and pushes all seven dwords
// of it onto the stack before the vtable call, which is the by-value ABI for this 28-byte type.
void gameLogicNoVehiclesOmit(std::string name)
{
    gameLogic->noVehiclesOmit(name);
}

} // namespace

// Direct console field references; offsets name the retail ELF fields, not native STL layouts.
struct GameLogicConsoleAccess
{
    static bool& spawnPlayers() { return serverGameLogic()->m_roundGoing; }        // +0x214
    static void setSpawnPlayers(bool value) { spawnPlayers() = value; }
    static bool& spawnAtCameraPosition() { return serverGameLogic()->m_byte26B; }  // +0x26B
    static void setSpawnAtCameraPosition(bool value) { spawnAtCameraPosition() = value; }
    static float& timeToNextAIWave() { return serverGameLogic()->m_timeToNextAIWave; } // +0x20C
    static void setTimeToNextAIWave(float value) { timeToNextAIWave() = value; }
    static int& roundsPlayed() { return serverGameLogic()->m_roundsPlayed; }       // +0x210
    static void setRoundNr(int value) { roundsPlayed() = static_cast<int>(static_cast<U32>(value) - 1); }
    static float& spawnObjectSpeed() { return serverGameLogic()->m_spawnObjectSpeed; } // +0x274
    static void setSpawnObjectSpeed(float value) { spawnObjectSpeed() = value; }
};

// Voice-message commands belong to gamelogic with a messages. method prefix.
// They are active only after the voice registry exists. addRadioVoice accepts three
// to five arguments, defaulting the local sample to empty and flags to zero.
namespace {

VoiceMessages* getVoiceMessages()
{
    return gameLogic ? static_cast<GameLogic*>(gameLogic)->getVoiceMessages() : 0;
}

void messagesSetVolumes(float voVolume, float radioVolume)            // 's target
{
    getVoiceMessages()->setVolumes(voVolume, radioVolume);
}
int messagesAddMessage(const std::string& name)                      // 's target
{
    return getVoiceMessages()->addMessage(name);
}
int messagesAddRadioVoice(const std::string& voice, const std::string& radioSample,
                          const std::string& text, const std::string& localVOSample,
                          int voFlags)                               // 's target
{
    return getVoiceMessages()->addRadioVoice(voice, radioSample, text, localVOSample, voFlags);
}
int messagesAddRadioFilter(const std::string& name, const std::string& sample)
{
    return getVoiceMessages()->addRadioFilter(name, sample);
}
int messagesAddHelpMessage(const std::string& name, const std::string& sample)
{
    return getVoiceMessages()->addHelpMessage(name, sample);
}

void messagesAddEmoteTrigger(const std::string& emote)   // [CHOSEN, not recovered]
{
    getVoiceMessages()->addEmoteTrigger(emote);
}

int messagesPlayRadioMessage(int team, const std::string& message,
                             const std::string& voice, const std::string& filter)
{
    return getVoiceMessages()->playRadioMessage(team, message, voice, filter);
}
int messagesPlayHelpMessage(const std::string& key)
{
    return getVoiceMessages()->playHelpMessage(key);
}

} // namespace

// BF2.exe 0x439BF7 / 0x439CBF: dynamic int result, four arguments, voice-owner gate.
namespace {
class ConsoleClassPlayRadioMessage : public ConsoleObjectBaseImpl
{
public:
    ConsoleClassPlayRadioMessage()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "messages.playRadioMessage";
        m_type = 0;
        m_minNoArgs = m_maxNoArgs = 4;
        m_returnType = "int";
        m_hasReturnValue = false;
        m_isDynamic = true;
        m_argTypes[0] = "int";
        m_argTypes[1] = "std::string";
        m_argTypes[2] = "std::string";
        m_argTypes[3] = "std::string";
    BF2_CC_TAIL(4, kGameLogicConsoleTag)
    bool isObjectActive() const { return getVoiceMessages() != 0; }
    void executeObjectMethod()
    {
        if (m_argCount != 4) return;
        // ELF 0x0853C000, BF2.exe 0x00439CBF, dedicated PE 0x004181A0.
        const int team = BF2_CC_ARG(int, 0);
        const std::string message = BF2_CC_ARG(std::string, 1);
        const std::string voice = BF2_CC_ARG(std::string, 2);
        const std::string filter = BF2_CC_ARG(std::string, 3);
        m_hasReturnValue = true;
        m_returnValue = messagesPlayRadioMessage(team, message, voice, filter);
    }
    void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(int, 1)
        BF2_CC_CONVERT(std::string, 2)
        BF2_CC_CONVERT(std::string, 3)
        BF2_CC_CONVERT(std::string, 4)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    int m_returnValue;
};
}

std::list<ConsoleObject*>& gameLogicConsoleObjects()
{
    return consoleBindingList(kGameLogicConsoleTag);
}

// BF2.exe converter 0x43A12D calls the KitType parser 0x43755C directly, including on
// failed token extraction. ELF 0x853CD96 calls the hfe kit vocabulary (0x85264F0).
namespace {
class ConsoleClassSetKit : public ConsoleObjectBaseImpl
{
public:
    ConsoleClassSetKit()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "setKit";
        m_type = 0;
        m_minNoArgs = m_maxNoArgs = 4;
        m_returnType = "void";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argTypes[0] = "int";
        m_argTypes[1] = "KitType";
        m_argTypes[2] = "std::string";
        m_argTypes[3] = "std::string";
    BF2_CC_TAIL(4, kGameLogicConsoleTag)
    bool isObjectActive() const { return gameLogic != 0; }
    void executeObjectMethod()
    {
        if (m_argCount != 4) return;
        // ELF 0x853D040 / BF2.exe 0x43A0C2: capture scalars, then own both names.
        const int team = BF2_CC_ARG(int, 0);
        const KitType kit = BF2_CC_ARG(KitType, 1);
        const std::string kitTemplate = BF2_CC_ARG(std::string, 2);
        const std::string soldierTemplate = BF2_CC_ARG(std::string, 3);
        m_hasReturnValue = false;
        gameLogicSetKit(team, kit, kitTemplate, soldierTemplate);
    }
    void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(int, 1)
        if (index == 2)
        {
            static KitType kit;
            std::istringstream in(value);
            dice::hfe::operator>>(in, kit);
            m_args[1] = reinterpret_cast<std::string*>(&kit);
        }
        BF2_CC_CONVERT(std::string, 3)
        BF2_CC_CONVERT(std::string, 4)
    }
    std::string getReturnValueAsString() const { return std::string(); }
    BF2_CC_COMMON_HOOKS
};
}

// ELF ConsoleClass193 0x0853F2A0 / BF2.exe 0x43A984. Omitted arguments are zero.
#define BF2_CONSOLE_REMOTE_COMMAND(fnName, listTag)                                               \
namespace {                                                                                     \
class BF2_CC_NAME : public ConsoleObjectBaseImpl                                                 \
{                                                                                                \
    BF2_CC_HEAD(fnName, 0, 1, 5, "bool", true)                                                    \
        m_argTypes[0] = "int"; m_argTypes[1] = "int"; m_argTypes[2] = "int";                     \
        m_argTypes[3] = "int"; m_argTypes[4] = "int";                                             \
    BF2_CC_TAIL(5, listTag)                                                                      \
    bool isObjectActive() const { return gameLogic != 0; }                                       \
    void executeObjectMethod()                                                                  \
    {                                                                                            \
        if (m_argCount < 1 || m_argCount > 5) return;                                             \
        int args[5] = {};                                                                       \
        for (int i = 0; i < m_argCount; ++i) args[i] = BF2_CC_ARG(int, i);                        \
        m_hasReturnValue = true;                                                                \
        m_returnValue = gameLogic->remoteCommand(args[0], args[1], args[2], args[3], args[4]);     \
    }                                                                                            \
    void setArgFromString(int index, const std::string& value)                                   \
    {                                                                                            \
        BF2_CC_CONVERT(int, 1) BF2_CC_CONVERT(int, 2) BF2_CC_CONVERT(int, 3)                       \
        BF2_CC_CONVERT(int, 4) BF2_CC_CONVERT(int, 5)                                              \
    }                                                                                            \
    BF2_CC_RETURN_AS_STRING                                                                      \
    BF2_CC_COMMON_HOOKS                                                                          \
private:                                                                                         \
    bool m_returnValue;                                                                         \
};                                                                                               \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                              \
}

// Renderer fog property backed by game logic. Level scripts use this Vec4 setter
// to update both settings and the renderer's fog range.

// player.kit - reads or sets the active player's kit index. Dedicated PE defaults 0x75A5C0; ctor
// 0x41C520 (vtable off_7886E8, +0xA1 = 1); the shared gate 0x41C040 is `playerManager &&
// getActivePlayer() != 0`; executor 0x41C670 dispatches IPlayer::getKit / setKit on the active
// player. Retail appends this binding to the same gameLogic list (0x83C4EC).

namespace {
world::IPlayer* activeGamePlayer()
{
    return world::playerManager ? world::playerManager->getActivePlayer() : 0;
}
void gameLogicSetActivePlayerKit(int kit)
{
    activeGamePlayer()->setKit(kit);
}
void gameLogicPlayerPickup(const std::string& name)
{
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x43CA67 / dedicated PE 0x41C81B select the player before the second copy.
    auto* receiver = static_cast<Player*>(activeGamePlayer());
    std::string argument(name);
    receiver->pickup(std::move(argument));
#else
    // ELF 0x8549F74 makes the second copy before the nullable player-manager lookup.
    std::string argument(name);
    static_cast<Player*>(activeGamePlayer())->pickup(std::move(argument));
#endif
}
// ELF 0x0854AB90, BF2.exe 0x0043CD6F, bf2_w32ded.exe 0x0041CC70:
// capture all three coordinates before querying the active player.
std::string gameLogicPlayerMoveTo(Vec3 position)
{
    return static_cast<Player*>(activeGamePlayer())->moveTo(position);
}
} // namespace

// BF2.exe 0x43F237..0x43F7EE, active iff reservedSlots exists (0x43F28A).
// These share the game-logic command list and are available at administrator access level 1.

// BF2.exe 0x43CEAC/0x43CFB5; dedicated PE 0x41CE40/0x41D000;
// ELF accessors 0x811EF20..0x811EF5D. Both delays are raw, unranged floats.

} // namespace hfe
} // namespace dice


// Registration order follows the original ELF list instances.
namespace dice { namespace hfe {


namespace {  }

namespace {  }


} } // namespace dice::hfe

// Admin console bindings registered by ModuleGameLogic at access level 1.
// [CHOSEN, not recovered] Separate translation unit beside the receivers.
// runNextLevel performs the action; nextLevel is its property, and no runLevel binding exists.

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/Ids.h"
#include "../../Core/SettingsRepostitory.h"
#include "../IGame.h"
#include "../IGameLogic.h"
#include "../IGameServer.h"
#include "ServerGameLogic.h"
#include "../GameServer/BanList.h"

#include <list>
#include <string>

namespace dice {
namespace hfe {

namespace {

const char* const kBanListConsoleTag = "hfe.gameLogic";

// ConsoleClass322..325 use this exact server-game-logic selection: the GSIsServer setting first,
// then the published gameLogic pointer. The executor trusts the console's active-object gate.
ServerGameLogic* adminServerGameLogic()
{
    if (!settings->boolGet(std::string("GSIsServer"), false))
        return 0;
    return static_cast<ServerGameLogic*>(gameLogic);
}

void adminRunNextLevel()
{
    adminServerGameLogic()->runNextLevel();
}

int adminCurrentLevel()
{
    return adminServerGameLogic()->getCurrentLevel();
}

int adminNextLevel()
{
    return adminServerGameLogic()->getNextLevel();
}

void adminSetNextLevel(int index)
{
    adminServerGameLogic()->setNextLevel(index);
}

void adminRestartMap()
{
    adminServerGameLogic()->restartMap();
}

std::string adminBanPlayer(const std::string& id)
{
    return BanList::getInstance()->consoleBanPlayer(id);
}

std::string adminBanPlayer(const std::string& id, const std::string& time)
{
    return BanList::getInstance()->consoleBanPlayer(id, time);
}

std::string adminBanPlayerKey(const std::string& id)
{
    return BanList::getInstance()->consoleBanPlayerKey(id);
}

std::string adminBanPlayerKey(const std::string& id, const std::string& time)
{
    return BanList::getInstance()->consoleBanPlayerKey(id, time);
}

void adminAddAddressToBanList(const std::string& address)
{
    BanList::getInstance()->consoleAddAddressToBanList(address);
}

void adminAddAddressToBanList(const std::string& address, const std::string& time)
{
    BanList::getInstance()->consoleAddAddressToBanList(address, time);
}

void adminAddKeyToBanList(const std::string& key)
{
    BanList::getInstance()->consoleAddKeyToBanList(key);
}

void adminAddKeyToBanList(const std::string& key, const std::string& time)
{
    BanList::getInstance()->consoleAddKeyToBanList(key, time);
}

void adminRemoveAddressFromBanList(const std::string& address)
{
    BanList::getInstance()->consoleRemoveAddressFromBanList(address);
}

void adminRemoveKeyFromBanList(const std::string& key)
{
    BanList::getInstance()->consoleRemoveKeyFromBanList(key);
}

void adminClearBanList()
{
    BanList::getInstance()->consoleClearBanList();
}

std::string adminListBannedAddresses()
{
    return BanList::getInstance()->consoleListBannedAddresses();
}

std::string adminListBannedKeys()
{
    return BanList::getInstance()->consoleListBannedKeys();
}

IGameServer* adminGameServer()
{
    return game ? static_cast<IGameServer*>(game->queryInterface(IID_IGameServer)) : 0;
}

IGame* adminGame()
{
    return game ? static_cast<IGame*>(game->queryInterface(IID_IGame)) : 0;
}

std::string adminKickPlayer(const std::string& id)
{
    return adminGameServer()->consoleKickPlayer(id);
}

std::string adminListPlayers()
{
    return adminGame()->listPlayers();
}

} // anonymous namespace

std::list<ConsoleObject*>& banListConsoleObjects()
{
    return consoleBindingList(kBanListConsoleTag);
}

} // namespace hfe
} // namespace dice


// Static declarations retain the original list order in every image.
namespace dice { namespace hfe {
BF2_CONSOLE_OBJECT("gameLogic", 1, 0)
// ELF ConsoleClass137 0x08531560 / BF2.exe 0x43785F; access 1, server-setting gate.
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(togglePause, serverGameLogic()->togglePause,
                                   serverGameLogic() != 0, kGameLogicConsoleTag)
BF2_CONSOLE_OBJECT("gameLogic", 2, 0)
// [CHOSEN, not recovered] Ryan1490/OpenBF2#2. Server-only runtime controls.
namespace {
void set_regenEnabled(bool v) { if (world::regen::valid(v)) { auto& db=world::regen::registry(); db.global.regenEnabled=v; db.clocks.clear(); } }
void set_regenAIEnabled(bool v) { if (world::regen::valid(v)) { auto& db=world::regen::registry(); db.global.regenAIEnabled=v; db.clocks.clear(); } }
void set_regenSoldierDefault(bool v) { if (world::regen::valid(v)) { auto& db=world::regen::registry(); db.global.regenSoldierDefault=v; db.clocks.clear(); } }
void set_regenAIDefault(bool v) { if (world::regen::valid(v)) { auto& db=world::regen::registry(); db.global.regenAIDefault=v; db.clocks.clear(); } }
void set_regenRateMultiplier(float v) { if (world::regen::valid(v)) { auto& db=world::regen::registry(); db.global.regenRateMultiplier=v; } }
void set_regenDelayMultiplier(float v) { if (world::regen::valid(v)) { auto& db=world::regen::registry(); db.global.regenDelayMultiplier=v; } }
}
BF2_CONSOLE_PROPERTY_FN(regenEnabled, bool, serverGameLogic()!=0, world::regen::registry().global.regenEnabled, set_regenEnabled, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regenAIEnabled, bool, serverGameLogic()!=0, world::regen::registry().global.regenAIEnabled, set_regenAIEnabled, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regenSoldierDefault, bool, serverGameLogic()!=0, world::regen::registry().global.regenSoldierDefault, set_regenSoldierDefault, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regenAIDefault, bool, serverGameLogic()!=0, world::regen::registry().global.regenAIDefault, set_regenAIDefault, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regenRateMultiplier, float, serverGameLogic()!=0, world::regen::registry().global.regenRateMultiplier, set_regenRateMultiplier, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regenDelayMultiplier, float, serverGameLogic()!=0, world::regen::registry().global.regenDelayMultiplier, set_regenDelayMultiplier, kGameLogicConsoleTag)
// ConsoleClass142
BF2_CONSOLE_PROPERTY(maximumLevelViewDistance, float, gameLogic,
                     setMaximumLevelViewDistance, getMaximumLevelViewDistance,
                     kGameLogicConsoleTag)
// PE executors 0x414C00/0x415D40/0x415EF0/0x4160A0: argc 1 calls the virtual setter, argc 0
// calls the virtual getter and publishes the float return value.
BF2_CONSOLE_PROPERTY(extraUAVVehicleFlightHeight, float, gameLogic,
                     setExtraUAVVehicleFlightHeight, getExtraUAVVehicleFlightHeight,
                     kGameLogicConsoleTag)
// ELF ConsoleClass144 0x08532270 / BF2.exe 0x437B1B; isServer is a virtual query,
// unlike the GSIsServer setting used by togglePause and the server field properties.
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(reset, authoritativeGameLogic()->reset,
                                   authoritativeGameLogic() != 0, kGameLogicConsoleTag)
// ELF ConsoleClass147 0x08532440 / BF2.exe 0x437B89.
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(refreshTriggerables, gameLogic->refreshTriggerables,
                                   gameLogic != 0, kGameLogicConsoleTag)
// ELF 0x085329E0/0x085335B0/0x08534170/0x08536D20; client PE
// 0x00437C38/0x00437EC6/0x0043814E/0x00438A2E; dedicated PE
// 0x00414F50/0x00415330/0x00415780/0x00416580: own the string before dispatch.
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(setTeamLanguage, gameLogicSetTeamLanguage, gameLogic != 0,
                                   int, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(getTeamLanguage, gameLogicGetTeamLanguage, std::string,
                                gameLogic != 0, int, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(setTeamName, gameLogicSetTeamName, gameLogic != 0,
                                   int, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(getTeamName, gameLogicGetTeamName, std::string,
                                gameLogic != 0, int, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(setTeamFlag, gameLogicSetTeamFlag, gameLogic != 0,
                                   int, std::string, kGameLogicConsoleTag)
// ELF ConsoleClass155 0x085346F0 / BF2.exe 0x438303.
BF2_CONSOLE_METHOD_1_RET_ACTIVE(becomeSquadLeader, gameLogic->becomeSquadLeader, bool,
                                gameLogic != 0, bool, kGameLogicConsoleTag)
// ELF ConsoleClass156 0x8534C40 / PE executor 0x4383FF. The write arm calls the nonvirtual
// GameLogic::setEnableVoHelp; the read arm dispatches IGameLogic +0x22C.
BF2_CONSOLE_PROPERTY(enableVoHelp, bool, static_cast<GameLogic*>(gameLogic),
                     setEnableVoHelp, getEnableVoHelp, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY(supplyDropHeight, float, gameLogic,
                     setSupplyDropHeight, getSupplyDropHeight,
                     kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY(supplyDropNumSecsToLive, float, gameLogic,
                     setSupplyDropNumSecsToLive, getSupplyDropNumSecsToLive,
                     kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY(vehicleDropHeight, float, gameLogic,
                     setVehicleDropHeight, getVehicleDropHeight, kGameLogicConsoleTag)
// ELF ConsoleClass160/161 0x085361C0 / 0x08536740; BF2.exe 0x438840 / 0x43894F.
BF2_CONSOLE_PROPERTY(hitIndicationThreshold, float, gameLogic,
                     setHitIndicationThreshold, getHitIndicationThreshold, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY(feslEnvironment, int, gameLogic,
                     setFeslEnvironment, getFeslEnvironment, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(setTeamDropVehicle, gameLogicSetTeamDropVehicle, gameLogic != 0,
                                   int, std::string, kGameLogicConsoleTag)
// [CHOSEN, not recovered] docs/command-assets.md, "Vehicles". For the Init.con of a level; the game of the original does not know them and goes on.
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(addTeamDropVehicle, addTeamDropVehicle, true, int, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(clearTeamDropVehicles, clearTeamDropVehicles, true, int, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(setDropVehicleReload, setDropVehicleReload, true, int, std::string, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(setDropVehicleFirst, setDropVehicleFirst, true, int, std::string, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(setDropVehicleLimit, setDropVehicleLimit, true, int, std::string, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(setDropVehicleAtOnce, setDropVehicleAtOnce, true, int, std::string, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(setDropVehiclePlayers, setDropVehiclePlayers, true, int, std::string, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(setDropVehicleName, setDropVehicleName, true, int, std::string, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(getTeamDropVehicle, gameLogicGetTeamDropVehicle, std::string,
                                gameLogic != 0, int, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setNumDropVehiclesForTeam,
                                   gameLogicSetNumDropVehiclesForTeam, gameLogic != 0,
                                   int, int, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setDropVehicleDeviationRadius,
                                   gameLogicSetDropVehicleDeviationRadius, gameLogic != 0,
                                   int, int, kGameLogicConsoleTag)
// Commander vehicle-drop commands. The mixed dynamic flags are shipped behavior: the getter
// stores a return value and is dynamic, while the four mutation-only methods are not.
// ELF 0x85383C0 / BF2.exe 0x438F31: snapshot string then bool before the result flag.
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(AddInvalidDropVehicleObject,
                                   gameLogicAddInvalidDropVehicleObject, gameLogic != 0,
                                   std::string, bool, kGameLogicConsoleTag)
// Adds a vehicle template to the no-vehicles omission list. Matching spawners use
// the dummy template when the server setting or game mode disables vehicles.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(noVehiclesOmit, gameLogicNoVehiclesOmit, gameLogic != 0,
                                   std::string, kGameLogicConsoleTag)
// ConsoleClass171 - exec 0x8538DE0, isObjectActive 0x8538920, argc exactly 2, returns void.
// Unlike the four return-valued adders below, its PE/ELF constructor stores m_isDynamic=false.
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(messages.setVolumes, messagesSetVolumes, getVoiceMessages() != 0,
                                   float, float, kGameLogicConsoleTag)
// ConsoleClass172 - exec 0x8539390, isObjectActive 0x8539060, argc exactly 1, returns int.
BF2_CONSOLE_METHOD_1_RET_ACTIVE(messages.addMessage, messagesAddMessage, int,
                                getVoiceMessages() != 0, std::string, kGameLogicConsoleTag)
// ConsoleClass173 - exec 0x853A170, isObjectActive 0x8539650, argc 3..5, returns int.
BF2_CONSOLE_METHOD_3_5_RET_ACTIVE(messages.addRadioVoice, messagesAddRadioVoice, int,
                                  getVoiceMessages() != 0,
                                  std::string, std::string, std::string, std::string, int,
                                  std::string(), 0, kGameLogicConsoleTag)
// ConsoleClass174 - exec 0x853ABC0, isObjectActive 0x853A680, argc exactly 2, returns int.
BF2_CONSOLE_METHOD_2_RET_ACTIVE(messages.addRadioFilter, messagesAddRadioFilter, int,
                                getVoiceMessages() != 0, std::string, std::string,
                                kGameLogicConsoleTag)
// ConsoleClass175 - exec 0x853B400, isObjectActive 0x853AEC0, argc exactly 2, returns int.
BF2_CONSOLE_METHOD_2_RET_ACTIVE(messages.addHelpMessage, messagesAddHelpMessage, int,
                                getVoiceMessages() != 0, std::string, std::string,
                                kGameLogicConsoleTag)
// [CHOSEN, not recovered] Not a Battlefield 2 command: docs/radio-emotes.md.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(messages.addEmoteTrigger, messagesAddEmoteTrigger,
                                   getVoiceMessages() != 0, std::string, kGameLogicConsoleTag)
namespace { ConsoleClassPlayRadioMessage s_consolePlayRadioMessage; }
// BF2.exe 0x439EB2 / 0x439F31: same gate, one string argument and int result.
BF2_CONSOLE_METHOD_1_RET_ACTIVE(messages.playHelpMessage, messagesPlayHelpMessage, int,
                                getVoiceMessages() != 0, std::string, kGameLogicConsoleTag)
// [CHOSEN, not recovered] Our soldier's automatic voices (docs/bot-auto-voices.md).
namespace {
void messagesAddAutoVoice(std::string message, float chance, float cooldown)
{
    botAutoVoice::addPlayerVoice(message, chance, cooldown);
}
void messagesFriendlyFireVoiceDamage(float percent) { botAutoVoice::setPlayerFriendlyFireDamage(percent); }
}
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(messages.addAutoVoice, messagesAddAutoVoice, true, std::string, float, float,
                                   kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(messages.friendlyFireVoiceDamage, messagesFriendlyFireVoiceDamage, true, float,
                                   kGameLogicConsoleTag)
// [CHOSEN, not recovered] docs/closed-vehicle-radio.md.
namespace { void messagesClosedVehicleRadio(bool on) { g_closedVehicleRadio = on; } }
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(messages.closedVehicleRadio, messagesClosedVehicleRadio, true, bool,
                                   kGameLogicConsoleTag)
namespace { ConsoleClassSetKit s_consoleSetKit; }
// ELF ConsoleClass181 0x0853D310 / BF2.exe 0x43A2C4.
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(teleport, serverGameLogic()->moveLocalHumanPlayerToCamera,
                                   serverGameLogic() != 0, kGameLogicConsoleTag)
// BF2.exe 0x43A422 / 0x43A53C / 0x43B9BC; gate 0x43C019 resolves the
// GSIsServer receiver (0x437813). Dedicated executors 0x418C30 / 0x418DF0 / 0x41ADA0.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(teleportTo, gameLogicTeleportTo,
                                   serverGameLogic() != 0, Vec3, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(teleportCameraTo, gameLogicTeleportCameraTo,
                                   serverGameLogic() != 0, Vec3, kGameLogicConsoleTag)
// ELF ConsoleClass190/191 0x0853E0E0 / 0x0853E610; BF2.exe 0x43A635 / 0x43A71E.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAirMouseInverted, static_cast<GameLogic*>(gameLogic)->setAirMouseInverted,
                                   gameLogic != 0, bool, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY(setAirMouseSensitivity, float, gameLogic,
                     setAirMouseSensitivity, getAirMouseSensitivity, kGameLogicConsoleTag)
BF2_CONSOLE_REMOTE_COMMAND(remoteCommand, kGameLogicConsoleTag)
// ConsoleClass195 - exec 0x419710, gate 0x418D60 (GSIsServer && gameLogic), argc exactly 1,
// returns void. Only caller of ServerGameLogic::createObject.
// ELF 0x853F850 / BF2.exe 0x43AB0B: snapshot, then by-value copy before the server selector.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(createObject, gameLogicCreateObject,
                                   serverGameLogic() != 0, std::string, kGameLogicConsoleTag)
// ELF ConsoleClass196..198 0x0853FED0 / 0x08540590 / 0x08540C40;
// BF2.exe 0x43AC89 / 0x43ADA2 / 0x43AEAA. The latter two access raw bool fields.
BF2_CONSOLE_PROPERTY(outputPlayerStats, bool, serverGameLogic(),
                     setOutputPlayerStats, getOutputPlayerStats, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(spawnPlayers, bool, serverGameLogic() != 0,
    GameLogicConsoleAccess::spawnPlayers(), GameLogicConsoleAccess::setSpawnPlayers, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(spawnAtCameraPosition, bool, serverGameLogic() != 0,
    GameLogicConsoleAccess::spawnAtCameraPosition(), GameLogicConsoleAccess::setSpawnAtCameraPosition, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setBeforeSpawnCamera, gameLogicSetBeforeSpawnCamera,
                                   gameLogic != 0, Vec3, Vec3, kGameLogicConsoleTag)
// ELF ConsoleClass200 0x08541630 / BF2.exe 0x43B0F2.
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(printCameraCoordToConsole, serverGameLogic()->printCameraCoordToConsole,
                                   serverGameLogic() != 0, kGameLogicConsoleTag)
// ConsoleClass201/202 - exec 0x88F7C0 / 0x88F620, 0 args, dynamic, return Vec3; active only while
// GSIsServer is set. The setter above uses the plain gameLogic check instead.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(getBeforeSpawnCameraPosition,
                                gameLogicGetBeforeSpawnCameraPosition, Vec3,
                                serverGameLogic() != 0, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(getBeforeSpawnCameraDirection,
                                gameLogicGetBeforeSpawnCameraDirection, Vec3,
                                serverGameLogic() != 0, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setDefaultNumberOfTickets,
                                   gameLogicSetDefaultNumberOfTickets, gameLogic != 0,
                                   U32, U32, kGameLogicConsoleTag)
// ELF ConsoleClass204 0x08542AC0 / BF2.exe 0x43B4AA.
BF2_CONSOLE_METHOD_1_RET_ACTIVE(getDefaultNumberOfTickets, gameLogic->getDefaultNumberOfTickets, U32,
                                gameLogic != 0, U32, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setDefaultNumberOfTicketsEx,
                                   gameLogicSetDefaultNumberOfTicketsEx, gameLogic != 0,
                                   U32, U32, U32, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_2_RET_ACTIVE(getDefaultNumberOfTicketsEx,
                                gameLogicGetDefaultNumberOfTicketsEx, U32,
                                gameLogic != 0, U32, U32, kGameLogicConsoleTag)
// ELF ConsoleClass209 0x08543F10 / BF2.exe 0x43B8D6.
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setNumberOfTickets, serverGameLogic()->setNumberOfTickets,
                                   serverGameLogic() != 0, U32, U32, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(getNumberOfTickets, gameLogicGetNumberOfTickets, U32,
                                serverGameLogic() != 0, U32, kGameLogicConsoleTag)
// ELF ConsoleClass211/212 0x08544B00 / 0x085450D0; BF2.exe 0x43BAA9 / 0x43BBB8.
BF2_CONSOLE_PROPERTY(defaultTimeToNextAIWave, float, gameLogic,
                     setDefaultTimeToNextAIWave, getDefaultTimeToNextAIWave, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(timeToNextAIWave, float, serverGameLogic() != 0,
    GameLogicConsoleAccess::timeToNextAIWave(), GameLogicConsoleAccess::setTimeToNextAIWave, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTicketLossAtEndPerMin,
                                   gameLogicSetTicketLossAtEndPerMin, gameLogic != 0,
                                   float, kGameLogicConsoleTag)
// Client PE ctor 0x0043BCF0, executor 0x0043BD43, gate 0x004390AB; dedicated executor
// 0x0041B350: zero arguments, virtual float getter, active while gameLogic is live.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(getTicketLossAtEndPerMin,
                                gameLogicGetTicketLossAtEndPerMin, float,
                                gameLogic != 0, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setTicketLossPerMin, gameLogicSetTicketLossPerMin,
                                   gameLogic != 0, U32, float, kGameLogicConsoleTag)
// ELF ConsoleClass216 0x08546380 / BF2.exe 0x43BF75.
BF2_CONSOLE_METHOD_1_RET_ACTIVE(getTicketLossPerMin, gameLogic->getTicketLossPerMin, float,
                                gameLogic != 0, U32, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(damageForBeingOutSideWorld, float, serverGameLogic() != 0,
    gameLogicOutsideWorldValue(), gameLogicSetOutsideWorldValue, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(timeAllowedOutSideWorld, float, serverGameLogic() != 0,
    gameLogicOutsideWorldValue(), gameLogicSetOutsideWorldValue, kGameLogicConsoleTag)
// ELF ConsoleClass220/221 0x08547630 / 0x08547CE0; BF2.exe 0x43C225 / 0x43C32F.
// roundNr exposes a one-based view of the update path's completed-round counter.
BF2_CONSOLE_PROPERTY_FN(roundNr, int, serverGameLogic() != 0,
    static_cast<int>(static_cast<U32>(GameLogicConsoleAccess::roundsPlayed()) + 1),
    GameLogicConsoleAccess::setRoundNr, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(spawnObjectSpeed, float, serverGameLogic() != 0,
    GameLogicConsoleAccess::spawnObjectSpeed(), GameLogicConsoleAccess::setSpawnObjectSpeed, kGameLogicConsoleTag)
// ELF 0x085483F0; BF2.exe 0x0043C3FF; dedicated PE 0x0041BE40:
// SET owns its input; GET copies the borrowed level name.
BF2_CONSOLE_PROPERTY_FN_VALUE(defaultLevel, std::string, gameLogic != 0,
    gameLogic->getDefaultLevel(),
    [](const std::string& level) { gameLogic->setDefaultLevel(level); }, kGameLogicConsoleTag)
BF2_CONSOLE_OBJECT("player", 2, 0)
// ELF ConsoleClass255..257 0x085489A0 / 0x08548F60 / 0x08549530;
// BF2.exe 0x43C5C2 / 0x43C6F7 / 0x43C82C. Team writes pass false to setTeam.
// Dedicated PE 0x0041C0D0: capture the Boolean before the active-player query.
BF2_CONSOLE_PROPERTY_FN_VALUE(isAlive, bool, activeGamePlayer() != 0, activeGamePlayer()->getIsAlive(),
    [](bool alive) { activeGamePlayer()->setIsAlive(alive); }, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(team, int, activeGamePlayer() != 0, activeGamePlayer()->getTeam(),
                        [ ](int team) { activeGamePlayer()->setTeam(team, false); }, kGameLogicConsoleTag)
// Dedicated PE 0x0041C490: capture the index before the active-player query.
BF2_CONSOLE_PROPERTY_FN_VALUE(spawnGroup, int, activeGamePlayer() != 0, activeGamePlayer()->getSpawnGroup(),
    [](int group) { activeGamePlayer()->setSpawnGroup(group); }, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY_FN(kit, int, activeGamePlayer() != 0, activeGamePlayer()->getKit(),
                        gameLogicSetActivePlayerKit, kGameLogicConsoleTag)
// BF2.exe 0x43CA45 / 0x43CD6F, shared active-player predicate 0x43C555.
// ELF 0x8549F30 / BF2.exe 0x43CA45: own the input before clearing the result flag.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(pickup, gameLogicPlayerPickup,
                                   activeGamePlayer() != 0, std::string, kGameLogicConsoleTag)
// ELF ConsoleClass260 0x0854A520 / BF2.exe 0x43CC2B / dedicated PE 0x41CAB0:
// both floats are captured before selecting the player.
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(setFov, activeGamePlayer()->setFov,
                                   activeGamePlayer() != 0, float, float, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(moveTo, gameLogicPlayerMoveTo, std::string,
                                activeGamePlayer() != 0, Vec3, kGameLogicConsoleTag)
BF2_CONSOLE_OBJECT("localPlayer", 2, 0)
BF2_CONSOLE_PROPERTY(firstCommanderSelectDelay, float, getServerSquadManager(),
                     setFirstCommanderSelectDelay, getFirstCommanderSelectDelay, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY(commanderSelectDelay, float, getServerSquadManager(),
                     setCommanderSelectDelay, getCommanderSelectDelay, kGameLogicConsoleTag)
BF2_CONSOLE_OBJECT("CombatArea", 2, 0)
// ConsoleClass294 - exec 0x854BA90, isObjectActive 0x854B760. Find-or-create, then make active.
BF2_CONSOLE_METHOD_1_ACTIVE(create, combatAreaCreate, combatAreaManager() != 0,
                            std::string, kCombatAreaConsoleTag)
// ConsoleClass295 - exec 0x854BC80, isObjectActive 0x854BB60. argc exactly 0.
BF2_CONSOLE_METHOD_0_ACTIVE(deleteActiveCombatArea, combatAreaDeleteActive, combatAreaManager() != 0,
                            kCombatAreaConsoleTag)
// ConsoleClass296 - exec 0x854C040, isObjectActive 0x854BD10.
// A name that matches nothing clears THE cursor; see CombatAreaManager::setActiveCombatArea.
BF2_CONSOLE_METHOD_1_ACTIVE(active, combatAreaSetActive, combatAreaManager() != 0,
                            std::string, kCombatAreaConsoleTag)
// ConsoleClass297 - exec 0x854C460, isObjectActive 0x854C340. argc exactly 0, returns std::string.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(getActiveCombatAreaName, combatAreaActiveName, std::string,
                                combatAreaManager() != 0, kCombatAreaConsoleTag)
// the eight property rows, every one gated on the cursor
// ConsoleClass304 - exec 0x854C9F0. +0x30, the AI layer. Constructor default 1.
BF2_CONSOLE_FIELD(layer, int, CAM_acc_active(), m_layer, kCombatAreaConsoleTag)
// ConsoleClass305 - exec 0x854CF60. +0x1C, 0 = any team.
BF2_CONSOLE_FIELD(team, int, CAM_acc_active(), m_team, kCombatAreaConsoleTag)
// ConsoleClass306 - exec 0x854D540. +0x04 / +0x08.
BF2_CONSOLE_PROPERTY_FN(min, Vec2, CAM_acc_active() != 0,
                        combatAreaGetMin(), combatAreaSetMin, kCombatAreaConsoleTag)
// ConsoleClass307 - exec 0x854DB50. +0x0C / +0x10.
BF2_CONSOLE_PROPERTY_FN(max, Vec2, CAM_acc_active() != 0,
                        combatAreaGetMax(), combatAreaSetMax, kCombatAreaConsoleTag)
// ConsoleClass308 - exec 0x854E0D0. +0x20, a byte. This is the exclusion flag: isPlayerInside runs
// the inclusions first and the exclusions second, and being inside an exclusion clears the result.
BF2_CONSOLE_FIELD(inverted, bool, CAM_acc_active(), m_isExclusion, kCombatAreaConsoleTag)
// ConsoleClass309 - exec 0x854E640. +0x14, the vehicle-category filter. 4 = all, 5 = 2 and 3.
BF2_CONSOLE_FIELD(vehicles, int, CAM_acc_active(), m_vehicleCategory, kCombatAreaConsoleTag)
// ConsoleClass310 - exec 0x854EB90. +0x21, a byte, and the field directly beside `inverted` - see
// the width note in CombatArea.h. It is the AI's filter: getAiCombatAreas copies out only the
// areas whose byte is set.
BF2_CONSOLE_FIELD(usedByPathFinding, bool, CAM_acc_active(), m_usedByPathFinding, kCombatAreaConsoleTag)
// ConsoleClass311 - exec 0x854EF90, isObjectActive 0x854EC50. argc exactly 1, void, takes a Vec2.
BF2_CONSOLE_METHOD_1_ACTIVE(addAreaPoint, combatAreaAddAreaPoint, CAM_acc_active() != 0,
                            Vec2, kCombatAreaConsoleTag)
BF2_CONSOLE_OBJECT("CombatAreaManager", 2, 0)
// Set-only console method. Enables authored combat areas; disabled mode uses
// heightmap bounds instead.
BF2_CONSOLE_METHOD_1_ACTIVE(use, combatAreaManagerSetUse, combatAreaManager() != 0,
                            bool, kCombatAreaConsoleTag)
// ConsoleClass315 - exec 0x854F8C0, isObjectActive 0x854F400. argc exactly 2. Writes the +0x1C map.
BF2_CONSOLE_METHOD_2_ACTIVE(addVehicleDamage, combatAreaManagerAddVehicleDamage,
                            combatAreaManager() != 0, world::VehicleCategory, float, kCombatAreaConsoleTag)
// ConsoleClass316 - exec 0x854FE20, isObjectActive 0x854F960. argc exactly 2. Writes the +0x28 map.
BF2_CONSOLE_METHOD_2_ACTIVE(addVehicleTimer, combatAreaManagerAddVehicleTimer,
                            combatAreaManager() != 0, world::VehicleCategory, float, kCombatAreaConsoleTag)
// ConsoleClass317 - exec 0x8550350. SET writes +0x18 directly; GET calls getDamage(NULL).
BF2_CONSOLE_PROPERTY_FN(damage, float, combatAreaManager() != 0,
                        combatAreaManagerGetDamage(), combatAreaManagerSetDamage,
                        kCombatAreaConsoleTag)
// ConsoleClass318 - exec 0x85508A0. SET writes +0x14 directly; GET calls getTimeAllowedOutside(NULL).
BF2_CONSOLE_PROPERTY_FN(timeAllowedOutside, float, combatAreaManager() != 0,
                        combatAreaManagerGetTimeAllowedOutside(), combatAreaManagerSetTimeAllowedOutside,
                        kCombatAreaConsoleTag)
BF2_CONSOLE_OBJECT("admin", 1, 0)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(runNextLevel, adminRunNextLevel,
                                    adminServerGameLogic() != 0, kBanListConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(currentLevel, adminCurrentLevel, int,
                                adminServerGameLogic() != 0, kBanListConsoleTag)
BF2_CONSOLE_PROPERTY_FN(nextLevel, int, adminServerGameLogic() != 0,
                        adminNextLevel(), adminSetNextLevel, kBanListConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(restartMap, adminRestartMap,
                                    adminServerGameLogic() != 0, kBanListConsoleTag)
BF2_CONSOLE_METHOD_1_2_RET_ACTIVE(banPlayer, adminBanPlayer, std::string,
                                  BanList::getInstance() != 0,
                                  std::string, std::string, kBanListConsoleTag)
BF2_CONSOLE_METHOD_1_2_RET_ACTIVE(banPlayerKey, adminBanPlayerKey, std::string,
                                  BanList::getInstance() != 0,
                                  std::string, std::string, kBanListConsoleTag)
BF2_CONSOLE_METHOD_1_2_STATIC_ACTIVE(addAddressToBanList, adminAddAddressToBanList,
                                     BanList::getInstance() != 0,
                                     std::string, std::string, kBanListConsoleTag)
BF2_CONSOLE_METHOD_1_2_STATIC_ACTIVE(addKeyToBanList, adminAddKeyToBanList,
                                     BanList::getInstance() != 0,
                                     std::string, std::string, kBanListConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(removeAddressFromBanList,
                                   adminRemoveAddressFromBanList,
                                   BanList::getInstance() != 0,
                                   std::string, kBanListConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(removeKeyFromBanList,
                                   adminRemoveKeyFromBanList,
                                   BanList::getInstance() != 0,
                                   std::string, kBanListConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(clearBanList, adminClearBanList,
                                    BanList::getInstance() != 0, kBanListConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(listBannedAddresses, adminListBannedAddresses, std::string,
                                BanList::getInstance() != 0, kBanListConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(listBannedKeys, adminListBannedKeys, std::string,
                                BanList::getInstance() != 0, kBanListConsoleTag)
// ELF 0x8555190 / BF2.exe 0x43F0B9: own the ID before querying the server interface.
BF2_CONSOLE_METHOD_1_VALUE_RET_ACTIVE(kickPlayer, adminKickPlayer, std::string,
                                adminGameServer() != 0, std::string, kBanListConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(listPlayers, adminListPlayers, std::string,
                                adminGame() != 0, kBanListConsoleTag)
BF2_CONSOLE_OBJECT("reservedSlots", 1, 0)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(load, reservedSlots->load, bool,
                                reservedSlots != 0, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(save, reservedSlots->save, bool,
                                reservedSlots != 0, kGameLogicConsoleTag)
BF2_CONSOLE_PROPERTY(configFile, std::string, reservedSlots,
                     setConfigFile, getConfigFile, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(addNick, reservedSlots->addNick,
                                   reservedSlots != 0, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(removeNick, reservedSlots->removeNick,
                                   reservedSlots != 0, std::string, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(clear, reservedSlots->clear,
                                   reservedSlots != 0, kGameLogicConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(list, reservedSlots->list, std::string,
                                reservedSlots != 0, kGameLogicConsoleTag)
BF2_CONSOLE_OBJECT("renderer", 2, 0)
// ELF 0x08557840; BF2.exe 0x0043F9CC; dedicated PE 0x00421110.
BF2_CONSOLE_PROPERTY_FN_VALUE(fogStartEndAndBase, Vec4, gameLogic != 0,
    gameLogic->getFogStartEndAndBase(),
    [](const Vec4& value) { gameLogic->setFogStartEndAndBase(value); }, kGameLogicConsoleTag)
} } // namespace dice::hfe

BF2_CONSOLE_OBJECT("Renderer", 2, 0)
#undef BF2_CONSOLE_REMOTE_COMMAND
