// [CHOSEN, not recovered] The OpenBF2 extension channel: messages between OpenBF2 clients and OpenBF2
// servers that a vanilla peer drops unread. No retail image has it.
//
// This file carries only the handshake. Features add their own message types and capability bits;
// the numbers below are taken, so builds with different feature sets stay wire compatible:
//   message ids  1, 6 and capability bits 0, 1, 5, 6: hit registration (server-confirmed hits)
//   message ids  2, 4, 5, 7 and capability bits 2, 3, 4, 7: kill feed details
//   message id   8 and capability bit 8: suppression
//   message id  32 and capability bit 24: vehicle functional damage (Ryan1490/OpenBF2#4)
//   capability bit 25: handling, the settings of a mod that change how a vehicle moves (movesAlike)
//   message id  33 and capability bit 26: how bots lean and hold their guns at a cover (Objects/Game/CoverPose.h)
//   capability bit 27: the driving of tracked vehicles (branch feat/vehicle-drive)
//   capability bit 28: cameras, screens and visions are known (docs/screens.md, docs/visions.md)
//   capability bits 29, 30, 31: what shakes, stuns and hits is felt by the components of the mod (docs/camera-shake.md, docs/stun.md)
//   capability bits 22, 23, of a server alone: the blasts of friends hurt; the blur of the screen counts whole for everybody
//   capability bit 21: smoke fills the room it is in (docs/smoke-volume.md)
// Taken from AndreasLauvhjell/OpenBF2CE c35fc40b (GPL-3.0).
//
// Carrier: a PostRemoteEvent in event category 7, in both directions. No retail 1.50 image (BF2.exe,
// bf2_w32ded.exe, the Linux bf2) registers a category 7 handler, and EventManager::postEvent releases
// an event whose category has no handler without dispatching it, so a vanilla client and a vanilla
// server both drop these messages silently. The event id is the message type; the payload (at most
// PostRemoteEvent's 0x34 bytes) starts with a version byte. Unknown types and unknown versions are
// ignored, never misread. Messages are event-driven only, never per tick.
//
// Handshake: after joining, an OpenBF2 client sends MSG_HELLO (magic, protocol version, its
// capability bits). An OpenBF2 server records the capabilities per connection and answers with
// MSG_WELCOME (its version and capabilities). The server sends an extension message only to a
// connection that announced the matching capability; the client uses a server feature only when the
// welcome announced it. A vanilla server never answers: after kWelcomeTimeoutSeconds the client
// treats the server as vanilla.
#ifndef GAME_COMMON_OPENBF2CHANNEL_H
#define GAME_COMMON_OPENBF2CHANNEL_H

#include "../IEventListener.h"

#include <vector>

namespace dice {
namespace hfe {
namespace world { class IPlayer; }
namespace openbf2_channel {

// The event category the channel uses (unused by retail, inside EventManager's handler array).
const EventCategory kCategory = static_cast<EventCategory>(7);

// Message types (the PostRemoteEvent event id). Only the handshake ids are defined here.
enum MessageType
{
    MSG_HELLO         = 0,   // client -> server, once after joining: Handshake
    MSG_WELCOME       = 3,   // server -> client, the answer to MSG_HELLO: Handshake
    MSG_SUPPRESSION   = 8,   // server -> the CAP_SUPPRESSION client who is pressed: SuppressionMessage, on change
    MSG_FUNCTIONAL    = 32,  // server -> one CAP_FUNCTIONAL client: GameLogicComp/FunctionalNet.h, on change
    MSG_COVER_POSE    = 33,  // server -> every CAP_COVER_POSE client: Objects/Game/CoverPoseRules.h, on change
    MSG_ROOM_SMOKE    = 36   // server -> a CAP_ROOM_SMOKE client who has just come: RoomSmokeMessage, one for each smoke that is there already
};

// Capability bits, announced in MSG_HELLO (what the client can use) and MSG_WELCOME (what the server
// sends now). The features define them (see the list at the top of this file).
enum Capability
{
    CAP_NONE = 0,
    CAP_FUNCTIONAL    = 1u << 24,  // MSG_FUNCTIONAL
    CAP_COVER_POSE    = 1u << 26,  // MSG_COVER_POSE
    CAP_SIGHTS        = 1u << 28,  // nothing is sent for it: this side knows cameras, screens and visions (docs/screens.md, docs/visions.md)
    CAP_SUPPRESSION   = 1u << 8,   // MSG_SUPPRESSION
    CAP_VEILS         = 1u << 18,  // the same of what explosions hide (openbf2.effects.hide)
    CAP_ROOM_SMOKE    = 1u << 21,  // both sides work out the same smoke, and a server has the function on (openbf2.smoke.volume); MSG_ROOM_SMOKE
    CAP_FRIENDLY_BLASTS = 1u << 22,
    CAP_WHOLE_BLUR    = 1u << 23,
    // Nothing is sent for these: a client feels by the components of the mod, and a server has the function on (openbf2.feel.shake, .stun, .hits).
    CAP_SHAKE         = 1u << 29,
    CAP_STUN          = 1u << 30,
    CAP_HITS          = 1u << 31,
    CAP_HANDLING      = 1u << 25   // this side applies enginePowerDelay, enginePowerRampUp and ignoreParentRotation
};

// "OBF2" read as a little-endian 32-bit value.
const unsigned int  kMagic = 0x3246424Fu;
// The channel protocol version both sides announce.
const unsigned char kProtocolVersion = 1;
const unsigned char kHandshakeVersion = 1;
// A client that got no welcome this long after its hello treats the server as vanilla.
const double kWelcomeTimeoutSeconds = 5.0;

// MSG_HELLO and MSG_WELCOME payload, 12 bytes.
struct Handshake
{
    unsigned char  version;           // kHandshakeVersion
    unsigned char  protocolVersion;   // the sender's kProtocolVersion
    unsigned short reserved;          // 0
    unsigned int   magic;             // kMagic
    unsigned int   capabilities;      // Capability bits
};

// MSG_SUPPRESSION, 20 bytes: the meter of who gets it. With its number and its bit from AndreasLauvhjell/OpenBF2CE 186af5b69 (GPL-3.0), so that either game understands the other.
const unsigned char kSuppressionVersion = 1;
struct SuppressionMessage
{
    unsigned char version;              // kSuppressionVersion
    unsigned char reserved[3];          // 0
    float         level, size;          // now, and all of it
    float         lockSeconds;          // it is held for so long
    float         reductionPerSecond;   // and then goes down
};

// MSG_ROOM_SMOKE, 36 bytes. Which walls it has around it everybody finds out for himself.
const unsigned char kRoomSmokeVersion = 1;
struct RoomSmokeMessage
{
    unsigned char  version;             // kRoomSmokeVersion
    unsigned char  gas;                 // 1: tear gas
    unsigned short reserved;            // 0
    unsigned int   round;               // the template of the round that it came out of,
    unsigned int   name;                // and a sum of its name: SmokeClouds.cpp, nameSum
    float          at[3];
    float          out;                 // seconds that it has been out
    float          wind[2];             // along x and z, when it began
};

// ---- Server ----

// Registers / unregisters the server's category 7 listener (GameServer constructor / shutdown).
void serverRegisterListener();
void serverUnregisterListener();

// Forgets a closed connection's handshake (GameServer::closeClientConnection).
void serverForgetConnection(int connectionId);

// The capabilities the client on this connection announced; 0 for a vanilla client, a bot or an
// unknown connection. On the server the connection id is the player id.
unsigned int serverClientCapabilities(int connectionId);

// The capabilities the server announces now (from the features' server settings).
unsigned int serverCapabilities();

// The connections that announced this capability.
std::vector<int> serverPeers(unsigned int capability);

// Sends one encoded vehicle state to a connection that announced CAP_FUNCTIONAL. The caller decides who may
// know what (FunctionalNet.h, Book).
void serverSendFunctional(int connectionId, const void* state, unsigned int size);
// The same for CAP_COVER_POSE.
void serverSendCoverPoses(int connectionId, const void* poses, unsigned int size);
// The same for CAP_SUPPRESSION.
void serverSendSuppression(int connectionId, const SuppressionMessage& message);
// The same for CAP_ROOM_SMOKE.
void serverSendRoomSmoke(int connectionId, const RoomSmokeMessage& message);

// Sends a new welcome to every handshaked connection whose announced capabilities no longer match.
void serverCapabilitiesChanged();

// ---- Client ----

enum ClientHandshakeState
{
    CLIENT_NOT_CONNECTED = 0,   // no hello sent on this connection yet
    CLIENT_WAITING       = 1,   // hello sent, no welcome yet
    CLIENT_OPENBF2       = 2,   // welcome received
    CLIENT_VANILLA       = 3    // no welcome within kWelcomeTimeoutSeconds
};

// Registers / unregisters the client's category 7 listener (GameClient constructor / shutdown). The
// listener dispatches the welcome to the function below.
void clientRegisterListener();
void clientUnregisterListener();

// Sends the hello to the server (GameClient, after it told the server it is ready).
void clientSendHello();

// A welcome arrived. payload is the 52-byte event buffer.
void clientHandleWelcome(const void* payload);

// Forgets the server's handshake (GameClient::disconnect).
void clientReset();

// The handshake state; turns WAITING into VANILLA once the timeout has passed.
ClientHandshakeState clientState();

// The server's protocol version and capabilities from its welcome (0 when not CLIENT_OPENBF2).
unsigned int clientServerProtocolVersion();
unsigned int clientServerCapabilities();

// ---- Both ----

// Do the settings behind CAP_HANDLING count for a vehicle or a turret with this player at its controls? Null for
// nobody. No for an EA client on our server, and for our client on an EA server: see OpenBF2Hello.h.
bool movesAlike(world::IPlayer* player);

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_OPENBF2CHANNEL_H
