#include "SpottedEvent.h"

// PostRemoteEvent is declared alongside GameEvent, in Game/Common/GameEvent.h - already included
// through SpottedEvent.h. No separate header exists.
#include "../Common/ClientEventRefusal.h"
#include "../IGame.h"
#include "../Objects/IObject.h"                  // m_aiObject (+0x34) via LayoutAccess
#include "../Objects/IPlayer.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Core/Ids.h"                      // IID_IPlayerControlObject
#include "../../IO/Network/INetworkable.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"
#include "SquadEvents.h"                         // sendToTeam
#include "../Python/PyRef.h"
#include "../Python/PythonHost.h"                // pythonHost, buildArgs, handleEvent
#include "../../AI/AIInterface/AIInstance.h"     // aiInstance()->isBotsGame()  (ds:0x8AC37F8)
#include "../../Core/EventManager.h"             // eventManager->postEvent
#include "../../IO/BitStream.h"                  // readBits / writeBits
#include "../Command/Flights.h"                  // [CHOSEN, not recovered] docs/command-assets.md
#include "../Objects/IPlayer.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../Main/Game.h"                        // isDedicated() - the client-only HUD post (BF2.exe 0x440510)

namespace dice {
namespace hfe {

namespace {
// .rodata dword GESpotted (0x888A724) = 29.
const int GESpotted = 29;

// The Python callback slot this event fires. [UNRESOLVED] name - Game/Python/PythonHost.h records
// the ScriptEvent enumerators as unrecovered, so the value travels bare, as it does at every other
// handleEvent site in this tree.
const int SCRIPT_EVENT_SPOTTED = 41;             // 0x29

// The AI notification: category ecai (3), event id 0x16 = 22.
const unsigned int NOTIFY_AI_SPOTTED = 0x16u;

// The block executeServer hands to the ecai listener - built on the stack, eight bytes, passed by
// address. Its real name is [UNRESOLVED]; only its shape is attested (a dword at [ebp-0x28] and a
// byte at [ebp-0x24], with the address of the dword passed).
struct AiSpottedNotification
{
    void*         aiObject;      // IObject +0x34
    unsigned char team;          // the low byte of m_team
};

// [CHOSEN, not recovered] Everybody near hears the taunt at a man who lies on the ground (Bf2MenuMapNode, event 43).
bool isManDown(world::IObject* target)
{
    world::IPlayerControlObject* const pco = target
        ? static_cast<world::IPlayerControlObject*>(target->queryInterface(world::IID_IPlayerControlObject)) : 0;
    world::IPlayer* const player = pco ? pco->getOccupingPlayer() : 0;
    return player && player->getIsManDown();
}
} // namespace

// Initializes only the two fields below; the remaining payload is filled by deserialization.
SpottedEvent::SpottedEvent()
    : GameEvent()
{
    m_position.x = 0.0f;                         // +0x14
    m_position.y = 0.0f;                         // +0x18
}

int SpottedEvent::getType() const
{
    return GESpotted;
}

// `mov eax, 1; ret`. This event travels client-to-server only.
void SpottedEvent::executeClient()
{
}

// Notifies Python using the sending connection ID, optionally informs bots, then rebroadcasts
// the payload to all playing clients. Missing AI/target state does not suppress the broadcast.
// The received HUD event ID is forwarded without validation.
bool SpottedEvent::executeServer(int connectionId)
{
    // [CHOSEN, not recovered] docs/retail-fixes.md, "A client speaks for its own player only". 43 is a target, 46 to 50 are the
    // calls for a medic, ammunition and repair (Game::sendSpottedMessage, callForSpecialist): retail posts any event into the
    // HUD of every player. -1 is the server itself.
    world::IPlayer* const sender = connectionId == -1 ? 0 : world::playerManager->getPlayerFromId(connectionId);
    if ((m_hudEventId != 43 && (m_hudEventId < 46 || m_hudEventId > 50)) || !isPlace(m_position.x, m_position.y)
        || (connectionId != -1 && (!sender || sender->getTeam() != m_team)))
    {
        static bool reported = false;
        reportRefusedClientEvent(reported, "SpottedEvent::executeServer", "not a call of this player", connectionId, m_hudEventId);
        return true;
    }
    if (sender)
    {
        world::IObject* const body = sender->getDefaultVehicle();
        io::INetworkable* const known = body ? body->getNetworkable() : 0;
        m_spotterVehicleNetId = known ? static_cast<unsigned short>(known->m_networkableId) : 0;
    }

    {
        python::PyRef args = python::buildArgs(connectionId);
        python::pythonHost()->handleEvent(static_cast<ScriptEvent>(SCRIPT_EVENT_SPOTTED),
                                          args.get());
    }

    if (ai::g_aiInstance && ai::aiInstance()->isBotsGame())                       // +0x1C
    {
        world::IObject* target = game->getObjectFromNetworkableId(m_targetNetId); // +0x7C
        if (target)
        {
            void* aiObject = world::object_detail::LayoutAccess::aiObject(target);   // +0x34
            if (aiObject)
            {
                AiSpottedNotification note;
                note.aiObject = aiObject;
                note.team     = m_team;
                eventManager->postEvent(ECAI, NOTIFY_AI_SPOTTED, &note, 0.0f);   // +0x14
            }
        }
    }

    // [CHOSEN, not recovered] docs/command-assets.md. An enemy (43; the others are calls for help): whoever stands where his map is jammed does not hear of him.
    if (m_hudEventId == 43 && command::jams())
    {
        const std::list<world::IPlayer*> all = world::playerManager->getPlayers();
        for (std::list<world::IPlayer*>::const_iterator it = all.begin(); it != all.end(); ++it)
            if (!(*it)->getIsAIPlayer() && (*it)->getId() != 255 && !command::mapJammed(**it))
                game->sendGameEventIfPlaying((*it)->getId(), new PostRemoteEvent(ECHud, 43u, false, &m_spotterVehicleNetId, 24, 0.0f));
#if !DEDICATED
        world::IPlayer* const local = world::playerManager->getLocalHumanPlayer();
        if (!isDedicated() && (!local || !command::mapJammed(*local)))
            eventManager->postEvent(ECHud, 43u, &m_spotterVehicleNetId, 0.0f);
#endif
        return true;
    }

    PostRemoteEvent* broadcast = new PostRemoteEvent(
        ECHud,                                   // the category is fixed; the ID is not
        static_cast<unsigned int>(m_hudEventId),
        false,
        &m_spotterVehicleNetId,                  // +0x0C
        24,                                      // +0x0C..+0x23 - the whole payload
        0.0f);
    // [CHOSEN, not recovered] docs/retail-fixes.md, "Calls and targets go to their own side only".
    if (m_hudEventId == 43 && isManDown(game->getObjectFromNetworkableId(m_targetNetId)))
        game->sendGameEventToAllPlaying(broadcast);                              // +0x84
    else
        squadevents::sendToTeam(m_team, broadcast);

#if !DEDICATED
    // BF2.exe 0x540034..0x540051: a non-dedicated server also posts the event to its own HUD,
    // directly, with the same id and payload. The hosting player has no client connection, so
    // the broadcast above never reaches it - without this, a local game's player never sees its
    // spotted-enemy markers (HUD 43) or its medic/ammo/repair calls (46..50). The dedicated ELF
    // has no such tail.
    if (!isDedicated())
        eventManager->postEvent(ECHud, static_cast<unsigned int>(m_hudEventId),
                                &m_spotterVehicleNetId, 0.0f);                    // PE +0x10
#endif

    return true;
}

// Reads team directly as one byte. Other narrow values use zero-initialized temporaries.
bool SpottedEvent::deSerialize(io::BitStream* stream)
{
    int spotterVehicleNetId = 0;
    stream->readBits(&spotterVehicleNetId, 16);
    m_spotterVehicleNetId = static_cast<unsigned short>(spotterVehicleNetId);

    int targetNetId = 0;
    stream->readBits(&targetNetId, 16);
    m_targetNetId = static_cast<unsigned short>(targetNetId);

    stream->readBits(&m_position.x, 32);
    stream->readBits(&m_position.y, 32);

    stream->readBits(&m_team, 8);                // in place, one byte wide - see above

    int vehicleType = 0;
    stream->readBits(&vehicleType, 32);
    m_vehicleType = static_cast<world::VehicleType>(vehicleType);

    int hudEventId = 0;
    stream->readBits(&hudEventId, 32);
    m_hudEventId = hudEventId;

    if (!stream->hasError())
        return true;
    stream->clearError();
    return false;
}

// serialize - 0x807BBD0, 315 B. The same order.
bool SpottedEvent::serialize(io::BitStream* stream)
{
    int type = getType();
    stream->writeBits(&type, gameEventTypeIdBitCount());

    int spotterVehicleNetId = m_spotterVehicleNetId;
    stream->writeBits(&spotterVehicleNetId, 16);

    int targetNetId = m_targetNetId;
    stream->writeBits(&targetNetId, 16);

    stream->writeBits(&m_position.x, 32);
    stream->writeBits(&m_position.y, 32);

    stream->writeBits(&m_team, 8);               // straight from the field - no load in the ELF

    int vehicleType = static_cast<int>(m_vehicleType);
    stream->writeBits(&vehicleType, 32);

    int hudEventId = m_hudEventId;
    stream->writeBits(&hudEventId, 32);

    if (!stream->hasError())
        return true;
    stream->clearError();
    return false;
}


} // namespace hfe
} // namespace dice
