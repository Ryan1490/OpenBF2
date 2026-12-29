// [CHOSEN, not recovered] The OpenBF2 extension channel (handshake and vehicle functional damage).
// See OpenBF2Channel.h.

#include "OpenBF2Channel.h"
#include "OpenBF2Hello.h"

#include "GameEvent.h"
#include "../IGame.h"
#include "../IGameLogic.h"                             // isServer
#include "../Objects/IPlayer.h"
#include "../Objects/Game/CoverPose.h"
#include "../Objects/Projectiles/SmokeClouds.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Core/EventManager.h"
#include "../../Core/System.h"                         // the welcome timeout clock
#include "../Objects/GameLogicComp/FunctionalDamage.h"  // forgetPlayer / receive / forgetServer
#include "../Functions/FunctionEngine.h"
#include "../Feel/FeelEngine.h"

#include <cstdio>
#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace openbf2_channel {

// The payloads must fit PostRemoteEvent's 52-byte buffer; the layouts are the wire format.
static_assert(sizeof(Handshake) == 12, "Handshake is a 12-byte wire payload");
static_assert(sizeof(SuppressionMessage) == 20, "SuppressionMessage is a 20-byte wire payload");
static_assert(sizeof(RoomSmokeMessage) == 36, "RoomSmokeMessage is a 36-byte wire payload");

namespace {

const unsigned int kOurCapabilities = CAP_FUNCTIONAL | CAP_HANDLING | CAP_COVER_POSE | CAP_SIGHTS | CAP_SHAKE | CAP_STUN | CAP_HITS | CAP_SUPPRESSION | CAP_ROOM_SMOKE | CAP_VEILS;

// Reads a handshake from a received 52-byte event buffer. False for a foreign layout.
bool readHandshake(const void* payload, Handshake& out)
{
    if (!payload)
        return false;
    std::memcpy(&out, payload, sizeof(out));
    return out.version == kHandshakeVersion && out.magic == kMagic;
}

double now()
{
    return g_system ? g_system->getWallClockTime() : 0.0;
}

void sendHandshake(unsigned int connectionId, MessageType type, unsigned int capabilities, bool toServer)
{
    if (!game)
        return;
    Handshake message;
    message.version         = kHandshakeVersion;
    message.protocolVersion = kProtocolVersion;
    message.reserved        = 0;
    message.magic           = kMagic;
    message.capabilities    = capabilities;
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, static_cast<unsigned int>(type), false,
                                                       &message, sizeof(message), 0.0f);
    if (toServer)
        game->sendGameEvent(0xFFFFFFFFu, event);        // a client has the one server connection
    else
        game->sendGameEventIfConnected(connectionId, event);
}

// ---- Server state ----

struct Peer
{
    unsigned int protocolVersion = 0;
    unsigned int capabilities = 0;       // what the client announced
    unsigned int announcedCapabilities = 0;   // what the last welcome to it said
    HelloGate    gate;
};

std::map<int, Peer>& peers()
{
    static std::map<int, Peer> value;
    return value;
}

void serverHandleHello(int connectionId, const void* payload)
{
    Handshake hello;
    if (connectionId < 0 || !readHandshake(payload, hello))
        return;                                       // malformed or foreign: ignored
    Peer& peer = peers()[connectionId];
    if (!peer.gate.opens(now()))
        return;
    peer.protocolVersion       = hello.protocolVersion;
    peer.capabilities          = hello.capabilities;
    peer.announcedCapabilities = serverCapabilities();
    sendHandshake(static_cast<unsigned int>(connectionId), MSG_WELCOME, peer.announcedCapabilities, false);
    world::functional::forgetPlayer(connectionId);    // his game starts from nothing: the damaged vehicles around him tell him again
    coverpose::forgetPeer(connectionId);
    if ((peer.capabilities & CAP_ROOM_SMOKE) && (peer.announcedCapabilities & CAP_ROOM_SMOKE))
        world::smoke::tellPeer(connectionId);
}

// The server's category 7 listener. Only MSG_HELLO is meant for it; everything else is ignored.
class ServerListener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode* node, void* userData)
    {
        if (category != kCategory || id != MSG_HELLO || !node)
            return;
        // PostRemoteEvent::executeServer posts a RemoteEvent carrying the sender's connection id.
        serverHandleHello(static_cast<RemoteEvent*>(node)->m_connectionId, userData);
    }
};

ServerListener& serverListener()
{
    static ServerListener value;
    return value;
}

// ---- Client state ----

struct ClientState
{
    ClientHandshakeState state;
    double       helloTime;
    unsigned int serverProtocol;
    unsigned int serverCaps;
};

ClientState& client()
{
    static ClientState value = { CLIENT_NOT_CONNECTED, 0.0, 0, 0 };
    return value;
}

// The client's category 7 listener: the welcome. Unknown message types (and the server-bound hello)
// are ignored.
class ClientListener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode*, void* userData)
    {
        if (category != kCategory || !userData)
            return;
        if (id == MSG_WELCOME)
            clientHandleWelcome(userData);
        else if (id == MSG_FUNCTIONAL)
            world::functional::receive(userData);
        else if (id == MSG_COVER_POSE)
            coverpose::receive(userData);
        else if (id == MSG_ROOM_SMOKE)
            world::smoke::told(*static_cast<const RoomSmokeMessage*>(userData));
#if !DEDICATED
        else if (id == MSG_SUPPRESSION)
            feel::pressed(*static_cast<const SuppressionMessage*>(userData));
#endif
    }
};

ClientListener& clientListener()
{
    static ClientListener value;
    return value;
}

} // namespace

// ---- Server ----

void serverRegisterListener()
{
    peers().clear();
    if (eventManager)
        eventManager->registerEventHandler(kCategory, &serverListener(), 0);
}

void serverUnregisterListener()
{
    if (eventManager)
        eventManager->unregisterEventHandler(kCategory, &serverListener());
    peers().clear();
}

void serverForgetConnection(int connectionId)
{
    peers().erase(connectionId);
    world::functional::forgetPlayer(connectionId);    // the next one gets this number
    coverpose::forgetPeer(connectionId);
}

unsigned int serverClientCapabilities(int connectionId)
{
    std::map<int, Peer>::const_iterator it = peers().find(connectionId);
    return it == peers().end() ? 0u : it->second.capabilities;
}

unsigned int serverCapabilities()
{
    static const struct { functions::Id function; Capability bit; } kFelt[] = {
        { functions::FeelShake, CAP_SHAKE }, { functions::FeelStun, CAP_STUN }, { functions::FeelHits, CAP_HITS }, { functions::FeelSuppression, CAP_SUPPRESSION }, { functions::SmokeVolume, CAP_ROOM_SMOKE },
        { functions::EffectsHide, CAP_VEILS } };
    unsigned int all = kOurCapabilities;
    if (feel::friendlyBlasts())
        all |= CAP_FRIENDLY_BLASTS;
    if (feel::wholeBlur())
        all |= CAP_WHOLE_BLUR;
    for (const auto& one : kFelt)
        if (!functions::on(one.function))
            all &= ~static_cast<unsigned int>(one.bit);
    return all;
}

std::vector<int> serverPeers(unsigned int capability)
{
    std::vector<int> found;
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        if (it->second.capabilities & capability)
            found.push_back(it->first);
    return found;
}

namespace {

void serverSend(int connectionId, MessageType type, Capability capability, const void* state, unsigned int size)
{
    if (!game || !state || size > sizeof(PostRemoteEvent().m_payload)
        || !(serverClientCapabilities(connectionId) & capability))
        return;
    unsigned char copy[sizeof(PostRemoteEvent().m_payload)];   // PostRemoteEvent takes a non-const payload
    std::memcpy(copy, state, size);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId),
                                   new PostRemoteEvent(kCategory, static_cast<unsigned int>(type), false, copy, size, 0.0f));
}

} // namespace

void serverSendFunctional(int connectionId, const void* state, unsigned int size)
{
    serverSend(connectionId, MSG_FUNCTIONAL, CAP_FUNCTIONAL, state, size);
}

void serverSendCoverPoses(int connectionId, const void* poses, unsigned int size)
{
    serverSend(connectionId, MSG_COVER_POSE, CAP_COVER_POSE, poses, size);
}

void serverSendSuppression(int connectionId, const SuppressionMessage& message)
{
    serverSend(connectionId, MSG_SUPPRESSION, CAP_SUPPRESSION, &message, sizeof(message));
}

void serverSendRoomSmoke(int connectionId, const RoomSmokeMessage& message)
{
    serverSend(connectionId, MSG_ROOM_SMOKE, CAP_ROOM_SMOKE, &message, sizeof(message));
}

void serverCapabilitiesChanged()
{
    const unsigned int caps = serverCapabilities();
    for (std::map<int, Peer>::iterator it = peers().begin(); it != peers().end(); ++it)
    {
        if (it->second.announcedCapabilities == caps)
            continue;
        it->second.announcedCapabilities = caps;
        sendHandshake(static_cast<unsigned int>(it->first), MSG_WELCOME, caps, false);
    }
}

// ---- Client ----

void clientRegisterListener()
{
    if (eventManager)
        eventManager->registerEventHandler(kCategory, &clientListener(), 0);
}

void clientUnregisterListener()
{
    if (eventManager)
        eventManager->unregisterEventHandler(kCategory, &clientListener());
    clientReset();
}

void clientSendHello()
{
    ClientState& c = client();
    c.state          = CLIENT_WAITING;
    c.helloTime      = now();
    c.serverProtocol = 0;
    c.serverCaps     = 0;
    // The client can use every message this build knows; the poses at a wall only with their clips, or it would show a man where the
    // server does not have him.
    world::functional::forgetServer();
    const unsigned int without = coverpose::hasClips() ? 0u : static_cast<unsigned int>(CAP_COVER_POSE);
    sendHandshake(0xFFFFFFFFu, MSG_HELLO, kOurCapabilities & ~without, true);
}

void clientHandleWelcome(const void* payload)
{
    Handshake welcome;
    if (!readHandshake(payload, welcome))
        return;
    ClientState& c = client();
    c.state          = CLIENT_OPENBF2;
    c.serverProtocol = welcome.protocolVersion;
    c.serverCaps     = welcome.capabilities;
}

void clientReset()
{
    world::functional::forgetServer();
    coverpose::forgetAll();
    ClientState& c = client();
    c.state          = CLIENT_NOT_CONNECTED;
    c.helloTime      = 0.0;
    c.serverProtocol = 0;
    c.serverCaps     = 0;
}

ClientHandshakeState clientState()
{
    ClientState& c = client();
    if (c.state == CLIENT_WAITING && now() - c.helloTime > kWelcomeTimeoutSeconds)
    {
        c.state = CLIENT_VANILLA;
    }
    return c.state;
}

unsigned int clientServerProtocolVersion()
{
    return clientState() == CLIENT_OPENBF2 ? client().serverProtocol : 0u;
}

unsigned int clientServerCapabilities()
{
    return clientState() == CLIENT_OPENBF2 ? client().serverCaps : 0u;
}

// ---- Both ----

bool movesAlike(world::IPlayer* player)
{
    if (!gameLogic || !gameLogic->isServer())
        return movesAlike(false, HandHere, (clientServerCapabilities() & CAP_HANDLING) != 0);
    const Hand hand = !player ? HandNobody : player->getIsAIPlayer() ? HandBot
        : world::playerManager && player == world::playerManager->getLocalHumanPlayer() ? HandHere : HandElsewhere;
    return movesAlike(true, hand, player && (serverClientCapabilities(player->getId()) & CAP_HANDLING));
}

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice
