// docs/bot-soldiers.md, "The pose": the spring that takes a soldier into it, and what goes over the wire.
// Build: see the head of bot_brain_rules.cpp.

#include <cstdio>

#include "../BF2/Game/Objects/Game/CoverPoseRules.h"

using namespace dice::hfe::coverpose;

static int checks = 0, failures = 0;
#define CHECK(what) do { ++checks; if (!(what)) { ++failures; std::printf("FAILED %d: %s\n", __LINE__, #what); } } while (0)

static void eases()
{
    Eased one;
    float most = 0.0f, last = 0.0f;
    bool back = false;
    for (int i = 0; i < 60; ++i)
    {
        one.go(1.0f, 1.0f / 60.0f, 11.0f);
        most = one.at > most ? one.at : most;
        back = back || one.at < last - 0.0001f;
        last = one.at;
    }
    CHECK(one.at > 0.97f && most <= 1.001f && !back);       // there within a second, without a swing
    for (int i = 0; i < 120; ++i)
        one.go(0.0f, 1.0f / 60.0f, 11.0f);
    CHECK(one.rests(0.0f) && !one.rests(1.0f));
    // A slow machine sees the same, however long a frame takes.
    Eased slow, quick;
    for (int i = 0; i < 5; ++i)
        slow.go(1.0f, 0.1f, 8.0f);
    for (int i = 0; i < 100; ++i)
        quick.go(1.0f, 0.005f, 8.0f);
    CHECK(std::fabs(slow.at - quick.at) < 0.05f);
    slow.go(1.0f, 1.0f, 11.0f);
    CHECK(slow.at > 0.9f && slow.at < 1.01f);
}

static void travels()
{
    CHECK(packed(0.0f) == 0 && packed(1.0f) == 100 && packed(-1.0f) == -100 && packed(7.0f) == 100 && packed(-7.0f) == -100);
    for (int i = -100; i <= 100; ++i)
        CHECK(packed(unpacked(static_cast<signed char>(i))) == i);
    CHECK(unpacked(127) == 1.0f && unpacked(-128) == -1.0f);

    std::vector<Told> all;
    for (int i = 0; i < 30; ++i)
    {
        const Told told = {static_cast<unsigned char>(200 + i), static_cast<signed char>(i - 15), static_cast<signed char>(-i), 7};
        all.push_back(told);
    }
    std::vector<Told> got;
    int messages = 0;
    for (std::size_t from = 0; from < all.size(); from += kPosesAtOnce, ++messages)
    {
        unsigned char wire[52] = {0};
        const unsigned int size = writePoses(all, from, wire);
        CHECK(size <= sizeof(wire));
        CHECK(readPoses(wire, got));
    }
    CHECK(messages == 3 && got.size() == all.size());
    for (std::size_t i = 0; i < got.size(); ++i)
        CHECK(got[i].player == all[i].player && got[i].lean == all[i].lean && got[i].gun == all[i].gun && got[i].hips == all[i].hips);
    // What another version sends, or what is no message of ours, is left alone.
    unsigned char wire[52] = {0};
    writePoses(all, 0, wire);
    got.clear();
    wire[0] = kPoseVersion + 1;
    CHECK(!readPoses(wire, got) && got.empty());
    wire[0] = kPoseVersion;
    wire[1] = 200;
    CHECK(!readPoses(wire, got) && got.empty());
}

int main()
{
    eases();
    travels();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
