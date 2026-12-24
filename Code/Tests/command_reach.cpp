// [CHOSEN, not recovered] docs/commander.md: how far from his installations a commander still has what they give him, and how the server says it.
#include "../BF2/Game/Command/Reach.h"

#include <cstdio>

using namespace dice::hfe::command;

namespace {

int g_failures = 0;

void check(bool good, const char* what)
{
    if (!good)
    {
        ++g_failures;
        std::printf("FAILED: %s\n", what);
    }
}

void distances()
{
    ReachRule rule;
    check(!rule.isOn() && reachAt(rule, true, true, 5000.0f) == AtPost && reachAt(rule, true, false, -1.0f) == AtPost, "without a limit he has everything everywhere, as in the original game");
    rule.post = 120.0f;
    check(rule.touch() == 300.0f, "who says one distance has the other one with it");
    check(reachAt(rule, true, true, 0.0f) == AtPost && reachAt(rule, true, true, 120.0f) == AtPost, "beside his guns he is at his post");
    check(reachAt(rule, true, true, 121.0f) == InTouch && reachAt(rule, true, true, 300.0f) == InTouch, "further away he has a radio");
    check(reachAt(rule, true, true, 301.0f) == OnlyVoice, "and at last his voice alone");
    check(reachAt(rule, true, false, 10.0f) == InTouch, "dead, he has the radio of the page and no more");
    check(reachAt(rule, true, true, -1.0f) == OnlyVoice && reachAt(rule, true, false, -1.0f) == OnlyVoice, "nothing of his stands: only his voice");
    check(reachAt(rule, false, true, -1.0f) == AtPost, "a side that has never had an installation on this map has nothing to be near to");
    rule.link = 80.0f;
    check(rule.touch() == 120.0f && reachAt(rule, true, true, 121.0f) == OnlyVoice, "the second distance is never the shorter one");
}

void what()
{
    for (const int far : { AssetScan, AssetDrone, AssetArtillery })
        check(reaches(AtPost, far) && !reaches(InTouch, far) && !reaches(OnlyVoice, far), "the scan, the drone and the guns ask for the post itself");
    for (const int near : { AssetCrate, AssetVehicle })
        check(reaches(AtPost, near) && reaches(InTouch, near) && !reaches(OnlyVoice, near), "a crate and a vehicle come over the radio");
    check(waitTimes(AtPost) == 1.0f && waitTimes(InTouch) == 2.0f, "but he waits twice as long for the next one");
}

void patience()
{
    ReachWatch watch;
    check(watch.now(OnlyVoice, 100.0) == OnlyVoice && watch.left(100.0) == 0.0, "who takes the post far away has nothing yet");
    check(watch.now(AtPost, 101.0) == AtPost, "what he gains he has at once");
    check(watch.now(InTouch, 105.0) == AtPost && watch.left(105.0) == 6.0, "what he loses, after ten seconds");
    check(watch.now(AtPost, 108.0) == AtPost && watch.left(108.0) == 0.0, "back in time: nothing has happened");
    check(watch.now(InTouch, 117.0) == AtPost && watch.now(InTouch, 118.5) == InTouch && watch.left(118.5) == 0.0, "and then it is gone");
    check(watch.now(OnlyVoice, 120.0) == InTouch && watch.now(OnlyVoice, 129.0) == OnlyVoice, "step by step");
    check(watch.now(AtPost, 5.0) == AtPost, "a clock that begins again does not hold anything back");
    watch.clear();
    check(watch.now(InTouch, 6.0) == InTouch, "nobody inherits the time of whoever had the post before");
}

void message()
{
    State state;
    check(write(state).find("reach") == std::string::npos && write(state).find("cameras") == std::string::npos, "no limit: nothing is said");
    state.cameras = false;
    state.reach.level = InTouch;
    state.reach.post = 120;
    state.reach.link = 300;
    state.reach.seconds = 7;
    state.reach.stands = true;
    state.reach.x = -512;
    state.reach.z = 78;
    state.assist = -1;
    State back;
    check(read(write(state), back) && back.reach.level == InTouch && back.reach.post == 120 && back.reach.link == 300 && back.reach.seconds == 7 && back.reach.stands && back.reach.x == -512
              && back.reach.z == 78 && back.assist == -1 && !back.cameras && back.looks, "the page hears the same");
    state.looks = false;
    check(read(write(state), back) && !back.cameras && !back.looks, "a match without the cameras is told apart from a dish that is down");
    check(read("v 1\nreach 9 120 300 0 1 0 0\nreach 1 nonsense\n", back) && back.reach.post == 0 && back.reach.level == AtPost && back.cameras, "a line that makes no sense limits nobody");
}

} // anonymous namespace

int main()
{
    distances();
    what();
    patience();
    message();
    std::printf(g_failures ? "command_reach: %d check(s) failed\n" : "command_reach: all well\n", g_failures);
    return g_failures != 0;
}
