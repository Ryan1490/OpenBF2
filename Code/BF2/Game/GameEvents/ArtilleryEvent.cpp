#include "ArtilleryEvent.h"

#include "../Objects/IObject.h"                  // queryInterface, handleMessage (slot 65 = +0x104)
#include "../Objects/IObjectTemplate.h"          // getClassID
#include "../Objects/Game/ArtilleryHandler.h"
#include "../Objects/Weapons/GenericFireArm.h"
#include "../../Core/Debug.h"                    // executeClient's abort site
#include "../Common/ClientEventRefusal.h"        // executeServer's refused-event report
#include "../../Core/IBase.h"
#include "../Command/CommandServer.h"          // [CHOSEN, not recovered] docs/commander.md
#include "../GameLogic/SquadManager/ISquadManager.h" // typed +0x70 dispatch
#include "../../Core/Ids.h"                      // IID_IPlayerControlObject
#include "../../IO/BitStream.h"                  // readBits / writeBits
#include "../../IO/Network/NetworkManager.h"     // getObject
#include "../../Scene/Object/PlayerManager.h"    // getPlayerFromId
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"   // getWeapons(int)

namespace dice {
namespace hfe {

extern IBase* squadManager;                      // ds:0x8ACBFA4 - Core/Globals.cpp (IBase*, no layout)
namespace io    { extern NetworkManager* networkManager; }              // ds:0x8AC3D1C

namespace {
// .rodata dword GEArtillery (0x88883E4) = 30.
const int GEArtillery = 30;

// The message the fired weapon is handed. IObject::handleMessage takes a TemplateMessage; 7 is a
// bare immediate here and Game/Objects/IObject.h does not name the enumerators.
const int WEAPON_MESSAGE_FIRE = 7;               // [UNRESOLVED] enumerator name

inline ISquadManager* squadManagerIface()
{
    return static_cast<ISquadManager*>(squadManager);
}
} // namespace

// Zeros only the target vector; the remaining payload must be supplied by a producer or deserialization.
ArtilleryEvent::ArtilleryEvent()
    : GameEvent()
{
    m_target.x = 0.0f;                           // +0x0C
    m_target.y = 0.0f;                           // +0x10
}

#if !DEDICATED
// Complete PE7B23F0. The request constructor does not initialize the other
// direction's fire tick/net id or the surrounding padding. See header for the
// explicitly chosen source spelling of the unread fourth stack word.
// BF2.exe 0x007B23F0
ArtilleryEvent::ArtilleryEvent(int team, Vec2 target, unsigned int /*unusedWord*/)
    : GameEvent(), m_target(target), m_team(static_cast<unsigned char>(team)),
      m_artilleryType(ArtilleryTypeRequestFire)
{
}
#endif

int ArtilleryEvent::getType() const
{
    return GEArtillery;
}

// Plays artillery firing on the control object's first weapon. Only DidFire is valid;
// other types are fatal. Commander lookup may yield null. Preserve the weapon
// operation order: tick stamp, enable, player, firing flag, then message 7.
void ArtilleryEvent::executeClient()
{
    if (m_artilleryType != ArtilleryTypeDidFire)
    {
        Debug(DEBUGTYPE_6, "Game/GameEvents/ArtilleryEvent.cpp", 128, "")
            << "Should never be sent to client";                  // aborts
        return;
    }

    world::IObject* object = io::networkManager->getObject(m_weaponNetId);
    if (!object)
        return;

    world::IPlayerControlObject* pco = static_cast<world::IPlayerControlObject*>(
        object->queryInterface(world::IID_IPlayerControlObject));  // IObject +0x0C
    if (!pco)
        return;

    // getWeapons(0) returns a vector-like; the first word is `begin`, and element zero is the gun.
    world::IObject* const* const* weapons =
        static_cast<world::IObject* const* const*>(pco->getWeapons(0));        // +0x74
    // [CHOSEN, not recovered] docs/retail-fixes.md, "A client looks at what an event of the server names". Not every seat has a
    // weapon (`begin` is `end` then), nor is every weapon a gun.
    if (weapons[0] == weapons[1])
        return;
    world::IObject* weaponObject = (*weapons)[0];
    if (!weaponObject || weaponObject->getTemplate()->getClassID() != world::CID_GenericFireArmTemplate)
        return;
    world::GenericFireArm* weapon = static_cast<world::GenericFireArm*>(weaponObject);

    world::IPlayer* commander = 0;
    if (squadManager)
    {
        const int commanderId = squadManagerIface()->getCommander(m_team);        // +0x70
        commander = world::playerManager->getPlayerFromId(commanderId);           // +0x20
    }

    weapon->m_dword1C4 = m_fireTick;
    weapon->enableWeapon();
    weapon->setPlayer(commander);
    weapon->m_byte208 = true;
    weapon->handleMessage(static_cast<world::TemplateMessage>(WEAPON_MESSAGE_FIRE), 0, false);
}

// Requests artillery fire only for the commander; compares the connection's low
// byte. Missing managers/handler or unauthorized senders are ignored with true.
// [CHOSEN, not recovered] Retail fix "The server drops game events that a client may not send or
// that name entries outside its tables" (docs/retail-fixes.md). Retail ends the server on a wrong
// event type (Error, bf2_w32ded.exe 0x53D90B) and indexes the two artillery handlers with the
// unchecked team byte; a wrong type or a team other than 1 or 2 is dropped instead.
bool ArtilleryEvent::executeServer(int connectionId)
{
    if (m_artilleryType != ArtilleryTypeRequestFire)
    {
        static bool reported = false;
        reportRefusedClientEvent(reported, "ArtilleryEvent::executeServer",
                                 "Should never be sent to server", connectionId,
                                 static_cast<int>(m_artilleryType));
        return false;
    }

    // [CHOSEN, not recovered] docs/retail-fixes.md, "A place that a client sends is a number".
    if (!isPlace(m_target.x, m_target.y))
        return true;

    if (m_team < 1 || m_team > 2)
    {
        static bool reported = false;
        reportRefusedClientEvent(reported, "ArtilleryEvent::executeServer", "team outside 1..2",
                                 connectionId, static_cast<int>(m_team));
        return true;
    }

    if (!squadManager)
        return true;

#if DEDICATED
    // The server images widen only the connection id (bf2_w32ded.exe 0x53D958 cmp eax,ecx).
    if (squadManagerIface()->getCommander(m_team) !=
        static_cast<int>(static_cast<unsigned char>(connectionId)))
        return true;
#else
    // The client image compares both low bytes (BF2.exe 0x5404A8 cmp al,cl), so the AI
    // commander's local dispatch (connection -1) matches an empty commander slot (-1).
    if (static_cast<unsigned char>(squadManagerIface()->getCommander(m_team)) !=
        static_cast<unsigned char>(connectionId))
        return true;
#endif

    if (!world::artilleryManager)
        return true;

    world::ArtilleryHandler* handler =
        world::artilleryManager->getHandler(m_team);                   // team checked above
    if (!handler)
        return true;

    // copied TO A stack Vec2 first. setTarget takes a NON-const reference, so it may write back;
    // the ELF builds the pair at [ebp-0x148] from +0x0C and +0x10 rather than passing the member.
    Vec2 target;
    target.x = m_target.x;
    target.y = m_target.y;

    if (command::mayUse(m_team, command::AssetArtillery) && handler->setTarget(target))      // [CHOSEN, not recovered] docs/commander.md: not from too far away
        handler->requestFire();
    else
        handler->failedFire();

    return true;
}

// Reads type, rereads its member to select payload, and truncates the 32-bit team
// to a byte. Unknown types consume only type/team without reporting a stream error.
bool ArtilleryEvent::deSerialize(io::BitStream* stream)
{
    int artilleryType = 0;
    stream->readBits(&artilleryType, 2);
    m_artilleryType = artilleryType;

    int team = 0;
    stream->readBits(&team, 32);                 // 32 bits in, one byte kept
    m_team = static_cast<unsigned char>(team);

    if (m_artilleryType == ArtilleryTypeRequestFire)
    {
        stream->readBits(&m_target.x, 32);
        stream->readBits(&m_target.y, 32);
    }
    else if (m_artilleryType == ArtilleryTypeDidFire)
    {
        stream->readBits(&m_weaponNetId, 16);    // in place - the field is exactly 16 bits wide
        stream->readBits(&m_fireTick, 32);
    }

    if (!stream->hasError())
        return true;
    stream->clearError();
    return false;
}

// serialize - 0x8069760, 304 B. The exact mirror.
// THE type IS  straight from THE field (`lea eax, [esi+1Ch]`, no load), and so is the net
// id - only the team needs a temporary, because it is one byte going into thirty-two.
bool ArtilleryEvent::serialize(io::BitStream* stream)
{
    int type = getType();
    stream->writeBits(&type, gameEventTypeIdBitCount());

    stream->writeBits(&m_artilleryType, 2);      // from the field, no load

    int team = m_team;                           // movzx - zero-extended into 32 wire bits
    stream->writeBits(&team, 32);

    if (m_artilleryType == ArtilleryTypeRequestFire)
    {
        stream->writeBits(&m_target.x, 32);
        stream->writeBits(&m_target.y, 32);
    }
    else if (m_artilleryType == ArtilleryTypeDidFire)
    {
        stream->writeBits(&m_weaponNetId, 16);
        stream->writeBits(&m_fireTick, 32);
    }

    if (!stream->hasError())
        return true;
    stream->clearError();
    return false;
}

} // namespace hfe
} // namespace dice
