// [CHOSEN, not recovered] docs/weather.md: the seven bits of ClientInfo that say that a client is one of ours, and whether it can show the
// weather. The block keeps its size and everything that the original game reads in it, and a client that says nothing is told apart.
#include "../BF2/Game/GameServer/ClientInfo.h"

#include "../BF2/Core/Debug.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace dice {
namespace hfe {
// BitStream speaks up only when it is used wrongly: that fails the test.
Debug::Debug(DebugType, const std::string&, int, const std::string&) { std::puts("FAILED: BitStream complains"); std::exit(1); }
Debug::~Debug() {}
} // namespace hfe
} // namespace dice

using dice::hfe::ClientInfo;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { ++s_failed; std::printf("FAILED line %d: %s\n", __LINE__, #what); } } while (0)

static std::vector<unsigned char> block(ClientInfo& info)
{
    const unsigned char* const bytes = info.getNetBuffer();
    return std::vector<unsigned char>(bytes, bytes + info.getNetBufferSize());
}

int main()
{
    int blocks = 0;
    for (int name = 0; name <= 70; ++name)
        for (int tag = 0; tag < 3; ++tag)
            for (int voip = 0; voip < 2; ++voip)
            {
                ClientInfo original, ours, plain;
                for (ClientInfo* const one : { &original, &ours, &plain })
                {
                    one->m_playerName = std::string(name, 'N');
                    one->m_clanTag = std::string(tag * 3, 'T');
                    one->m_playerNameHash = 0x89ABCDEFu + name;
                    one->m_profileId = tag == 1 ? -12345 : 500000 + name;
                    one->m_usesVoip = voip != 0;
                    one->setGameSpyAuth("ab+/=c");
                }
                ours.m_ofOurs = ours.m_seesWeather = true;
                plain.m_ofOurs = true;
                const std::vector<unsigned char> was = block(original), now = block(ours), without = block(plain);
                ++blocks;
                CHECK(without.size() == was.size() && std::equal(was.begin(), was.end() - 1, without.begin()) && (without.back() & 1) == voip);
                ClientInfo unseeing;
                unseeing.m_seesWeather = true;
                unseeing.setFromDataBlock(&without[0], static_cast<unsigned int>(without.size()));
                CHECK(unseeing.m_ofOurs && !unseeing.m_seesWeather && unseeing.m_usesVoip == (voip != 0));
                CHECK(was.size() == now.size() && !was.empty());
                for (size_t i = 0; i + 1 < was.size(); ++i)
                    CHECK(was[i] == now[i]);
                CHECK((was.back() & 0xFE) == 0 && (was.back() & 1) == (now.back() & 1) && (was.back() & 1) == voip);

                ClientInfo stranger, friendly;
                friendly.m_seesWeather = false;
                stranger.m_ofOurs = stranger.m_seesWeather = true;
                stranger.setFromDataBlock(&was[0], static_cast<unsigned int>(was.size()));
                friendly.setFromDataBlock(&now[0], static_cast<unsigned int>(now.size()));
                CHECK(!stranger.m_seesWeather && friendly.m_seesWeather && !stranger.m_ofOurs && friendly.m_ofOurs);
                CHECK(friendly.m_playerName == stranger.m_playerName && friendly.m_clanTag == stranger.m_clanTag
                      && friendly.m_playerNameHash == stranger.m_playerNameHash && friendly.m_profileId == stranger.m_profileId
                      && friendly.m_gameSpyAuthString == stranger.m_gameSpyAuthString && friendly.m_usesVoip == stranger.m_usesVoip);
                CHECK(friendly.m_profileId == (tag == 1 ? -12345 : 500000 + name));

                // A block cut short says nothing.
                ClientInfo cut;
                cut.m_ofOurs = cut.m_seesWeather = true;
                std::vector<unsigned char> part(now.begin(), now.end() - 1);
                part.reserve(now.size() + 16);
                cut.setFromDataBlock(&part[0], static_cast<unsigned int>(part.size()));
                CHECK(!cut.m_seesWeather && !cut.m_ofOurs);
            }
    std::printf(s_failed ? "%d FAILED\n" : "weather on the wire: all passed, ", s_failed);
    std::printf("%d blocks\n", blocks);
    return s_failed ? 1 : 0;
}
