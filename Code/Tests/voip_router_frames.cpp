// [CHOSEN, not recovered] docs/retail-fixes.md, "A voice frame names no more channels than it holds": the router of the voice server with frames that a
// client may send, whole ones and some that lie about themselves. No socket, no engine.
#include "../BF2/VoipServer/VoipRouter.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace VOIP;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

class Router : public CVoipRouterInstance
{
public:
    std::vector<std::string> waiting, sent;

    VRESULT Send(bool, const ClientData*, const ClientData*, char* data, int length) override
    {
        sent.push_back(std::string(data, length));
        return VRESULT_SUCCESS;
    }
    VRESULT Receive(unsigned& connection, unsigned short& client, char* buffer, int size, int& length) override
    {
        length = 0;
        if (waiting.empty())
            return VRESULT_SUCCESS;
        length = static_cast<int>(waiting[0].size());
        check(length <= size, "the test's own frame");
        std::memcpy(buffer, waiting[0].data(), waiting[0].size());
        waiting.erase(waiting.begin());
        connection = 0x0100007fu;
        client = 5000;
        return VRESULT_SUCCESS;
    }
    bool runs() const { return m_running; }
};

void add(Router& router, unsigned short session, unsigned short player, unsigned short port, unsigned char channel)
{
    ClientData data;
    data.m_sessionId = session;
    data.m_connectionId = 0x0100007fu;
    data.m_clientId = port;
    data.m_playerId = player;
    data.m_channel = channel;
    data.m_outgoingSets.push_back(ChannelArray(1, 1));
    data.m_outgoingSets.push_back(ChannelArray(1, 2));
    data.m_singleChannel = 0;
    data.m_multi = 0;
    check(router.SetClientData(data) == VRESULT_SUCCESS, "a client");
}

// What is said, the sets it is for, how many the frame says there are, the speaker's session and the kind of frame.
std::string frame(const std::string& said, const std::string& sets, int count)
{
    std::string all = said + sets;
    all += static_cast<char>(count);
    all += '\x07';
    all += '\0';
    all += '\x03';
    return all;
}

} // namespace

int main()
{
    Router router;
    router.Start();
    add(router, 7, 0x0100, 5000, 9);            // who speaks; the low byte of his number is 0
    add(router, 8, 2, 5001, 1);
    add(router, 9, 3, 5002, 2);

    router.waiting.push_back(frame("abc", std::string("\1\0", 2), 2));
    router.Update();
    check(router.sent.size() == 2 && router.sent[0] == std::string("abc\0\1", 5) && router.sent[1] == router.sent[0],
          "a frame for two sets reaches both, with the number of who speaks");

    // More sets than there are bytes.
    for (int more = 1; more < 256 && !s_failed; ++more)
    {
        router.sent.clear();
        router.waiting.push_back(frame("", "", more));
        router.waiting.push_back(frame("", std::string("\1\0", 2), more > 2 ? more : 255));
        router.Update();
        check(router.runs(), "a frame that names more sets than it holds stops the server");
        if (!s_failed)
            router.Update();
        check(router.sent.empty() && router.waiting.empty(), "a frame that names more sets than it holds is for nobody");
    }
    router.waiting.push_back(frame("abc", std::string("\1\0", 2), 2));
    router.Update();
    check(router.sent.size() == 2, "it goes on afterwards");

    if (s_failed)
        std::printf("%d FAILED\n", s_failed);
    else
        std::printf("voice frames: all checks passed\n");
    return s_failed ? 1 : 0;
}
