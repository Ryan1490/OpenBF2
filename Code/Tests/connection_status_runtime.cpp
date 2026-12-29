// [TEMP] [CHOSEN, not recovered] Content-free observers for packet-status accounting.
// Calls the production connection with real managers, player storage and input queues.
#include "Core/EventManager.h"
#include "Core/SettingsRepostitory.h"
#include "Core/System.h"
#include "Game/Common/ClientConnection.h"
#include "Game/Common/GhostManager.h"
#include "Game/GameLogic/ActionBuffer.h"
#include "Game/GameLogic/Player.h"
#include "IO/Network/NetworkManager.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace dice::hfe;

namespace {
void require(bool condition, const char* name)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL %s\n", name);
        std::exit(1);
    }
}

struct Clock : System
{
    double now = 10.0;
    int reads = 0;
    double getExactTime() override { ++reads; return now; }
};

struct Participant : Player
{
    // The unassigned id suppresses camera allocation in the real player constructor.
    Participant() : Player(-1, nullptr) {}
    bool remote = false;
    mutable int remoteReads = 0;
    int queueReads = 0;
    int pingWrites = 0;
    unsigned int lastPing = 0;
    bool getIsRemote() const override { ++remoteReads; return remote; }
    ActionBuffer* getActionBuffer() override { ++queueReads; return Player::getActionBuffer(); }
    void setPing(unsigned int value) override { ++pingWrites; lastPing = value; }
};

bool finishWindow(ClientConnection& c)
{
    // Reject all samples from smoothing so the latency branch can be tested independently.
    for (float& sample : c.m_pingSamples) sample = 2.0f;
    c.m_curPingIndex = 31;
    c.m_lastPingMs = 2000;
    c.m_packetStatuses.push_back(PacketStatus{});
    bool delivered = true;
    return c.handlePacketStatusNotification(delivered);
}
}

int main()
{
    Clock clock;
    g_system = &clock;
    SettingsRepostitory repository;
    settings = &repository;
    EventManager events;
    eventManager = &events;
    {
        io::NetworkManager network;
        io::networkManager = &network;
        Participant participant;
        {
            // BF2.exe 0x00973504 starts at 1 and is only read.
            require(ClientConnection::m_useAutoPingAdjust, "automatic adjustment starts enabled");
            ClientConnection c(CONNECTIONDEMOMODE_0);
            c.m_player = &participant;
            c.m_pingValue = 0.1;
            c.m_packetStatuses.clear();
            c.m_lastUpdateTime = 10.0;
            c.m_nbProcessedPackets = 7;
            network.setInterpolationTime(901);
            network.setExtrapolationTime(902);
            ClientConnection::m_useAutoPingAdjust = false;
            const int initialReads = clock.reads;

            // Rising samples below 1.5 s count as much as falling ones; 1.5 s and more never do.
            c.m_pingValue = 0.0;
            for (int i = 0; i < 32; ++i)
                c.m_pingSamples[i] = i < 16 ? 0.1f : i < 24 ? 0.3f : 1.5f;
            c.m_curPingIndex = 31;
            c.m_lastPingMs = 1500;
            c.m_packetStatuses.push_back(PacketStatus{});
            bool smoothed = true;
            require(c.handlePacketStatusNotification(smoothed), "mixed window succeeds");
            // (16 * 0.1 + 8 * 0.3) / 24, halved with the previous 0.
            require(c.m_pingValue > 0.08333 && c.m_pingValue < 0.08334, "every sample below 1.5 s is averaged");
            c.m_pingValue = 0.1;
            c.m_dword114 = 0;
            c.m_float168 = 0.0f;
            c.m_dword16C = 0;

            // Disabled adjustment still collects all eight local backlog samples.
            for (int i = 0; i < 8; ++i)
            {
                participant.Player::getActionBuffer()->m_entries.resize(i < 4 ? 1 : 2);
                require(finishWindow(c), "local window succeeds with adjustment disabled");
            }
            require(c.m_float168 == 12.0f && c.m_dword16C == 8, "disabled backlog accumulates");
            require(c.m_dword114 == 0 && c.m_packetStatuses.empty(), "eighth window resets and retires status");
            require(c.m_nbProcessedPackets == 7 && clock.reads == initialReads, "disabled clock and packet count untouched");
            require(network.getInterpolationTime() == 901 && network.getExtrapolationTime() == 902,
                    "disabled limits untouched");

            ClientConnection::m_useAutoPingAdjust = true;
            c.m_dword114 = 7;
            c.m_nbProcessedPackets = 8;
            c.m_lastUpdateTime = 10.0;
            clock.now = 10.25;
            participant.Player::getActionBuffer()->m_entries.resize(3);
            require(finishWindow(c), "enabled local adjustment succeeds");
            // 0.25 s / 8 packets => 31 ms; (12 + 3) / 9 samples at 30 Hz => 55 ms.
            require(network.getInterpolationTime() == 86 && network.getExtrapolationTime() == 86,
                    "both limits receive separately truncated packet and queue durations");
            require(c.m_lastUpdateTime == 10.25 && c.m_nbProcessedPackets == 0 &&
                    c.m_float168 == 0.0f && c.m_dword16C == 0 && c.m_dword114 == 0,
                    "successful adjustment resets accounting");
            require(clock.reads == initialReads + 1 && participant.pingWrites == 0,
                    "one clock read and no local ping publication");

            participant.remote = true;
            participant.remoteReads = 0;
            const int queueReads = participant.queueReads;
            c.m_dword114 = 7;
            require(finishWindow(c), "remote window succeeds");
            require(participant.remoteReads == 3 && participant.queueReads == queueReads,
                    "remote checks retain their separate dispatches and skip queue access");
            require(participant.pingWrites == 1 && participant.lastPing == 100,
                    "remote ping still published");
            require(clock.reads == initialReads + 1 && c.m_dword114 == 0,
                    "remote window resets without reading clock");

            participant.remote = false;
            c.m_dword114 = 7;
            c.m_nbProcessedPackets = 1;
            c.m_lastUpdateTime = 0.0;
            participant.Player::getActionBuffer()->m_entries.clear();
            clock.now = 2147483.75;
            c.m_lastPacketTime = clock.now;          // no pause in it
            require(finishWindow(c), "unsigned packet duration above signed int range succeeds");
            require(network.getInterpolationTime() == static_cast<int>(2147483750u) &&
                    network.getExtrapolationTime() == static_cast<int>(2147483750u),
                    "duration conversion and both stores retain all 32 bits");
            network.setInterpolationTime(86);
            network.setExtrapolationTime(86);

            // A map that loads for a minute is no part of the time between packets.
            c.m_dword114 = 7;
            c.m_nbProcessedPackets = 10;
            c.m_lastPacketTime = 100.0;
            c.m_lastUpdateTime = 99.5;
            clock.now = 160.0;
            require(finishWindow(c) && network.getInterpolationTime() == 50, "a pause is left out where the time is used");
            require(c.m_lastUpdateTime == 160.0 && c.m_lastPacketTime == 160.0, "and is not left out twice");
            network.setInterpolationTime(86);
            network.setExtrapolationTime(86);

            c.m_player = nullptr;
            c.m_dword114 = 7;
            require(finishWindow(c) && c.m_dword114 == 0, "absent player still resets eighth window");

            participant.remote = false;
            c.m_player = &participant;
            c.m_dword114 = 7;
            c.m_nbProcessedPackets = 4;
            c.m_pingValue = -0.1;
            c.m_lastUpdateTime = 10.25;
            c.m_lastPacketTime = 10.25;
            clock.now = 10.5;
            require(!finishWindow(c), "negative smoothed ping refuses adjustment");
            require(c.m_nbProcessedPackets == 0 && c.m_float168 == 0.0f && c.m_dword16C == 0 &&
                    c.m_lastUpdateTime == 10.5, "negative ping clears accounting before failure");
            require(c.m_dword114 == 8 && c.m_packetStatuses.size() == 1,
                    "negative ping preserves window counter and pending status");
            require(network.getInterpolationTime() == 86 && network.getExtrapolationTime() == 86,
                    "negative ping leaves latency limits untouched");
            c.m_packetStatuses.clear();

            c.m_pingValue = std::numeric_limits<double>::infinity();
            const int oldQueueReads = participant.queueReads;
            require(!finishWindow(c) && participant.queueReads == oldQueueReads,
                    "nonfinite ping returns before local queue sampling");
            c.m_packetStatuses.clear();
            c.m_curPingIndex = 31;
            c.m_packetStatuses.push_back(PacketStatus{});
            bool delivered = false;
            require(c.handlePacketStatusNotification(delivered) && c.m_curPingIndex == 31 &&
                    c.m_packetStatuses.empty(), "lost packet retires without sampling");
        }
        io::networkManager = nullptr;
    }
    eventManager = nullptr;
    settings = nullptr;
    g_system = nullptr;
    std::puts("PASS connection packet-status latency accounting");
    return 0;
}
