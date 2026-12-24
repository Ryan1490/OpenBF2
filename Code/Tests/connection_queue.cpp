// [CHOSEN, not recovered] What a datagram may claim about its own length, with the real sources of SWConnection and its queue
// (docs/retail-fixes.md, "A packet is read no further than it came").
// cl /std:c++14 /permissive /EHsc connection_queue.cpp && connection_queue
#define CORE_DEBUG_H
#define CORE_STRINGUTIL_H
#define IO_NETWORK_PROTOCOLLAYER_NETSERVER_H
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
enum DebugType { DebugTypeError = 6, DEBUGTYPE_6 = 6 };
struct Debug
{
    Debug(DebugType, const char*, int, const std::string& = std::string()) {}
    template <class T> Debug& operator<<(const T&) { return *this; }
};
inline std::string formatString(const char*, ...) { return std::string(); }
namespace io {
class BitStream;
bool writeBasicHeader(BitStream*, unsigned char, unsigned int) { return true; }
bool writeExtendedHeader(BitStream*, unsigned int, unsigned int, unsigned int) { return true; }
} // namespace io
} // namespace hfe
} // namespace dice

#include "../BF2/IO/BitStream.cpp"
#include "../BF2/IO/Network/ProtocolLayer/PacketQueue.cpp"
#include "../BF2/IO/Network/ProtocolLayer/PacketBuffer.cpp"
#include "../BF2/IO/Network/ProtocolLayer/SWConnection.cpp"

using namespace dice::hfe::io;

static int s_failures = 0;
static void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "  ok  " : "FAILED", what);
    if (!ok)
        ++s_failures;
}

// Seven bytes of header, the length as the sender states it, then what he really sent. Returns the event, 0 for a packet.
static const unsigned int kHeader = 7;
static int receive(SWConnection& c, unsigned int stated, const char* sent, unsigned int cut, std::string& got)
{
    unsigned char bytes[1472] = {};
    bytes[kHeader] = static_cast<unsigned char>(stated);
    bytes[kHeader + 1] = static_cast<unsigned char>(stated >> 8);
    const unsigned int n = static_cast<unsigned int>(std::strlen(sent));
    std::memcpy(bytes + kHeader + 2, sent, n);
    Packet p = {};
    p.size = cut ? cut : kHeader + 2 + n;
    p.currBytePositionBitStream = kHeader;
    p.pvoid14 = bytes;
    c.addPacketToRecvQueue(p);
    unsigned char* data = 0;
    unsigned int length = 0;
    const int event = c.getPacketPtrFromRecvQueue(&data, &length);
    got = event == 0 && data ? std::string(reinterpret_cast<char*>(data), length < 4096 ? length : 4096) : std::string();
    if (event == 0 && length > n)
        std::printf("         %u bytes handed on, %u came\n", length, n);
    return event;
}

int main()
{
    SWConnection c;
    std::string got;
    check(receive(c, 4, "four", 0, got) == 0 && got == "four", "an honest packet comes whole");
    check(receive(c, 3, "four", 0, got) == 0 && got == "fou", "one that states less than it holds is read as far as it states");
    check(receive(c, 0xFFFF, "four", 0, got) != 0 || got == "four", "one that states 65535 bytes is read as far as it came");

    // The slots of the queue are used again: fill each of them with a text first.
    for (int i = 0; i < 256; ++i)
        receive(c, 6, "former", 0, got);
    check(receive(c, 6, "", kHeader, got) != 0, "one that ends before its length does not bring back what the slot held");
    for (int i = 0; i < 256; ++i)
        receive(c, 6, "former", 0, got);
    check(receive(c, 6, "", kHeader + 1, got) != 0, "nor one that ends inside its length");

    // A disconnect whose reason a client chose as 0 is stored as a packet without bytes.
    Packet empty = {};
    c.addPacketToRecvQueue(empty);
    unsigned char* data = 0;
    unsigned int length = 0;
    check(c.getPacketPtrFromRecvQueue(&data, &length) != 0, "a packet without bytes is no packet");
    check(c.getPacketPtrFromRecvQueue(&data, &length) == 8, "the queue is empty afterwards");

    std::printf(s_failures ? "%d failure(s)\n" : "all good\n", s_failures);
    return s_failures != 0;
}
