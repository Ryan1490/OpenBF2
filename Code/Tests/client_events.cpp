// [CHOSEN, not recovered] The remote events that a server takes from a client, with the real source of PostRemoteEvent and an
// event manager of a few lines (docs/retail-fixes.md, "The server posts only the remote events that a client sends").
// cl /std:c++14 /permissive /EHsc client_events.cpp && client_events
#include <cstdio>
#include <map>
#include <string>

#define GAME_OBJECTS_IPLAYER_H
#define SCENE_OBJECT_PLAYERMANAGER_H
#define CORE_EVENTMANAGER_H
#define CORE_DEBUG_H
#define IO_NETWORK_BITSTREAM_H

#include "../BF2/Core/IBase.h"
#include "../BF2/Game/IEventListener.h"

static int s_posts = 0, s_category = -1;
static unsigned int s_id = 0;

namespace dice {
namespace hfe {

namespace io {
class BitStream
{
public:
    void readBits(void*, unsigned int) {}
    void writeBits(const void*, unsigned int) {}
    void skipBits(unsigned int) {}
    bool hasError() { return false; }
    void clearError() {}
};
} // namespace io

namespace world {
class IPlayer
{
public:
    int getId() const { return 0; }
};
class PlayerManager
{
public:
    IPlayer* getLocalHumanPlayer() { return 0; }
};
PlayerManager* playerManager = new PlayerManager;
} // namespace world

class EventNode
{
public:
    EventNode() : m_next(0) {}
    virtual ~EventNode() {}
    virtual void release() { delete this; }
    virtual int  getType() const = 0;
    EventNode*   m_next;
};
class NotificationEventNode : public EventNode
{
public:
    NotificationEventNode() : m_id(0), m_data(0) {}
    virtual int  getType() const { return -1; }
    unsigned int m_id;
    void*        m_data;
};
class EventManager
{
public:
    void postEvent(EventCategory category, EventNode* node, float)
    {
        ++s_posts;
        s_category = category;
        s_id = static_cast<NotificationEventNode*>(node)->m_id;
    }
};
EventManager* eventManager = new EventManager;

enum { DEBUGTYPE_6 = 6 };
class Debug
{
public:
    Debug(int, const char*, int, const char* = "") {}
    template <class T> Debug& operator<<(const T&) { return *this; }
};

} // namespace hfe
} // namespace dice

#include "../BF2/Game/Common/GameEvent.cpp"

using namespace dice::hfe;

static int s_failed = 0;
static void check(bool good, const char* what, int category, unsigned int id)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s: category %d, event %u\n", what, category, id);
    }
}

// Whether the event manager gets this event when a client has sent it.
static bool posted(int category, unsigned int id, float delay)
{
    s_posts = 0;
    PostRemoteEvent* const event = new PostRemoteEvent(static_cast<EventCategory>(category), id, false, 0, 0, delay);
    event->executeServer(3);
    event->release();
    return s_posts == 1 && s_category == category && s_id == id;
}

int main()
{
    // What GameClient, ClientGameLogic, DistributedLightRenderer and HudQuestionManager send.
    const unsigned int network[] = {2, 4, 5, 6, 7, 8, 12, 14, 15, 16}, hud[] = {18, 19};
    for (int category = -1; category < 16; ++category)
        for (unsigned int id = 0; id < 200; ++id)
        {
            bool sent = false;
            for (unsigned int one : network)
                sent = sent || (category == ECNetwork && id == one);
            for (unsigned int one : hud)
                sent = sent || (category == ECHud && id == one);
            sent = sent || (category == 7 && id == 0);          // the hello of a client of ours, OpenBF2Channel.h
            check(posted(category, id, 0.0f) == sent, sent ? "a client's event is lost" : "an event of the server's own", category, id);
            check(!posted(category, id, 1.0f), "a client delays none", category, id);
        }
    check(!posted(ECNetwork, 0x80000004u, 0.0f), "a large number", ECNetwork, 0x80000004u);
    if (s_failed)
        std::printf("%d FAILED\n", s_failed);
    else
        std::printf("client events: all checks passed\n");
    return s_failed ? 1 : 0;
}
