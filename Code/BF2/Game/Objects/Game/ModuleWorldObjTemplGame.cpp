// One translation unit owns this original console list; registration follows ELF instance addresses.
// Console bindings for gameplay object templates. Module registration lives in Core/ModuleRegistry.cpp.
// [INFERRED] Source filename.
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/ConsoleVectorCopy.h"
#include "../../../IO/Console/Console.h"
#include "../../../Core/Ids.h"                            // CID_TriggerTemplate
#include "../../../Core/StringUtil.h"                     // equalsIgnoreCase
#include "../../../Core/Types.h"                          // U32 - the metadata's spelling
#include "../../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplate
#include "../../Command/AssetEngine.h"                    // [CHOSEN, not recovered] docs/command-assets.md
#include "../../Functions/ModLog.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Scene/Object/ObjectManager.h"          // objectManager->getActiveObject() - the spawner block
#include "../../../Scene/Object/ObjectPredicator.h"
#include "../../../Math/Vec3.h"                           // Vec2 / Vec3 and their text forms
#include "../../../Platform/X87Compat.h"
#include "../../../IO/Input/Input.h"                     // specialToggleWeaponInput enum parsing
#include "../AnimatedBundleTemplate.h"
#include "../MaskObjectTemplate.h"
#include "../ControlPointTemplate.h"
#include "../IPlayerControlObjectTemplate.h"              // VehicleCategory
#include "../PlayerControlObjectTemplate.h"               // authored exit transform/policy
#include "../ObjectSpawnerTemplate.h"
#include "../RemoteControlledObjectTemplate.h"
#include "../SupplyObjectTemplate.h"
#include "../DestroyableObjectTemplate.h"                 // respawn/corner console block
#include "../AntennaObjectTemplate.h"                     // the antenna.* console block
#include "../ItemContainerTemplate.h"                     // unlockLevel / replaceItem
#include "../ItemTemplate.h"
#include "KitTemplate.h"                                  // the kit console block
#include "KitPart.h"
#include "SupplyDepot.h"
#include "../TargetObjectTemplate.h"
#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../Projectiles/ProjectileCompTemplates.h"       // TargetType stream pair
#include "../Projectiles/SmokeClouds.h"            // [CHOSEN, not recovered] docs/smoke-volume.md
#include "../TemplateLeaves.h"                         // LadderTemplate console property
#include "AmbientEffectArea.h"
#include "ObjectSpawner.h"
#include "SoldierTemplate.h"
#if defined(BF2_ANIM_SHOULDERS) && BF2_ANIM_SHOULDERS
#include "FirstPersonShoulders.h"
#endif
#include "Trigger.h"
#include "TemplateValueTypes.h"
#include <utility>
#include "AreaObject.h"
#include "../ObjectLayoutAccess.h"
#include "../../../Core/SettingsRepostitory.h"
#include "../../../IO/File/File.h"
#include "../../../Physics/ICollisionMesh.h"
#include "../../../Physics/IPhysicsNode.h"
#include "../../../Physics/CollisionGeometry.h"
#include "../../../AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../../AI/AIDLL/AI/DrawPrimitives/DPManager.h"
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#include <string>
#include <sstream>                                        // world::addConstantHelper's formatter

namespace dice {
namespace hfe {

namespace io {
void addConstantToAllConsoles(const std::string& name, const std::string& value);   // IO/Console/Console.cpp, 0x843AEF0
}

namespace world {

// ELF 0x0857C790: values outside 0..6 append nothing.
std::ostream& operator<<(std::ostream& stream, AmmoType type)
{
    switch (static_cast<int>(type))
    {
    case 0: stream << "ATNone"; break;
    case 1: stream << "ATAmmoBar"; break;
    case 2: stream << "ATIcon"; break;
    case 3: stream << "ATIconAndStrengthBar"; break;
    case 4: stream << "ATIconAndReloadBar"; break;
    case 5: stream << "ATIconNoText"; break;
    case 6: stream << "ATIconAndHeatBar"; break;
    }
    return stream;
}

// ELF 0x0857C810: full name then short name, case-sensitive; no numeric conversion.
std::istream& operator>>(std::istream& stream, AmmoType& type)
{
    std::string token;
    stream >> token;
    if (token == "ATNone" || token == "None") type = static_cast<AmmoType>(0);
    else if (token == "ATAmmoBar" || token == "AmmoBar") type = static_cast<AmmoType>(1);
    else if (token == "ATIcon" || token == "Icon") type = static_cast<AmmoType>(2);
    else if (token == "ATIconAndStrengthBar" || token == "IconAndStrengthBar") type = static_cast<AmmoType>(3);
    else if (token == "ATIconAndReloadBar" || token == "IconAndReloadBar") type = static_cast<AmmoType>(4);
    else if (token == "ATIconNoText" || token == "IconNoText") type = static_cast<AmmoType>(5);
    else if (token == "ATIconAndHeatBar" || token == "IconAndHeatBar") type = static_cast<AmmoType>(6);
    else type = static_cast<AmmoType>(7);
    return stream;
}

// ELF 0x0857CA00: values outside 0..6 append nothing.
std::ostream& operator<<(std::ostream& stream, AmmoBar type)
{
    switch (static_cast<int>(type))
    {
    case 0: stream << "ABNone"; break;
    case 1: stream << "ABAmmoBarOnly"; break;
    case 2: stream << "ABAmmoBarHeatBar"; break;
    case 3: stream << "ABAmmoBarReloadBar"; break;
    case 4: stream << "ABHeatBarOnly"; break;
    case 5: stream << "ABReloadBarOnly"; break;
    case 6: stream << "ABIconOnly"; break;
    }
    return stream;
}

// ELF 0x0857CA80: unknown tokens and failed reads write 7.
std::istream& operator>>(std::istream& stream, AmmoBar& type)
{
    std::string token;
    stream >> token;
    if (token == "ABNone" || token == "None") type = static_cast<AmmoBar>(0);
    else if (token == "ABAmmoBarOnly" || token == "AmmoBarOnly") type = static_cast<AmmoBar>(1);
    else if (token == "ABAmmoBarHeatBar" || token == "AmmoBarHeatBar") type = static_cast<AmmoBar>(2);
    else if (token == "ABAmmoBarReloadBar" || token == "AmmoBarReloadBar") type = static_cast<AmmoBar>(3);
    else if (token == "ABHeatBarOnly" || token == "HeatBarOnly") type = static_cast<AmmoBar>(4);
    else if (token == "ABReloadBarOnly" || token == "ReloadBarOnly") type = static_cast<AmmoBar>(5);
    else if (token == "ABIconOnly" || token == "IconOnly") type = static_cast<AmmoBar>(6);
    else type = static_cast<AmmoBar>(7);
    return stream;
}

// ELF 0x0857CC70: values outside 0..2 append nothing.
std::ostream& operator<<(std::ostream& stream, CrossHairType type)
{
    switch (static_cast<int>(type))
    {
    case 0: stream << "CHTNone"; break;
    case 1: stream << "CHTIcon"; break;
    case 2: stream << "CHTCrossHair"; break;
    }
    return stream;
}

// ELF 0x0857CCD0: exact full/short names; unknown tokens and failed reads write 3.
std::istream& operator>>(std::istream& stream, CrossHairType& type)
{
    std::string token;
    stream >> token;
    if (token == "CHTNone" || token == "None") type = static_cast<CrossHairType>(0);
    else if (token == "CHTIcon" || token == "Icon") type = static_cast<CrossHairType>(1);
    else if (token == "CHTCrossHair" || token == "CrossHair") type = static_cast<CrossHairType>(2);
    else type = static_cast<CrossHairType>(3);
    return stream;
}

// ELF 0x0857DB20: DefGun (15), the sentinel (22), and other values append nothing.
std::ostream& operator<<(std::ostream& stream, ToolTipType type)
{
    static const char* const names[] = {"TTHeavyTank", "TTLightTank", "TTArtillery", "TTApc", "TTScoutCar",
        "TTFighter", "TTDiveBomber", "TTBomber", "TTAAGun", "TTStationaryMG", "TTDestroyer", "TTBattleship",
        "TTCarrier", "TTSubmarine", "TTLcvp", "", "TTBF110", "TTMosquito", "TTATGun", "TTArmoredCar",
        "TTSturmGeschutz", "TTM3GMC"};
    const int value = static_cast<int>(type);
    if (value >= 0 && value < 22 && value != 15) stream << names[value];
    return stream;
}

// ELF 0x08580820: only the four individual trigger values have text forms.
std::ostream& operator<<(std::ostream& stream, TriggerType type)
{
    switch (static_cast<int>(type))
    {
    case 0: stream << "TTYNone"; break;
    case 1: stream << "TTYTime"; break;
    case 2: stream << "TTYFire"; break;
    case 4: stream << "TTYMove"; break;
    }
    return stream;
}

// ELF 0x08580890: every one-character token is normalized with atoi and the writer.
// Unknown tokens and failed extractions leave the destination unchanged.
std::istream& operator>>(std::istream& stream, TriggerType& type)
{
    std::string token;
    stream >> token;
    std::ostringstream normalized;
    if (token.length() == 1)
    {
        normalized << static_cast<TriggerType>(std::atoi(token.c_str()));
        token = normalized.str();
    }
    if (equalsIgnoreCase(token, "TTYNone")) type = static_cast<TriggerType>(0);
    else if (equalsIgnoreCase(token, "TTYTime")) type = static_cast<TriggerType>(1);
    else if (equalsIgnoreCase(token, "TTYMove")) type = static_cast<TriggerType>(4);
    else if (equalsIgnoreCase(token, "TTYFire")) type = static_cast<TriggerType>(2);
    return stream;
}

// BF2.exe 0x50871A: exact full or short names, no numeric arm; unknown tokens select 22.
std::istream& operator>>(std::istream& stream, ToolTipType& type)
{
    static const char* const names[] = {"HeavyTank", "LightTank", "Artillery", "Apc", "ScoutCar",
        "Fighter", "DiveBomber", "Bomber", "AAGun", "StationaryMG", "Destroyer", "Battleship",
        "Carrier", "Submarine", "Lcvp", "DefGun", "BF110", "Mosquito", "ATGun", "ArmoredCar",
        "SturmGeschutz", "M3GMC"};
    std::string token;
    stream >> token;
    type = static_cast<ToolTipType>(22);
    for (int i = 0; i < 22; ++i)
        if (token == names[i] || token == std::string("TT") + names[i])
        { type = static_cast<ToolTipType>(i); break; }
    return stream;
}

// BF2.exe 0x5068F8/0x508E90: case-insensitive names and exact decimal -1..3.
std::ostream& operator<<(std::ostream& stream, CameraShakeTriggers type)
{
    static const char* const names[] = {"CstNoShake", "CstExplosion", "CstMachinegun", "CstHitShake", "CstDieShake"};
    const int value = static_cast<int>(type);
    if (value >= -1 && value <= 3) stream << names[value + 1];
    return stream;
}

std::istream& operator>>(std::istream& stream, CameraShakeTriggers& type)
{
    std::string token;
    stream >> token;
    if (token.size() == 1)
    {
        std::ostringstream text;
        text << static_cast<CameraShakeTriggers>(std::atoi(token.c_str()));
        token = text.str();
    }
    static const char* const names[] = {"CstNoShake", "CstExplosion", "CstMachinegun", "CstHitShake", "CstDieShake"};
    for (int i = 0; i < 5; ++i)
        if (equalsIgnoreCase(token, names[i]) || token == std::to_string(i - 1))
        { type = static_cast<CameraShakeTriggers>(i - 1); break; }
    return stream;
}

// Publishes an unsigned constant to all consoles using standard stream formatting.
void addConstantHelper(const std::string& name, unsigned int value)
{
    std::ostringstream text;
    text << value;
    io::addConstantToAllConsoles(name, text.str());
}

// The PCO serializer's two vocabulary writers live in this TU in both retail ports. VehicleCategory
// leaves an out-of-range value blank (ELF 0x857CDF0 / PE 0x47D280); VehicleType maps every
// unhandled value, including the intentional hole at 15, to VTNoVehicleType (ELF 0x857D3F0 /

// BF2.exe 0x005066D7.
std::ostream& operator<<(std::ostream& stream, VehicleCategory category)
{
    switch (static_cast<int>(category))
    {
    case 0: stream << "VCLand";              break;
    case 1: stream << "VCSea";               break;
    case 2: stream << "VCAir";               break;
    case 3: stream << "VCHelicopter";        break;
    case 4: stream << "VCNoVehicleCategory"; break;
    default:                                  break;
    }
    return stream;
}

// . Unlike most engine enum readers this one is case-sensitive, accepts both the
// prefixed and short spellings, and maps every unknown token to VCNoVehicleCategory. A one-byte
// numeric token first round-trips through the writer; only 0..4 therefore survive normalization.
std::istream& operator>>(std::istream& stream, VehicleCategory& category)
{
    std::string token;
    stream >> token;
    if (token.length() == 1)
    {
        int numeric = 0;
        if (std::sscanf(token.c_str(), "%d", &numeric) == 1)
        {
            std::ostringstream normalized;
            normalized << static_cast<VehicleCategory>(numeric);
            token = normalized.str();
        }
    }

    if (token == "VCLand" || token == "Land")
        category = static_cast<VehicleCategory>(0);
    else if (token == "VCSea" || token == "Sea")
        category = static_cast<VehicleCategory>(1);
    else if (token == "VCAir" || token == "Air")
        category = static_cast<VehicleCategory>(2);
    else if (token == "VCHelicopter" || token == "Helicopter")
        category = static_cast<VehicleCategory>(3);
    else
        category = static_cast<VehicleCategory>(4);
    return stream;
}

// / 0x47F7B0. The range metadata deliberately extends one value past the named
// vocabulary; 6 therefore remains unnamed and an input spelling that normalizes to it leaves the
// destination unchanged.
// BF2.exe 0x0050697B.
std::ostream& operator<<(std::ostream& stream, RemoteControlledObjectType type)
{
    switch (static_cast<int>(type))
    {
    case 0: stream << "RCNone";           break;
    case 1: stream << "RCArtillery";      break;
    case 2: stream << "RCSatellite";      break;
    case 3: stream << "RCUav";            break;
    case 4: stream << "RCHorizontalTurn"; break;
    case 5: stream << "RCVerticalTurn";   break;
    // [CHOSEN, not recovered] docs/command-assets.md: what a mod can give its commander besides. The original keeps RCNone.
    case RCStrike:   stream << "RCStrike";   break;
    case RCDrop:     stream << "RCDrop";     break;
    case RCRecon:    stream << "RCRecon";    break;
    case RCJammer:   stream << "RCJammer";   break;
    case RCParadrop: stream << "RCParadrop"; break;
    case RCGunship:  stream << "RCGunship";  break;
    default:                               break;
    }
    return stream;
}

std::istream& operator>>(std::istream& stream, RemoteControlledObjectType& type)
{
    std::string token;
    stream >> token;
    if (token.length() == 1)
    {
        std::ostringstream normalized;
        normalized << static_cast<RemoteControlledObjectType>(std::atoi(token.c_str()));
        token = normalized.str();
    }

    if (equalsIgnoreCase(token, "RCNone"))
        type = RCNone;
    else if (equalsIgnoreCase(token, "RCArtillery"))
        type = RCArtillery;
    else if (equalsIgnoreCase(token, "RCSatellite"))
        type = RCSatellite;
    else if (equalsIgnoreCase(token, "RCUav"))
        type = RCUav;
    else if (equalsIgnoreCase(token, "RCHorizontalTurn"))
        type = RCHorizontalTurn;
    else if (equalsIgnoreCase(token, "RCVerticalTurn"))
        type = RCVerticalTurn;
    else if (equalsIgnoreCase(token, "RCStrike"))
        type = RCStrike;
    else if (equalsIgnoreCase(token, "RCDrop"))
        type = RCDrop;
    else if (equalsIgnoreCase(token, "RCRecon"))
        type = RCRecon;
    else if (equalsIgnoreCase(token, "RCJammer"))
        type = RCJammer;
    else if (equalsIgnoreCase(token, "RCParadrop"))
        type = RCParadrop;
    else if (equalsIgnoreCase(token, "RCGunship"))
        type = RCGunship;
    return stream;
}

// BF2.exe 0x0050671B; dedicated PE 0x0047D310. Invalid values emit VTNoVehicleType.
std::ostream& operator<<(std::ostream& stream, VehicleType type)
{
    switch (static_cast<int>(type))
    {
    case 0:  stream << "VTHeavyTank";           break;
    case 1:  stream << "VTLightTank";           break;
    case 2:  stream << "VTArtillery";           break;
    case 3:  stream << "VTApc";                 break;
    case 4:  stream << "VTScoutCar";            break;
    case 5:  stream << "VTFighter";             break;
    case 6:  stream << "VTDiveBomber";          break;
    case 7:  stream << "VTBomber";              break;
    case 8:  stream << "VTAAGun";               break;
    case 9:  stream << "VTStationaryMG";        break;
    case 10: stream << "VTDestroyer";           break;
    case 11: stream << "VTBattleship";          break;
    case 12: stream << "VTCarrier";             break;
    case 13: stream << "VTSubmarine";           break;
    case 14: stream << "VTLcvp";                break;
    case 16: stream << "VTLevelBomber";         break;
    case 17: stream << "VTArmoredCar";          break;
    case 18: stream << "VTTankHunter";          break;
    case 19: stream << "VTATGun";               break;
    case 20: stream << "VTAA";                  break;
    case 21: stream << "VTBoat";                break;
    case 22: stream << "VTHelicopterAttack";    break;
    case 23: stream << "VTHelicopterTransport"; break;
    case 24: stream << "VTSniper";              break;
    case 25: stream << "VTInfantry";            break;
    default: stream << "VTNoVehicleType";        break;
    }
    return stream;
}

// Reads a case-sensitive prefixed or short vehicle-type token. Unknown and numeric tokens select VTNoVehicleType.
// The reader accepts DefGun, but the writer emits that value as VTNoVehicleType, so it does not round-trip.
std::istream& operator>>(std::istream& stream, VehicleType& type)
{
    std::string token;
    stream >> token;
    if (token == "VTHeavyTank" || token == "HeavyTank")
        type = static_cast<VehicleType>(0);
    else if (token == "VTLightTank" || token == "LightTank")
        type = static_cast<VehicleType>(1);
    else if (token == "VTArtillery" || token == "Artillery")
        type = static_cast<VehicleType>(2);
    else if (token == "VTApc" || token == "Apc")
        type = static_cast<VehicleType>(3);
    else if (token == "VTScoutCar" || token == "ScoutCar")
        type = static_cast<VehicleType>(4);
    else if (token == "VTFighter" || token == "Fighter")
        type = static_cast<VehicleType>(5);
    else if (token == "VTDiveBomber" || token == "DiveBomber")
        type = static_cast<VehicleType>(6);
    else if (token == "VTBomber" || token == "Bomber")
        type = static_cast<VehicleType>(7);
    else if (token == "VTAAGun" || token == "AAGun")
        type = static_cast<VehicleType>(8);
    else if (token == "VTStationaryMG" || token == "StationaryMG")
        type = static_cast<VehicleType>(9);
    else if (token == "VTDestroyer" || token == "Destroyer")
        type = static_cast<VehicleType>(10);
    else if (token == "VTBattleship" || token == "Battleship")
        type = static_cast<VehicleType>(11);
    else if (token == "VTCarrier" || token == "Carrier")
        type = static_cast<VehicleType>(12);
    else if (token == "VTSubmarine" || token == "Submarine")
        type = static_cast<VehicleType>(13);
    else if (token == "VTLcvp" || token == "Lcvp")
        type = static_cast<VehicleType>(14);
    else if (token == "VTDefGun" || token == "DefGun")                    // the writer's hole
        type = static_cast<VehicleType>(15);
    else if (token == "VTLevelBomber" || token == "LevelBomber")
        type = static_cast<VehicleType>(16);
    else if (token == "VTArmoredCar" || token == "ArmoredCar")
        type = static_cast<VehicleType>(17);
    else if (token == "VTTankHunter" || token == "TankHunter")
        type = static_cast<VehicleType>(18);
    else if (token == "VTATGun" || token == "ATGun")
        type = static_cast<VehicleType>(19);
    else if (token == "VTHelicopterAttack" || token == "HelicopterAttack")     // 22 before 21/20
        type = static_cast<VehicleType>(22);
    else if (token == "VTHelicopterTransport" || token == "HelicopterTransport")
        type = static_cast<VehicleType>(23);
    else if (token == "VTBoat" || token == "Boat")
        type = static_cast<VehicleType>(21);
    else if (token == "VTAA" || token == "AA")
        type = static_cast<VehicleType>(20);
    else if (token == "VTSniper" || token == "Sniper")
        type = static_cast<VehicleType>(24);
    else if (token == "VTInfantry" || token == "Infantry")
        type = static_cast<VehicleType>(25);
    else
    {
        if (token != "VTNoVehicleType")
            (void)(token == "NoVehicleType");                                // dead test, shipped
        type = static_cast<VehicleType>(26);
    }
    return stream;
}

// Kit-type conversion accepts the seven standard world kit types. Unknown tokens select 13; values above 6 print nothing.
// The AI kit parser supports additional types and is a separate contract.
std::ostream& operator<<(std::ostream& stream, KitType type)
{
    switch (static_cast<int>(type))
    {
    case 0: stream << "KTSpecops"; break;
    case 1: stream << "KTSniper"; break;
    case 2: stream << "KTAssault"; break;
    case 3: stream << "KTSupport"; break;
    case 4: stream << "KTEngineer"; break;
    case 5: stream << "KTMedic"; break;
    case 6: stream << "KTAT"; break;
    default: break;
    }
    return stream;
}

// One token, compared case-sensitively against the prefixed name, the bare name and the number;
// an unknown token stores 13 without introducing a stream error.
std::istream& operator>>(std::istream& stream, KitType& type)
{
    std::string token;
    stream >> token;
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
    else
        type = static_cast<KitType>(13);
    return stream;
}

// BF2.exe 0x005068C8; dedicated PE 0x0047D840. Out-of-range values emit no token.
std::ostream& operator<<(std::ostream& stream, MaskObjectType type)
{
    switch (static_cast<int>(type))
    {
    case 0: stream << "MOTNightVisionGoggles"; break;
    case 1: stream << "MOTGasMask"; break;
    case 2: stream << "MOTNoMask"; break;
    default: break;
    }
    return stream;
}

// . Case-sensitive names, short names and numeric tokens;
// an unknown token selects NoMask without introducing a stream error.
std::istream& operator>>(std::istream& stream, MaskObjectType& type)
{
    std::string token;
    stream >> token;
    if (token == "MOTNightVisionGoggles" || token == "NightVisionGoggles" || token == "0")
        type = static_cast<MaskObjectType>(0);
    else if (token == "MOTGasMask" || token == "GasMask" || token == "1")
        type = static_cast<MaskObjectType>(1);
    else
    {
        if (token != "MOTNoMask" && token != "NoMask")
            (void)(token == "2");
        type = static_cast<MaskObjectType>(2);
    }
    return stream;
}

// Zero-layout bridge for generated bindings whose retail executors read/write protected template
// fields directly. It is friended by only the six templates represented here; no invented public
// gameplay accessor is added to their ABI.
struct GameTemplateConsoleAccess
{
    static MaskObjectTemplate* maskObject()
    {
        return static_cast<MaskObjectTemplate*>(getActiveTemplate(CID_MaskObjectTemplate));
    }
    static Vec3 getMaskOffset()
    {
#if !DEDICATED
        return maskObject()->getMaskOffset();
#else
        return maskObject()->m_maskOffset;
#endif
    }
    // ELF 0x086252F0; client/dedicated PE 0x0052683C/0x004AF2C0: snapshot before selection.
    static void setMaskOffset(Vec3 value)
    {
#if !DEDICATED
        const auto copied = copyConsoleValueVector(value);
        maskObject()->setMaskOffset(copied);
#else
        maskObject()->m_maskOffset = value;
#endif
    }

    // GrapplingHookRopeTemplate rope constants. The dedicated PE template ctor writes them at
    // +0x240..+0x294 and each generated ConsoleClass executor stores/loads its float directly
    // (PE gate sub_4BC4A0 = getActiveTemplate(40013)).
    static GrapplingHookRopeTemplate* grapplingHookRope()
    {
        return static_cast<GrapplingHookRopeTemplate*>(
            getActiveTemplate(CID_GrapplingHookRopeTemplate));
    }
    static float getMaxRopeLength() { return grapplingHookRope()->m_maxRopeLength; }
    static void setMaxRopeLength(float value) { grapplingHookRope()->m_maxRopeLength = value; }
    static int getNumberOfLinks() { return grapplingHookRope()->m_numberOfLinks; }
    static void setNumberOfLinks(int value) { grapplingHookRope()->m_numberOfLinks = value; }
    static float getThrowStrength() { return grapplingHookRope()->m_throwStrength; }
    static void setThrowStrength(float v) { grapplingHookRope()->m_throwStrength = v; }
    static float getUpThrowBoost() { return grapplingHookRope()->m_upThrowBoost; }
    static void setUpThrowBoost(float v) { grapplingHookRope()->m_upThrowBoost = v; }
    static float getDegradeThrowStrength() { return grapplingHookRope()->m_degradeThrowStrength; }
    static void setDegradeThrowStrength(float v) { grapplingHookRope()->m_degradeThrowStrength = v; }
    static float getThrowStrength2() { return grapplingHookRope()->m_throwStrength2; }
    static void setThrowStrength2(float v) { grapplingHookRope()->m_throwStrength2 = v; }
    static float getUpThrowBoost2() { return grapplingHookRope()->m_upThrowBoost2; }
    static void setUpThrowBoost2(float v) { grapplingHookRope()->m_upThrowBoost2 = v; }
    static float getDegradeThrowStrength2() { return grapplingHookRope()->m_degradeThrowStrength2; }
    static void setDegradeThrowStrength2(float v) { grapplingHookRope()->m_degradeThrowStrength2 = v; }
    static float getDropStrength() { return grapplingHookRope()->m_dropStrength; }
    static void setDropStrength(float v) { grapplingHookRope()->m_dropStrength = v; }
    static float getUpDropBoost() { return grapplingHookRope()->m_upDropBoost; }
    static void setUpDropBoost(float v) { grapplingHookRope()->m_upDropBoost = v; }
    static float getDegradeDropStrength() { return grapplingHookRope()->m_degradeDropStrength; }
    static void setDegradeDropStrength(float v) { grapplingHookRope()->m_degradeDropStrength = v; }
    static float getLinkAttachMovement() { return grapplingHookRope()->m_linkAttachMovement; }
    static void setLinkAttachMovement(float v) { grapplingHookRope()->m_linkAttachMovement = v; }
    static float getLinkAttachTime() { return grapplingHookRope()->m_linkAttachTime; }
    static void setLinkAttachTime(float v) { grapplingHookRope()->m_linkAttachTime = v; }
    static float getDismountCheckOffset() { return grapplingHookRope()->m_dismountCheckOffset; }
    static void setDismountCheckOffset(float v) { grapplingHookRope()->m_dismountCheckOffset = v; }
    static float getMinYNormal() { return grapplingHookRope()->m_minYNormal; }
    static void setMinYNormal(float v) { grapplingHookRope()->m_minYNormal = v; }
    static float getAttachClimberRadius() { return grapplingHookRope()->m_attachClimberRadius; }
    static void setAttachClimberRadius(float v) { grapplingHookRope()->m_attachClimberRadius = v; }
    static float getClimbingSpeed() { return grapplingHookRope()->m_climbingSpeed; }
    static void setClimbingSpeed(float v) { grapplingHookRope()->m_climbingSpeed = v; }
    static float getElasticity() { return grapplingHookRope()->m_elasticity; }
    static void setElasticity(float v) { grapplingHookRope()->m_elasticity = v; }
    static float getAirFriction() { return grapplingHookRope()->m_airFriction; }
    static void setAirFriction(float v) { grapplingHookRope()->m_airFriction = v; }
    static float getClimbableAngle() { return grapplingHookRope()->m_climbableAngle; }
    static void setClimbableAngle(float v) { grapplingHookRope()->m_climbableAngle = v; }
    static float getDismountAngle() { return grapplingHookRope()->m_dismountAngle; }
    static void setDismountAngle(float v) { grapplingHookRope()->m_dismountAngle = v; }
    static float getClimbersAttachForce() { return grapplingHookRope()->m_climbersAttachForce; }
    static void setClimbersAttachForce(float v) { grapplingHookRope()->m_climbersAttachForce = v; }
    static float getAwakeTime() { return grapplingHookRope()->m_awakeTime; }
    static void setAwakeTime(float v) { grapplingHookRope()->m_awakeTime = v; }

    // ObjectTemplate.timeout writes the GrapplingHookRope template's PE +0x240 word - the field the
    // rope consumer names its unused lifetime (GrapplingHookRopeTemplate::m_ropeUnusedLifetime).
    static float getRopeTimeout() { return grapplingHookRope()->m_ropeUnusedLifetime; }
    static void setRopeTimeout(float v) { grapplingHookRope()->m_ropeUnusedLifetime = v; }

    // ObjectTemplate.Timeout writes the Zipline template's PE +0x240 word, which
    // Zipline::updateTimeOut compares the live timer against (ZiplineTemplate::_float17C).
    static ZiplineTemplate* zipline() { return static_cast<ZiplineTemplate*>(getActiveTemplate(CID_ZiplineTemplate)); }
    static float getZiplineTimeout() { return zipline()->_float17C; }
    static void setZiplineTimeout(float v) { zipline()->_float17C = v; }

    // DropVehicleTemplate: the console field is the recovered m_destroyVehicleTime (PE +0x210).
    static DropVehicleTemplate* activeDropVehicleTemplate()
    {
        return static_cast<DropVehicleTemplate*>(getActiveTemplate(CID_DropVehicleTemplate));
    }
    static int getNoPassengerTimeToLive() { return activeDropVehicleTemplate()->m_destroyVehicleTime; }
    static void setNoPassengerTimeToLive(int v) { activeDropVehicleTemplate()->m_destroyVehicleTime = v; }
    static PlayerControlObjectTemplate* playerControlObject()
    {
        return static_cast<PlayerControlObjectTemplate*>(
            getActiveTemplate(CID_PlayerControlObjectTemplate));
    }
    static float getShakeFactor() { return playerControlObject()->m_shakeFactor; }
    static void setShakeFactor(float value) { playerControlObject()->m_shakeFactor = value; }
    static float getDamageForBeingOutSideWorld() { return playerControlObject()->m_damageForBeingOutSideWorld; }
    static void setDamageForBeingOutSideWorld(float value) { playerControlObject()->m_damageForBeingOutSideWorld = value; }
    static float getRegWhenMinInput() { return playerControlObject()->m_regWhenMinInput; }
    static void setRegWhenMinInput(float value) { playerControlObject()->m_regWhenMinInput = value; }
    // BF2.exe 0x52C60A/0x52C740 -> 0x402EE0; ELF 0x863BDA0/0x863C220.
    // [PLATFORM] PE selects zero for NaN; ELF retains it. Both preserve signed zero.
    static float clampSoundLevel(float value)
    {
#if defined(_WIN32)
        const float capped = value >= 1.0f ? 1.0f : value;
        return capped >= 0.0f ? capped : 0.0f;
#else
        return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
#endif
    }
    static float getGroundContactVolume() { return playerControlObject()->m_groundContactVolume; }
    static void setGroundContactVolume(float value)
    {
        PlayerControlObjectTemplate* const pco = playerControlObject();
        pco->m_groundContactVolume = clampSoundLevel(value);
    }
    static float getDamagedAmbientSoundLimit() { return playerControlObject()->m_damagedAmbientSoundLimit; }
    static void setDamagedAmbientSoundLimit(float value)
    {
        PlayerControlObjectTemplate* const pco = playerControlObject();
        pco->m_damagedAmbientSoundLimit = clampSoundLevel(value);
    }
    static io::PlayerInputMap getSpecialToggleWeaponInput()
    {
        return static_cast<io::PlayerInputMap>(playerControlObject()->m_specialToggleWeaponInput);
    }
    static void setSpecialToggleWeaponInput(io::PlayerInputMap input)
    {
        playerControlObject()->m_specialToggleWeaponInput = input;
    }
    static io::PlayerInputMap getRegulateYawInput()
    { return static_cast<io::PlayerInputMap>(playerControlObject()->m_regulateYawInput); }
    static void setRegulateYawInput(io::PlayerInputMap value)
    { playerControlObject()->m_regulateYawInput = value; }
    static io::PlayerInputMap getRegulatePitchInput()
    { return static_cast<io::PlayerInputMap>(playerControlObject()->m_regulatePitchInput); }
    static void setRegulatePitchInput(io::PlayerInputMap value)
    { playerControlObject()->m_regulatePitchInput = value; }
    static io::PlayerInputMap getRegulateRollInput()
    { return static_cast<io::PlayerInputMap>(playerControlObject()->m_regulateRollInput); }
    static void setRegulateRollInput(io::PlayerInputMap value)
    { playerControlObject()->m_regulateRollInput = value; }
    static io::PlayerInputMap getRegulateVerticalPosInput()
    { return static_cast<io::PlayerInputMap>(playerControlObject()->m_regulateVerticalPosInput); }
    static void setRegulateVerticalPosInput(io::PlayerInputMap value)
    { playerControlObject()->m_regulateVerticalPosInput = value; }
    static Vec2 getRegulateYaw()
    {
#if !DEDICATED
        return copyConsoleVector(playerControlObject()->m_regulateYaw);
#else
        return playerControlObject()->m_regulateYaw;
#endif
    }
    static void setRegulateYaw(const Vec2& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        playerControlObject()->setRegulateYaw(copied);
#else
        playerControlObject()->m_regulateYaw = value;
#endif
    }
    static Vec2 getRegulatePitch()
    {
#if !DEDICATED
        return copyConsoleVector(playerControlObject()->m_regulatePitch);
#else
        return playerControlObject()->m_regulatePitch;
#endif
    }
    static void setRegulatePitch(const Vec2& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        playerControlObject()->setRegulatePitch(copied);
#else
        playerControlObject()->m_regulatePitch = value;
#endif
    }
    static Vec2 getRegulateRoll()
    {
#if !DEDICATED
        return copyConsoleVector(playerControlObject()->m_regulateRoll);
#else
        return playerControlObject()->m_regulateRoll;
#endif
    }
    static void setRegulateRoll(const Vec2& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        playerControlObject()->setRegulateRoll(copied);
#else
        playerControlObject()->m_regulateRoll = value;
#endif
    }
    static Vec2 getRegulateVerticalPos()
    {
#if !DEDICATED
        return copyConsoleVector(playerControlObject()->m_regulateVerticalPos);
#else
        return playerControlObject()->m_regulateVerticalPos;
#endif
    }
    static void setRegulateVerticalPos(const Vec2& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        playerControlObject()->setRegulateVerticalPos(copied);
#else
        playerControlObject()->m_regulateVerticalPos = value;
#endif
    }
    static float getMaxVertRegAngle() { return playerControlObject()->m_maxVertRegAngle; }
    static void setMaxVertRegAngle(float value) { playerControlObject()->m_maxVertRegAngle = value; }
    static float getNoVertRegAngle() { return playerControlObject()->m_noVertRegAngle; }
    static void setNoVertRegAngle(float value) { playerControlObject()->m_noVertRegAngle = value; }
    static void setSoldierExitLocation(const Vec3& position, const Vec3& rotation)
    {
        playerControlObject()->setSoldierExitLocation(position, rotation);
    }
    static void seatInformation(const std::string& parent, const Vec3& position,
                                const Vec3& rotation)
    {
        playerControlObject()->seatInformation(parent, position, rotation);
    }
    static Vec3 getAltSoldierExitPosition()
    {
#if !DEDICATED
        return playerControlObject()->getAltSoldierExitPosition();
#else
        return playerControlObject()->m_altSoldierExitPosition;
#endif
    }
    static void setAltSoldierExitPosition(const Vec3& position)
    {
        playerControlObject()->m_altSoldierExitPosition = position;
    }
    static bool getHasRestrictedExit()
    {
        return playerControlObject()->m_hasRestrictedExit;
    }
    static void setHasRestrictedExit(bool restricted)
    {
        playerControlObject()->m_hasRestrictedExit = restricted;
    }
    static float getExitSpeedMod()
    {
        return playerControlObject()->m_positionalSpeedModifier;
    }
    static void setExitSpeedMod(float modifier)
    {
        playerControlObject()->m_positionalSpeedModifier = modifier;
    }
    static int getAutoUseAbility() { return playerControlObject()->m_autoUseAbility ? 1 : 0; }
    static void setAutoUseAbility(int value) { playerControlObject()->m_autoUseAbility = value != 0; }
    // ConsoleClass1043 / 1044 (see the binding block): both executors read and store the template
    // field raw (ELF +0x2BC / +0x2C0, BF2.exe +0x3A0 / +0x3A4); neither image has an accessor.
    static U32 getCockpitLod() { return playerControlObject()->m_cockpitLod; }
    static void setCockpitLod(U32 value) { playerControlObject()->m_cockpitLod = value; }
    static U32 getCockpitSubGeom() { return playerControlObject()->m_cockpitSubGeom; }
    static void setCockpitSubGeom(U32 value) { playerControlObject()->m_cockpitSubGeom = value; }

    // Sprint recovery, dissipation and factor keep only positive values; zero, negative and NaN inputs store positive zero.
    static float getPcoSprintRecoverTime() { return playerControlObject()->m_sprintRecoverTime; }
    static void setPcoSprintRecoverTime(float value)
    {
        PlayerControlObjectTemplate* const pco = playerControlObject();
        pco->m_sprintRecoverTime = (0.0f < value) ? value : 0.0f;
    }
    static float getPcoSprintDissipationTime() { return playerControlObject()->m_sprintDissipationTime; }
    static void setPcoSprintDissipationTime(float value)
    {
        PlayerControlObjectTemplate* const pco = playerControlObject();
        pco->m_sprintDissipationTime = (0.0f < value) ? value : 0.0f;
    }
    // [PLATFORM] sprintLimit clamps to [0, 1]. BF2.exe exec 0x52BECC pushes (v, 0.0f, 1.0f) to the
    // image's one float clamp 0x402EE0 (bf2_w32ded: exec 0x4B7540 -> 0x402500, the same body):
    // `fcomi st(1); fcmovnb` takes the upper bound first when v >= 1, then `fcomi st(2); fcmovb`
    // takes the lower bound when below - and fcomi sets CF for unordered too, so a NaN stores 0.
    // The ELF inlines `v < 0 ? 0 : (v > 1 ? 1 : v)` (0x863A0BC..0x863A0D3: ja / fcmovnbe), which
    // keeps a NaN. Signed zero survives both (-0 is neither below 0 nor above 1). The same split,
    // spelled the same way, as PlayerControlObjectTemplate::setListenerObstruction.
    static float getPcoSprintLimit() { return playerControlObject()->m_sprintLimit; }
    static void setPcoSprintLimit(float value)
    {
        PlayerControlObjectTemplate* const pco = playerControlObject();
#if defined(_WIN32)
        const float capped = value >= 1.0f ? 1.0f : value;
        pco->m_sprintLimit = capped >= 0.0f ? capped : 0.0f;
#else
        pco->m_sprintLimit = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
#endif
    }
    static float getPcoSprintFactor() { return playerControlObject()->m_sprintFactor; }
    static void setPcoSprintFactor(float value)
    {
        PlayerControlObjectTemplate* const pco = playerControlObject();
        pco->m_sprintFactor = (0.0f < value) ? value : 0.0f;
    }

    // Category bindings dispatch through the player-control template interface; integer getters are converted to the console enum.
    static VehicleCategory getPcoVehicleCategory()
    {
        return static_cast<VehicleCategory>(playerControlObject()->getVehicleCategory());
    }
    static void setPcoVehicleCategory(VehicleCategory category)
    {
        playerControlObject()->setVehicleCategory(category);
    }
    static VehicleCategory getPcoControlsCategory()
    {
        return static_cast<VehicleCategory>(playerControlObject()->getControlsCategory());
    }
    static void setPcoControlsCategory(VehicleCategory category)
    {
        playerControlObject()->setControlsCategory(category);
    }
    static void setPcoVehicleType(VehicleType type)
    {
        playerControlObject()->setVehicleType(type);
    }

    // Occupancy and exit-policy fields retail registers as plain ObjectTemplate properties, each
    // gated on CID_PlayerControlObjectTemplate (dedicated PE executors 0x4B78F0 etc. read/write the
    // raw field; disableSpawnPointsOnEnter normalizes its stored byte to 0/1).
    static bool getAllowDucking() { return playerControlObject()->m_allowDucking; }
    static void setAllowDucking(bool value) { playerControlObject()->m_allowDucking = value; }
    static bool getDisableInputWhileDucking()
    {
        return playerControlObject()->m_disableInputWhileDucking;
    }
    static void setDisableInputWhileDucking(bool value)
    {
        playerControlObject()->m_disableInputWhileDucking = value;
    }
    static bool getDontClearTeamOnExit() { return playerControlObject()->m_dontClearTeamOnExit; }
    static void setDontClearTeamOnExit(bool value)
    {
        playerControlObject()->m_dontClearTeamOnExit = value;
    }
    static bool getDestroyOnExit() { return playerControlObject()->m_destroyOnExit; }
    static void setDestroyOnExit(bool value) { playerControlObject()->m_destroyOnExit = value; }
    static bool getDontAllowExit() { return playerControlObject()->m_dontAllowExit; }
    static void setDontAllowExit(bool value) { playerControlObject()->m_dontAllowExit = value; }
    static bool getDisableSpawnPointsOnEnter()
    {
        return playerControlObject()->m_disableSpawnPointsOnEnter;
    }
    static void setDisableSpawnPointsOnEnter(bool value)
    {
        playerControlObject()->m_disableSpawnPointsOnEnter = value;
    }
    static bool getToggleWeapon() { return playerControlObject()->m_toggleWeapon; }
    static void setToggleWeapon(bool value) { playerControlObject()->m_toggleWeapon = value; }
    static bool getIsOpenVehicle() { return playerControlObject()->m_isOpenVehicle; }
    static void setIsOpenVehicle(bool value) { playerControlObject()->m_isOpenVehicle = value; }
    static int getCrewKitIndex() { return playerControlObject()->m_crewKitIndex; }
    static void setCrewKitIndex(int value) { playerControlObject()->m_crewKitIndex = value; }
    static float getBoundingRadiusModifierWhenOccupied()
    {
        return playerControlObject()->m_boundingRadiusModifierWhenOccupied;
    }
    static void setBoundingRadiusModifierWhenOccupied(float value)
    {
        playerControlObject()->m_boundingRadiusModifierWhenOccupied = value;
    }
    // addTargetObjectTypeToWatch appends to the watched-type set; duplicates collapse.
    static void addTargetObjectTypeToWatch(int type)
    {
        // ELF 0x08638F40: preserve the call to the template member.
        playerControlObject()->addTargetObjectTypeToWatch(type);
    }
    // Seat name and rotation limits dispatch through the template's own accessors, matching retail's
    // virtual seat-component set/get pair (dedicated PE executors 0x4B27B0 / 0x4B34A0 / 0x4B3670).
    static std::string getSeatParent() { return playerControlObject()->getSeatParent(); }
    static void setSeatParent(const std::string& value) { playerControlObject()->setSeatParent(value); }
    static float getSeatLeftRotationLimit()
    {
        return playerControlObject()->getSeatLeftRotationLimit();
    }
    static void setSeatLeftRotationLimit(float value)
    {
        playerControlObject()->setSeatLeftRotationLimit(value);
    }
    static float getSeatRightRotationLimit()
    {
        return playerControlObject()->getSeatRightRotationLimit();
    }
    static void setSeatRightRotationLimit(float value)
    {
        playerControlObject()->setSeatRightRotationLimit(value);
    }

    static SoldierTemplate* soldier()
    {
        return static_cast<SoldierTemplate*>(getActiveTemplate(CID_SoldierTemplate));
    }
    static void setSoldierGeometry1P(const std::string& value)
    {
        soldier()->m_geometry1P = value;
    }
    static void setSoldierGeometry3P(const std::string& value)
    {
        soldier()->m_geometry3P = value;
    }
    static float getSoldierSprintRecoverTime() { return soldier()->m_sprintRecoverTime; }
    static void setSoldierSprintRecoverTime(float value) { soldier()->m_sprintRecoverTime = value; }
    static float getSoldierSprintDissipationTime() { return soldier()->m_sprintDissipationTime; }
    static void setSoldierSprintDissipationTime(float value)
    {
        soldier()->m_sprintDissipationTime = value;
    }
    static float getSoldierSprintLimit() { return soldier()->m_sprintLimit; }
    static void setSoldierSprintLimit(float value) { soldier()->m_sprintLimit = value; }
    static float getSoldierSprintLossAtJump() { return soldier()->m_sprintLossAtJump; }
    static void setSoldierSprintLossAtJump(float value) { soldier()->m_sprintLossAtJump = value; }
    static float getSoldierGasMaskSprintFactor() { return soldier()->m_gasMaskSprintFactor; }
    static void setSoldierGasMaskSprintFactor(float value) { soldier()->m_gasMaskSprintFactor = value; }
    static float getSoldierRagdollLandedDelay() { return soldier()->m_ragdollLandedDelay; }
    static void setSoldierRagdollLandedDelay(float value) { soldier()->m_ragdollLandedDelay = value; }

    static SupplyObjectTemplate* supply()
    {
        return static_cast<SupplyObjectTemplate*>(getActiveTemplate(CID_SupplyObjectTemplate));
    }
    static float getSupplyRadius() { return supply()->radius; }
    static void setSupplyRadius(float value) { supply()->radius = value; }
    static int getSupplyTeam() { return supply()->team; }
    static void setSupplyTeam(int value) { supply()->team = value; }
    static bool getWorkOnVehicles() { return supply()->workOnVehicles; }
    static void setWorkOnVehicles(bool value) { supply()->workOnVehicles = value; }
    static bool getWorkOnSoldiers() { return supply()->workOnSoldiers; }
    static void setWorkOnSoldiers(bool value) { supply()->workOnSoldiers = value; }
    static float getHealSpeed() { return supply()->healSpeed; }
    static void setHealSpeed(float value) { supply()->healSpeed = value; }
    static float getDamageSpeed() { return supply()->damageSpeed; }
    static void setDamageSpeed(float value) { supply()->damageSpeed = value; }
    static float getRefillAmmoSpeed() { return supply()->refillAmmoSpeed; }
    static void setRefillAmmoSpeed(float value) { supply()->refillAmmoSpeed = value; }
    static float getRestoreSpeed() { return supply()->restoreSpeed; }
    static void setRestoreSpeed(float value) { supply()->restoreSpeed = value; }
    static float getHealStorageSize() { return supply()->healStorageSize; }
    static void setHealStorageSize(float value) { supply()->healStorageSize = value; }
    static float getAmmoStorageSize() { return supply()->ammoStorageSize; }
    static void setAmmoStorageSize(float value) { supply()->ammoStorageSize = value; }
    static float getSharedStorageSize() { return supply()->sharedStorageSize; }
    static void setSharedStorageSize(float value) { supply()->sharedStorageSize = value; }
    static bool getDestroyWhenEmptyStorage() { return supply()->destroyWhenEmptyStorage; }
    static void setDestroyWhenEmptyStorage(bool value) { supply()->destroyWhenEmptyStorage = value; }
    static bool getTeamFromClosestCP() { return supply()->teamFromClosestCP; }
    static void setTeamFromClosestCP(bool value) { supply()->teamFromClosestCP = value; }
    static bool getVisibleOn3dMap() { return supply()->visibleOn3dMap; }
    static void setVisibleOn3dMap(bool value) { supply()->visibleOn3dMap = value; }
    static int get3dMapIcon() { return supply()->mapIcon3d; }
    static void set3dMapIcon(int value) { supply()->mapIcon3d = value; }
    static void addVehicleType(VehicleCategory category)
    {
        supply()->vehicleTypes.push_back(static_cast<int>(category));
    }

    static TargetObjectTemplate* target()
    {
        return static_cast<TargetObjectTemplate*>(getActiveTemplate(CID_TargetObjectTemplate));
    }
    static TargetType getTargetType() { return static_cast<TargetType>(target()->targetType); }
    static void setTargetType(TargetType value) { target()->targetType = static_cast<int>(value); }
    static float getTargetTimeToLive() { return target()->timeToLive; }
    static void setTargetTimeToLive(float value) { target()->setTimeToLive(value); }
    static bool getDisableWhenEmptyVehicle() { return target()->disableWhenEmptyVehicle; }
    static void setDisableWhenEmptyVehicle(bool value) { target()->disableWhenEmptyVehicle = value; }
    static float getDisableWhenEmptyVehicleDelay() { return target()->disableWhenEmptyVehicleDelay; }
    static void setDisableWhenEmptyVehicleDelay(float value)
    {
        target()->disableWhenEmptyVehicleDelay = value;
    }
    static bool getDisableWhenWreck() { return target()->disableWhenWreck; }
    static void setDisableWhenWreck(bool value) { target()->disableWhenWreck = value; }

    static RemoteControlledObjectTemplate* remote()
    {
        return static_cast<RemoteControlledObjectTemplate*>(
            getActiveTemplate(CID_RemoteControlledObjectTemplate));
    }
    static RemoteControlledObjectType getRemoteType()
    {
        return static_cast<RemoteControlledObjectType>(remote()->rcType);
    }
    static void setRemoteType(RemoteControlledObjectType value)
    {
        remote()->rcType = static_cast<int>(value);
        std::ostringstream name;                // [CHOSEN, not recovered] docs/command-assets.md
        name << value;
        if (value >= RCStrike && !ObjectTemplateManager::isOfItsOwn(remote()->getId()))
        {
            // The number of every other template goes over the network: whoever has not this one would take each that comes after it for its neighbour.
            remote()->rcType = RCNone;
            modlog::wrong("Scripts: %s: ObjectTemplate.rcType: %s is for a template of the class CommanderAsset: ObjectTemplate.create CommanderAsset %s", modlog::where().c_str(),
                          name.str().c_str(), remote()->getName().c_str());
            return;
        }
        command::templateIs(remote()->getName(), name.str());
    }
    static float getMinTimeBetweenActivation() { return remote()->minTimeBetweenActivation; }
    static void setMinTimeBetweenActivation(float value) { remote()->minTimeBetweenActivation = value; }
    static std::string getUavVehicleTemplate() { return remote()->uavVehicleTemplate; }
    static void setUavVehicleTemplate(const std::string& value) { remote()->uavVehicleTemplate = value; }
    static float getUavVehicleSpeed() { return remote()->uavVehicleSpeed; }
    static void setUavVehicleSpeed(float value) { remote()->uavVehicleSpeed = value; }
    static float getUavVehicleRadius() { return remote()->uavVehicleRadius; }
    static void setUavVehicleRadius(float value) { remote()->uavVehicleRadius = value; }
    static float getUavVehicleFlightHeight() { return remote()->uavVehicleFlightHeight; }
    static void setUavVehicleFlightHeight(float value) { remote()->uavVehicleFlightHeight = value; }
    static float getUavVehicleSampleResolution() { return remote()->uavVehicleSampleResolution; }
    static void setUavVehicleSampleResolution(float value)
    {
        remote()->uavVehicleSampleResolution = value;
    }

    static TurnableRemoteControlledObjectTemplate* turnable()
    {
        return static_cast<TurnableRemoteControlledObjectTemplate*>(
            getActiveTemplate(CID_TurnableRemoteControlledObjectTemplate));
    }
    static float getTurnVelocity() { return turnable()->turnVelocity; }
    static void setTurnVelocity(float value) { turnable()->turnVelocity = value; }

    // Kit console field access.
    static KitTemplate* kit()
    {
        return static_cast<KitTemplate*>(getActiveTemplate(CID_KitTemplate));
    }
    static int   getKitGeometry() { return kit()->m_defaultGeomIndex; }              // +408
    static void  setKitGeometry(int v) { kit()->m_defaultGeomIndex = v; }
    static float getKitTimeToLiveAfterDeath() { return kit()->m_timeToLiveAfterDeath; }   // +412
    static void  setKitTimeToLiveAfterDeath(float v) { kit()->m_timeToLiveAfterDeath = v; }
    // ConsoleClass952 kitType goes through the template's own pair - getKitType 0x8186420 and
    // setKitType 0x8186400 (its executor 0x86211E0 calls both by name); the field is +416.
    static KitType getKitType() { return static_cast<KitType>(kit()->getKitType()); }
    static void    setKitType(KitType v) { kit()->setKitType(static_cast<int>(v)); }
    static int   getKitTeam() { return kit()->m_kitTeam; }                           // +420
    static void  setKitTeam(int v) { kit()->m_kitTeam = v; }
    static int   getKitUnlockIndex() { return kit()->m_creationIndex; }              // +424
    static void  setKitUnlockIndex(int v) { kit()->m_creationIndex = v; }
    static int   getKitDefaultWeaponIndex() { return kit()->m_defaultWeaponIndex; }  // +428
    static void  setKitDefaultWeaponIndex(int v) { kit()->m_defaultWeaponIndex = v; }
    static int   getKitDropGeom() { return kit()->m_dropGeom; }                      // +432
    static void  setKitDropGeom(int v) { kit()->m_dropGeom = v; }
    static const std::string& getKitDropHeadwear() { return kit()->m_dropHeadwear; } // +436, get raw
    static void  setKitDropHeadwear(const std::string& v) { kit()->setDropHeadwear(v); }
    static float getKitSprintStaminaDissipationFactor()                              // +440
        { return kit()->m_sprintStaminaDissipationFactor; }
    static void  setKitSprintStaminaDissipationFactor(float v)
        { kit()->m_sprintStaminaDissipationFactor = v; }
    // GET reads +456 raw; SET goes through the accessor because it also writes the /30 companion
    // at +460 - and aborts at 0.2 or more. See KitTemplate.cpp.
    static float getKitAbilityRestoreRate() { return kit()->m_abilityRestoreRate; }  // +456
    static void  setKitAbilityRestoreRate(float v) { kit()->setAbilityRestoreRate(v); }
    static int   getKitAbilityInVehicleMaterial() { return kit()->m_abilityInVehicleMaterial; } // +464
    static void  setKitAbilityInVehicleMaterial(int v) { kit()->m_abilityInVehicleMaterial = v; }
    static float getKitAbilityInVehicleStrength() { return kit()->m_abilityInVehicleStrength; } // +468
    static void  setKitAbilityInVehicleStrength(float v) { kit()->m_abilityInVehicleStrength = v; }
    static float getKitAbilityInVehicleRadius() { return kit()->m_abilityInVehicleRadius; }     // +472
    static void  setKitAbilityInVehicleRadius(float v) { kit()->m_abilityInVehicleRadius = v; }
    static void  addKitVehicleMod(std::string name, int mod) { kit()->addKitVehicleMod(name, mod); }

    // Typed access to destroyable-object settings.
    static DestroyableObjectTemplate* destroyable()
    {
        return static_cast<DestroyableObjectTemplate*>(
            getActiveTemplate(CID_DestroyableObjectTemplate));
    }
    static bool  getUsedByAi() { return destroyable()->usedByAi; }                   // +0x188
    static void  setUsedByAi(bool v) { destroyable()->usedByAi = v; }
    static bool  getInitiallyWalkable() { return destroyable()->initiallyWalkable; } // +0x189
    static void  setInitiallyWalkable(bool v) { destroyable()->initiallyWalkable = v; }
    // minCorner/maxCorner are float[3] on the class, not Vec3 - the console metadata says Vec3 and
    // the executor moves three dwords, which is the same thing laid out differently.
    static Vec3  getMinCorner()
    {
        const float* c = destroyable()->minCorner;
        Vec3 out;
        out.x = c[0]; out.y = c[1]; out.z = c[2];
        return out;
    }
    // ELF 0x086184E0; client/dedicated PE 0x00523081/0x004A9EE0.
    static void  setMinCorner(Vec3 v)
    {
        float* c = destroyable()->minCorner;
        c[0] = v.x; c[1] = v.y; c[2] = v.z;
    }
    static Vec3  getMaxCorner()
    {
        const float* c = destroyable()->maxCorner;
        Vec3 out;
        out.x = c[0]; out.y = c[1]; out.z = c[2];
        return out;
    }
    // ELF 0x08618A60; client/dedicated PE 0x00523231/0x004AA140.
    static void  setMaxCorner(Vec3 v)
    {
        float* c = destroyable()->maxCorner;
        c[0] = v.x; c[1] = v.y; c[2] = v.z;
    }

    // Antenna console fields, including the two-component sway-angle limit.
    static AntennaObjectTemplate* antenna()
    {
        return static_cast<AntennaObjectTemplate*>(getActiveTemplate(CID_AntennaObjectTemplate));
    }
    static Vec2  getAntennaMaxSwayAngle()                                            // +0x16C
    {
        const float* a = antenna()->maxSwayAngle;
        Vec2 out;
        out.x = a[0]; out.y = a[1];
        return out;
    }
    // ELF 0x085C0820; client/dedicated PE 0x0050CBBF/0x00487DE0.
    static void  setAntennaMaxSwayAngle(Vec2 v)
    {
        float* a = antenna()->maxSwayAngle;
        a[0] = v.x; a[1] = v.y;
    }
    static float getAntennaStiffness() { return antenna()->stiffness; }              // +0x174
    static void  setAntennaStiffness(float v) { antenna()->stiffness = v; }
    static float getAntennaDamping() { return antenna()->damping; }                  // +0x178
    static void  setAntennaDamping(float v) { antenna()->damping = v; }
    static float getAntennaAccelerationFactor() { return antenna()->accelerationFactor; }  // +0x17C
    static void  setAntennaAccelerationFactor(float v) { antenna()->accelerationFactor = v; }
    static float getAntennaSpeedFactor() { return antenna()->speedFactor; }          // +0x180
    static void  setAntennaSpeedFactor(float v) { antenna()->speedFactor = v; }

    // ItemContainerTemplate
    static ItemContainerTemplate* itemContainer()
    {
        return static_cast<ItemContainerTemplate*>(getActiveTemplate(CID_ItemContainerTemplate));
    }
    static int   getUnlockLevel() { return itemContainer()->m_unlockLevel; }         // +400
    static void  setUnlockLevel(int v) { itemContainer()->m_unlockLevel = v; }
    static void  replaceItem(const std::string& item) { itemContainer()->replaceItem(item); }
};

namespace {

// Shared registration tag for game-template and weapon console bindings; matched by string value.
const char* const kObjTemplGameConsoleTag = "world.objTemplGame";

// The six Trigger bindings narrow the cursor the same way (ConsoleClass1198's isObjectActive,
// ): the active template, but only if it IS-A TriggerTemplate.
TriggerTemplate* activeTrigger()
{
    return static_cast<TriggerTemplate*>(getActiveTemplate(CID_TriggerTemplate));
}

// chance SET (ConsoleClass1200 exec 0x864EA40-ish): the ONE of the six that goes through an
// accessor - TriggerTemplate::setChance clamps to [0, 1]. GET reads the field raw (+0x18C).
void objTemplTriggerChanceSet(float v)
{
    activeTrigger()->setChance(v);
}

} // namespace

// The game-object template block - SetConsoleClassDefaults("ObjectTemplate", 2, 9) at 0x8586958.

// Stock vehicle seats opt into passive kit abilities with an integer normalized to a Boolean.
// ELF defaults 0x085933A2.

// ELF defaults 0x08586958.

// Occupant entry/exit policy, ducking and seat setup. Retail registers each as a plain ObjectTemplate
// property (or, for addTargetObjectTypeToWatch, a one-int method) gated on CID_PlayerControlObjectTemplate.
// ELF defaults 0x085933A2.

// ConsoleClass1033: ELF 0x08631FA0, direct +0x208 float; BF2.exe 0x00529DFB, +0x2D0.

// ELF ConsoleClass1003, executor 0x0862C480: ObstacleTemplate float +0x17C.

// ELF ConsoleClass1016, executor 0x0862D1A0: PCO virtual +0x1FC/+0x200.

// BF2.exe executors 0x52D170/0x52D28D/0x52D3AA/0x52D5E4/0x52D82A;
// dedicated PE 0x4B9210/0x4B93D0/0x4B9590/0x4B9910/0x4B9CB0.
// These are the placement and entry fields read by ZiplineTemplate, not per-rope state.

// Destroyable-window bundle fields exposed as plain ObjectTemplate properties.
namespace {
DestroyableWindowsBundleTemplate* activeDestroyableWindowsBundle()
{
    return static_cast<DestroyableWindowsBundleTemplate*>(
        getActiveTemplate(CID_DestroyableWindowsBundleTemplate));
}
void setWindowSizeVector(Vec3 value)
{
#if !DEDICATED
    const Vec3 copied = copyConsoleValueVector(value); // BF2.exe 0x52353B..0x52355C
    activeDestroyableWindowsBundle()->setWindowSizeVector(copied);
#else
    activeDestroyableWindowsBundle()->windowSizeVector = value;
#endif
}
Vec3 getWindowSizeVector()
{
#if !DEDICATED
    return activeDestroyableWindowsBundle()->getWindowSizeVector();
#else
    return activeDestroyableWindowsBundle()->windowSizeVector;
#endif
}
// PE executor 0x4AAB70 writes the window count; the value is the int at template +568
// (openBF2 DestroyableWindowsBundleTemplate::numWindows at +0x188).
void objectTemplateSetNumWindows(int count)
{
    activeDestroyableWindowsBundle()->numWindows = count;
}
} // namespace
// ELF defaults 0x08598FB5.

// BF2.exe 0x523395: separate from the destroyable-object and dynamic-bundle overloads.

// Stock parachutes preserve the soldier's camera pitch when entering and leaving the seat.

// BF2.exe 0x529E5A/0x529EFE: player-control secondary interface, ranged -1..3.
namespace {
CameraShakeTriggers getVehicleShake()
{ return static_cast<CameraShakeTriggers>(GameTemplateConsoleAccess::playerControlObject()->getVehicleCameraShake()); }
void setVehicleShake(CameraShakeTriggers value)
{ GameTemplateConsoleAccess::playerControlObject()->setVehicleCameraShake(value); }
}

// BF2.exe 0x535EE2/0x535F53: set-only method on the player-control secondary interface.
namespace {
class ConsoleSetToolTipType : public ConsoleObjectBaseImpl
{
public:
    ConsoleSetToolTipType()
    {
        m_objectName = consoleDefaultName(); m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory(); m_functionName = "setToolTipType";
        m_type = 0; m_minNoArgs = m_maxNoArgs = 1; m_returnType = "void";
        m_hasReturnValue = false; m_isDynamic = false;
        m_argTypes[0] = "dice::hfe::world::ToolTipType"; m_argNeedsConversion[0] = -1;
        consoleBindingList(kObjTemplGameConsoleTag).push_back(this);
    }
    bool isObjectActive() const { return GameTemplateConsoleAccess::playerControlObject() != 0; }
    void executeObjectMethod()
    {
        if (m_argCount != 1) return;
        const ToolTipType value = BF2_CC_ARG(ToolTipType, 0);
        m_hasReturnValue = false;
        GameTemplateConsoleAccess::playerControlObject()->setToolTipType(value);
    }
    void setArgFromString(int index, const std::string& value)
    {
        if (index != 1) return;
        static ToolTipType argument;
        std::istringstream stream(value);
        // BF2.exe 0x535F81 keeps the reader's default even when token extraction fails.
        stream >> argument;
        m_args[0] = reinterpret_cast<std::string*>(&argument);
    }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
}

// ELF executors 0x862E9F0/0x862F1D0 gate on CID_PlayerControlObjectTemplate.
// The client instead registers TWO independent adapters: CRT 84B53A -> 528E1C
// and 84B550 -> 52907B. Their tables 8BCA00/8BCA98 differ only at +64
// (converters 528F46/529128); shared execute 528EC9 has no template-null guard.
// Stock parachutes name themselves as the seat parent; without this registration enter()
// instead takes the no-seat-parent fallback and sets the carried soldier's disabled flag.
#if !DEDICATED
namespace {
// Distinct specializations retain independent persistent converter storage, as the two retail adapters do.
template<int Instance>
class SeatInformationConsole : public ConsoleObjectBaseImpl
{
public:
    SeatInformationConsole()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "seatInformation";
        m_type = 0;
        m_minNoArgs = m_maxNoArgs = 3;
        m_returnType = "void";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argTypes[0] = "std::string";
        m_argTypes[1] = m_argTypes[2] = "Vec3";
        m_argNeedsConversion[0] = 0;
        m_argNeedsConversion[1] = m_argNeedsConversion[2] = -1;
        consoleBindingList(kObjTemplGameConsoleTag).push_back(this);
    }
    // BF2.exe 0x005362FC: getActiveTemplate(50370), then test the returned class face.
    // Helper 71D140 calls manager+54, null-checks, then queryImplementation at template+4C.
    bool isObjectActive() const override
    { return getActiveTemplate(CID_PlayerControlObjectTemplate) != 0; }
    // BF2.exe 0x00528EC9: argc == 3, copies arguments, then calls
    // getActiveTemplate(50370)->face +22C virtual +C4 without an executor null guard.
    // The class query is inside helper 71D140, as in the separate activity slot.
    void executeObjectMethod() override
    {
        if (m_argCount != 3) return;
        const std::string parent = BF2_CC_ARG(std::string, 0);
        const Vec3 position = BF2_CC_ARG(Vec3, 1);
        const Vec3 rotation = BF2_CC_ARG(Vec3, 2);
        m_hasReturnValue = false;
        GameTemplateConsoleAccess::playerControlObject()->seatInformation(parent, position, rotation);
    }
    // BF2.exe 0x00528F46, 0x00529128: independent persistent storage for the two instances.
    void setArgFromString(int index, const std::string& value) override
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(Vec3, 2)
        BF2_CC_CONVERT(Vec3, 3)
    }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
}
#endif

// ELF defaults 0x085933A2.

// ELF ConsoleClass1046, executor 0x08634EC0: PCO virtual getter +0x220/setter +0x224.

// Stock vehicle scripts configure stabilization through these live template properties.
// Input mappings include PINone; gain pairs and attitude thresholds are stored without clamping.
// ConsoleClass1049: ELF 0x08635370 stores +0x21C; BF2.exe 0x0052AC56 stores +0x2E4.

// Ambient effect properties. playAtEventPosition and playAtPlayerPosition address the same field.
namespace {
AmbientEffectAreaTemplate* activeAmbientArea()
{
    return static_cast<AmbientEffectAreaTemplate*>(getActiveTemplate(CID_AmbientEffectAreaTemplate));
}
} // namespace

// Capture-point properties and supply-group methods.
// team sets the starting team; supplyGroupNeeded accepts an optional boolean defaulting to false.
namespace {
ControlPointTemplate* activeCP()
{
    return static_cast<ControlPointTemplate*>(getActiveTemplate(CID_ControlPointTemplate));
}
void objTemplCPTeam(int team) { activeCP()->setStartTeam(team); }          // ConsoleClass1232
Vec2 getCPMinimapNameOffset()
{
#if !DEDICATED
    return copyConsoleVector(activeCP()->ControlPointTemplate::getMinimapNameOffset());
#else
    return activeCP()->getMinimapNameOffset();
#endif
}
void setCPMinimapNameOffset(const Vec2& value)
{
#if !DEDICATED
    const auto copied = copyConsoleVector(value);
    activeCP()->setMinimapNameOffsetValue(copied);
#else
    activeCP()->setMinimapNameOffset(value);
#endif
}
void objTemplCPSupplyGroupNeeded(int team, int group, bool needed = false)
{
    activeCP()->addSupplyGroupNeeded(team, group, needed);
}
} // namespace

// Vehicle and control categories select input maps and gameplay classification.
// Vehicle type uses a one-argument method; categories use getter/setter properties.
// ELF ConsoleClass1285, executor 0x0865F860: PCO virtual +0x140/+0x144.
// ELF defaults 0x08586958.

// Spawner-template methods and properties. spawnDelay and setSpawnDelay both set minimum and maximum delay.

// KitPart executors: PE 0x4ACFB0 / 0x4AD230 / 0x4AD4A0; map insert helper 0x4AD510.
// Repeated setTeamGeometry for a team preserves the first entry (map::insert, not assignment).
namespace {
KitPartTemplate* activeKitPart()
{ return static_cast<KitPartTemplate*>(getActiveTemplate(CID_KitPartTemplate)); }
// Source adapter stages the string before template lookup, as at 525496..5254B9.
void kitPartTeamGeometry(int team, std::string geometry)
{ activeKitPart()->setTeamGeometry(team, std::move(geometry)); }
SupplyDepotTemplate* activeSupplyDepot()
{ return static_cast<SupplyDepotTemplate*>(getActiveTemplate(CID_SupplyDepotTemplate)); }
}

// LadderTemplate::seatAnimationSystem - ConsoleClass1095, ELF executor 0x863E6C0; PE executor
// . This is the first binding after the category-0 defaults call at ELF 0x85933A2.
// Both executors gate on CID_LadderTemplate and call the concrete non-virtual pair directly.
namespace {
LadderTemplate* activeLadderTempl()
{
    return static_cast<LadderTemplate*>(getActiveTemplate(CID_LadderTemplate));
}
} // namespace
// ELF ConsoleClass1095, executor 0x0863E6C0: category 15, LadderTemplate only.

namespace {
ObjectSpawnerTemplate* activeSpawner()
{
    return static_cast<ObjectSpawnerTemplate*>(getActiveTemplate(CID_ObjectSpawnerTemplate));
}
void objTemplSpawnerSetObjectTemplate(int index, const std::string& name)
{
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x523A05 / dedicated PE 0x4AAD08 select before the by-value copy.
    auto* receiver = activeSpawner();
    std::string argument(name);
    receiver->setObjectTemplate(static_cast<unsigned int>(index), std::move(argument));
#else
    // ELF 0x861A72F copies before selecting the template at 0x861A73C.
    std::string argument(name);
    activeSpawner()->setObjectTemplate(static_cast<unsigned int>(index), std::move(argument));
#endif
}
void objTemplSpawnerSetCurrentObjectTemplate(const std::string& name)
{
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x524259 / dedicated PE 0x4AB9A1 select before the by-value copy.
    auto* receiver = activeSpawner();
    std::string argument(name);
    receiver->setObjectTemplate(std::move(argument));
#else
    // ELF 0x861C4E6 copies before selecting the template at 0x861C4F3.
    std::string argument(name);
    activeSpawner()->setObjectTemplate(std::move(argument));
#endif
}
void objTemplSpawnerSpawnDelay(float v)    { activeSpawner()->spawnDelay(v); }        // +0x128
void objTemplSpawnerSetSpawnDelay(float v) { activeSpawner()->setSpawnDelay(v); }     // +0x124
} // namespace

// Live spawner properties, available only when the active object has an ObjectSpawnerTemplate.
// Control-point id links the spawner to its capture point.

namespace {
ObjectSpawner* activeSpawnerObject()
{
    IObject* object = objectManager->getActiveObject();
    if (!object)
        return 0;
    const IObjectTemplate* objectTemplate = object->getTemplate();
    if (!objectTemplate || objectTemplate->getClassID() != CID_ObjectSpawnerTemplate)
        return 0;
    return static_cast<ObjectSpawner*>(object);
}
void objSpawnerSetControlPointId(int id) { activeSpawnerObject()->setControlPointId(id); }
void objSpawnerSetVisibleTeam(int team)  { activeSpawnerObject()->setVisibleTeam(team); }
void objSpawnerSetActive(bool active)    { activeSpawnerObject()->setActive(active); }
void objSpawnerSetTeam(int team)        { activeSpawnerObject()->setTeam(team); }
int  objSpawnerGetVisibleTeam()          { return activeSpawnerObject()->getVisibleTeam(); }
int  objSpawnerGetControlPointId()       { return activeSpawnerObject()->getControlPointId(); }
} // namespace

// Restore the console object before registering ObjectTemplate properties.

// Soldier rig, inventory, sprint and collision-bone authoring.
// Rig setters are methods; numeric properties expose both read and write forms.
namespace {
SoldierTemplate* activeSoldierTempl()
{
    return static_cast<SoldierTemplate*>(getActiveTemplate(CID_SoldierTemplate));
}
void objTemplSoldierSkeleton1P(const std::string& n)        { activeSoldierTempl()->skeleton1P(n); }
void objTemplSoldierSkeleton3P(const std::string& n)        { activeSoldierTempl()->skeleton3P(n); }
void objTemplSoldierAnimSystem1P(const std::string& n)      { activeSoldierTempl()->animationSystem1P(n); }
void objTemplSoldierAnimSystem3P(const std::string& n)      { activeSoldierTempl()->animationSystem3P(n); }
void objTemplSoldierInventorySizeSet(U32 size)
{
    activeSoldierTempl()->m_inventorySize = static_cast<int>(size);   // retail SET is a raw store
}
void objTemplSoldierPoseCameraPos(int pose, const Vec3& p)  { activeSoldierTempl()->poseCameraPosition(pose, p); }
void objTemplSoldierCollisionBone(std::string name, int material, Vec3 offset,
                                  float radius, float length)
{
    activeSoldierTempl()->setSkeletonCollisionBone(name, material, offset, radius, length);
}
} // namespace

// ConsoleClass275/276: ELF 0x085BD220/0x085BD690, primary +0x158..+0x164;
// BF2.exe 0x0050BD5D/0x0050BE86. Both float pairs have no range or clamping.

// AnimatedBundleTemplate - the three retail method bindings immediately following the Soldier
// rig block. PE generated executors: skeleton 0x4875C0, animationSystem1P 0x487790 and
// animationSystem3P 0x487980; all are argc==1 / std::string / void and gate on
// CID_AnimatedBundleTemplate (0x949C). The two animation names are deliberately duplicate console
// keys of SoldierTemplate's bindings above: ConsoleObjects is a multimap and skips whichever CID
// gate is inactive. GenericFireArmTemplate answers the AnimatedBundle CID in queryImplementation,
// so every stock handheld weapon reaches these base setters.
namespace {
AnimatedBundleTemplate* activeAnimatedBundleTempl()
{
    return static_cast<AnimatedBundleTemplate*>(getActiveTemplate(CID_AnimatedBundleTemplate));
}
void objTemplAnimatedBundleSkeleton(const std::string& n)   { activeAnimatedBundleTempl()->skeleton(n); }
void objTemplAnimatedBundleAnimSystem1P(const std::string& n)
{
    activeAnimatedBundleTempl()->animationSystem1P(n);
}
void objTemplAnimatedBundleAnimSystem3P(const std::string& n)
{
    activeAnimatedBundleTempl()->animationSystem3P(n);
}
} // namespace

// AreaObjectTemplate: ELF ConsoleClass1007/1008 executors 0x862C820/0x862CC70;
// /0x4B2430. addLinePoint is a one-argument Vec2 method; radius is a property.
namespace {
AreaObjectTemplate* activeAreaObjectTemplate()
{
    return static_cast<AreaObjectTemplate*>(getActiveTemplate(CID_AreaObjectTemplate));
}
void addAreaLinePoint(const Vec2& point) { activeAreaObjectTemplate()->addLinePoint(point); }
}

namespace {
// BF2.exe 0x50AB62 selects by the active object's template class, not its runtime class.
AreaObject* activeAreaObject()
{
    IObject* object = objectManager->getActiveObject();
    if (!object) return 0;
    const IObjectTemplate* objectTemplate = object->getTemplate();
    return objectTemplate && objectTemplate->getClassID() == CID_AreaObjectTemplate
        ? static_cast<AreaObject*>(object) : 0;
}
void addAreaAbsolutePoint() { activeAreaObject()->addAbsolutePoint(); }
}
// BF2.exe 0x50AB04/0x50AB93; dedicated PE 0x484BA0. Zero arguments, no result.

// Triggerable object and target authoring.
// The target input key is type, while its serializer emits targetType. addTriggerableTarget takes one name.
namespace {
TriggerableTemplate* activeTriggerableTemplate()
{ return static_cast<TriggerableTemplate*>(getActiveTemplate(CID_TriggerableTemplate)); }
TriggerableTargetTemplate* activeTriggerableTargetTemplate()
{ return static_cast<TriggerableTargetTemplate*>(getActiveTemplate(CID_TriggerableTargetTemplate)); }
void objTemplTriggerableChance(float value) { activeTriggerableTemplate()->setChance(value); }
void objTemplAddTriggerableTarget(std::string name)
{ activeTriggerableTemplate()->addTriggerableTarget(name); }
}
// ELF defaults 0x085933A2.

namespace {
class ObjectChecker
{
public:
    static void checkStaticCollisionMeshes(int lod);
};

// ModuleWorldObjTemplBF.cpp's predicate, distinct from the ai-namespace version.
// [INFERRED] Placement beside this tree's ObjectChecker split of that original TU.
class NoMobilePredicate : public ObjectPredicator
{
public:
    // ELF 0x085B6FD0: cached collision mesh, then optional physics node.
    // BF2.exe 0x00506B49; same guards and mobile-node test (PE slot +130).
    virtual bool predicate(IObject* object)
    {
        if (!object_detail::LayoutAccess::collisionMesh(object))
            return false;
        IPhysicsNode* const node = static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(object));
        return !node || !node->getIsMobile();
    }
    // ELF 0x085B7010.
    virtual unsigned int getFlags() const { return 0x1000000; }
    // ELF 0x085B7020.
    virtual bool performCulling(IObject*) { return true; }
};

// ELF 0x08581BF0: static member (lod is [ebp+8]), from ModuleWorldObjTemplBF.cpp.
// [INFERRED] Placement in this tree's split of that TU, beside its existing bindings.
void ObjectChecker::checkStaticCollisionMeshes(int lod)
{
    const std::string& level = settings->stringGet("GSLoadLevel", "");
    const std::string path = settings->stringGet("GSLevelDirectory", "") + level;
    // Retail never opens this File (ELF 0x08435070 / 0x08435960).
    io::File file;
    const std::map<unsigned int, IObject*> objects = objectManager->getAllObjectsFromGrid();
    std::stringstream text;
    int errors = 0;
    ai::IDPStaticCreator* const drawer =
        static_cast<ai::IDPStaticCreator*>(ai::CommonSingletonServer::m_iDPStaticCreator);
    NoMobilePredicate predicate;
    for (std::map<unsigned int, IObject*>::const_iterator object = objects.begin(); object != objects.end(); ++object)
    {
        IObject* const current = object->second;
        if (!predicate.predicate(current))
            continue;

        std::map<std::pair<int, int>, int> edges;
        text.str("");
        text << std::endl << "Checking collision mesh "
             << object_detail::LayoutAccess::objectTemplate(current)->getName()
             << " on lodlevel " << lod << std::endl;
        const Mat4& transform = current->getAbsoluteTransformation();
        if (!current->hasCollisionLod(lod))
        {
            // [CHOSEN, not recovered] Retail fix: Collision checks skip missing LODs
            // (docs/retail-fixes.md). ELF 0x085820E4 -> abort 0x08582BFE;
            // dedicated PE INT3 0x004806D2; client PE INT3 0x00536AD6.
            text << "Skipping collision mesh: requested LOD is not available." << std::endl;
            io::OldConsole* const console = io::g_executingConsole ? io::g_executingConsole : io::mainConsole;
            if (console)
                console->output(text.str());
            if (file.isOpen())
                file.write(text.str());
            continue;
        }
        ICollisionMesh* const mesh = static_cast<ICollisionMesh*>(object_detail::LayoutAccess::collisionMesh(current));
        const int faceCount = mesh->getFaceCount(lod);
        const CollisionFace* const faces = static_cast<const CollisionFace*>(mesh->getFaceVector(lod));
        const Vec3* const vertices = static_cast<const Vec3*>(mesh->getVertexVector(lod));
        float maxY = FLT_MIN;
        bool drewLine = false;
        for (int face = 0; face < faceCount; ++face)
        {
            const unsigned short indices[3] = { static_cast<unsigned short>(faces[face].v0),
                static_cast<unsigned short>(faces[face].v1), static_cast<unsigned short>(faces[face].v2) };
            int previous = indices[2];
            for (int edge = 0; edge < 3; ++edge)
            {
                const int vertex = indices[edge];
                const std::pair<int, int> key = vertex < previous
                    ? std::make_pair(vertex, previous) : std::make_pair(previous, vertex);
                const std::pair<std::map<std::pair<int, int>, int>::iterator, bool> inserted =
                    edges.insert(std::make_pair(key, 1));
                // ELF fucomi/fcmovbe retains maxY for equal, lower or unordered input.
                if (vertices[previous].y > maxY)
                    maxY = vertices[previous].y;
                if (!inserted.second && ++inserted.first->second > 2)
                {
                    const Vec3& a = vertices[vertex];
                    const Vec3& b = vertices[previous];
                    text << "ERROR: " << inserted.first->second << " found using edge "
                         << a.x << '/' << a.y << '/' << a.z << "\t\t"
                         << b.x << '/' << b.y << '/' << b.z << std::endl;
                    if (drawer)
                    {
                        Vec3 endpoints[2] = { a, b };
#if !DEDICATED
                        // BF2.exe 0x536C56/0x536C74 calls the member with aliased
                        // input/output.
                        transform.transformPoint(endpoints[0], endpoints[0]);
                        transform.transformPoint(endpoints[1], endpoints[1]);
#elif defined(_WIN32)
                        // Dedicated PE 0x4808CD..0x4809A3 snapshots both inputs;
                        // its y association differs from the member call and ELF.
                        for (int i = 0; i < 2; ++i)
                        {
                            const Vec3 p = endpoints[i];
                            const auto product = [&](float value, int index) {
                                return bf2x87::mul(bf2x87::wide(value), bf2x87::wide(transform.m[index]));
                            };
                            const auto z = bf2x87::add(bf2x87::add(bf2x87::add(product(p.x, 2),
                                product(p.z, 10)), product(p.y, 6)), bf2x87::wide(transform.m[14]));
                            const auto y = bf2x87::add(bf2x87::add(bf2x87::add(product(p.z, 9),
                                product(p.y, 5)), product(p.x, 1)), bf2x87::wide(transform.m[13]));
                            const auto x = bf2x87::add(bf2x87::add(bf2x87::add(product(p.z, 8),
                                product(p.y, 4)), product(p.x, 0)), bf2x87::wide(transform.m[12]));
                            endpoints[i].x = bf2x87::store(x);
                            endpoints[i].y = bf2x87::store(y);
                            endpoints[i].z = bf2x87::store(z);
                        }
#else
                        for (int i = 0; i < 2; ++i)
                        {
                            const Vec3 p = endpoints[i];
                            endpoints[i].x = (transform.m[0] * p.x + transform.m[4] * p.y) + transform.m[8] * p.z + transform.m[12];
                            endpoints[i].y = (transform.m[1] * p.x + transform.m[5] * p.y) + transform.m[9] * p.z + transform.m[13];
                            endpoints[i].z = (p.x * transform.m[2] + p.y * transform.m[6]) + p.z * transform.m[10] + transform.m[14];
                        }
#endif
                        drawer->createStaticLine(1000000000.0f, 0xffff0000u, endpoints[0], endpoints[1], 0.1f);
                        drewLine = true;
                    }
                    ++errors;
                }
                previous = vertex;
            }
        }
        if (drewLine && drawer)
        {
            const std::string& name = object_detail::LayoutAccess::objectTemplate(current)->getName();
            const Vec3& position = current->getAbsolutePosition();
            const float height = maxY + 1.0f;
            const Vec3 label = { position.x + 0.0f, height + position.y, position.z + 0.0f };
            drawer->createStatic3dText(1000000000.0f, 0xffff0000u, label, name, 0,
                static_cast<ai::AITextAlignmentX>(0), static_cast<ai::AITextAlignmentY>(0));
        }
        // [CHOSEN, not recovered] Retail fix: Collision checks skip unopened report files
        // (docs/retail-fixes.md). Unguarded write: ELF 0x0858236D,
        // dedicated PE 0x00480A61, BF2.exe 0x00536D55.
        if (file.isOpen())
            file.write(text.str());
    }
    text.str("");
    text << std::endl << "Total number of errors: " << errors << std::endl;
    // [CHOSEN, not recovered] Retail fix: Collision checks skip unopened report files.
    // Unguarded summary write: ELF 0x0858250F, dedicated PE 0x00480B72,
    // BF2.exe 0x00536E00; keep the check and its other output intact.
    if (file.isOpen())
        file.write(text.str());
    file.close();
}
} // namespace

// ELF 0x08585EAF / 0x08585F5D: final binding in list 0x08AD54F8.

namespace {
class ConsoleCheckStaticCollisionMeshes : public ConsoleObjectBaseImpl
{
public:
    ConsoleCheckStaticCollisionMeshes()
    {
        // ELF 0x08585EE7 uses the original static name, preserving its initial capital.
        m_objectName = "CollisionCheck"; m_functionName = "checkStaticCollisionMeshes";
        m_access = 2; m_category = 0; m_type = 0;
        m_minNoArgs = m_maxNoArgs = 1; m_returnType = "void";
        m_hasReturnValue = false; m_isDynamic = false;
        m_argTypes[0] = "int"; m_argNeedsConversion[0] = -1;
        consoleBindingList(kObjTemplGameConsoleTag).push_back(this);
    }
    bool isObjectActive() const { return true; }
    void executeObjectMethod()
    {
        if (m_argCount != 1) return;
        m_hasReturnValue = false;
        ObjectChecker::checkStaticCollisionMeshes(BF2_CC_ARG(int, 0));
    }
    void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(int, 1) }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};

} // namespace

// Handed to the console registry by GameLogicObjTemplBFModule::init, the way the original
// registers 0x8AD54F8.
ConsoleObjectList& objTemplGameConsoleObjects()
{
    return consoleBindingList(kObjTemplGameConsoleTag);
}

// Preserve ascending ELF instance order within this part of the original list.


namespace {  }


namespace {  }

} // namespace world
} // namespace hfe
} // namespace dice


// Registers projectile collision, detonation, seek/follow and penetration console properties.
// Collision siblings share names and are selected through IID/CID-qualified active-component queries.
// The authored Default collision property is bouncing, while the accessor is getIsBouncing.
// [CHOSEN] ObjectTemplate access/category defaults are inherited from the sibling component bindings;
// original registration-unit placement is [INFERRED].

#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/Ids.h"                            // the two IIDs and their CIDs
#include "../../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplateComponent
#include "../Projectiles/GenericProjectileTemplate.h"
#include "../Projectiles/ProjectileCompTemplates.h"
#include "../GameLogicComp/ArmorProjectile.h"   // [CHOSEN, not recovered] detonation.triggerOnProjectiles
#include "../../../Core/StringUtil.h"
#include "../../../Sound/TimedSound.h"
#include <cstdlib>
#include <sstream>

namespace dice {
namespace hfe {
namespace world {

// (writer), ELF 0x8581100 / PE 0x4800A0 (reader).
// Full instructions ConsoleClass663::setArgFromString (ELF 0x8608E80)
// calls this enum reader for the +0x70 trigger type; stock MTYPco must not use integer extraction.
// BF2.exe 0x00506A9D.
std::ostream& operator<<(std::ostream& stream, RadiusTriggerType type)
{
    switch (type)
    {
    case MTYNone:      stream << "MTYNone"; break;
    case MTYPersonnel: stream << "MTYPersonnel"; break;
    case MTYVehicle:   stream << "MTYVehicle"; break;
    case MTYPco:       stream << "MTYPco"; break;
    default: break;
    }
    return stream;
}

std::istream& operator>>(std::istream& stream, RadiusTriggerType& type)
{
    std::string token;
    stream >> token;
    std::ostringstream normalized;
    if (token.length() == 1)
    {
        normalized << static_cast<RadiusTriggerType>(std::atoi(token.c_str()));
        token = normalized.str();
    }
    if (equalsIgnoreCase(token, "MTYNone"))
        type = MTYNone;
    // Shipped defect in both images: reads RTAmmo for value 1, while the writer emits
    // MTYPersonnel. Consequently "1" and "MTYPersonnel" leave the destination unchanged.
    else if (equalsIgnoreCase(token, "RTAmmo"))
        type = MTYPersonnel;
    else if (equalsIgnoreCase(token, "MTYVehicle"))
        type = MTYVehicle;
    else if (equalsIgnoreCase(token, "MTYPco"))
        type = MTYPco;
    return stream;
}

namespace {
// Retail inserts these generated objects into the same list as GameLogicObjTemplBFModule and the
// weapon vocabulary (ELF list 0x8AD54F8). A private projectile-only tag produces an orphan list
// that no module ever registers, so the properties parse and silently disappear.
const char* const kProjectileCompConsoleTag = "world.objTemplGame";

GenericProjectileTemplate* activeGenericProjectile()
{
    return static_cast<GenericProjectileTemplate*>(
        getActiveTemplate(CID_GenericProjectileTemplate));
}

void setGenericProjectileTimeToLive(const RandomDistribution& value)
{
    activeGenericProjectile()->m_timeToLive = value;
}

void setGenericProjectileMinDamage(float value)
{
    activeGenericProjectile()->m_minDamage = value;
}

// armingDelay's SET arm goes through the accessor because setArmingDelay does two stores - the
// seconds at +0x1CC and the int(seconds * 30) tick count at +0x1D0 - while its GET arm reads
// +0x1CC raw. Writing the field directly here would leave the tick count stale, which is the whole
// reason retail's executor is asymmetric.
void setGenericProjectileArmingDelay(float value)
{
    activeGenericProjectile()->setArmingDelay(value);
}

// `3dMapIcon` begins with a digit, so it can only be bound through the _NAMED property macro, and
// that macro takes a setter call. Retail's SET arm is a plain store (ELF 0x85FBC60 writes +0x1FC,
// BF2.exe 0x51BDB9 writes +0x2DC), so this is one too.
void setGenericProjectile3dMapIcon(int value)
{
    activeGenericProjectile()->m_field1FC = value;
}

// Returns the active collision component only if it implements the Default class ID.
// Checking IID alone would accept sibling layouts and make the concrete cast unsafe.
DefaultCollisionCompTemplate* activeCollision()
{
    return static_cast<DefaultCollisionCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileCollisionCompTemplate,      // 50507
                                   CID_DefaultCollisionCompTemplate));        // 38202
}

ReplenishCollisionCompTemplate* activeReplenishCollision()
{
    return static_cast<ReplenishCollisionCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileCollisionCompTemplate,
                                   CID_ReplenishCollisionCompTemplate));
}

ResurrectCollisionCompTemplate* activeResurrectCollision()
{
    return static_cast<ResurrectCollisionCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileCollisionCompTemplate,
                                   CID_ResurrectCollisionCompTemplate));
}

StickyCollisionCompTemplate* activeStickyCollision()
{
    return static_cast<StickyCollisionCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileCollisionCompTemplate,
                                   CID_StickyCollisionCompTemplate));
}

// All three penetration executors use retail's two-id form. The interface id selects the
// projectile-penetration component and the class id prevents a future sibling implementation from
// being cast to DefaultPenetrateCompTemplate. PE 0x4A15D0 and ELF 0x8601D90/0x8602200/0x8602680
// agree on IID 50531 and CID 38206.
DefaultPenetrateCompTemplate* activePenetrate()
{
    return static_cast<DefaultPenetrateCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectilePenetrateCompTemplate,     // 50531
                                   CID_DefaultPenetrateCompTemplate));       // 38206
}

// Requires the DefaultDetonationCompTemplate class as well as the component interface.
// invisibleAtEndEffect and stopAtEndEffect have inert setters and false getters, so are omitted.
// waterEndEffectTemplate is serialized without a parser binding.
DefaultDetonationCompTemplate* activeDetonation()
{
    return static_cast<DefaultDetonationCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileDetonationCompTemplate,     // 50511
                                   CID_DefaultDetonationCompTemplate));       // 38203
}

// [CHOSEN, not recovered] docs/retail-fixes.md: Sounds timed on an approach. Giving incomingPeak adds
// the projectile's Incoming sound, S_<projectile>_Incoming.
DefaultProjectileSoundCompTemplate* activeProjectileSound()
{
    return static_cast<DefaultProjectileSoundCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileSoundCompTemplate, CID_DefaultProjectileSoundCompTemplate));
}
void setIncomingPeak(float seconds)
{
    activeProjectileSound()->timing.incomingPeak = seconds;
#if !DEDICATED
    if (seconds > 0.0f)
        addTimedSoundTemplate(static_cast<SimpleObjectTemplate*>(getActiveTemplate(CID_GenericProjectileTemplate)),
                              "Incoming", 20.0f, 80.0f);
#endif
}
void setIncomingRadius(float metres) { activeProjectileSound()->timing.incomingRadius = metres; }
void setLoopOnDescent(bool on)       { activeProjectileSound()->timing.loopOnDescent = on; }
void setLoopFadeIn(float seconds)    { activeProjectileSound()->timing.loopFadeIn = seconds; }
void setLoopFadeOut(float seconds)   { activeProjectileSound()->timing.loopFadeOut = seconds; }

// [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots.
void setSmokeRadius(float value) { activeGenericProjectile()->smoke.radius = value; }
void setSmokeStartDelay(float value) { activeGenericProjectile()->smoke.startDelay = value; }
void setSmokeGrowTime(float value) { activeGenericProjectile()->smoke.growTime = value; }
void setSmokeDuration(float value) { activeGenericProjectile()->smoke.duration = value; }
void setSmokeFadeTime(float value) { activeGenericProjectile()->smoke.fadeTime = value; }
void setSmokeDensity(float value) { activeGenericProjectile()->smoke.density = value; }
void setSmokeFromImpact(bool on) { activeGenericProjectile()->smoke.fromImpact = on; }
void setSmokeGas(bool on) { activeGenericProjectile()->smoke.gas = on; }
void setSmokeVolume(float cubic) { activeGenericProjectile()->smoke.volume = cubic > 0.0f ? cubic : 0.0f; }
void setSmokeClear(float metres) { activeGenericProjectile()->smoke.clear = metres > 0.3f ? metres : 0.3f; }
void setSmokeHeat(float heat) { activeGenericProjectile()->smoke.heat = heat < -1.0f ? -1.0f : heat > 1.0f ? 1.0f : heat; }
Vec3 smokeColour() { const float* const c = activeGenericProjectile()->smoke.colour; return Vec3{ c[0], c[1], c[2] }; }
void setSmokeColour(const Vec3& colour) { float* const c = activeGenericProjectile()->smoke.colour; c[0] = colour.x; c[1] = colour.y; c[2] = colour.z; }
template <unsigned What> bool smokeBlocks() { return (activeGenericProjectile()->smoke.blocks & What) != 0; }
template <unsigned What> void setSmokeBlocks(bool on) { unsigned& all = activeGenericProjectile()->smoke.blocks; all = on ? all | What : all & ~What; }
// Percent that is left of what is behind it: hidden, and an outline; one number alone, and there is nothing between.
std::string smokeHides()
{
    char text[48];
    std::snprintf(text, sizeof(text), "%g/%g", activeGenericProjectile()->smoke.hidden, activeGenericProjectile()->smoke.outline);
    return text;
}
void setSmokeHides(const std::string& percent)
{
    float hidden = 0.0f, outline = 0.0f;
    const int found = std::sscanf(percent.c_str(), "%f/%f", &hidden, &outline);
    if (found < 1 || !(hidden > 0.0f) || hidden >= 100.0f)
        return;
    activeGenericProjectile()->smoke.hidden = hidden;
    activeGenericProjectile()->smoke.outline = found == 2 && outline > hidden && outline < 100.0f ? outline : hidden;
}
void setSmokeGasBlur(float seconds) { activeGenericProjectile()->smoke.gasBlur = seconds > 0.0f ? seconds : 0.0f; }
void setSmokeGasHold(float seconds) { activeGenericProjectile()->smoke.gasHold = seconds > 0.0f ? seconds : 0.0f; }
void setSmokeGasDamage(float health) { activeGenericProjectile()->smoke.gasDamage = health > 0.0f ? health : 0.0f; }
void setSmokeHoleBlast(float seconds) { activeGenericProjectile()->smoke.holeBlast = seconds > 0.0f ? seconds : 0.0f; }
void setSmokeHoleShot(float seconds) { activeGenericProjectile()->smoke.holeShot = seconds > 0.0f ? seconds : 0.0f; }

// [CHOSEN, not recovered] docs/secondary-material-effect.md. Plain stores: a radius of 0 or less
// keeps the shipped single impact; play bits other than 1 (sound) and 2 (effect) are ignored.
void setSecondaryMaterialRadius(float metres) { activeDetonation()->secondaryMaterial.radius = metres; }
void setSecondaryMaterialPlay(int bits)       { activeDetonation()->secondaryMaterial.play = bits; }

// effectRotation is one Vec3 console argument over the template's three-float array. The generated
// executor copies x/y/z to +0x74/+0x78/+0x7C in both ports (ELF 0x8609E50, PE 0x4A4660).
Vec3 detonationEffectRotationGet()
{
    DefaultDetonationCompTemplate* component = activeDetonation();
#if !DEDICATED
    return component->getEffectRotation();
#else
    Vec3 value;
    value.x = component->getEffectRotation(0);
    value.y = component->getEffectRotation(1);
    value.z = component->getEffectRotation(2);
    return value;
#endif
}

// BF2.exe 0x0051F5FD / dedicated PE 0x004A4660 capture before selecting the component.
void detonationEffectRotationSet(Vec3 value)
{
#if !DEDICATED
    const auto copied = copyConsoleVector(value);
    activeDetonation()->setEffectRotation(copied);
#else
    activeDetonation()->setEffectRotation(value.x, value.y, value.z);
#endif
}

// ELF 0x08608010/0x08608480, BF2.exe shared executor 0x0051EF0F:
// both obsolete properties select the component but ignore writes and return false.
bool detonationEndEffectFlagGet()
{
    activeDetonation();
    return false;
}
void detonationEndEffectFlagSet(bool)
{
    activeDetonation();
}

// [CHOSEN, not recovered] destructible projectiles, see ArmorProjectile.h (Fuses). Reading never
// creates an entry; a template without the line keeps the retail fuse.
bool detonationTriggerOnProjectilesGet()
{
    return projectile_armor::fuses().onProjectiles(activeDetonation());
}
void detonationTriggerOnProjectilesSet(bool value)
{
    projectile_armor::fuses().models[activeDetonation()] = value;
}

// The replenishing leaf inherits the complete DefaultDetonation surface, so the base receiver above
// deliberately continues to answer for its common properties through queryImplementation(38203).
// Its two additional fields use the concrete CID, matching both ports' generated executors.
ReplenishDetonationCompTemplate* activeReplenishDetonation()
{
    return static_cast<ReplenishDetonationCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileDetonationCompTemplate,
                                   CID_ReplenishDetonationCompTemplate));
}

// Retail's two FixedTarget executors use this exact two-id receiver: the shared seek interface is
// not enough, because SeekClosestTargetCompTemplate implements it as well.
FixedTargetCompTemplate* activeFixedTarget()
{
    return static_cast<FixedTargetCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileSeekCompTemplate,           // 50519
                                   CID_FixedTargetCompTemplate));             // 38209
}

SeekClosestTargetCompTemplate* activeSeekClosestTarget()
{
    return static_cast<SeekClosestTargetCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileSeekCompTemplate,
                                   CID_SeekClosestTargetCompTemplate));
}

DefaultFollowCompTemplate* activeDefaultFollow()
{
    return static_cast<DefaultFollowCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileFollowCompTemplate,
                                   CID_DefaultFollowCompTemplate));
}
} // namespace

   // +0x0D
   // +0x0C

// ConsoleClass660/661, ELF initializer 0x08582C10: dynamic, unranged bool properties.

                                        // +0x84
  // +0xDC

} // namespace world
} // namespace hfe
} // namespace dice


// Registration order follows the original ELF list instances.
namespace dice { namespace hfe { namespace world {


} } } // namespace dice::hfe::world

// Registers firearm and weapon-component console properties in startup declaration order.
// projectileTemplate stores the name and clears the cached pointer, allowing later precaching to reserve projectile IDs.
// Original translation-unit placement is [INFERRED].

#include <cstdlib>
#include <istream>
#include <ostream>
#include <sstream>
#include <string>

#include "../FireCompTemplate.h"
#include "../ExplosivesFireCompTemplate.h"
#include "../GenericFireArmTemplate.h"
#include "../ItemTemplate.h"
#include "../ItemTemplate.h"
#include "../SingleFireCompTemplate.h"
#include "../ThrownFireCompTemplate.h"
#include "../AmmoCompTemplate.h"
#include "../Weapons/FireComponents/FireComp.h"
#include "../Weapons/FireComponents/LPFireComp.h"
#include "../Weapons/FireComponents/MultiFireComp.h"
#include "../Weapons/AmmoComponents/ReplenishingAmmoComp.h"
#include "../Weapons/AnimationComponents/DefaultAnimationComp.h"
#include "../Weapons/DeviationComponents/TargetDeviationComp.h"
#include "../Weapons/DeviationComponents/SimpleDeviationComp.h"
#include "../Weapons/DeviationComponents/SoldierDeviationComp.h"
#include "../Weapons/RecoilComponents/SoldierBasedRecoilComp.h"
#include "../Weapons/RecoilComponents/WeaponBasedRecoilComp.h"
#include "../Weapons/SoundComponents/DefaultSoundComp.h"
#include "../Weapons/TargetComponents/LPTargetComp.h"
#include "../Weapons/TargetComponents/MultiFireArmTargetComp.h"
#include "../Weapons/TargetComponents/SimpleTargetComp.h"
#include "../Weapons/ZoomComponents/DefaultZoomComp.h"
#include "../Weapons/ZoomComponents/ToggleCameraComp.h"
#include "../ICameraObject.h"
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/Ids.h"
#include "../../../Core/StringUtil.h"
#include "../../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplate

namespace dice {
namespace hfe {
namespace world {

// BF2.exe 0x506AD7/0x509B12: one-character numbers normalize through the writer;
// unknown names leave the destination untouched. The comparison is case-insensitive.
std::ostream& operator<<(std::ostream& stream, CameraViewMode mode)
{
    static const char* const names[] = {"CVMFirstPerson", "CVMInside", "CVMNose", "CVMChase",
        "CVMFrontChase", "CVMFlyBy", "CVMTrace", "CVMExternTrace"};
    const unsigned int index = static_cast<unsigned int>(mode);
    if (index < 8) stream << names[index];
    return stream;
}

std::istream& operator>>(std::istream& stream, CameraViewMode& mode)
{
    std::string token;
    stream >> token;
    if (token.size() == 1)
    {
        std::ostringstream text;
        text << static_cast<CameraViewMode>(std::atoi(token.c_str()));
        token = text.str();
    }
    static const char* const names[] = {"CVMFirstPerson", "CVMInside", "CVMNose", "CVMChase",
        "CVMFrontChase", "CVMFlyBy", "CVMTrace", "CVMExternTrace"};
    for (int i = 0; i < 8; ++i)
        if (equalsIgnoreCase(token, names[i])) { mode = static_cast<CameraViewMode>(i); break; }
    return stream;
}

// /0x8580020 and 0x85803F0/0x8580450.  These enum stream pairs are part of this
// weapons-vocabulary TU in retail.  The readers intentionally leave an unknown token unchanged
// and accept a one-character numeric spelling by round-tripping it through the matching writer.
// BF2.exe 0x00506A17; dedicated PE 0x0047DAD0.
std::ostream& operator<<(std::ostream& stream, WeaponTrigger trigger)
{
    switch (trigger)
    {
    case WTPostFire:     stream << "WTPostFire";     break;
    case WTFireComplete: stream << "WTFireComplete"; break;
    case WTReload:       stream << "WTReload";       break;
    default:                                            break;
    }
    return stream;
}

std::istream& operator>>(std::istream& stream, WeaponTrigger& trigger)
{
    std::string token;
    stream >> token;
    if (token.length() == 1)
    {
        std::ostringstream normalized;
        normalized << static_cast<WeaponTrigger>(std::atoi(token.c_str()));
        token = normalized.str();
    }

    if (equalsIgnoreCase(token, "WTPostFire"))
        trigger = WTPostFire;
    else if (equalsIgnoreCase(token, "WTReload"))
        trigger = WTReload;
    else if (equalsIgnoreCase(token, "WTFireComplete"))
        trigger = WTFireComplete;
    return stream;
}

// BF2.exe 0x00506A47; dedicated PE 0x0047DB20.
std::ostream& operator<<(std::ostream& stream, WeaponAction action)
{
    switch (action)
    {
    case WAShow: stream << "WAShow"; break;
    case WAHide: stream << "WAHide"; break;
    case WADrop: stream << "WADrop"; break;
    default:                         break;
    }
    return stream;
}

std::istream& operator>>(std::istream& stream, WeaponAction& action)
{
    std::string token;
    stream >> token;
    if (token.length() == 1)
    {
        std::ostringstream normalized;
        normalized << static_cast<WeaponAction>(std::atoi(token.c_str()));
        token = normalized.str();
    }

    if (equalsIgnoreCase(token, "WAShow"))
        action = WAShow;
    else if (equalsIgnoreCase(token, "WAHide"))
        action = WAHide;
    else if (equalsIgnoreCase(token, "WADrop"))
        action = WADrop;
    return stream;
}

// /0x8580D30. As with the weapon action/trigger readers above, retail accepts a
// one-character numeric spelling by normalising it through the matching writer first; an unknown
// token leaves the destination unchanged.
// BF2.exe 0x00506A77; dedicated PE 0x0047DBE0.
std::ostream& operator<<(std::ostream& stream, ReplenishingType type)
{
    switch (type)
    {
    case RTHeal: stream << "RTHeal"; break;
    case RTAmmo: stream << "RTAmmo"; break;
    default:                         break;
    }
    return stream;
}

// BF2.exe 0x005098BF.
std::istream& operator>>(std::istream& stream, ReplenishingType& type)
{
    std::string token;
    stream >> token;
    if (token.length() == 1)
    {
        std::ostringstream normalized;
        normalized << static_cast<ReplenishingType>(std::atoi(token.c_str()));
        token = normalized.str();
    }

    if (equalsIgnoreCase(token, "RTHeal"))
        type = RTHeal;
    else if (equalsIgnoreCase(token, "RTAmmo"))
        type = RTAmmo;
    return stream;
}

namespace {

// Weapon bindings join the shared BF object-template list; no separate weapons module registers a list.
// Keep this tag equal to the one registered by GameLogicObjTemplBFModule.
const char* const kWeaponConsoleTag = "world.objTemplGame";

GenericFireArmTemplate* activeFireArm()
{
    return static_cast<GenericFireArmTemplate*>(getActiveTemplate(CID_GenericFireArmTemplate));
}

IItemTemplate* activeFireArmItemTemplate()
{
    // The PE executors explicitly adjust to the secondary IItemTemplate face. The ELF emits the
    // equivalent calls through GenericFireArmTemplate's appended primary override slots; this
    // source spelling preserves the PE dispatch while reaching the same four retail bodies.
    return static_cast<IItemTemplate*>(activeFireArm());
}

ItemTemplate* activeItemTemplate()
{
    return static_cast<ItemTemplate*>(getActiveTemplate(CID_ItemTemplate));
}

FireCompTemplate* activeFireCompTemplate()
{
    return static_cast<FireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_FireCompTemplate));
}

SingleFireCompTemplate* activeSingleFireCompTemplate()
{
    return static_cast<SingleFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_SingleFireCompTemplate));
}

ThrownFireCompTemplate* activeThrownFireCompTemplate()
{
    return static_cast<ThrownFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_ThrownFireCompTemplate));
}

ExplosivesFireCompTemplate* activeExplosivesFireCompTemplate()
{
    return static_cast<ExplosivesFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_ExplosivesFireCompTemplate));
}

MultiFireCompTemplate* activeMultiFireCompTemplate()
{
    return static_cast<MultiFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_MultiFireCompTemplate));
}

LPFireCompTemplate* activeLPFireCompTemplate()
{
    return static_cast<LPFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_LPFireCompTemplate));
}

AmmoCompTemplate* activeAmmoCompTemplate()
{
    return static_cast<AmmoCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponAmmoCompTemplate, CID_AmmoCompTemplate));
}

ReplenishingAmmoCompTemplate* activeReplenishingAmmoCompTemplate()
{
    return static_cast<ReplenishingAmmoCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponAmmoCompTemplate,
                                   CID_ReplenishingAmmoCompTemplate));
}

ZoomCompTemplate* activeZoomCompTemplate()
{
    return static_cast<ZoomCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponZoomCompTemplate, CID_ZoomCompTemplate));
}

DefaultZoomCompTemplate* activeDefaultZoomCompTemplate()
{
    return static_cast<DefaultZoomCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponZoomCompTemplate, CID_DefaultZoomCompTemplate));
}

ToggleCameraCompTemplate* activeToggleCameraCompTemplate()
{
    return static_cast<ToggleCameraCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponZoomCompTemplate,
                                   CID_ToggleCameraCompTemplate));
}

DefaultSoundCompTemplate* activeDefaultSoundCompTemplate()
{
    return static_cast<DefaultSoundCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponSoundCompTemplate,
                                   CID_DefaultSoundCompTemplate));
}

AnimationCompTemplate* activeAnimationCompTemplate()
{
    return static_cast<AnimationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponAnimationCompTemplate,
                                   CID_AnimationCompTemplate));
}

DefaultAnimationCompTemplate* activeDefaultAnimationCompTemplate()
{
    return static_cast<DefaultAnimationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponAnimationCompTemplate,
                                   CID_DefaultAnimationCompTemplate));
}

WeaponBasedRecoilCompTemplate* activeWeaponBasedRecoilCompTemplate()
{
    return static_cast<WeaponBasedRecoilCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponRecoilCompTemplate,
                                   CID_WeaponBasedRecoilCompTemplate));
}

SoldierBasedRecoilCompTemplate* activeSoldierBasedRecoilCompTemplate()
{
    return static_cast<SoldierBasedRecoilCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponRecoilCompTemplate,
                                   CID_SoldierBasedRecoilCompTemplate));
}

DeviationCompTemplate* activeDeviationCompTemplate()
{
    return static_cast<DeviationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponDeviationCompTemplate,
                                   CID_DeviationCompTemplate));
}

TargetDeviationCompTemplate* activeTargetDeviationCompTemplate()
{
    return static_cast<TargetDeviationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponDeviationCompTemplate,
                                   CID_TargetDeviationCompTemplate));
}

SimpleDeviationCompTemplate* activeSimpleDeviationCompTemplate()
{
    return static_cast<SimpleDeviationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponDeviationCompTemplate,
                                   CID_SimpleDeviationCompTemplate));
}

SoldierDeviationCompTemplate* activeSoldierDeviationCompTemplate()
{
    return static_cast<SoldierDeviationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponDeviationCompTemplate,
                                   CID_SoldierDeviationCompTemplate));
}

TargetCompTemplate* activeTargetCompTemplate()
{
    return static_cast<TargetCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponTargetCompTemplate,
                                   CID_TargetCompTemplate));
}

MultiFireArmTargetCompTemplate* activeMultiFireArmTargetCompTemplate()
{
    return static_cast<MultiFireArmTargetCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponTargetCompTemplate,
                                   CID_MultiFireArmTargetCompTemplate));
}

LPTargetCompTemplate* activeLPTargetCompTemplate()
{
    return static_cast<LPTargetCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponTargetCompTemplate,
                                   CID_LPTargetCompTemplate));
}

SimpleTargetCompTemplate* activeSimpleTargetCompTemplate()
{
    return static_cast<SimpleTargetCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponTargetCompTemplate,
                                   CID_SimpleTargetCompTemplate));
}

void objTemplDeviationSetFireDev(float maximum, float add, float subtract)
{
    activeDeviationCompTemplate()->setFireDev(maximum, add, subtract);
}

void objTemplFireAddFireRate(int fireRate)
{
    activeFireCompTemplate()->addFireRate(fireRate);
}

void objTemplFireAddTimeEvent(WeaponTrigger trigger, WeaponAction action, float seconds)
{
    activeSingleFireCompTemplate()->addWeaponTimeEvent(trigger, action, seconds);
}

void objTemplZoomAddZoomFactor(float factor)
{
    activeDefaultZoomCompTemplate()->addZoomFactor(factor);
}

void objTemplTargetSetOnLockChangeToWeapon(bool enabled, std::string weaponName)
{
    activeTargetCompTemplate()->setOnLockChangeToWeapon(enabled, weaponName);
}

void objTemplMultiFireAddBarrelName(std::string name)
{
    activeMultiFireCompTemplate()->addBarrelName(name);
}

void objTemplMultiFireRemoveBarrelName(std::string name)
{
    activeMultiFireCompTemplate()->removeBarrelName(name);
}

bool objTemplMultiFireIsBarrel(std::string name)
{
    return activeMultiFireCompTemplate()->isBarrel(name);
}

void objTemplSoldierDeviationSetTurnDev(float maximum, float pitch, float yaw, float subtract)
{
    activeSoldierDeviationCompTemplate()->setTurnDev(maximum, pitch, yaw, subtract);
}

void objTemplSoldierDeviationSetSpeedDev(float maximum, float forward, float strafe, float subtract)
{
    activeSoldierDeviationCompTemplate()->setSpeedDev(maximum, forward, strafe, subtract);
}

void objTemplSoldierDeviationSetMiscDev(float maximum, float jump, float subtract)
{
    activeSoldierDeviationCompTemplate()->setMiscDev(maximum, jump, subtract);
}

// The SET arm, as the retail exec has it: assign the authored name, null the resolved cache.
void objTemplProjectileTemplateSet(const std::string& templateName)
{
    GenericFireArmTemplate* const fireArm = activeFireArm();
    fireArm->m_projectileTemplateName = templateName;
    fireArm->m_projectileTemplate = 0;
}

// ConsoleClass324, 0x85C3E80 - the exact mirror of the primary above, on +476/+484.
void objTemplSecondaryProjectileTemplateSet(const std::string& templateName)
{
    GenericFireArmTemplate* const fireArm = activeFireArm();
    fireArm->m_secondaryProjectileTemplateName = templateName;
    fireArm->m_secondaryProjectileTemplate = 0;
}

// the ten raw-field SET arms
// Each generated executor stores straight into the field off getActiveTemplate(...) with no setter
// symbol in between; the offset each one writes is in the comment. See GenericFireArmTemplate.h's
// public-island block for the whole table.
void objTemplVelocitySet(float v)               { activeFireArm()->m_velocity = v; }               // +456
void objTemplKeepProjectilesSet(float v)        { activeFireArm()->m_keepProjectiles = v; }        // +488
void objTemplHeatAddWhenFireSet(float v)        { activeFireArm()->m_heatAddWhenFire = v; }        // +432
void objTemplCoolDownPerSecSet(float v)         { activeFireArm()->m_coolDownPerSec = v; }         // +436
void objTemplInheritHeatFromPrimarySet(bool v)  { activeFireArm()->m_inheritHeatFromPrimary = v; } // +444
void objTemplIsSelectableSet(bool v)            { activeFireArm()->m_isSelectable = v; }           // +492
void objTemplForceSustainedFireSet(bool v)      { activeFireArm()->m_canInternalHandleMessage = v; } // +493
void objTemplHideFirstPersonSet(bool v)         { activeFireArm()->m_setHideFirstPerson = v; }     // +424
void objTemplBlockInputOnRotBundleSet(const std::string& v)
                                                { activeFireArm()->m_blockInputOnRotBundle = v; }  // +500

// the two that route through a real method
void objTemplDelayToUseSet(float v)      { activeFireArm()->setDelayToUse(v); }        // also caches x30
void objTemplOverheatPenaltySet(float v) { activeFireArm()->setOverheatPenalty(v); }   // clamped at 10

} // namespace

// Item defaults are category 0; the following firearm block uses category 16.

// BF2.exe 0x50D2AE: the obsolete Item yaw property only selects the template.
namespace {
float objectTemplateGetYawSpeed()
{
    getActiveTemplate(CID_ItemTemplate);
    return 0.0f;
}
void objectTemplateSetYawSpeed(float)
{
    getActiveTemplate(CID_ItemTemplate);
}
}

// GenericFireArmTemplate's item identity properties. The generated executors are attested in the
// PE at 0x489AF0 (itemIndex) and the adjacent itemType class; the ELF accessors are
// ..0x8256D40. These are load-bearing for Kit::init: without itemIndex registration every
// firearm retains -1, so the retail duplicate-index assertion sees the second weapon as a duplicate.
// ELF defaults 0x085ADE11.

// `fire.addTimeEvent` is the one recovered three-argument active method in this slice.  Spell the
// local generated class out because the shared macro family currently has active forms only up to
// arity two.  Constructor metadata and executor are PE 0x48D0A0 / 0x48D230; the type spellings are
// exactly WeaponTrigger, WeaponAction, float and the active concrete CID is 38107.
#define BF2_WEAPON_METHOD_3_ACTIVE(fnName, target, activeExpr, A0, A1, A2, listTag)                \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                     \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 3, 3, "void", false)                                                   \
        m_argTypes[0] = #A0;                                                                       \
        m_argTypes[1] = #A1;                                                                       \
        m_argTypes[2] = #A2;                                                                       \
    BF2_CC_TAIL(3, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 3) return;                                                               \
        m_hasReturnValue = false;                                                                  \
        target(BF2_CC_ARG(A0, 0), BF2_CC_ARG(A1, 1), BF2_CC_ARG(A2, 2));                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                            \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                               \
}

// ToggleCameraCompTemplate's six camera-switch properties (IID 50440/CID 38118).
// BF2.exe 0x51688F/0x516C28 binds the two view modes with CameraViewMode metadata.
namespace {
CameraViewMode getChangeViewMode() { return static_cast<CameraViewMode>(activeToggleCameraCompTemplate()->getChangeCameraViewMode()); }
void setChangeViewMode(CameraViewMode value) { activeToggleCameraCompTemplate()->setChangeCameraViewMode(value); }
CameraViewMode getStartViewMode() { return static_cast<CameraViewMode>(activeToggleCameraCompTemplate()->getStartCameraViewMode()); }
void setStartViewMode(CameraViewMode value) { activeToggleCameraCompTemplate()->setStartCameraViewMode(value); }
}

} // namespace world
} // namespace hfe
} // namespace dice


// Registration order follows the original ELF list instances.
namespace dice { namespace hfe { namespace world {


} } } // namespace dice::hfe::world

// Static declarations retain the original list order in every image.
namespace dice { namespace hfe { namespace world {
BF2_CONSOLE_OBJECT("object", 2, 0)
// BF2.exe 0x50A47D; dedicated PE 0x483FA0: set the live spawner team through its typed interface.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTeam, objSpawnerSetTeam, activeSpawnerObject() != 0, int, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(team, int, activeSpawnerObject(), setTeamOnStart, getTeamOnStart, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(setActive, objSpawnerSetActive, activeSpawnerObject() != 0, bool, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(setControlPointId, objSpawnerSetControlPointId, activeSpawnerObject() != 0, int, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(getControlPointId, objSpawnerGetControlPointId, int, activeSpawnerObject() != 0, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(setVisibleTeam, objSpawnerSetVisibleTeam, activeSpawnerObject() != 0, int, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(getVisibleTeam, objSpawnerGetVisibleTeam, int, activeSpawnerObject() != 0, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(spawnOffset, Vec3, activeSpawnerObject(), setSpawnOffset, getSpawnOffset, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(addAbsolutePoint, addAreaAbsolutePoint,
    activeAreaObject() != 0, kObjTemplGameConsoleTag)
BF2_CONSOLE_OBJECT("Renderer", 2, 0)
// BF2.exe 0x0050AC6D; ELF 0x085B9630. Static, always-active, unranged property.
BF2_CONSOLE_PROPERTY_STATIC(soldier.debugDrawSkeletons, bool, SoldierTemplate::m_drawSkeleton,
    [](bool value) { SoldierTemplate::m_drawSkeleton = value; }, kObjTemplGameConsoleTag)
// BF2.exe 0x0050AD61; ELF 0x085B9A60. Static, always-active, unranged property.
BF2_CONSOLE_PROPERTY_STATIC(soldier.debugDrawCollision, bool, SoldierTemplate::m_drawCollision,
    [](bool value) { SoldierTemplate::m_drawCollision = value; }, kObjTemplGameConsoleTag)
// BF2.exe 0x0050AE55; ELF 0x085B9EB0. Static, always-active, unranged property.
BF2_CONSOLE_PROPERTY_STATIC(soldier.debugCharacterMode, int, SoldierTemplate::m_debugCharacterMode,
    [](int value) { SoldierTemplate::m_debugCharacterMode = value; }, kObjTemplGameConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 0)
// ELF 0x085BA220/0x085BA5C0; BF2.exe 0x0050AF0E/0x0050B03F;
// dedicated PE 0x00485270/0x00485440: own the name before selecting the soldier template.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(geometry1P, GameTemplateConsoleAccess::setSoldierGeometry1P,
                                   getActiveTemplate(CID_SoldierTemplate) != 0,
                                   std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(geometry3P, GameTemplateConsoleAccess::setSoldierGeometry3P,
                                   getActiveTemplate(CID_SoldierTemplate) != 0,
                                   std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(skeleton1P, objTemplSoldierSkeleton1P, getActiveTemplate(CID_SoldierTemplate) != 0, std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(skeleton3P, objTemplSoldierSkeleton3P, getActiveTemplate(CID_SoldierTemplate) != 0, std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(animationSystem1P, objTemplSoldierAnimSystem1P, getActiveTemplate(CID_SoldierTemplate) != 0, std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(animationSystem3P, objTemplSoldierAnimSystem3P, getActiveTemplate(CID_SoldierTemplate) != 0, std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_2_ACTIVE(poseCameraPosition, objTemplSoldierPoseCameraPos, getActiveTemplate(CID_SoldierTemplate) != 0, int, Vec3, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(inventorySize, U32,
                        getActiveTemplate(CID_SoldierTemplate) != 0,
                        static_cast<U32>(activeSoldierTempl()->getInventorySize()),
                        objTemplSoldierInventorySizeSet, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_5(setSkeletonCollisionBone, objTemplSoldierCollisionBone,
                     getActiveTemplate(CID_SoldierTemplate) != 0,
                     std::string, int, Vec3, float, float, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(soundFilter, std::string, activeSoldierTempl(), setSoundFilter, getSoundFilter, kObjTemplGameConsoleTag)
#if defined(BF2_ANIM_SHOULDERS) && BF2_ANIM_SHOULDERS
// [CHOSEN, not recovered] Ryan1490/OpenBF2#19. Percentage per soldier.
BF2_CONSOLE_PROPERTY_FN(firstPersonShoulderFollow, int,
                        getActiveTemplate(CID_SoldierTemplate) != 0,
                        shoulders::profiles().get(activeSoldierTempl()),
                        [](int value) { shoulders::profiles().set(activeSoldierTempl(),value); },
                        kObjTemplGameConsoleTag)
#endif
BF2_CONSOLE_PROPERTY(manDownCameraOffsetInDof, float, activeSoldierTempl(),
                     setManDownCameraOffsetInDof, getManDownCameraOffsetInDof, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(manDownCameraOffsetInUp, float, activeSoldierTempl(),
                     setManDownCameraOffsetInUp, getManDownCameraOffsetInUp, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintRecoverTime, float,
                        getActiveTemplate(CID_SoldierTemplate) != 0,
                        GameTemplateConsoleAccess::getSoldierSprintRecoverTime(),
                        GameTemplateConsoleAccess::setSoldierSprintRecoverTime,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintDissipationTime, float,
                        getActiveTemplate(CID_SoldierTemplate) != 0,
                        GameTemplateConsoleAccess::getSoldierSprintDissipationTime(),
                        GameTemplateConsoleAccess::setSoldierSprintDissipationTime,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_FLOAT(sprintLimit, float,
    getActiveTemplate(CID_SoldierTemplate) != 0, GameTemplateConsoleAccess::getSoldierSprintLimit(), GameTemplateConsoleAccess::setSoldierSprintLimit, 0.0f, 1.0f, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintLossAtJump, float,
                        getActiveTemplate(CID_SoldierTemplate) != 0,
                        GameTemplateConsoleAccess::getSoldierSprintLossAtJump(),
                        GameTemplateConsoleAccess::setSoldierSprintLossAtJump,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(gasMaskSprintFactor, float,
                        getActiveTemplate(CID_SoldierTemplate) != 0,
                        GameTemplateConsoleAccess::getSoldierGasMaskSprintFactor(),
                        GameTemplateConsoleAccess::setSoldierGasMaskSprintFactor,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(ragdollLandedDelay, float,
                        getActiveTemplate(CID_SoldierTemplate) != 0,
                        GameTemplateConsoleAccess::getSoldierRagdollLandedDelay(),
                        GameTemplateConsoleAccess::setSoldierRagdollLandedDelay,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(skeleton, objTemplAnimatedBundleSkeleton,
                            getActiveTemplate(CID_AnimatedBundleTemplate) != 0,
                            std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(animationSystem1P, objTemplAnimatedBundleAnimSystem1P,
                            getActiveTemplate(CID_AnimatedBundleTemplate) != 0,
                            std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(animationSystem3P, objTemplAnimatedBundleAnimSystem3P,
                            getActiveTemplate(CID_AnimatedBundleTemplate) != 0,
                            std::string, kObjTemplGameConsoleTag)
// Antenna sway properties. maxSwayAngle contains separate X and Z limits.
// BF2.exe 0x50C9E7; dedicated PE 0x487B50: shared skeleton property.
BF2_CONSOLE_PROPERTY_FN_NAMED("antenna.skeleton", std::string, getActiveTemplate(CID_AntennaObjectTemplate) != 0,
    GameTemplateConsoleAccess::antenna()->getSkeleton(),
    GameTemplateConsoleAccess::antenna()->setSkeleton, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("antenna.maxSwayAngle", Vec2, getActiveTemplate(CID_AntennaObjectTemplate) != 0,
                              GameTemplateConsoleAccess::getAntennaMaxSwayAngle(),
                              GameTemplateConsoleAccess::setAntennaMaxSwayAngle, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("antenna.stiffness", float, getActiveTemplate(CID_AntennaObjectTemplate) != 0,
                              GameTemplateConsoleAccess::getAntennaStiffness(),
                              GameTemplateConsoleAccess::setAntennaStiffness, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("antenna.damping", float, getActiveTemplate(CID_AntennaObjectTemplate) != 0,
                              GameTemplateConsoleAccess::getAntennaDamping(),
                              GameTemplateConsoleAccess::setAntennaDamping, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("antenna.accelerationFactor", float, getActiveTemplate(CID_AntennaObjectTemplate) != 0,
                              GameTemplateConsoleAccess::getAntennaAccelerationFactor(),
                              GameTemplateConsoleAccess::setAntennaAccelerationFactor, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("antenna.speedFactor", float, getActiveTemplate(CID_AntennaObjectTemplate) != 0,
                              GameTemplateConsoleAccess::getAntennaSpeedFactor(),
                              GameTemplateConsoleAccess::setAntennaSpeedFactor, kObjTemplGameConsoleTag)
// ELF initializes ConsoleClass308 at 0x085AE563 before yawSpeed at 0x085AE42F.
// Its executors 0x085C1E7A/0x085C1EA8 select CID_ItemTemplate.
// BF2.exe 0x50D18F and dedicated PE 0x4886D0 use IItemTemplate +0x18/+0x1C.
// This registration is independent of GenericFireArmTemplate's later itemType binding.
BF2_CONSOLE_PROPERTY(itemType, int, activeItemTemplate(),
                     setItemType, getItemType, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN(yawSpeed, float, getActiveTemplate(CID_ItemTemplate) != 0,
                        objectTemplateGetYawSpeed(), objectTemplateSetYawSpeed, kWeaponConsoleTag)
// ELF ConsoleClass310, executor 0x085C2730: ItemTemplate primary +0x158/+0x15C.
BF2_CONSOLE_PROPERTY(team, int, static_cast<ItemTemplate*>(getActiveTemplate(CID_ItemTemplate)),
                     setTeam, getTeam, kObjTemplGameConsoleTag)
// ConsoleClass311: ELF 0x085C2BA0, ItemTemplate primary +0x160/+0x164;
// BF2.exe 0x0050D4CC, primary +0x110/+0x114. Select ItemTemplate, not IItemTemplate.
BF2_CONSOLE_PROPERTY(teamChange, bool,
                     static_cast<ItemTemplate*>(getActiveTemplate(CID_ItemTemplate)),
                     setTeamChange, getTeamChange, kObjTemplGameConsoleTag)
// Item-container unlock level and replacement-item bindings.
BF2_CONSOLE_PROPERTY_FN(unlockLevel, int, getActiveTemplate(CID_ItemContainerTemplate) != 0,
                        GameTemplateConsoleAccess::getUnlockLevel(),
                        GameTemplateConsoleAccess::setUnlockLevel, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(replaceItem, GameTemplateConsoleAccess::replaceItem,
                                   getActiveTemplate(CID_ItemContainerTemplate) != 0,
                                   std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 16)
// ELF 0x085C3900/0x085C3E80 snapshot the string before selecting the firearm.
// BF2.exe 0x0050D814/0x0050D98A and dedicated PE 0x00489100/0x00489320 agree.
BF2_CONSOLE_PROPERTY_FN_VALUE(projectileTemplate, std::string,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_projectileTemplateName,
                        objTemplProjectileTemplateSet, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(secondaryProjectileTemplate, std::string,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_secondaryProjectileTemplateName,
                        objTemplSecondaryProjectileTemplateSet, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN(keepProjectiles, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_keepProjectiles,
                        objTemplKeepProjectilesSet, kWeaponConsoleTag)
// Firearm template properties. delayToUse and overheatPenalty call setters with side effects;
// the remaining rows directly update their authored values.
BF2_CONSOLE_PROPERTY_FN(velocity, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_velocity,
                        objTemplVelocitySet, kWeaponConsoleTag)
// Class-gated firearm properties for equipment type, deployment and HUD behavior.
BF2_CONSOLE_FIELD(weaponType,          int,   activeFireArm(), m_weaponType,          kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(itemIndex, int, activeFireArmItemTemplate(),
                     setItemIndex, getItemIndex, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(itemType, int, activeFireArmItemTemplate(),
                     setItemType, getItemType, kWeaponConsoleTag)
// the overheat model. All four were dead, which is why GenericFireArm::postFire's heat
// arithmetic has never had an effect: heatAddWhenFire stayed 0.0f on every weapon.
BF2_CONSOLE_PROPERTY_FN(heatAddWhenFire, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_heatAddWhenFire,
                        objTemplHeatAddWhenFireSet, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN(coolDownPerSec, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_coolDownPerSec,
                        objTemplCoolDownPerSecSet, kWeaponConsoleTag)
// Same GET/SET asymmetry as delayToUse: the read is the raw field, the write is clamped at 10.
BF2_CONSOLE_PROPERTY_FN(overheatPenalty, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_overheatPenalty,
                        objTemplOverheatPenaltySet, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN(inheritHeatFromPrimary, bool,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_inheritHeatFromPrimary,
                        objTemplInheritHeatFromPrimarySet, kWeaponConsoleTag)
// registered AS `hideFirstPerson`, which is the bare property string at 0x88FEE16 - NOT the
// `setHideFirstPerson` spelling makeScript writes. Registering the parser's name is what makes a
// .con file load; retail's save side emits a line its own parser rejects. No stock file writes it.
BF2_CONSOLE_PROPERTY_FN(hideFirstPerson, bool,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_setHideFirstPerson,
                        objTemplHideFirstPersonSet, kWeaponConsoleTag)
// The GET arm reads the float at +412 directly; only the SET arm goes through the method that
// also refreshes the +416 tick cache. That asymmetry is the executor's, not ours.
BF2_CONSOLE_PROPERTY_FN(delayToUse, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_delayToUse,
                        objTemplDelayToUseSet, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN(isSelectable, bool,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_isSelectable,
                        objTemplIsSelectableSet, kWeaponConsoleTag)
// The .con spelling and the member name differ - see the header's note on this field.
BF2_CONSOLE_PROPERTY_FN(forceSustainedFire, bool,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_canInternalHandleMessage,
                        objTemplForceSustainedFireSet, kWeaponConsoleTag)
// ELF 0x085C7DC0 / BF2.exe 0x0050E948 / dedicated PE 0x0048ABD0:
// own the input string before selecting the firearm.
BF2_CONSOLE_PROPERTY_FN_VALUE(blockInputOnRotBundle, std::string,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_blockInputOnRotBundle,
                        objTemplBlockInputOnRotBundleSet, kWeaponConsoleTag)
BF2_CONSOLE_FIELD(isGasMask,           bool,  activeFireArm(), m_isGasMask,           kWeaponConsoleTag)
BF2_CONSOLE_FIELD(isNightVision,       bool,  activeFireArm(), m_isNightVision,       kWeaponConsoleTag)
BF2_CONSOLE_FIELD(deployAnimationTime, float, activeFireArm(), m_deployAnimationTime, kWeaponConsoleTag)
BF2_CONSOLE_FIELD(canFireGuiIndex,     int,   activeFireArm(), m_canFireGuiIndex,     kWeaponConsoleTag)
BF2_CONSOLE_FIELD(cannotFireGuiIndex,  int,   activeFireArm(), m_cannotFireGuiIndex,  kWeaponConsoleTag)
BF2_CONSOLE_FIELD(cannotFireTimer,     float, activeFireArm(), m_cannotFireTimer,     kWeaponConsoleTag)
BF2_CONSOLE_FIELD(crosshairFireTime,   float, activeFireArm(), m_crosshairFireTime,   kWeaponConsoleTag)
// [CHOSEN, not recovered] Not a Battlefield 2 property: docs/radio-emotes.md.
BF2_CONSOLE_FIELD(allowEmoteAnimation, bool,  activeFireArm(), m_allowEmoteAnimation, kWeaponConsoleTag)
// Common fire-component template surface.  The PE generated executors are 0x48BA40..0x48D040;
// all gate through getActiveTemplateComponent(50417, 38100).  `addFireRate` is exactly an `int`
// method argument in the generated constructor (0x48C7E0), not an unresolved FireRate parser.
BF2_CONSOLE_PROPERTY(fire.roundsPerMinute, int, activeFireCompTemplate(),
                     setRoundsPerMinute, getRoundsPerMinute, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.fireStartDelay, RandomDistribution, activeFireCompTemplate(),
                     setFireStartDelay, getFireStartDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.fireLaunchDelay, float, activeFireCompTemplate(),
                     setFireLaunchDelay, getFireLaunchDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(fire.fireInput, io::PlayerInputMap,
    activeFireCompTemplate(), setFireInput, getFireInput, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(fire.altFireInput, io::PlayerInputMap,
    activeFireCompTemplate(), setAltFireInput, getAltFireInput, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(fire.ignoreFireButton, io::PlayerInputMap,
    activeFireCompTemplate(), setIgnoreFireButton, getIgnoreFireButton, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.batchSize, int, activeFireCompTemplate(),
                     setBatchSize, getBatchSize, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.burstSize, int, activeFireCompTemplate(),
                     setBurstSize, getBurstSize, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(fire.addFireRate, objTemplFireAddFireRate,
                            activeFireCompTemplate() != 0, int, kWeaponConsoleTag)
#if !DEDICATED
namespace {
void setFireProjectileStartPosition(const Vec3& value)
{
    const auto copied = copyConsoleValueVector(value);
    activeFireCompTemplate()->setProjectileStartPosition(copied);
}
}
BF2_CONSOLE_PROPERTY_FN(fire.projectileStartPosition, Vec3, activeFireCompTemplate() != nullptr,
    copyConsoleVector(activeFireCompTemplate()->getProjectileStartPosition()),
    setFireProjectileStartPosition, kWeaponConsoleTag)
#else
BF2_CONSOLE_PROPERTY(fire.projectileStartPosition, Vec3, activeFireCompTemplate(),
                     setProjectileStartPosition, getProjectileStartPosition, kWeaponConsoleTag)
#endif
BF2_CONSOLE_PROPERTY(fire.fireInCameraDof, bool, activeFireCompTemplate(),
                     setFireInCameraDof, getFireInCameraDof, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.fireInCameraDofLocked, bool, activeFireCompTemplate(),
                     setFireInCameraDofLocked, getFireInCameraDofLocked, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.maxProjectilesInWorld, int, activeFireCompTemplate(),
                     setMaxProjectilesInWorld, getMaxProjectilesInWorld, kWeaponConsoleTag)
BF2_WEAPON_METHOD_3_ACTIVE(fire.addTimeEvent, objTemplFireAddTimeEvent,
                           activeSingleFireCompTemplate() != 0,
                           WeaponTrigger, WeaponAction, float, kWeaponConsoleTag)
// SingleFireCompTemplate surface.  These bindings all gate CID 38107 in the PE executors
// (0x48D4B0..0x48E2B0); the five delay properties call the named time-event wrappers while the
// four scalar properties directly address the recovered leaf fields.
BF2_CONSOLE_PROPERTY(fire.hideWeaponAfterFiringDelay, float, activeSingleFireCompTemplate(),
                     setHideWeaponAfterFiringDelay, getHideWeaponAfterFiringDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.dropWeaponAfterFiringDelay, float, activeSingleFireCompTemplate(),
                     setDropWeaponAfterFiringDelay, getDropWeaponAfterFiringDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.showWeaponAfterReloadDelay, float, activeSingleFireCompTemplate(),
                     setShowWeaponAfterReloadDelay, getShowWeaponAfterReloadDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.dropWeaponAfterReloadDelay, float, activeSingleFireCompTemplate(),
                     setDropWeaponAfterReloadDelay, getDropWeaponAfterReloadDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.hideWeaponAfterReloadDelay, float, activeSingleFireCompTemplate(),
                     setHideWeaponAfterReloadDelay, getHideWeaponAfterReloadDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.dropLod, int, activeSingleFireCompTemplate(),
                     setDropLod, getDropLod, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.hideLod, int, activeSingleFireCompTemplate(),
                     setHideLod, getHideLod, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.busyUntilButtonRelease, bool, activeSingleFireCompTemplate(),
                     setBusyUntilButtonRelease, getBusyUntilButtonRelease, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.onlyFireWhenProne, bool, activeSingleFireCompTemplate(),
                     setOnlyFireWhenProne, getOnlyFireWhenProne, kWeaponConsoleTag)
// MultiFireCompTemplate and LPFireCompTemplate.  The first three entries are genuine methods:
// add/remove mutate the authored barrel-name list and isBarrel returns a bool.  `radioMessageDelay`
// belongs to LPFire, despite sitting beside MultiFire's registrations in the retail weapons TU.
BF2_CONSOLE_METHOD_1_ACTIVE(fire.addBarrelName, objTemplMultiFireAddBarrelName,
                            activeMultiFireCompTemplate() != 0,
                            std::string, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(fire.removeBarrelName, objTemplMultiFireRemoveBarrelName,
                            activeMultiFireCompTemplate() != 0,
                            std::string, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(fire.isBarrel, objTemplMultiFireIsBarrel, bool,
                                activeMultiFireCompTemplate() != 0,
                                std::string, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.useDummyProjectiles, bool, activeMultiFireCompTemplate(),
                     setUseDummyProjectiles, getUseDummyProjectiles, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.radioMessageDelay, float, activeLPFireCompTemplate(),
                     setRadioMessageDelay, getRadioMessageDelay, kWeaponConsoleTag)
// ThrownFireCompTemplate.  The property constructors at PE 0x48EC60..0x48F600 spell all scalar
// arguments `float`, except the exact `Vec3` spelling for projectileStartRotation.  Their
// executors gate CID 38110.  In particular, projectileStartRotation writes the leaf's own Vec3 at
// PE +0xA0; it is not a guessed alias of FireCompTemplate's earlier rotation member.
BF2_CONSOLE_PROPERTY(fire.fireLaunchDelaySoft, float, activeThrownFireCompTemplate(),
                     setFireLaunchDelaySoft, getFireLaunchDelaySoft, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.timeToReachMaxStrengthSlow, float, activeThrownFireCompTemplate(),
                     setTimeToReachMaxStrengthSlow, getTimeToReachMaxStrengthSlow,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.pullbackTime, float, activeThrownFireCompTemplate(),
                     setPullbackTime, getPullbackTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.showWeaponAfterReloadDelay, float, activeThrownFireCompTemplate(),
                     setShowWeaponAfterReloadDelay, getShowWeaponAfterReloadDelay,
                     kWeaponConsoleTag)
#if !DEDICATED
namespace {
void setThrownProjectileStartRotation(const Vec3& value)
{
    const auto copied = copyConsoleValueVector(value);
    activeThrownFireCompTemplate()->setProjectileStartRotation(copied);
}
}
BF2_CONSOLE_PROPERTY_FN(fire.projectileStartRotation, Vec3, activeThrownFireCompTemplate() != nullptr,
    copyConsoleVector(activeThrownFireCompTemplate()->getProjectileStartRotation()),
    setThrownProjectileStartRotation, kWeaponConsoleTag)
#else
BF2_CONSOLE_PROPERTY(fire.projectileStartRotation, Vec3, activeThrownFireCompTemplate(),
                     setProjectileStartRotation, getProjectileStartRotation, kWeaponConsoleTag)
#endif
BF2_CONSOLE_PROPERTY(fire.randomRotationSpeed, float, activeThrownFireCompTemplate(),
                     setRandomRotationSpeed, getRandomRotationSpeed, kWeaponConsoleTag)
// ExplosivesFireCompTemplate. PE constructors 0x48F7C0/0x48F9A0/0x48FB70/0x48FDC0 in .CRT
// declaration order and their
// generated executors gate CID 38111; detonatorObject is the recovered direct std::string field
// binding while the three times use their cache-updating named setters.
BF2_CONSOLE_PROPERTY(fire.toggleWeaponTime, float, activeExplosivesFireCompTemplate(),
                     setToggleWeaponTime, getToggleWeaponTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.triggerChargesTime, float, activeExplosivesFireCompTemplate(),
                     setTriggerChargesTime, getTriggerChargesTime, kWeaponConsoleTag)
namespace {
// These three executors make a second argument copy and a value-returning GET.
// [PLATFORM] ELF 0x085D5050/0x085D88A0/0x085F0200 copy after selection;
// PE copies first (client 0x00511DFD/0x00512BF9/0x00518DB5,
// dedicated 0x0048FC60/0x004911A0/0x0049A570).
template<class Receiver>
void copyConsoleString(Receiver* (*select)(),
                       void (Receiver::*setter)(const std::string&), const std::string& input)
{
#if !DEDICATED || defined(_WIN32)
    const std::string value = input;
    Receiver* receiver = select();
#else
    Receiver* receiver = select();
    const std::string value = input;
#endif
    (receiver->*setter)(value);
}
std::string detonatorObjectGet() { return activeExplosivesFireCompTemplate()->getDetonatorObject(); }
void detonatorObjectSet(const std::string& value)
{ copyConsoleString(activeExplosivesFireCompTemplate, &ExplosivesFireCompTemplate::setDetonatorObject, value); }
std::string magLinkWeaponGet() { return activeAmmoCompTemplate()->getMagLinkWeapon(); }
void magLinkWeaponSet(const std::string& value)
{ copyConsoleString(activeAmmoCompTemplate, &AmmoCompTemplate::setMagLinkWeapon, value); }
std::string connectionEffectGet() { return activeTargetCompTemplate()->getConnectionEffect(); }
void connectionEffectSet(const std::string& value)
{ copyConsoleString(activeTargetCompTemplate, &TargetCompTemplate::setConnectionEffect, value); }
}
BF2_CONSOLE_PROPERTY_FN_VALUE(fire.detonatorObject, std::string, activeExplosivesFireCompTemplate() != 0,
                             detonatorObjectGet(), detonatorObjectSet, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.showWeaponAfterReloadDelay, float, activeExplosivesFireCompTemplate(),
                     setShowWeaponAfterReloadDelay, getShowWeaponAfterReloadDelay,
                     kWeaponConsoleTag)
// AmmoCompTemplate's fourteen common properties.  The generated executors gate the abstract base
// implementation CID so both concrete ammo leaves inherit this surface.  Duration/fraction fields
// use the recovered setters: they preserve the clamped `changeMagAt` and the truncated 30 Hz caches.
BF2_CONSOLE_PROPERTY(ammo.autoReload, bool, activeAmmoCompTemplate(),
                     setAutoReload, getAutoReload, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.instantReloadOnEnable, bool, activeAmmoCompTemplate(),
                     setInstantReloadOnEnable, getInstantReloadOnEnable, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.ammoType, int, activeAmmoCompTemplate(),
                     setAmmoType, getAmmoType, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.magSize, int, activeAmmoCompTemplate(),
                     setMagSize, getMagSize, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.nrOfMags, int, activeAmmoCompTemplate(),
                     setNrOfMags, getNrOfMags, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.reloadAmount, int, activeAmmoCompTemplate(),
                     setReloadAmount, getReloadAmount, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.reloadTime, float, activeAmmoCompTemplate(),
                     setReloadTime, getReloadTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.firstShotExtraTime, float, activeAmmoCompTemplate(),
                     setExtraReloadTimeFirst, getFirstShotExtraTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.lastShotExtraTime, float, activeAmmoCompTemplate(),
                     setExtraReloadTimeLast, getLastShotExtraTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.changeMagAt, float, activeAmmoCompTemplate(),
                     setChangeMagAt, getChangeMagAt, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(ammo.magLinkWeapon, std::string, activeAmmoCompTemplate() != 0,
                             magLinkWeaponGet(), magLinkWeaponSet, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.minimumTimeUntilReload, float, activeAmmoCompTemplate(),
                     setMinimumTimeToReload, getMinimumTimeUntilReload, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.toggleWhenNoAmmo, bool, activeAmmoCompTemplate(),
                     setToggleWhenNoAmmo, getToggleWhenNoAmmo, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.reloadWithoutPlayer, bool, activeAmmoCompTemplate(),
                     setReloadWithoutPlayer, getReloadWithoutPlayer, kWeaponConsoleTag)
// ReplenishingAmmoCompTemplate's seven leaf properties.  abilityDrain/abilityStrength use their
// cache-updating setters; replenishingType is the recovered RTHeal/RTAmmo enum parser above.
BF2_CONSOLE_PROPERTY(ammo.abilityDrain, float, activeReplenishingAmmoCompTemplate(),
                     setAbilityDrain, getAbilityDrain, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.abilityCost, float, activeReplenishingAmmoCompTemplate(),
                     setAbilityCost, getAbilityCost, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.abilityMaterial, int, activeReplenishingAmmoCompTemplate(),
                     setAbilityMaterial, getAbilityMaterial, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.abilityRadius, float, activeReplenishingAmmoCompTemplate(),
                     setAbilityRadius, getAbilityRadius, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.abilityStrength, float, activeReplenishingAmmoCompTemplate(),
                     setAbilityStrength, getAbilityStrength, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(ammo.replenishingType, ReplenishingType,
    activeReplenishingAmmoCompTemplate(), setReplenishingType, getReplenishingType, 0, 2, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.onlyActiveWhileFiring, bool, activeReplenishingAmmoCompTemplate(),
                     setOnlyActiveWhileFiring, getOnlyActiveWhileFiring, kWeaponConsoleTag)
// Common deviation surface. The generated executors resolve the base implementation through
// IID 50428/CID 38102, so all three leaves inherit it. Registration order is the PE's .CRT order;
// each grouped method preserves retail's non-obvious `maximum`-first argument order.
BF2_CONSOLE_METHOD_3(deviation.setFireDev, objTemplDeviationSetFireDev,
                     activeDeviationCompTemplate() != 0,
                     float, float, float, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.minDev, float, activeDeviationCompTemplate(),
                     setMinDev, getMinDev, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.subProjectileDev, float, activeDeviationCompTemplate(),
                     setSubProjectileDev, getSubProjectileDev, kWeaponConsoleTag)
// ELF ConsoleClass441, executor 0x085DCCD0: IID_IWeaponDeviationCompTemplate,
// CID_SimpleDeviationCompTemplate; direct maximum field at +0x10.
BF2_CONSOLE_PROPERTY(deviation.fireDevMax, float, activeSimpleDeviationCompTemplate(),
                     setFireDevMax, getFireDevMax, kWeaponConsoleTag)
// ELF ConsoleClass442, executor 0x085DD150: SimpleDeviationCompTemplate +0x08.
BF2_CONSOLE_PROPERTY(deviation.fireDevAdd, float, activeSimpleDeviationCompTemplate(),
                     setFireDevAdd, getFireDevAdd, kWeaponConsoleTag)
// ELF ConsoleClass443, executor 0x085DD5D0: SimpleDeviationCompTemplate +0x0C.
BF2_CONSOLE_PROPERTY(deviation.fireDevSub, float, activeSimpleDeviationCompTemplate(),
                     setFireDevSub, getFireDevSub, kWeaponConsoleTag)
// TargetDeviation's one leaf field. Retail gates it through the same deviation IID and concrete
// CID 38126, then addresses the template's +0x20 radius.
BF2_CONSOLE_PROPERTY(deviation.radius, float, activeTargetDeviationCompTemplate(),
                     setRadius, getRadius, kWeaponConsoleTag)
// SoldierDeviationCompTemplate. The four-argument setters store maximum last in memory (at the
// highest field offset); the three-argument misc setter follows the same maximum-first contract.
BF2_CONSOLE_METHOD_4(deviation.setTurnDev, objTemplSoldierDeviationSetTurnDev,
                     activeSoldierDeviationCompTemplate() != 0,
                     float, float, float, float, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_4(deviation.setSpeedDev, objTemplSoldierDeviationSetSpeedDev,
                     activeSoldierDeviationCompTemplate() != 0,
                     float, float, float, float, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_3(deviation.setMiscDev, objTemplSoldierDeviationSetMiscDev,
                     activeSoldierDeviationCompTemplate() != 0,
                     float, float, float, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.turnDevAddPitch, float, activeSoldierDeviationCompTemplate(),
                     setTurnDevAddPitch, getTurnDevAddPitch, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.turnDevAddYaw, float, activeSoldierDeviationCompTemplate(),
                     setTurnDevAddYaw, getTurnDevAddYaw, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.turnDevSub, float, activeSoldierDeviationCompTemplate(),
                     setTurnDevSub, getTurnDevSub, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.turnDevMax, float, activeSoldierDeviationCompTemplate(),
                     setTurnDevMax, getTurnDevMax, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.speedDevAddForward, float, activeSoldierDeviationCompTemplate(),
                     setSpeedDevAddForward, getSpeedDevAddForward, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.speedDevAddStrafe, float, activeSoldierDeviationCompTemplate(),
                     setSpeedDevAddStrafe, getSpeedDevAddStrafe, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.speedDevSub, float, activeSoldierDeviationCompTemplate(),
                     setSpeedDevSub, getSpeedDevSub, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.speedDevMax, float, activeSoldierDeviationCompTemplate(),
                     setSpeedDevMax, getSpeedDevMax, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.miscDevAddJump, float, activeSoldierDeviationCompTemplate(),
                     setMiscDevAddJump, getMiscDevAddJump, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.miscDevSub, float, activeSoldierDeviationCompTemplate(),
                     setMiscDevSub, getMiscDevSub, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.miscDevMax, float, activeSoldierDeviationCompTemplate(),
                     setMiscDevMax, getMiscDevMax, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.devModStand, float, activeSoldierDeviationCompTemplate(),
                     setDevModStand, getDevModStand, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.devModCrouch, float, activeSoldierDeviationCompTemplate(),
                     setDevModCrouch, getDevModCrouch, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.devModLie, float, activeSoldierDeviationCompTemplate(),
                     setDevModLie, getDevModLie, kWeaponConsoleTag)
// [PLATFORM] Win32 registers devModZoom. The Linux ELF's corresponding string is the shorter
// deviation.devMod; this dedicated-server rebuild follows the PE console ABI.
BF2_CONSOLE_PROPERTY(deviation.devModZoom, float, activeSoldierDeviationCompTemplate(),
                     setDevModZoom, getDevModZoom, kWeaponConsoleTag)
// ELF ConsoleClass467..469, executors 0x085E3790/0x085E3C10/0x085E4090:
// the soldier receiver has separate registrations for the inherited +0x08/+0x0C/+0x10 fields.
BF2_CONSOLE_PROPERTY(deviation.fireDevAdd, float, activeSoldierDeviationCompTemplate(),
                     setFireDevAdd, getFireDevAdd, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.fireDevSub, float, activeSoldierDeviationCompTemplate(),
                     setFireDevSub, getFireDevSub, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.fireDevMax, float, activeSoldierDeviationCompTemplate(),
                     setFireDevMax, getFireDevMax, kWeaponConsoleTag)
// DefaultZoomCompTemplate.  PE generated executors gate the base two properties through
// IID 50440/CID 38104 and the seven leaf properties through IID 50440/CID 38117.
// The spelling mismatch is shipped: the standalone command registered here is `zoomInput`, while
// ZoomCompTemplate::makeScript emits `cameraInput`. Preserve both rather than normalising them.
BF2_CONSOLE_PROPERTY_RANGED(zoom.zoomInput, io::PlayerInputMap,
    activeZoomCompTemplate(), setCameraInput, getCameraInput, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.onlyZoomWhenProne, bool, activeZoomCompTemplate(),
                     setOnlyZoomWhenProne, getOnlyZoomWhenProne, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(zoom.addZoomFactor, objTemplZoomAddZoomFactor,
                            activeDefaultZoomCompTemplate() != 0, float, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.zoomDelay, float, activeDefaultZoomCompTemplate(),
                     setZoomDelay, getZoomDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.zoomLod, int, activeDefaultZoomCompTemplate(),
                     setZoomLod, getZoomLod, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.changeFovDelay, float, activeDefaultZoomCompTemplate(),
                     setChangeFovDelay, getChangeFovDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.zoomOutAfterFire, bool, activeDefaultZoomCompTemplate(),
                     setZoomOutAfterFire, getZoomOutAfterFire, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.mouseSpeedMod, float, activeDefaultZoomCompTemplate(),
                     setMouseSpeedMod, getMouseSpeedMod, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.disableMuzzleWhenZoomed, bool, activeDefaultZoomCompTemplate(),
                     setDisableMuzzleWhenZoomed, getDisableMuzzleWhenZoomed, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.changeCameraId, int, activeToggleCameraCompTemplate(),
                     setChangeCameraId, getChangeCameraId, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(zoom.changeCameraViewMode, CameraViewMode, activeToggleCameraCompTemplate() != 0,
                               getChangeViewMode(), setChangeViewMode, 0, 8, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.startCameraId, int, activeToggleCameraCompTemplate(),
                     setStartCameraId, getStartCameraId, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(zoom.startCameraViewMode, CameraViewMode, activeToggleCameraCompTemplate() != 0,
                               getStartViewMode(), setStartViewMode, 0, 8, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.useProjectileCamera, bool, activeToggleCameraCompTemplate(),
                     setUseProjectileCamera, getUseProjectileCamera, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.allowUntoggledFire, bool, activeToggleCameraCompTemplate(),
                     setAllowUntoggledFire, getAllowUntoggledFire, kWeaponConsoleTag)
// SoldierBasedRecoilCompTemplate's eight properties come first in the retail registration order.
// The following six WeaponBased properties resolve the same recoil-template secondary identity
// (IID 50424), then require their respective concrete CID. Cache-updating setters retain the
// derived periods and recoil graph consumed by the runtimes.
BF2_CONSOLE_PROPERTY(recoil.hasRecoilForce, bool, activeSoldierBasedRecoilCompTemplate(),
                     setHasRecoilForce, getHasRecoilForce, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.goBackOnRecoil, bool, activeSoldierBasedRecoilCompTemplate(),
                     setGoBackOnRecoil, getGoBackOnRecoil, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilForceUp, RandomDistribution,
                     activeSoldierBasedRecoilCompTemplate(),
                     setRecoilForceUp, getRecoilForceUp, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilForceLeftRight, RandomDistribution,
                     activeSoldierBasedRecoilCompTemplate(),
                     setRecoilForceLeftRight, getRecoilForceLeftRight, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.zoomModifier, float, activeSoldierBasedRecoilCompTemplate(),
                     setZoomModifier, getZoomModifier, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilGraphFrameCount, int,
                     activeSoldierBasedRecoilCompTemplate(),
                     setRecoilGraphNumFrames, getRecoilGraphFrameCount, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_FLOAT(recoil.recoilGraphExponent, float,
    activeSoldierBasedRecoilCompTemplate() != 0, activeSoldierBasedRecoilCompTemplate()->getRecoilGraphExponent(), activeSoldierBasedRecoilCompTemplate()->setRecoilGraphExponent, 0.0f, 10.0f, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilGraphTotalMovement, float,
                     activeSoldierBasedRecoilCompTemplate(),
                     setRecoilGraphTotalMove, getRecoilGraphTotalMovement, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilSize, float, activeWeaponBasedRecoilCompTemplate(),
                     setRecoilSize, getRecoilSize, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilSpeed, float, activeWeaponBasedRecoilCompTemplate(),
                     setRecoilSpeed, getRecoilSpeed, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilSpeedGB, float, activeWeaponBasedRecoilCompTemplate(),
                     setRecoilSpeedGB, getRecoilSpeedGB, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilForce, float, activeWeaponBasedRecoilCompTemplate(),
                     setRecoilForce, getRecoilForce, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.cameraRecoilSpeed, float, activeWeaponBasedRecoilCompTemplate(),
                     setCameraRecoilSpeed, getCameraRecoilSpeed, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.cameraRecoilSize, float, activeWeaponBasedRecoilCompTemplate(),
                     setCameraRecoilSize, getCameraRecoilSize, kWeaponConsoleTag)
// ELF ConsoleClass517, executor 0x085ED250 and gate 0x085ECFC0: IID 50436/CID 38120,
// DefaultAnimationCompTemplate, calling the inherited animate-on-zoom virtual pair.
// BF2.exe executor 0x00518266/gate 0x0051859E loads the same CID from 0x0091C2A4.
BF2_CONSOLE_PROPERTY(animation.animateOnZoom, bool, activeDefaultAnimationCompTemplate(),
                     setAnimateOnZoom, getAnimateOnZoom, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(animation.useShiftAnimation, bool, activeDefaultAnimationCompTemplate(),
                     setUseShiftAnimation, getUseShiftAnimation, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(animation.shiftDelay, float, activeDefaultAnimationCompTemplate(),
                     setShiftDelay, getShiftDelay, kWeaponConsoleTag)
// ELF 0x085EDEB0 / 0x085EE020 / 0x085EDC50: float extraction/formatting around Boolean accessors.
namespace {
float weaponGetLoopingFire() { return static_cast<float>(activeDefaultAnimationCompTemplate()->getLoopingFire()); }
void weaponSetLoopingFire(float value) { activeDefaultAnimationCompTemplate()->setLoopingFire(value != 0.0f); }
}
BF2_CONSOLE_PROPERTY_FN(animation.loopingFire, float, activeDefaultAnimationCompTemplate() != 0,
                        weaponGetLoopingFire(), weaponSetLoopingFire, kWeaponConsoleTag)
// Target component family in retail registration order. The base PE executors resolve
// IID 50444/CID 38106; the three leaf groups require their concrete CIDs. The two-argument
// onLockChangeToWeapon command is the shipped bool/string method rather than a scalar property.
BF2_CONSOLE_PROPERTY_RANGED(target.targetInput, io::PlayerInputMap,
    activeTargetCompTemplate(), setTargetInput, getTargetInput, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_2_ACTIVE(target.onLockChangeToWeapon,
                            objTemplTargetSetOnLockChangeToWeapon,
                            activeTargetCompTemplate() != 0,
                            bool, std::string, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(target.targetSystem, TargetSystem,
    activeTargetCompTemplate(), setTargetSystem, getTargetSystem, 0, 6, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.maxDistance, float, activeTargetCompTemplate(),
                     setMaxDistance, getMaxDistance, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.setTargetAtMaxDistance, bool, activeTargetCompTemplate(),
                     setSetTargetAtMaxDistance, getSetTargetAtMaxDistance, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(target.connectionEffect, std::string, activeTargetCompTemplate() != 0,
                             connectionEffectGet(), connectionEffectSet, kWeaponConsoleTag)
// These SET arms enable their flag even for false. Discard the macro argument before
// evaluation: the original executors do not read the parsed Boolean slot at all.
// ELF 0x85F0740 / BF2.exe 0x518F96 / dedicated PE 0x49A810.
#define BF2_TARGET_ENABLE_ZOOMED(ignored) activeTargetCompTemplate()->setConnectionEffectOnlyWhenZoomed(true)
BF2_CONSOLE_PROPERTY_FN(target.connectionEffectOnlyWhenZoomed, bool, activeTargetCompTemplate() != 0,
    activeTargetCompTemplate()->getConnectionEffectOnlyWhenZoomed(), BF2_TARGET_ENABLE_ZOOMED, kWeaponConsoleTag)
#undef BF2_TARGET_ENABLE_ZOOMED
// ELF 0x85F0BC0 / BF2.exe 0x5190AA / dedicated PE 0x49A9C0.
#define BF2_TARGET_ENABLE_CAMERA_DIRECTION(ignored) activeTargetCompTemplate()->setUseCameraDirectionToTarget(true)
BF2_CONSOLE_PROPERTY_FN(target.useCameraDirectionToTarget, bool, activeTargetCompTemplate() != 0,
    activeTargetCompTemplate()->getUseCameraDirectionToTarget(), BF2_TARGET_ENABLE_CAMERA_DIRECTION, kWeaponConsoleTag)
#undef BF2_TARGET_ENABLE_CAMERA_DIRECTION
// ELF 0x85F1040 / BF2.exe 0x5191BE / dedicated PE 0x49AB90.
#define BF2_TARGET_ENABLE_LOCK_WARNING(ignored) activeTargetCompTemplate()->setSendVehicleLockWarning(true)
BF2_CONSOLE_PROPERTY_FN(target.sendVehicleLockWarning, bool, activeTargetCompTemplate() != 0,
    activeTargetCompTemplate()->getSendVehicleLockWarning(), BF2_TARGET_ENABLE_LOCK_WARNING, kWeaponConsoleTag)
#undef BF2_TARGET_ENABLE_LOCK_WARNING
BF2_CONSOLE_PROPERTY(target.lockDelay, float, activeMultiFireArmTargetCompTemplate(),
                     setLockDelay, getLockDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.loseLockDelay, float, activeMultiFireArmTargetCompTemplate(),
                     setLoseLockDelay, getLoseLockDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.lockAngle, float, activeMultiFireArmTargetCompTemplate(),
                     setLockAngle, getLockAngle, kWeaponConsoleTag)
// ELF 0x085F2320 / BF2.exe 0x00519618 / dedicated PE 0x0049B260:
// snapshot first; assign the name, then clear the cached template.
BF2_CONSOLE_PROPERTY_FN_VALUE(target.targetObjectTemplate, std::string, activeLPTargetCompTemplate() != 0,
    activeLPTargetCompTemplate()->getTargetObjectTemplateName(),
    activeLPTargetCompTemplate()->setTargetObjectTemplate, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.updateInterval, float, activeLPTargetCompTemplate(),
                     setUpdateInterval, getUpdateInterval, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.disableFireWhenActiveMissile, bool, activeLPTargetCompTemplate(),
                     setDisableFireWhenActiveMissile, getDisableFireWhenActiveMissile,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.disableGuidanceOnReload, bool, activeLPTargetCompTemplate(),
                     setDisableGuidanceOnReload, getDisableGuidanceOnReload, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.useDynamicVelocity, bool, activeSimpleTargetCompTemplate(),
                     setUseDynamicVelocity, getUseDynamicVelocity, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.minVelocity, float, activeSimpleTargetCompTemplate(),
                     setMinVelocity, getMinVelocity, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.maxVelocity, float, activeSimpleTargetCompTemplate(),
                     setMaxVelocity, getMaxVelocity, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.velocityModifier, float, activeSimpleTargetCompTemplate(),
                     setVelocityModifier, getVelocityModifier, kWeaponConsoleTag)
// DefaultSoundCompTemplate. The generated PE executors gate both properties through
// IID 50432/CID 38119 and address the template's own +0x0C/+0x10 fields through these accessors.
BF2_CONSOLE_PROPERTY(sound.noisy, bool, activeDefaultSoundCompTemplate(),
                     setNoisy, getNoisy, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(sound.maxSoundsPerBurst, int, activeDefaultSoundCompTemplate(),
                     setMaxSoundsPerBurst, getMaxSoundsPerBurst, kWeaponConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 20)
BF2_CONSOLE_FIELD(hasOnTimeEffect, bool, activeGenericProjectile(), m_hasOnTimeEffect, kProjectileCompConsoleTag)
// The remaining stock TOW lifetime/direct-impact surface. timeToLive is a full five-word
// RandomDistribution (ELF executor 0x85F5540 / PE 0x49C690), not a scalar. minDamage has a raw SET
// but its GET calls getMinDamage so the shipped -1 sentinel falls back to damage. damage,
// hasOnTimeEffect and damageOwner are plain direct fields in both images.
BF2_CONSOLE_PROPERTY_FN(timeToLive, RandomDistribution,
                        getActiveTemplate(CID_GenericProjectileTemplate) != 0,
                        activeGenericProjectile()->getTimeToLive(),
                        setGenericProjectileTimeToLive, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(invisible,             bool,  activeGenericProjectile(), m_invisible,             kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(minDamage, float,
                        getActiveTemplate(CID_GenericProjectileTemplate) != 0,
                        activeGenericProjectile()->getMinDamage(),
                        setGenericProjectileMinDamage, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(damage, float, activeGenericProjectile(), m_projectileDamage, kProjectileCompConsoleTag)
// ConsoleClass569 (ELF 0x85F6750 / PE 0x49CE50) dispatches the template's bool
// setter/getter. The stock defibrillator enables this property so its point projectile
// reaches a disabled soldier's collision skeleton (ELF template byte +0x1F9 / PE +0x2D9).
BF2_CONSOLE_PROPERTY(damageMandownSoldiers, bool, activeGenericProjectile(), setDamageMandownSoldiers, getDamageMandownSoldiers, kProjectileCompConsoleTag)
// Generic projectile properties use the active-template class gate and zero/one arguments for get/set.
// armingDelay's setter also updates ticks; tracerTemplate's setter invalidates its cache.
// The trailEffectTemplate store is known, but its wet/dry label conflicts with activation's selector;
// verify that pairing before relying on the labels.
BF2_CONSOLE_FIELD(distToStartLoseDamage, float, activeGenericProjectile(), m_distToStartLoseDamage, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(distToMinDamage,       float, activeGenericProjectile(), m_distToMinDamage,       kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(damageOwner, bool, activeGenericProjectile(), m_byte1F8, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(timeToRemoveTK,        float, activeGenericProjectile(), m_timeToRemoveTK,        kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(addToProjectileList,   bool,  activeGenericProjectile(), m_addToProjectileList,   kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(localPredictOnClient, bool, activeGenericProjectile(),
                     setLocalPredictOnClient, getLocalPredictOnClient, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(detonateAfterProjectileStopped, bool, activeGenericProjectile(),
                  m_detonateAfterProjectileStopped, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(detonateAfterProjectileStoppedMinSpeed, float, activeGenericProjectile(),
                  m_detonateAfterProjectileStoppedMinSpeed, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(tracerTemplate, std::string, activeGenericProjectile(),
                     setTracerTemplateName, getTracerTemplateName, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(tracerInterval, int, activeGenericProjectile(),
                     setTracerInterval, getTracerInterval, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(tracerScaler,           float, activeGenericProjectile(), m_tracerScaler,           kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(maxTracerScaler,        float, activeGenericProjectile(), m_maxTracerScaler,        kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(minTracerScaler,        float, activeGenericProjectile(), m_minTracerScaler,        kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(tracerSizeModifier,     float, activeGenericProjectile(), m_tracerSizeModifier,     kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(tracerConvergeDistance, float, activeGenericProjectile(), m_tracerConvergeDistance, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(armingDelay, float, getActiveTemplate(CID_GenericProjectileTemplate) != 0,
                        activeGenericProjectile()->m_armingDelay,
                        setGenericProjectileArmingDelay, kProjectileCompConsoleTag)
// GenericProjectile's motor scalars are distinct from RotationalBundle's same-named Vec3
// properties. Retail selects between them with the active-template CID. Both ports' generated
// executors are direct field reads/writes: startDelay is ELF +0x1D4 / PE +0x2B4
// (0x85FB370 / 0x49EC40), acceleration is +0x1EC / +0x2CC (0x85FC0C0 / 0x49F160), and maxSpeed
// is +0x1F0 / +0x2D0 (0x85FC520 / 0x49F320). startDelay controls the launch effect only; the
// recovered GenericProjectile::handleUpdate motor consumes acceleration and maxSpeed directly.
BF2_CONSOLE_FIELD(startDelay,   float, activeGenericProjectile(), m_field1D4, kProjectileCompConsoleTag)
// Projectile map-marker properties share their spelling with SupplyObject properties.
// The active-template class gate selects the correct receiver; both bindings are required.
BF2_CONSOLE_FIELD(visibleOn3dMap, bool, activeGenericProjectile(), m_byte1FA, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("3dMapIcon", int,
                              getActiveTemplate(CID_GenericProjectileTemplate) != 0,
                              activeGenericProjectile()->m_field1FC,
                              setGenericProjectile3dMapIcon, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(acceleration, float, activeGenericProjectile(), m_field1EC, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(maxSpeed,     float, activeGenericProjectile(), m_field1F0, kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(useProjectileCamera,   bool,  activeGenericProjectile(), m_useProjectileCamera,   kProjectileCompConsoleTag)
// ELF 0x085FCEB0, client 0x0051C1DA, dedicated 0x0049F630: copy before selection.
BF2_CONSOLE_PROPERTY_FN_VALUE(trailEffectTemplate, std::string, activeGenericProjectile() != 0,
    activeGenericProjectile()->m_string208,
    ([](const std::string& value) { activeGenericProjectile()->m_string208 = value; }), kProjectileCompConsoleTag)
BF2_CONSOLE_FIELD(canPickup,             bool,  activeGenericProjectile(), m_canPickup,             kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.hasCollisionEffect, bool, activeCollision(), setHasCollisionEffect,  getHasCollisionEffect,  kProjectileCompConsoleTag)
// name                        T     receiver            setter                  getter                  tag
BF2_CONSOLE_PROPERTY(collision.bouncing,           bool, activeCollision(), setIsBouncing,          getIsBouncing,          kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.hasCollisionEffect, bool, activeReplenishCollision(), setHasCollisionEffect, getHasCollisionEffect, kProjectileCompConsoleTag)
// The three sibling collision templates are independent implementations rather than subclasses of
// DefaultCollision. Retail therefore registers separate active-CID executors for their shared two
// names; duplicate console spellings are selected by isObjectActive, as in the fire-component table.
BF2_CONSOLE_PROPERTY(collision.bouncing, bool, activeReplenishCollision(), setIsBouncing, getIsBouncing, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.replenishingType, ReplenishingType, activeReplenishCollision(), setReplenishingType, getReplenishingType, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.replenishingStrength, float, activeReplenishCollision(), setReplenishingStrength, getReplenishingStrength, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.hasCollisionEffect, bool, activeResurrectCollision(), setHasCollisionEffect, getHasCollisionEffect, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.bouncing, bool, activeResurrectCollision(), setIsBouncing, getIsBouncing, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.resurrectDamage, float, activeResurrectCollision(), setResurrectDamage, getResurrectDamage, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.restoreHP, float, activeResurrectCollision(), setRestoreHP, getRestoreHP, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.hasCollisionEffect, bool, activeStickyCollision(), setHasCollisionEffect, getHasCollisionEffect, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.bouncing, bool, activeStickyCollision(), setIsBouncing, getIsBouncing, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.maxStickAngle, float, activeStickyCollision(), setMaxStickAngle, getMaxStickAngleDegrees, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.stickToTerrain, bool, activeStickyCollision(), setStickToTerrain, getStickToTerrain, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.stickToStaticObjects, bool, activeStickyCollision(), setStickToStaticObjects, getStickToStaticObjects, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(collision.stickToVehicles, bool, activeStickyCollision(), setStickToVehicles, getStickToVehicles, kProjectileCompConsoleTag)
// PE/ELF executors write the solid and liquid bytes at +0x0C/+0x0D. neverPenetrate is a shipped
// dead property: SET resolves the receiver but stores nothing, while GET always returns true.
BF2_CONSOLE_PROPERTY(penetrate.neverPenetrate, bool, activePenetrate(), setNeverPenetrate, getNeverPenetrate, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(penetrate.allowSolidPenetration, bool, activePenetrate(), setAllowSolidPenetration, getAllowSolidPenetration, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(penetrate.allowLiquidPenetration, bool, activePenetrate(), setAllowLiquidPenetration, getAllowLiquidPenetration, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("projSound.incomingPeak", float, activeProjectileSound() != 0,
                              activeProjectileSound()->timing.incomingPeak, setIncomingPeak, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("projSound.incomingRadius", float, activeProjectileSound() != 0,
                              activeProjectileSound()->timing.incomingRadius, setIncomingRadius, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("projSound.loopOnDescent", bool, activeProjectileSound() != 0,
                              activeProjectileSound()->timing.loopOnDescent, setLoopOnDescent, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("projSound.loopFadeIn", float, activeProjectileSound() != 0,
                              activeProjectileSound()->timing.loopFadeIn, setLoopFadeIn, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("projSound.loopFadeOut", float, activeProjectileSound() != 0,
                              activeProjectileSound()->timing.loopFadeOut, setLoopFadeOut, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.radius", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.radius, setSmokeRadius, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.startDelay", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.startDelay, setSmokeStartDelay, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.growTime", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.growTime, setSmokeGrowTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.duration", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.duration, setSmokeDuration, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.fadeTime", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.fadeTime, setSmokeFadeTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.density", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.density, setSmokeDensity, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.fromImpact", bool, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.fromImpact, setSmokeFromImpact, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.gas", bool, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.gas, setSmokeGas, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.volume", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.volume, setSmokeVolume, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.clear", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.clear, setSmokeClear, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.heat", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.heat, setSmokeHeat, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.color", Vec3, activeGenericProjectile() != 0, smokeColour(), setSmokeColour, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.hides", std::string, activeGenericProjectile() != 0, smokeHides(), setSmokeHides, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.blockNames", bool, activeGenericProjectile() != 0,
                              smokeBlocks<smoke::Settings::Names>(), setSmokeBlocks<smoke::Settings::Names>, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.blockNametags", bool, activeGenericProjectile() != 0,
                              smokeBlocks<smoke::Settings::Nametags>(), setSmokeBlocks<smoke::Settings::Nametags>, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.blockLaserTarget", bool, activeGenericProjectile() != 0,
                              smokeBlocks<smoke::Settings::LaserTarget>(), setSmokeBlocks<smoke::Settings::LaserTarget>, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.blockHeatTarget", bool, activeGenericProjectile() != 0,
                              smokeBlocks<smoke::Settings::HeatTarget>(), setSmokeBlocks<smoke::Settings::HeatTarget>, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.blockUAV", bool, activeGenericProjectile() != 0,
                              smokeBlocks<smoke::Settings::Uav>(), setSmokeBlocks<smoke::Settings::Uav>, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.blockThermal", bool, activeGenericProjectile() != 0,
                              smokeBlocks<smoke::Settings::Thermal>(), setSmokeBlocks<smoke::Settings::Thermal>, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.blockSpotted", bool, activeGenericProjectile() != 0,
                              smokeBlocks<smoke::Settings::Spotted>(), setSmokeBlocks<smoke::Settings::Spotted>, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.blockScan", bool, activeGenericProjectile() != 0,
                              smokeBlocks<smoke::Settings::Scan>(), setSmokeBlocks<smoke::Settings::Scan>, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.blockRadar", bool, activeGenericProjectile() != 0,
                              smokeBlocks<smoke::Settings::Radar>(), setSmokeBlocks<smoke::Settings::Radar>, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.gasBlur", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.gasBlur, setSmokeGasBlur, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.gasHold", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.gasHold, setSmokeGasHold, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.gasDamage", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.gasDamage, setSmokeGasDamage, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.holeBlast", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.holeBlast, setSmokeHoleBlast, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("smoke.holeShot", float, activeGenericProjectile() != 0,
                              activeGenericProjectile()->smoke.holeShot, setSmokeHoleShot, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionMaterial, int, activeDetonation(), setExplosionMaterial, getExplosionMaterial, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionRadius, float, activeDetonation(), setExplosionRadius, getExplosionRadius, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionInnerConeRadius, float, activeDetonation(), setExplosionInnerConeRadius, getExplosionInnerConeRadius, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangRadiusWithNightVision, float, activeDetonation(), setFlashbangRadiusWithNightVision, getFlashbangRadiusWithNightVision, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionSoldierLineOfSight, float, activeDetonation(), setExplosionSoldierLineOfSight, getExplosionSoldierLineOfSight, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionSoldierLineOfSightTimer, float, activeDetonation(), setExplosionSoldierLineOfSightTimer, getExplosionSoldierLineOfSightTimer, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionSoldierLineOfSightHealRate, float, activeDetonation(), setExplosionSoldierLineOfSightHealRate, getExplosionSoldierLineOfSightHealRate, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionLineOfSightMinimumDamage, float, activeDetonation(), setExplosionLineOfSightMinimumDamage, getExplosionLineOfSightMinimumDamage, kProjectileCompConsoleTag)
// The two that clamp - see the defect note on setExplosionConeAngle in DefaultDetonationComp.cpp:
// an authored angle of 180 or more is stored as zero, not clamped to 180.
BF2_CONSOLE_PROPERTY(detonation.explosionConeAngle, float, activeDetonation(), setExplosionConeAngle, getExplosionConeAngle, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionYMod, float, activeDetonation(), setExplosionYMod, getExplosionYMod, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionForce, float, activeDetonation(), setExplosionForce, getExplosionForce, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.explosionDamage, float, activeDetonation(), setExplosionDamage, getExplosionDamage, kProjectileCompConsoleTag)
// The two virtual accessors retail really has (+0x30/+0x34 and +0x38/+0x3C).
BF2_CONSOLE_PROPERTY(detonation.detectionRadius, float, activeDetonation(), setDetectionRadius, getDetectionRadius, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.showMineIndicationIcon, bool, activeDetonation(), setShowMineIndicationIcon, getShowMineIndicationIcon, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.detonateDistanceToTarget, float, activeDetonation(), setDetonateDistanceToTarget, getDetonateDistanceToTarget, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.minDetonationSpeed, float, activeDetonation(), setMinDetonationSpeed, getMinDetonationSpeed, kProjectileCompConsoleTag)
// The registered effect-template name. Setting it clears its resolved-pointer cache, which the
// component constructor refills lazily; without that a renamed effect would keep the old target.
// waterEndEffectTemplate is makeScript-only in retail; see the shipped-asymmetry note above.
// ELF 0x086076C0, client 0x0051EC3A and dedicated PE 0x004A3740 snapshot the input
// and assign only the name; the cached end-effect pointer is left intact.
BF2_CONSOLE_PROPERTY_FN_VALUE(detonation.endEffectTemplate, std::string, activeDetonation() != 0,
    activeDetonation()->getEndEffectName(),
    activeDetonation()->setEndEffectName, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.useMMOnEndEffect, bool, activeDetonation(), setUseMMOnEndEffect, getUseMMOnEndEffect, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(detonation.invisibleAtEndEffect, bool, activeDetonation() != 0,
                        detonationEndEffectFlagGet(), detonationEndEffectFlagSet, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(detonation.stopAtEndEffect, bool, activeDetonation() != 0,
                        detonationEndEffectFlagGet(), detonationEndEffectFlagSet, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.triggerRadius, float, activeDetonation(), setTriggerRadius, getTriggerRadius, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(detonation.triggerType, RadiusTriggerType,
    activeDetonation() != 0, static_cast<RadiusTriggerType>(activeDetonation()->getTriggerType()), activeDetonation()->setTriggerType, 0, 4, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.triggerVictimMinSpeed, float, activeDetonation(), setTriggerVictimMinSpeed, getTriggerVictimMinSpeed, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(detonation.triggerOnProjectiles, bool, activeDetonation() != 0,
                        detonationTriggerOnProjectilesGet(), detonationTriggerOnProjectilesSet, kProjectileCompConsoleTag)   // [CHOSEN, not recovered]
BF2_CONSOLE_PROPERTY(detonation.detonateOnWaterCollision, bool, activeDetonation(), setDetonateOnWaterCollision, getDetonateOnWaterCollision, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN(detonation.effectRotation, Vec3, activeDetonation() != 0, detonationEffectRotationGet(), detonationEffectRotationSet, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.useCollisionNormal, bool, activeDetonation(), setUseCollisionNormal, getUseCollisionNormal, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.triggerAngle, float, activeDetonation(), setTriggerAngle, getTriggerAngle, kProjectileCompConsoleTag)
// The two settled by their executors this sitting.
BF2_CONSOLE_PROPERTY(detonation.triggerTime, float, activeDetonation(), setTriggerTime, getTriggerTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.playMaterialEffectAtSurface, bool, activeDetonation(), setPlayMaterialEffectAtSurface, getPlayMaterialEffectAtSurface, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.maxDepthForExplosion, float, activeDetonation(), setMaxDepthForExplosion, getMaxDepthForExplosion, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.radiusDetonateWithAirVehicles, bool, activeDetonation(), setRadiusDetonateWithAirVehicles, getRadiusDetonateWithAirVehicles, kProjectileCompConsoleTag)
// The 21 flashbang channels.
BF2_CONSOLE_PROPERTY(detonation.flashbangBillboardMinAlpha, float, activeDetonation(), setFlashbangBillboardMinAlpha, getFlashbangBillboardMinAlpha, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangBillboardMaxAlpha, float, activeDetonation(), setFlashbangBillboardMaxAlpha, getFlashbangBillboardMaxAlpha, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangBillboardMaxRampTime, float, activeDetonation(), setFlashbangBillboardMaxRampTime, getFlashbangBillboardMaxRampTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangBillboardMinHoldTime, float, activeDetonation(), setFlashbangBillboardMinHoldTime, getFlashbangBillboardMinHoldTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangBillboardMaxHoldTime, float, activeDetonation(), setFlashbangBillboardMaxHoldTime, getFlashbangBillboardMaxHoldTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangBillboardMinHealTime, float, activeDetonation(), setFlashbangBillboardMinHealTime, getFlashbangBillboardMinHealTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangBillboardMaxHealTime, float, activeDetonation(), setFlashbangBillboardMaxHealTime, getFlashbangBillboardMaxHealTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangAdditiveGlowMinAlpha, float, activeDetonation(), setFlashbangAdditiveGlowMinAlpha, getFlashbangAdditiveGlowMinAlpha, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangAdditiveGlowMaxAlpha, float, activeDetonation(), setFlashbangAdditiveGlowMaxAlpha, getFlashbangAdditiveGlowMaxAlpha, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangAdditiveGlowMaxRampTime, float, activeDetonation(), setFlashbangAdditiveGlowMaxRampTime, getFlashbangAdditiveGlowMaxRampTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangAdditiveGlowMinHoldTime, float, activeDetonation(), setFlashbangAdditiveGlowMinHoldTime, getFlashbangAdditiveGlowMinHoldTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangAdditiveGlowMaxHoldTime, float, activeDetonation(), setFlashbangAdditiveGlowMaxHoldTime, getFlashbangAdditiveGlowMaxHoldTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangAdditiveGlowMinHealTime, float, activeDetonation(), setFlashbangAdditiveGlowMinHealTime, getFlashbangAdditiveGlowMinHealTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangAdditiveGlowMaxHealTime, float, activeDetonation(), setFlashbangAdditiveGlowMaxHealTime, getFlashbangAdditiveGlowMaxHealTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangMotionBlurMinAlpha, float, activeDetonation(), setFlashbangMotionBlurMinAlpha, getFlashbangMotionBlurMinAlpha, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangMotionBlurMaxAlpha, float, activeDetonation(), setFlashbangMotionBlurMaxAlpha, getFlashbangMotionBlurMaxAlpha, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangMotionBlurMaxRampTime, float, activeDetonation(), setFlashbangMotionBlurMaxRampTime, getFlashbangMotionBlurMaxRampTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangMotionBlurMinHoldTime, float, activeDetonation(), setFlashbangMotionBlurMinHoldTime, getFlashbangMotionBlurMinHoldTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangMotionBlurMaxHoldTime, float, activeDetonation(), setFlashbangMotionBlurMaxHoldTime, getFlashbangMotionBlurMaxHoldTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangMotionBlurMinHealTime, float, activeDetonation(), setFlashbangMotionBlurMinHealTime, getFlashbangMotionBlurMinHealTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.flashbangMotionBlurMaxHealTime, float, activeDetonation(), setFlashbangMotionBlurMaxHealTime, getFlashbangMotionBlurMaxHealTime, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.allowFriendlyFireDetonation, bool, activeDetonation(), setAllowFriendlyFireDetonation, getAllowFriendlyFireDetonation, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.timeUntilCanDetonate, float, activeDetonation(), setTimeUntilCanDetonate, getTimeUntilCanDetonate, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("detonation.secondaryMaterialRadius", float, activeDetonation() != 0,
                              activeDetonation()->secondaryMaterial.radius, setSecondaryMaterialRadius, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("detonation.secondaryMaterialPlay", int, activeDetonation() != 0,
                              activeDetonation()->secondaryMaterial.play, setSecondaryMaterialPlay, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(detonation.replenishingType, ReplenishingType, activeReplenishDetonation(), setReplenishingType, getReplenishingType, kProjectileCompConsoleTag)
// ReplenishDetonationCompTemplate's leaf fields. Type is the shared RTHeal/RTAmmo vocabulary used
// by ReplenishingAmmoComp; makeScript emits replenishingType unconditionally and strength when nonzero.
BF2_CONSOLE_PROPERTY(detonation.replenishingStrength, float, activeReplenishDetonation(), setReplenishingStrength, getReplenishingStrength, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(seek.maxAngleLock, float, activeSeekClosestTarget(), setMaxAngleLock, getMaxAngleLock, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(seek.maxDistLock, float, activeSeekClosestTarget(), setMaxTargetDistance, getMaxTargetDistance, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(seek.trackingDelay, float, activeSeekClosestTarget(), setTrackingDelay, getTrackingDelay, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(seek.reLockTime, float, activeSeekClosestTarget(), setReLockDelay, getReLockDelay, kProjectileCompConsoleTag)
// SeekClosest has its own generated bindings for the two shared names plus four leaf properties.
// The angle setter converts degrees to the stored radians; both time setters refresh 30 Hz caches.
BF2_CONSOLE_PROPERTY_RANGED(seek.targetType, TargetType,
    activeSeekClosestTarget(), setTargetType, getTargetType, 0, 4, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_FLOAT(seek.directionBonus, float,
    activeSeekClosestTarget() != 0, activeSeekClosestTarget()->getDirectionBonus(), activeSeekClosestTarget()->setDirectionBonus, 0.0f, 1.0f, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(seek.trackingDelay, float, activeFixedTarget(), setTrackingDelay, getTrackingDelay, kProjectileCompConsoleTag)
// FixedTarget ConsoleClass715/714 in retail. targetType writes +0x0C directly; trackingDelay calls
// setTrackingDelay so the authored seconds and derived 30 Hz tick count change atomically.
BF2_CONSOLE_PROPERTY_RANGED(seek.targetType, TargetType,
    activeFixedTarget(), setTargetType, getTargetType, 0, 4, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(follow.maxYaw, float, activeDefaultFollow(), setMaxYaw, getMaxYaw, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(follow.maxPitch, float, activeDefaultFollow(), setMaxPitch, getMaxPitch, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(follow.changeYaw, float, activeDefaultFollow(), setChangeYaw, getChangeYaw, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(follow.changePitch, float, activeDefaultFollow(), setChangePitch, getChangePitch, kProjectileCompConsoleTag)
BF2_CONSOLE_PROPERTY(follow.minDist, float, activeDefaultFollow(), setMinDist, getMinDist, kProjectileCompConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 0)
// Destructible-object respawn, walkability and bounds properties.
BF2_CONSOLE_FIELD(respawnDelay, float, static_cast<DestroyableObjectTemplate*>(getActiveTemplate(CID_DestroyableObjectTemplate)),
                  respawnDelay, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(nrOfRespawns, int, static_cast<DestroyableObjectTemplate*>(getActiveTemplate(CID_DestroyableObjectTemplate)),
                  nrOfRespawns, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(usedByAi, bool, getActiveTemplate(CID_DestroyableObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getUsedByAi(),
                        GameTemplateConsoleAccess::setUsedByAi, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(initiallyWalkable, bool, getActiveTemplate(CID_DestroyableObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getInitiallyWalkable(),
                        GameTemplateConsoleAccess::setInitiallyWalkable, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(minCorner, Vec3, getActiveTemplate(CID_DestroyableObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getMinCorner(),
                        GameTemplateConsoleAccess::setMinCorner, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(maxCorner, Vec3, getActiveTemplate(CID_DestroyableObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getMaxCorner(),
                        GameTemplateConsoleAccess::setMaxCorner, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(respawnDelay, float, activeDestroyableWindowsBundle(),
                  respawnDelay, kObjTemplGameConsoleTag)
// ConsoleClass909: ELF 0x08619440, Vec3 at +0x18C; BF2.exe 0x005234EC, +0x23C.
BF2_CONSOLE_PROPERTY_FN(windowSizeVector, Vec3, activeDestroyableWindowsBundle() != 0,
    getWindowSizeVector(),
    setWindowSizeVector, kObjTemplGameConsoleTag)
// BF2.exe 0x523633: direct string get/set on the window bundle.
BF2_CONSOLE_FIELD(effectTemplateBaseName, std::string, activeDestroyableWindowsBundle(),
                  effectTemplateBaseName, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(clientHitDetection, bool, activeDestroyableWindowsBundle(),
                  clientHitDetection, kObjTemplGameConsoleTag)
// objectTemplate.setNumWindows - dedicated PE gate 0x4AAAF0 =
// `getActiveTemplate(0xC4DC = CID_DestroyableWindowsBundleTemplate) != 0`; ctor 0x4AAA00,
// executor 0x4AAB70, one int argument, void, file-static. Set-only: the shipped executor's only
// arm is argc 1.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setNumWindows, objectTemplateSetNumWindows,
                                   activeDestroyableWindowsBundle() != 0, int,
                                   kObjTemplGameConsoleTag)
// ELF 0x861A6E0 / BF2.exe 0x5239D6: snapshot index then string before the result flag.
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(setObjectTemplate, objTemplSpawnerSetObjectTemplate, getActiveTemplate(CID_ObjectSpawnerTemplate) != 0, int, std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(setSpawnDelay, objTemplSpawnerSetSpawnDelay, getActiveTemplate(CID_ObjectSpawnerTemplate) != 0, float, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(spawnDelay, objTemplSpawnerSpawnDelay, getActiveTemplate(CID_ObjectSpawnerTemplate) != 0, float, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(spawnDelayAtStart, bool, activeSpawner(), setSpawnDelayAtStart, getSpawnDelayAtStart, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(timeToLive, float, activeSpawner(), setTimeToLive, getTimeToLive, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(distance, float, activeSpawner(), setDistance, getDistance, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(team, U32, activeSpawner(), setTeam, getTeam, kObjTemplGameConsoleTag)
// ELF 0x861C490 / BF2.exe 0x5241ED: own SET input before the flag; GET returns an owned string.
BF2_CONSOLE_PROPERTY_FN_VALUE(objectTemplate, std::string, activeSpawner() != 0,
    activeSpawner()->getObjectTemplate(), objTemplSpawnerSetCurrentObjectTemplate, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(nrOfObjectToSpawn, int, activeSpawner(), setNrOfObjectToSpawn, getNrOfObjectToSpawn, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(maxNrOfObjectSpawned, U32, activeSpawner(), setMaxNrOfObjectSpawned, getMaxNrOfObjectSpawned, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(maxSpawnDelay, float, activeSpawner(), setMaxSpawnDelay, getMaxSpawnDelay, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(minSpawnDelay, float, activeSpawner(), setMinSpawnDelay, getMinSpawnDelay, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(useButtonRadius, float, activeSpawner(), setUseButtonRadius, getUseButtonRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(effectOnSpawn, std::string, activeSpawner(), setEffectOnSpawn, getEffectOnSpawn, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(spawnOffset, Vec3, activeSpawner(), setSpawnOffset, getSpawnOffset, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(damageWhenLost, float, activeSpawner(), setDamageWhenLost, getDamageWhenLost, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(holdObject, bool, activeSpawner(), setHoldObject, getHoldObject, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(teamOnVehicle, bool, activeSpawner(), setTeamOnVehicle, getTeamOnVehicle, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(controlPointId, int, activeSpawner(), m_controlPointId, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(boneName, std::string, activeKitPart(), setBoneName, getBoneName, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(copyLinksCount, int, activeKitPart(), setCopyLinksCount, getCopyLinksCount, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_2_ACTIVE(setTeamGeometry, kitPartTeamGeometry, activeKitPart() != 0, int, std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(timeToLiveAfterDeath, float, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitTimeToLiveAfterDeath(),
                        GameTemplateConsoleAccess::setKitTimeToLiveAfterDeath, kObjTemplGameConsoleTag)
// Kit loadout, geometry, ability and unlock properties. addKitVehicleMod takes a template name and modification value.
BF2_CONSOLE_PROPERTY_FN(kitType, hfe::KitType, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitType(),
                        GameTemplateConsoleAccess::setKitType, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(kitTeam, int, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitTeam(),
                        GameTemplateConsoleAccess::setKitTeam, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(unlockIndex, int, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitUnlockIndex(),
                        GameTemplateConsoleAccess::setKitUnlockIndex, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(defaultWeaponIndex, int, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitDefaultWeaponIndex(),
                        GameTemplateConsoleAccess::setKitDefaultWeaponIndex, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(addKitVehicleMod, GameTemplateConsoleAccess::addKitVehicleMod,
                                   getActiveTemplate(CID_KitTemplate) != 0,
                                   std::string, int, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintStaminaDissipationFactor, float, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitSprintStaminaDissipationFactor(),
                        GameTemplateConsoleAccess::setKitSprintStaminaDissipationFactor, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("geometry.kit", int, getActiveTemplate(CID_KitTemplate) != 0,
                              GameTemplateConsoleAccess::getKitGeometry(),
                              GameTemplateConsoleAccess::setKitGeometry, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("geometry.dropGeom", int, getActiveTemplate(CID_KitTemplate) != 0,
                              GameTemplateConsoleAccess::getKitDropGeom(),
                              GameTemplateConsoleAccess::setKitDropGeom, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(abilityRestoreRate, float, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitAbilityRestoreRate(),
                        GameTemplateConsoleAccess::setKitAbilityRestoreRate, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dropHeadwear, std::string, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitDropHeadwear(),
                        GameTemplateConsoleAccess::setKitDropHeadwear, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(abilityInVehicleRadius, float, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitAbilityInVehicleRadius(),
                        GameTemplateConsoleAccess::setKitAbilityInVehicleRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(abilityInVehicleStrength, float, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitAbilityInVehicleStrength(),
                        GameTemplateConsoleAccess::setKitAbilityInVehicleStrength, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(abilityInVehicleMaterial, int, getActiveTemplate(CID_KitTemplate) != 0,
                        GameTemplateConsoleAccess::getKitAbilityInVehicleMaterial(),
                        GameTemplateConsoleAccess::setKitAbilityInVehicleMaterial, kObjTemplGameConsoleTag)
// ConsoleClass968/969: ELF exec 0x8624DA0/0x86252F0, PE 0x4AF020/0x4AF2C0.
// maskType calls the typed getter/setter; maskOffset reads/writes Vec3 directly, without a clamp.
BF2_CONSOLE_PROPERTY(maskType, hfe::MaskObjectType, GameTemplateConsoleAccess::maskObject(),
                     setMaskType, getMaskType, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(maskOffset, Vec3, getActiveTemplate(CID_MaskObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getMaskOffset(),
                        GameTemplateConsoleAccess::setMaskOffset, kObjTemplGameConsoleTag)
// SupplyDepot executors PE 0x4AF520..0x4B03C2. Float radius, int team, two booleans and
// the three fixed-argument authoring methods match the template's ELF symbols.
BF2_CONSOLE_FIELD(radius, float, activeSupplyDepot(), m_radius, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(team, int, activeSupplyDepot(), m_team, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_4(addAmmoType, activeSupplyDepot()->addAmmoType, activeSupplyDepot() != 0, int, int, float, float, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_4(addVehicleType, activeSupplyDepot()->addVehicleType, activeSupplyDepot() != 0, std::string, int, float, float, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_3(setHealth, activeSupplyDepot()->setHealth, activeSupplyDepot() != 0, int, float, float, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(workOnVehicles, bool, activeSupplyDepot(), m_workOnVehicles, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(workOnSoldiers, bool, activeSupplyDepot(), m_workOnSoldiers, kObjTemplGameConsoleTag)
// Commander gameplay templates. All four groups self-register into this TU's retail list
// (ELF 0x8AD54F8, static initializer _522); each generated isObjectActive narrows the current
// template by the CID named below. The executors are direct field reads/writes except
// TargetObject.timeToLive, whose SET calls setTimeToLive so its cached 30-Hz tick count stays in
// sync, and SupplyObject.addVehicleType, whose method appends without de-duplication.
// SupplyObjectTemplate: PE active gate 0x4B1290. `3dMapIcon` is retail's literal spelling.
BF2_CONSOLE_PROPERTY_FN(radius, float, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getSupplyRadius(),
                        GameTemplateConsoleAccess::setSupplyRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(team, int, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getSupplyTeam(),
                        GameTemplateConsoleAccess::setSupplyTeam, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(workOnVehicles, bool, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getWorkOnVehicles(),
                        GameTemplateConsoleAccess::setWorkOnVehicles, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(workOnSoldiers, bool, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getWorkOnSoldiers(),
                        GameTemplateConsoleAccess::setWorkOnSoldiers, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(healSpeed, float, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getHealSpeed(),
                        GameTemplateConsoleAccess::setHealSpeed, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(damageSpeed, float, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDamageSpeed(),
                        GameTemplateConsoleAccess::setDamageSpeed, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(refillAmmoSpeed, float, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getRefillAmmoSpeed(),
                        GameTemplateConsoleAccess::setRefillAmmoSpeed, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(restoreSpeed, float, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getRestoreSpeed(),
                        GameTemplateConsoleAccess::setRestoreSpeed, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(healStorageSize, float, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getHealStorageSize(),
                        GameTemplateConsoleAccess::setHealStorageSize, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(ammoStorageSize, float, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getAmmoStorageSize(),
                        GameTemplateConsoleAccess::setAmmoStorageSize, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sharedStorageSize, float, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getSharedStorageSize(),
                        GameTemplateConsoleAccess::setSharedStorageSize, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(destroyWhenEmptyStorage, bool,
                        getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDestroyWhenEmptyStorage(),
                        GameTemplateConsoleAccess::setDestroyWhenEmptyStorage,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(teamFromClosestCP, bool, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getTeamFromClosestCP(),
                        GameTemplateConsoleAccess::setTeamFromClosestCP, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(visibleOn3dMap, bool, getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getVisibleOn3dMap(),
                        GameTemplateConsoleAccess::setVisibleOn3dMap, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("3dMapIcon", int,
                              getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                              GameTemplateConsoleAccess::get3dMapIcon(),
                              GameTemplateConsoleAccess::set3dMapIcon,
                              kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(addVehicleType, GameTemplateConsoleAccess::addVehicleType,
                            getActiveTemplate(CID_SupplyObjectTemplate) != 0,
                            VehicleCategory, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(damage, float, static_cast<ObstacleTemplate*>(getActiveTemplate(CID_ObstacleTemplate)),
                  m_unknown17C, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(addLinePoint, addAreaLinePoint,
    activeAreaObjectTemplate() != 0, Vec2, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(triggerRadius, float, activeAreaObjectTemplate(),
    setTriggerRadius, getTriggerRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 15)
BF2_CONSOLE_PROPERTY(seatAnimationSystem, std::string, GameTemplateConsoleAccess::playerControlObject(),
                     setSeatAnimationSystem, getSeatAnimationSystem, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(seatParent, std::string,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getSeatParent(),
                        GameTemplateConsoleAccess::setSeatParent, kObjTemplGameConsoleTag)
// BF2.exe 0x528C0C/0x528D90; dedicated PE 0x4B2A60/0x4B2C80.
// Preserve the typed seat accessors, including getSeatRotation's first-call cache.
BF2_CONSOLE_PROPERTY(seatPosition, Vec3, GameTemplateConsoleAccess::playerControlObject(),
                     setSeatPosition, getSeatPosition, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(seatRotation, Vec3, GameTemplateConsoleAccess::playerControlObject(),
                     setSeatRotation, getSeatRotation, kObjTemplGameConsoleTag)
#if !DEDICATED
namespace { static SeatInformationConsole<0> s_seatInformationFirst; }
#else
BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(seatInformation, GameTemplateConsoleAccess::seatInformation,
                     getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                     std::string, Vec3, Vec3, kObjTemplGameConsoleTag)
#endif
// The second attested instance retains the same receiver and argument types.
#if !DEDICATED
namespace { static SeatInformationConsole<1> s_seatInformationSecond; }
#else
BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(seatInformation, GameTemplateConsoleAccess::seatInformation,
                     getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                     std::string, Vec3, Vec3, kObjTemplGameConsoleTag)
#endif
BF2_CONSOLE_PROPERTY_FN(seatLeftRotationLimit, float,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getSeatLeftRotationLimit(),
                        GameTemplateConsoleAccess::setSeatLeftRotationLimit, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(seatRightRotationLimit, float,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getSeatRightRotationLimit(),
                        GameTemplateConsoleAccess::setSeatRightRotationLimit, kObjTemplGameConsoleTag)
// Vehicle exit position, orientation, restrictions and inherited-speed settings.
BF2_CONSOLE_PROPERTY_FN(hasRestrictedExit, bool,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getHasRestrictedExit(),
                        GameTemplateConsoleAccess::setHasRestrictedExit, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(altSoldierExitPosition, Vec3,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getAltSoldierExitPosition(),
                        GameTemplateConsoleAccess::setAltSoldierExitPosition,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(exitSpeedMod, float,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getExitSpeedMod(),
                        GameTemplateConsoleAccess::setExitSpeedMod, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(disableSpawnPointsOnEnter, bool,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDisableSpawnPointsOnEnter(),
                        GameTemplateConsoleAccess::setDisableSpawnPointsOnEnter,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dontClearTeamOnExit, bool,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDontClearTeamOnExit(),
                        GameTemplateConsoleAccess::setDontClearTeamOnExit, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(destroyOnExit, bool,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDestroyOnExit(),
                        GameTemplateConsoleAccess::setDestroyOnExit, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dontAllowExit, bool,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDontAllowExit(),
                        GameTemplateConsoleAccess::setDontAllowExit, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(damageForBeingOutSideWorld, float,
                        GameTemplateConsoleAccess::playerControlObject() != 0,
                        GameTemplateConsoleAccess::getDamageForBeingOutSideWorld(),
                        GameTemplateConsoleAccess::setDamageForBeingOutSideWorld, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(vehicleCameraShake, CameraShakeTriggers,
                               GameTemplateConsoleAccess::playerControlObject() != 0,
                               getVehicleShake(), setVehicleShake, -1, 3, kObjTemplGameConsoleTag)
// ConsoleClass1036: ELF 0x08632B20, primary +0x1E0/+0x1E4; BF2.exe 0x0052A1AF.
BF2_CONSOLE_PROPERTY(vehicleFov, float, GameTemplateConsoleAccess::playerControlObject(),
                     setVehicleFov, getVehicleFov, kObjTemplGameConsoleTag)
// ELF 0x8633140 / BF2.exe 0x52A383: copy both vectors before template selection.
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(setSoldierExitLocation,
                            GameTemplateConsoleAccess::setSoldierExitLocation,
                            getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                            Vec3, Vec3, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(soldierExitPosition, Vec3,
                     GameTemplateConsoleAccess::playerControlObject(),
                     setSoldierExitPosition, getSoldierExitPosition, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(soldierExitRotation, Vec3,
                     GameTemplateConsoleAccess::playerControlObject(),
                     setSoldierExitRotation, getSoldierExitRotation, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(toggleWeapon, bool,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getToggleWeapon(),
                        GameTemplateConsoleAccess::setToggleWeapon, kObjTemplGameConsoleTag)
// Vehicle cockpit LOD and geometry settings used by the local occupant's inside camera.
BF2_CONSOLE_PROPERTY_FN(cockpitLod, U32,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getCockpitLod(),
                        GameTemplateConsoleAccess::setCockpitLod, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cockpitSubGeom, U32,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getCockpitSubGeom(),
                        GameTemplateConsoleAccess::setCockpitSubGeom, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(soundFilter, std::string, GameTemplateConsoleAccess::playerControlObject(),
                     setSoundFilter, getSoundFilter, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regWhenMinInput, float,
                        GameTemplateConsoleAccess::playerControlObject() != 0,
                        GameTemplateConsoleAccess::getRegWhenMinInput(),
                        GameTemplateConsoleAccess::setRegWhenMinInput, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regulateYaw, Vec2, getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getRegulateYaw(),
                        GameTemplateConsoleAccess::setRegulateYaw, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regulatePitch, Vec2, getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getRegulatePitch(),
                        GameTemplateConsoleAccess::setRegulatePitch, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regulateRoll, Vec2, getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getRegulateRoll(),
                        GameTemplateConsoleAccess::setRegulateRoll, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(regulateYawInput, io::PlayerInputMap,
                               getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                               GameTemplateConsoleAccess::getRegulateYawInput(),
                               GameTemplateConsoleAccess::setRegulateYawInput,
                               0, 64, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(regulatePitchInput, io::PlayerInputMap,
                               getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                               GameTemplateConsoleAccess::getRegulatePitchInput(),
                               GameTemplateConsoleAccess::setRegulatePitchInput,
                               0, 64, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(regulateRollInput, io::PlayerInputMap,
                               getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                               GameTemplateConsoleAccess::getRegulateRollInput(),
                               GameTemplateConsoleAccess::setRegulateRollInput,
                               0, 64, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regulateVerticalPos, Vec2,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getRegulateVerticalPos(),
                        GameTemplateConsoleAccess::setRegulateVerticalPos, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(regulateVerticalPosInput, io::PlayerInputMap,
                               getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                               GameTemplateConsoleAccess::getRegulateVerticalPosInput(),
                               GameTemplateConsoleAccess::setRegulateVerticalPosInput,
                               0, 64, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(maxVertRegAngle, float, getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getMaxVertRegAngle(),
                        GameTemplateConsoleAccess::setMaxVertRegAngle, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(noVertRegAngle, float, getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getNoVertRegAngle(),
                        GameTemplateConsoleAccess::setNoVertRegAngle, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(addTargetObjectTypeToWatch,
                            GameTemplateConsoleAccess::addTargetObjectTypeToWatch,
                            getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                            int, kObjTemplGameConsoleTag)
// BF2.exe 0x52BB49; dedicated PE 0x4B6FC0. PlayerControlObject::getShakeFactor reads this field.
BF2_CONSOLE_PROPERTY_FN(shakeFactor, float,
                        GameTemplateConsoleAccess::playerControlObject() != 0,
                        GameTemplateConsoleAccess::getShakeFactor(),
                        GameTemplateConsoleAccess::setShakeFactor, kObjTemplGameConsoleTag)
// Vehicle sprint and afterburner properties use range-checked setters and raw getters.
// Soldier bindings with the same names are separate plain stores. Category metadata currently differs from retail.
BF2_CONSOLE_PROPERTY_FN(sprintRecoverTime, float,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getPcoSprintRecoverTime(),
                        GameTemplateConsoleAccess::setPcoSprintRecoverTime,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintDissipationTime, float,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getPcoSprintDissipationTime(),
                        GameTemplateConsoleAccess::setPcoSprintDissipationTime,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintLimit, float,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getPcoSprintLimit(),
                        GameTemplateConsoleAccess::setPcoSprintLimit, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(sprintFactor, float,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getPcoSprintFactor(),
                        GameTemplateConsoleAccess::setPcoSprintFactor, kObjTemplGameConsoleTag)
// [CHOSEN, not recovered] AIX build: BF2142's autoController binding (AutoController.cpp).
BF2_CONSOLE_FIELD(setAutoControllerTemplateName, std::string,
                  static_cast<PlayerControlObjectTemplate*>(getActiveTemplate(CID_PlayerControlObjectTemplate)),
                  m_autoControllerTemplateName, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(allowDucking, bool,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getAllowDucking(),
                        GameTemplateConsoleAccess::setAllowDucking, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(disableInputWhileDucking, bool,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDisableInputWhileDucking(),
                        GameTemplateConsoleAccess::setDisableInputWhileDucking,
                        kObjTemplGameConsoleTag)
// ConsoleClass1077: ELF exec 0x863B4D0 reads/writes template +0x2EC; PE 0x4B7C80
// does the same at +0x3E8. Both advertise PlayerInputMap range 0..64. Stock attack-helicopter
// gunner seats bind PIAltFire here; leaving the constructor's PINone rejects their weapon toggle.
BF2_CONSOLE_PROPERTY_FN_RANGED(specialToggleWeaponInput, io::PlayerInputMap,
                               getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                               GameTemplateConsoleAccess::getSpecialToggleWeaponInput(),
                               GameTemplateConsoleAccess::setSpecialToggleWeaponInput,
                               0, 64, kObjTemplGameConsoleTag)
// BF2.exe 0x52C471/0x52C5A2/0x52C6D8; dedicated PE 0x4B7E30/0x4B8000/0x4B81D0.
BF2_CONSOLE_PROPERTY(listenerObstruction, float, GameTemplateConsoleAccess::playerControlObject(),
                     setListenerObstruction, getListenerObstruction, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(groundContactVolume, float,
                        GameTemplateConsoleAccess::playerControlObject() != 0,
                        GameTemplateConsoleAccess::getGroundContactVolume(),
                        GameTemplateConsoleAccess::setGroundContactVolume, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(damagedAmbientSoundLimit, float,
                        GameTemplateConsoleAccess::playerControlObject() != 0,
                        GameTemplateConsoleAccess::getDamagedAmbientSoundLimit(),
                        GameTemplateConsoleAccess::setDamagedAmbientSoundLimit, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(crewKitIndex, int,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getCrewKitIndex(),
                        GameTemplateConsoleAccess::setCrewKitIndex, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(autoUseAbility, int,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getAutoUseAbility(),
                        GameTemplateConsoleAccess::setAutoUseAbility, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(maintainCameraOnExit, bool,
                     GameTemplateConsoleAccess::playerControlObject(),
                     setMaintainCameraOnExit, getMaintainCameraOnExit, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(maintainCameraOnEnter, bool,
                     GameTemplateConsoleAccess::playerControlObject(),
                     setMaintainCameraOnEnter, getMaintainCameraOnEnter, kObjTemplGameConsoleTag)
// ConsoleClass1086: ELF 0x0863D8B0, primary +0x240/+0x244; BF2.exe 0x0052CC96.
BF2_CONSOLE_PROPERTY(neverDrawAs1p, bool, GameTemplateConsoleAccess::playerControlObject(),
                     setNeverDrawAs1p, getNeverDrawAs1p, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(isOpenVehicle, bool,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getIsOpenVehicle(),
                        GameTemplateConsoleAccess::setIsOpenVehicle, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(boundingRadiusModifierWhenOccupied, float,
                        getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getBoundingRadiusModifierWhenOccupied(),
                        GameTemplateConsoleAccess::setBoundingRadiusModifierWhenOccupied,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(seatAnimationSystem, std::string, activeLadderTempl(),
                     setSeatAnimationSystem, getSeatAnimationSystem, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(MaxZiplineLength, float, GameTemplateConsoleAccess::zipline(),
                  m_searchRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(EntryRadius, float, GameTemplateConsoleAccess::zipline(),
                  m_entryRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(collisionStartRadius, float, GameTemplateConsoleAccess::zipline(),
                  m_collisionStartRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(Timeout, float,
                        getActiveTemplate(CID_ZiplineTemplate) != 0,
                        GameTemplateConsoleAccess::getZiplineTimeout(),
                        GameTemplateConsoleAccess::setZiplineTimeout, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(heightOffset, float, GameTemplateConsoleAccess::zipline(),
                  m_creationHeightOffset, kObjTemplGameConsoleTag)
// ConsoleClass1104: ELF 0x08640150 reads +0x178 and calls setZiplineSoldierHeight;
// BF2.exe 0x0052D701 reads +0x23C and calls 0x005DA080 (shared height, then member).
BF2_CONSOLE_PROPERTY_FN(ziplineSoldierHeight, float,
                        GameTemplateConsoleAccess::zipline() != 0,
                        GameTemplateConsoleAccess::zipline()->m_ziplineSoldierHeight,
                        GameTemplateConsoleAccess::zipline()->setZiplineSoldierHeight, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(distanceCannotEnter, float, GameTemplateConsoleAccess::zipline(),
                  m_minZiplineLength, kObjTemplGameConsoleTag)
// BF2.exe 0x52D959; dedicated PE 0x4B9E90. Zipline::init scales link geometry with this value.
BF2_CONSOLE_FIELD(ropeScaleFactor, float,
                  static_cast<ZiplineRopeTemplate*>(getActiveTemplate(CID_ZiplineRopeTemplate)),
                  m_lengthScale, kObjTemplGameConsoleTag)
// BF2.exe 0x52DA76/0x52DB93; dedicated PE 0x4BA050/0x4BA210.
// GrapplingHookRope::initialize reads these to size its particles and links.
BF2_CONSOLE_PROPERTY_FN(MaxRopeLength, float,
                        GameTemplateConsoleAccess::grapplingHookRope() != 0,
                        GameTemplateConsoleAccess::getMaxRopeLength(),
                        GameTemplateConsoleAccess::setMaxRopeLength, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(NumberOfLinks, int,
                        GameTemplateConsoleAccess::grapplingHookRope() != 0,
                        GameTemplateConsoleAccess::getNumberOfLinks(),
                        GameTemplateConsoleAccess::setNumberOfLinks, kObjTemplGameConsoleTag)
// The template self-removal timeout, a float->float property at PE +0x240 of two different templates.
// Retail registers it twice: `timeout` gated on the active GrapplingHookRopeTemplate (PE ctor
// 0x4BA270, gate 0x4BC4A0, executor 0x4BA3C0) and `Timeout` gated on the active ZiplineTemplate (PE
// ctor 0x4B9600, gate 0x4B9C30, executor 0x4B9750). The spellings differ only in case because retail
// is case-sensitive; the registry lookup is not, so both rows share one key and the active template's
// gate selects the matching one.
BF2_CONSOLE_PROPERTY_FN(timeout, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getRopeTimeout(),
                        GameTemplateConsoleAccess::setRopeTimeout, kObjTemplGameConsoleTag)
// Grappling-rope simulation constants. Retail registers each as a float->float ObjectTemplate
// property gated on the active GrapplingHookRopeTemplate (CID 40013; PE gate 0x4BC4A0, executor
// field writes at PE +0x244..+0x290 and +0x294). The values drive the recovered rope simulation.
BF2_CONSOLE_PROPERTY_FN(throwStrength, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getThrowStrength(),
                        GameTemplateConsoleAccess::setThrowStrength, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(upThrowBoost, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getUpThrowBoost(),
                        GameTemplateConsoleAccess::setUpThrowBoost, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(degradeThrowStrength, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getDegradeThrowStrength(),
                        GameTemplateConsoleAccess::setDegradeThrowStrength, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(throwStrength2, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getThrowStrength2(),
                        GameTemplateConsoleAccess::setThrowStrength2, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(upThrowBoost2, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getUpThrowBoost2(),
                        GameTemplateConsoleAccess::setUpThrowBoost2, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(degradeThrowStrength2, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getDegradeThrowStrength2(),
                        GameTemplateConsoleAccess::setDegradeThrowStrength2, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dropStrength, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getDropStrength(),
                        GameTemplateConsoleAccess::setDropStrength, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(upDropBoost, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getUpDropBoost(),
                        GameTemplateConsoleAccess::setUpDropBoost, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(degradeDropStrength, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getDegradeDropStrength(),
                        GameTemplateConsoleAccess::setDegradeDropStrength, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dismountCheckOffset, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getDismountCheckOffset(),
                        GameTemplateConsoleAccess::setDismountCheckOffset, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(minYNormal, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getMinYNormal(),
                        GameTemplateConsoleAccess::setMinYNormal, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(attachClimberRadius, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getAttachClimberRadius(),
                        GameTemplateConsoleAccess::setAttachClimberRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(linkAttachMovement, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getLinkAttachMovement(),
                        GameTemplateConsoleAccess::setLinkAttachMovement, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(linkAttachTime, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getLinkAttachTime(),
                        GameTemplateConsoleAccess::setLinkAttachTime, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(climbingSpeed, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getClimbingSpeed(),
                        GameTemplateConsoleAccess::setClimbingSpeed, kObjTemplGameConsoleTag)
// Phase-1 deferred command, same rope block (PE +0x280).
BF2_CONSOLE_PROPERTY_FN(elasticity, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getElasticity(),
                        GameTemplateConsoleAccess::setElasticity, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(airFriction, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getAirFriction(),
                        GameTemplateConsoleAccess::setAirFriction, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(climbableAngle, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getClimbableAngle(),
                        GameTemplateConsoleAccess::setClimbableAngle, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dismountAngle, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getDismountAngle(),
                        GameTemplateConsoleAccess::setDismountAngle, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(climbersAttachForce, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getClimbersAttachForce(),
                        GameTemplateConsoleAccess::setClimbersAttachForce, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(awakeTime, float,
                        getActiveTemplate(CID_GrapplingHookRopeTemplate) != 0,
                        GameTemplateConsoleAccess::getAwakeTime(),
                        GameTemplateConsoleAccess::setAwakeTime, kObjTemplGameConsoleTag)
// TargetObjectTemplate: PE active gate 0x4BCA00. The TargetType metadata range really is 0..4;
// value 4 is accepted even though the named TargetType writer stops at TTUnique (3).
BF2_CONSOLE_PROPERTY_FN_RANGED(targetType, TargetType,
                               getActiveTemplate(CID_TargetObjectTemplate) != 0,
                               GameTemplateConsoleAccess::getTargetType(),
                               GameTemplateConsoleAccess::setTargetType,
                               0, 4, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(timeToLive, float, getActiveTemplate(CID_TargetObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getTargetTimeToLive(),
                        GameTemplateConsoleAccess::setTargetTimeToLive, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(disableWhenEmptyVehicle, bool,
                        getActiveTemplate(CID_TargetObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDisableWhenEmptyVehicle(),
                        GameTemplateConsoleAccess::setDisableWhenEmptyVehicle,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(disableWhenEmptyVehicleDelay, float,
                        getActiveTemplate(CID_TargetObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDisableWhenEmptyVehicleDelay(),
                        GameTemplateConsoleAccess::setDisableWhenEmptyVehicleDelay,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(disableWhenWreck, bool,
                        getActiveTemplate(CID_TargetObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getDisableWhenWreck(),
                        GameTemplateConsoleAccess::setDisableWhenWreck,
                        kObjTemplGameConsoleTag)
// RemoteControlledObjectTemplate: PE active gate 0x4BD310; turnVelocity is the derived template's
// own block at 0x4BE250. rcType advertises retail's seemingly odd inclusive 0..6 range.
BF2_CONSOLE_PROPERTY_FN_RANGED(rcType, RemoteControlledObjectType,
                               getActiveTemplate(CID_RemoteControlledObjectTemplate) != 0,
                               GameTemplateConsoleAccess::getRemoteType(),
                               GameTemplateConsoleAccess::setRemoteType,
                               0, RCGunship, kObjTemplGameConsoleTag)     // [CHOSEN, not recovered] 6 in retail
BF2_CONSOLE_PROPERTY_FN(minTimeBetweenActivation, float,
                        getActiveTemplate(CID_RemoteControlledObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getMinTimeBetweenActivation(),
                        GameTemplateConsoleAccess::setMinTimeBetweenActivation,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(uavVehicleTemplate, std::string,
                        getActiveTemplate(CID_RemoteControlledObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getUavVehicleTemplate(),
                        GameTemplateConsoleAccess::setUavVehicleTemplate,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(uavVehicleSpeed, float,
                        getActiveTemplate(CID_RemoteControlledObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getUavVehicleSpeed(),
                        GameTemplateConsoleAccess::setUavVehicleSpeed, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(uavVehicleRadius, float,
                        getActiveTemplate(CID_RemoteControlledObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getUavVehicleRadius(),
                        GameTemplateConsoleAccess::setUavVehicleRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(uavVehicleFlightHeight, float,
                        getActiveTemplate(CID_RemoteControlledObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getUavVehicleFlightHeight(),
                        GameTemplateConsoleAccess::setUavVehicleFlightHeight,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(uavVehicleSampleResolution, float,
                        getActiveTemplate(CID_RemoteControlledObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getUavVehicleSampleResolution(),
                        GameTemplateConsoleAccess::setUavVehicleSampleResolution,
                        kObjTemplGameConsoleTag)
// DropVehicleTemplate: PE gate sub_4BE080 = getActiveTemplate(40020); the int executor stores the
// recovered m_destroyVehicleTime at PE +0x210 (int -> int).
BF2_CONSOLE_PROPERTY_FN(noPassengerTimeToLive, int,
                        getActiveTemplate(CID_DropVehicleTemplate) != 0,
                        GameTemplateConsoleAccess::getNoPassengerTimeToLive(),
                        GameTemplateConsoleAccess::setNoPassengerTimeToLive, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(turnVelocity, float,
                        getActiveTemplate(CID_TurnableRemoteControlledObjectTemplate) != 0,
                        GameTemplateConsoleAccess::getTurnVelocity(),
                        GameTemplateConsoleAccess::setTurnVelocity, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(radius, float, activeAmbientArea(), m_radius, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(triggerId, int, activeAmbientArea(), m_triggerId, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(playAtPlayerPosition, bool, activeAmbientArea(), m_playAtEventPosition, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(playAtEventPosition, bool, activeAmbientArea(), m_playAtEventPosition, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(projectOnHeightmap, bool, activeAmbientArea(), m_projectOnHeightmap, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(numNetworkedEffects, int, activeAmbientArea(), m_numNetworkedEffects, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(linkedEffectContainer, std::string, activeAmbientArea(), m_linkedEffectContainer, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(attachToEventObject, bool, activeAmbientArea(), m_attachToEventObject, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(radius, float, activeTrigger(), m_radius, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(triggerId, int, activeTrigger(), m_triggerId, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(events, int, activeTrigger(), m_events, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(chance, float, getActiveTemplate(CID_TriggerTemplate) != 0, activeTrigger()->getChance(), objTemplTriggerChanceSet, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(averageTimeBetweenTests, float, activeTrigger(), m_averageTimeBetweenTests, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(minimumTimeBetweenTriggering, float, activeTrigger(), m_minimumTimeBetweenTriggering, kObjTemplGameConsoleTag)
// Trigger timing, radius and event properties. chance uses its validating setter.
BF2_CONSOLE_FIELD(triggerForEachActivatingPlayer, bool, activeTrigger(), m_triggerForEachActivatingPlayer, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(radius, float, activeTriggerableTemplate(), m_radius, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(triggerId, int, activeTriggerableTemplate(), m_triggerId, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(events, int, activeTriggerableTemplate(), m_types, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(chance, float, activeTriggerableTemplate()!=0,
                        activeTriggerableTemplate()->m_float190, objTemplTriggerableChance,
                        kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(averageTimeBetweenTests, float, activeTriggerableTemplate(), m_float194, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(minimumTimeBetweenTriggering, float, activeTriggerableTemplate(), m_float198, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(triggerForEachActivatingPlayer, bool, activeTriggerableTemplate(), m_bool19C, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(addTriggerableTarget, objTemplAddTriggerableTarget,
                                   activeTriggerableTemplate()!=0, std::string, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(notCycledIfOccupied, bool, activeTriggerableTemplate(), m_bool19D, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(hasPartner, bool, activeTriggerableTemplate(), m_bool19E, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(movementSpeed, float, activeTriggerableTargetTemplate(), m_movementSpeed, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(movementType, int, activeTriggerableTargetTemplate(), m_movementType, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(clockwise, bool, activeTriggerableTargetTemplate(), m_clockwise, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(type, int, activeTriggerableTargetTemplate(), m_targetType, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(delayBeforeStart, float, activeTriggerableTargetTemplate(), m_delayBeforeStart, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(delayBeforeCycle, float, activeTriggerableTargetTemplate(), m_delayBeforeCycle, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(delayBeforeEnd, float, activeTriggerableTargetTemplate(), m_delayBeforeEnd, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(cycles, int, activeTriggerableTargetTemplate(), m_cycles, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(radius, float, activeCP(), setRadius, getRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(team, objTemplCPTeam, getActiveTemplate(CID_ControlPointTemplate) != 0, int, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(startTeam, int, activeCP(), setStartTeam, getStartTeam, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(timeToGetControl, float, activeCP(), setTimeToGetControl, getTimeToGetControl, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(timeToLoseControl, float, activeCP(), setTimeToLoseControl, getTimeToLoseControl, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(disableIfEnemyInsideRadius, bool, activeCP(), setDisableIfEnemyInsideRadius, getDisableIfEnemyInsideRadius, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(disableWhenLosingControl, bool, activeCP(), setDisableWhenLosingControl, getDisableWhenLosingControl, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(loseControlWhenEnemyClose, bool, activeCP(), setLoseControlWhenEnemyClose, getLoseControlWhenEnemyClose, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(loseControlWhenNotClose, bool, activeCP(), setLoseControlWhenNotClose, getLoseControlWhenNotClose, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(areaValueTeam1, U32, activeCP(), setAreaValueTeam1, getAreaValueTeam1, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(areaValueTeam2, U32, activeCP(), setAreaValueTeam2, getAreaValueTeam2, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(enemyTicketLossWhenCaptured, int, activeCP(), setEnemyTicketLossWhenCaptured, getEnemyTicketLossWhenCaptured, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(unableToChangeTeam, bool, activeCP(), setUnableToChangeTeam, getUnableToChangeTeam, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(onlyTakeableByTeam, U32, activeCP(), setOnlyTakeableByTeam, getOnlyTakeableByTeam, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(minNrToTakeControl, U32, activeCP(), setMinNrToTakeControl, getMinNrToTakeControl, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(isUnstrategicControlPoint, bool, activeCP(), setIsUnstrategicControlPoint, getIsUnstrategicControlPoint, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(controlPointName, std::string, activeCP(), setControlPointName, getControlPointName, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(controlPointId, int, activeCP(), setControlPointId, getControlPointId, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(showOnMinimap, bool, activeCP(), setShowOnMinimap, getShowOnMinimap, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(hoistFlag, bool, activeCP(), setHoistFlag, getHoistFlag, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(hoistMinMax, Vec2, activeCP(), setHoistMinMax, getHoistMinMax, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(signalTriggerId, int, activeCP(), setSignalTriggerId, getSignalTriggerId, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(flagTemplateTeam0, std::string, activeCP(), setFlagTemplateTeam0, getFlagTemplateTeam0, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(flagTemplateTeam1, std::string, activeCP(), setFlagTemplateTeam1, getFlagTemplateTeam1, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(flagTemplateTeam2, std::string, activeCP(), setFlagTemplateTeam2, getFlagTemplateTeam2, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(isHemisphere, bool, activeCP(), setIsHemisphere, getIsHemisphere, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(ForSoldierOnly, bool, activeCP(), setForSoldierOnly, getForSoldierOnly, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(HasGreyCapturingState, bool, activeCP(), setHasGreyCapturingState, getHasGreyCapturingState, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(radiusOffset, Vec3, activeCP(), setRadiusOffset, getRadiusOffset, kObjTemplGameConsoleTag)
// [CHOSEN, not recovered] docs/capture-zones.md
BF2_CONSOLE_PROPERTY(radiusVehicle, float, activeCP(), setRadiusVehicle, getRadiusVehicle, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(radiusBot, float, activeCP(), setRadiusBot, getRadiusBot, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(captureBox, Vec3, activeCP(), setCaptureBox, getCaptureBox, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(captureBoxVehicle, Vec3, activeCP(), setCaptureBoxVehicle, getCaptureBoxVehicle, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(captureOffsetVehicle, Vec3, activeCP(), setCaptureOffsetVehicle, getCaptureOffsetVehicle, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN(minimapNameOffset, Vec2, activeCP() != nullptr,
    getCPMinimapNameOffset(),
    setCPMinimapNameOffset, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY(supplyGroupId, int, activeCP(), setGroupId, getGroupId, kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(supplyValueNeededTeam1, int, activeCP(), m_supplyValueNeeded[0], kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(supplyValueNeededTeam2, int, activeCP(), m_supplyValueNeeded[1], kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(supplyValueTeam1, int, activeCP(), m_supplyValue[0], kObjTemplGameConsoleTag)
BF2_CONSOLE_FIELD(supplyValueTeam2, int, activeCP(), m_supplyValue[1], kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_2_3_ACTIVE(supplyGroupNeeded, objTemplCPSupplyGroupNeeded,
                              getActiveTemplate(CID_ControlPointTemplate) != 0,
                              int, int, bool, kObjTemplGameConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 9)
BF2_CONSOLE_PROPERTY(pcoId, int, GameTemplateConsoleAccess::playerControlObject(),
                     setPcoId, getPcoId, kObjTemplGameConsoleTag)
// ConsoleClass1286: ELF 0x0865FCF0, primary +0x148/+0x14C; BF2.exe 0x005358FF.
// The int console type preserves signed formatting; the setter ORs the supplied bits.
BF2_CONSOLE_PROPERTY(pcoFlags, int, GameTemplateConsoleAccess::playerControlObject(),
                     setPcoFlags, getPcoFlags, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(vehicleCategory, dice::hfe::world::VehicleCategory,
    getActiveTemplate(CID_PlayerControlObjectTemplate) != 0, GameTemplateConsoleAccess::getPcoVehicleCategory(), GameTemplateConsoleAccess::setPcoVehicleCategory, 0, 3, kObjTemplGameConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(controlsCategory, dice::hfe::world::VehicleCategory,
    getActiveTemplate(CID_PlayerControlObjectTemplate) != 0, GameTemplateConsoleAccess::getPcoControlsCategory(), GameTemplateConsoleAccess::setPcoControlsCategory, 0, 4, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVehicleType, GameTemplateConsoleAccess::setPcoVehicleType,
                                   getActiveTemplate(CID_PlayerControlObjectTemplate) != 0,
                                   dice::hfe::world::VehicleType, kObjTemplGameConsoleTag)
namespace { ConsoleSetToolTipType s_consoleSetToolTipType; }
// ConsoleClass1296/1307: ELF 0x086615A0/0x08661E90; BF2.exe 0x0053608C/0x0053635B.
BF2_CONSOLE_PROPERTY(artPos, bool, GameTemplateConsoleAccess::playerControlObject(),
                     setArtPos, getArtPos, kObjTemplGameConsoleTag)
// BF2.exe 0x005361ED: only the player-control template is active for this property;
// GET/SET dispatch through IPlayerControlObjectTemplate's typed offset accessors.
BF2_CONSOLE_PROPERTY(nameTagOffset, Vec3,
                     GameTemplateConsoleAccess::playerControlObject(),
                     setNameTagOffset, getNameTagOffset, kObjTemplGameConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(addPcoPosId,
                                   GameTemplateConsoleAccess::playerControlObject()->addPcoPosId,
                                   GameTemplateConsoleAccess::playerControlObject() != 0,
                                   int, kObjTemplGameConsoleTag)
BF2_CONSOLE_OBJECT("CollisionCheck", 2, 0)
namespace { ConsoleCheckStaticCollisionMeshes s_collisionCheck; }
} } } // namespace dice::hfe::world

BF2_CONSOLE_OBJECT("CollisionCheck", 2, 0)
#undef BF2_WEAPON_METHOD_3_ACTIVE

namespace dice { namespace hfe { namespace world { namespace {
// ELF 0x08577040: exact names, no numeric arm; failed reads also select spawn groups.
std::istream& operator>>(std::istream& stream, ControlPointType& type)
{
    std::string token;
    stream >> token;
    type = static_cast<ControlPointType>(2);
    if (token == "CPSpawnGroup") type = static_cast<ControlPointType>(2);
    else if (token == "CPObjectSpawner") type = static_cast<ControlPointType>(4);
    else if (token == "CPAreaValue") type = static_cast<ControlPointType>(16);
    return stream;
}
} } } }
