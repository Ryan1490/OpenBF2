// [CHOSEN, not recovered] What a modified client can put into a packet, with the real sources of PlayerActionManager and
// StringManager (docs/retail-fixes.md, "A packet holds no more actions than the server has room for" and "A text is not shorter
// than its own header").
// cl /std:c++14 /permissive /EHsc client_packets.cpp && client_packets
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

#define GAME_COMMON_CLIENTCONNECTION_H
#define GAME_COMMON_GAMEEVENTMANAGER_H
#define GAME_GAMEEVENTS_STRINGBLOCKEVENT_H
#define GAME_IGAME_H
#define GAME_OBJECTS_IPLAYER_H
#define CORE_DEBUG_H
#define CORE_STRINGUTIL_H
#define CORE_EVENTMANAGER_H
#define SCENE_OBJECT_PLAYERMANAGER_H

#include "../BF2/Core/IBase.h"
#include "../BF2/Core/Ids.h"
#include "../BF2/Game/Common/ClientEventRefusal.h"

static int s_failures = 0;
static void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "  ok  " : "FAILED", what);
    if (!ok)
        ++s_failures;
}

namespace dice {
namespace hfe {

enum DebugType { DebugTypeError = 6, DEBUGTYPE_6 = 6 };
struct Debug
{
    Debug(DebugType, const char*, int, const char* = "") {}
    template <class T> Debug& operator<<(const T&) { return *this; }
};
inline std::string formatString(const char*, ...) { return std::string(); }

struct PacketStatus
{
    unsigned int m_streamManagerMask;
};

class EventNode
{
public:
    EventNode() : m_next(0) {}
    virtual ~EventNode() {}
    virtual void release() { delete this; }
    virtual int getType() const = 0;
    EventNode* m_next;
};
enum EventCategory { ECNetwork = 6 };
static int s_posts = 0;
static unsigned int s_length = 0;
class EventManager
{
public:
    void postEvent(EventCategory, EventNode* node, float);
};
static EventManager s_events;
EventManager* eventManager = &s_events;

enum TargetChannel { TargetChannelNone = 0 };
enum ChannelMessageType { ChannelMessageTypeNone = 0 };

class GameEvent {};
class StringBlockEvent : public GameEvent
{
public:
    enum { MAX_CHUNK_SIZE = 15 };
    explicit StringBlockEvent(int) {}
    StringBlockEvent(void*, unsigned char) {}
};
class GameEventManager
{
public:
    int getConnectionId() { return 7; }
    bool addEvent(GameEvent*) { return true; }
};

class ActionBuffer;
namespace world {
class IPlayer
{
public:
    explicit IPlayer(ActionBuffer* buffer) : m_buffer(buffer) {}
    ActionBuffer* getActionBuffer() { return m_buffer; }
    void setInterpolationTime(int) {}
    ActionBuffer* m_buffer;
};
} // namespace world

} // namespace hfe
} // namespace dice

#include "../BF2/IO/BitStream.cpp"
#include "../BF2/Game/Common/PlayerAction.cpp"
#include "../BF2/Game/GameLogic/ActionBuffer.cpp"
#include "../BF2/Game/Common/PlayerActionManager.cpp"
#include "../BF2/Game/Common/StringManager.cpp"

namespace dice {
namespace hfe {
void EventManager::postEvent(EventCategory, EventNode* node, float)
{
    ++s_posts;
    s_length = static_cast<StringReceivedEvent*>(node)->m_messageLength;
    node->release();
}
} // namespace hfe
} // namespace dice

using namespace dice::hfe;

// Reads a packet of `count` actions into a manager with a guard behind it. True when the guard still stands.
static bool actions(unsigned int count, bool& taken, std::size_t& arrived)
{
    unsigned char bytes[1024];
    std::memset(bytes, 0, sizeof(bytes));
    io::BitStream out(bytes, sizeof(bytes));
    unsigned int present = 1, interpolation = 100, sign = 0, first = 1;
    out.writeBits(&present, 1);
    out.writeBits(&count, 4);
    out.writeBits(&interpolation, 9);
    out.writeBits(&sign, 1);
    out.writeBits(&first, 31);
    for (unsigned int i = 0; i < count; ++i)
    {
        PlayerAction action = PlayerAction();
        action.m_buttonMaskLow = 0x55555555u;
        action.writeToStream(&out);
    }
    io::BitStream in(bytes, sizeof(bytes));
    in.setReadMode();
    in.setBitSize(8 * sizeof(bytes));

    const std::size_t behind = 16 * sizeof(PlayerAction);
    unsigned char* const room = static_cast<unsigned char*>(::operator new(sizeof(PlayerActionManager) + behind));
    std::memset(room, 0xCD, sizeof(PlayerActionManager) + behind);
    PlayerActionManager* const manager = new (room) PlayerActionManager();
    ActionBuffer buffer;
    world::IPlayer player(&buffer);
    manager->setPlayer(&player);
    taken = manager->processReceivedPacket(&in);
    arrived = buffer.size();
    bool whole = true;
    for (std::size_t i = 0; i < behind; ++i)
        whole = whole && room[sizeof(PlayerActionManager) + i] == 0xCD;
    return whole;                                       // the memory is left: the manager counts its own references
}

// Announces a text of `size` bytes and sends them. True when the server posted it.
static bool text(unsigned int size, int type)
{
    GameEventManager events;
    StringManager manager(&events);
    unsigned char bytes[255];
    std::memset(bytes, 'a', sizeof(bytes));
    if (size >= sizeof(StringDataHeader))
    {
        StringDataHeader* const header = reinterpret_cast<StringDataHeader*>(bytes + size - sizeof(StringDataHeader));
        header->m_channel = 0;
        header->m_type = type;
    }
    else
        for (unsigned int i = 0; i + 4 <= size; i += 4)
            std::memcpy(bytes + i, &type, 4);
    s_posts = 0;
    manager.newStringDataBlock(size);
    manager.addStringDataChunk(bytes, static_cast<int>(size), false);
    return s_posts != 0;
}

int main()
{
    bool taken = false;
    std::size_t arrived = 0;
    check(actions(3, taken, arrived) && taken && arrived == 3, "the three actions of an unmodified client arrive");
    check(actions(6, taken, arrived) && taken && arrived == 6, "six actions, all that there is room for, arrive");
    const bool whole = actions(15, taken, arrived);
    check(whole, "fifteen actions do not write behind the manager");
    check(!taken && arrived == 0, "and the packet is refused");

    check(text(12 + 5, 2) && s_length == 5, "a text of five bytes is posted");
    check(text(12, 2) && s_length == 0, "so is an empty one");
    check(!text(8, 2), "a text of eight bytes, less than its header, is not");
    check(!text(0, 2), "nor is one of none");
    check(!text(12 + 5, 1), "nor one of another type than chat");

    const float none = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
    check(isPlace(-2047.5f, 1024.0f, 300.0f), "a place on a map is a place");
    check(!isPlace(none, 0.0f) && !isPlace(0.0f, none) && !isPlace(0.0f, 0.0f, none), "not-a-number is none");
    check(!isPlace(endless, 0.0f) && !isPlace(0.0f, -endless), "nor is infinity");
    bool reported = false;
    check(speaksForHimself(reported, "test", 7, 7) && !reported, "a player speaks for himself");
    check(!speaksForHimself(reported, "test", 7, 8) && reported, "not for another");

    std::printf(s_failures ? "client_packets: %d failed\n" : "client_packets OK\n", s_failures);
    return s_failures ? 1 : 0;
}
