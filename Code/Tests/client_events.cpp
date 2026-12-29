// [CHOSEN, not recovered] The remote events that a server and a client take from each other, with the real source of PostRemoteEvent
// and an event manager of a few lines (docs/retail-fixes.md, "The server posts only the remote events that a client sends" and
// "A client posts only the remote events that a server sends").
// cl /std:c++14 /permissive /EHsc client_events.cpp && client_events
#include <cstdio>
#include <cstring>
#include <limits>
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

// Whether the event manager gets this event when a server has sent it.
static bool taken(int category, unsigned int id, float delay)
{
    s_posts = 0;
    PostRemoteEvent* const event = new PostRemoteEvent(static_cast<EventCategory>(category), id, false, 0, 0, delay);
    event->executeClient();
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

    // What bf2_w32ded.exe builds, and what a script may name: any of the first 25 and 79. Not those that the game posts to itself
    // only, nor the commander's requests.
    const unsigned int steps[] = {3, 4, 5, 6, 9, 10, 20}, requests[] = {17, 18, 21}, own[] = {5, 7, 38, 73, 79, 80, 81};
    for (int category = -1; category < 16; ++category)
        for (unsigned int id = 0; id < 200; ++id)
        {
            bool sent = (category == ECGameLogic && id <= 24) || (category == ECHud && id <= 83) || category == 7;
            for (unsigned int one : steps)
                sent = sent || (category == ECNetwork && id == one);
            for (unsigned int one : requests)
                sent = sent && !(category == ECGameLogic && id == one);
            for (unsigned int one : own)
                sent = sent && !(category == ECHud && id == one);
            check(taken(category, id, 0.0f) == sent, sent ? "a server's event is lost" : "not an event of a server", category, id);
            check(!taken(category, id, 1.0f), "a server delays none", category, id);
            check(!taken(category, id, std::numeric_limits<float>::quiet_NaN()), "a delay that is no number", category, id);
        }
    check(!taken(ECHud, 0x80000003u, 0.0f), "a large number", ECHud, 0x80000003u);

    // HUD 51, what a revived player hears: a text of 32 bytes, then its channel.
    char text[36];
    std::memset(text, 'a', sizeof(text));
    PostRemoteEvent* const revived = new PostRemoteEvent(ECHud, 51, false, text, sizeof(text), 0.0f);
    revived->executeClient();
    check(revived->m_payload[30] == 'a' && revived->m_payload[31] == 0 && revived->m_payload[32] == 'a', "the text ends in its field", ECHud, 51);
    revived->release();
    if (s_failed)
        std::printf("%d FAILED\n", s_failed);
    else
        std::printf("remote events: all checks passed\n");
    return s_failed ? 1 : 0;
}
