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

static Pose atWall(float angle, bool right)
{
    Pose pose;
    pose.wall = true;
    pose.right = right;
    pose.angle = angle;
    pose.metres = 0.44f;
    pose.holds = true;
    return pose;
}

static void shows()
{
    Shown one;
    CHECK(one.none());
    float before = 0.0f, most = 0.0f;
    for (int i = 0; i < 36; ++i)
    {
        one.go(atWall(1.0f, true), false, 1.0f / 60.0f);
        CHECK(one.wall.at >= before - 0.0001f);
        before = one.wall.at;
    }
    CHECK(one.wall.at > 0.95f && one.right && std::fabs(one.angle - 1.0f) < 0.01f && std::fabs(one.metres - 0.44f) < 0.001f);
    CHECK(std::fabs(one.back() - (0.44f - kClipWall)) < 0.001f);
    // To its other side: away from it first, never through it.
    bool turned = false;
    for (int i = 0; i < 120; ++i)
    {
        const bool was = one.right;
        one.go(atWall(1.0f, false), false, 1.0f / 60.0f);
        if (was && !one.right)
        {
            turned = true;
            CHECK(one.wall.at < 0.1f);
        }
    }
    CHECK(turned && one.wall.at > 0.95f);
    // Another one round the corner as well, and across the seam of the circle none at all.
    one.go(atWall(3.1f, false), false, 0.02f);
    CHECK(one.wall.at < 0.99f);
    Shown seam;
    for (int i = 0; i < 60; ++i)
        seam.go(atWall(3.13f, true), false, 1.0f / 60.0f);
    for (int i = 0; i < 60; ++i)
    {
        seam.go(atWall(-3.13f, true), false, 1.0f / 60.0f);
        CHECK(seam.wall.at > 0.9f);
    }
    // Out of it, and down on a knee at it.
    for (int i = 0; i < 90; ++i)
    {
        Pose out;
        out.lean = 1.0f;
        one.go(out, false, 1.0f / 60.0f);
        most = one.lean.at > most ? one.lean.at : most;
    }
    CHECK(one.wall.at < 0.02f && one.lean.at > 0.97f && most < 1.001f && !one.none());
    for (int i = 0; i < 120; ++i)
        one.go(Pose(), false, 1.0f / 60.0f);
    CHECK(one.none());
    // His gun: up at the wall and on his way to its edge, level once he leans; and half up while he has a new magazine in his hand.
    Shown gun;
    Pose way;
    way.holds = true;
    for (int i = 0; i < 60; ++i)
        gun.go(atWall(1.0f, true), false, 1.0f / 60.0f);
    CHECK(gun.arms.at > 0.97f);
    for (int i = 0; i < 40; ++i)
        gun.go(way, false, 1.0f / 60.0f);
    CHECK(gun.arms.at > 0.97f && gun.wall.at < 0.02f && !gun.none());
    way.holds = false;
    way.lean = -1.0f;
    for (int i = 0; i < 24; ++i)
        gun.go(way, false, 1.0f / 60.0f);
    CHECK(gun.arms.at < 0.06f);
    Pose loads = atWall(1.0f, true);
    loads.holds = false;
    for (int i = 0; i < 90; ++i)
        gun.go(loads, false, 1.0f / 60.0f);
    CHECK(std::fabs(gun.arms.at - 0.42f) < 0.01f && gun.wall.at > 0.97f);
    for (int i = 0; i < 120; ++i)
        gun.go(Pose(), false, 1.0f / 60.0f);
    CHECK(gun.none());
    Shown knees;
    for (int i = 0; i < 90; ++i)
        knees.go(atWall(0.0f, true), i > 40, 1.0f / 60.0f);
    CHECK(knees.knees.at > 0.95f && knees.wall.at > 0.95f);
    // However far off, his body goes no further than it can.
    Pose far = atWall(0.0f, true);
    far.metres = 2.0f;
    Shown reach;
    reach.go(far, false, 1.0f);
    CHECK(std::fabs(reach.back() - kPullsBack) < 0.001f);
    far.metres = 0.1f;
    Shown close;
    close.go(far, false, 1.0f);
    CHECK(std::fabs(close.back() + 0.12f) < 0.001f);
}

// openbf2_animations.zip is not beside the program: he leans as he does, and nothing asks for a clip, on his way to the edge either.
static void withoutThem()
{
    Shown one;
    Pose way;
    way.holds = true;
    Pose out;
    out.lean = -1.0f;
    const Pose does[] = {atWall(1.0f, true), way, out, way, atWall(-2.0f, false), Pose()};
    for (int i = 0; i < 6; ++i)
        for (int k = 0; k < 60; ++k)
        {
            one.go(withoutClips(does[i]), (k & 32) != 0, 1.0f / 60.0f);
            CHECK(one.wall.at == 0.0f && one.arms.at == 0.0f);
            CHECK(i != 2 || k < 50 || one.lean.at < -0.97f);
        }
    CHECK(one.none());
}

static void travels()
{
    for (int i = -314; i <= 314; i += 3)
        for (int k = 0; k < 8; ++k)
        {
            Pose pose;
            pose.wall = (k & 1) != 0;
            pose.right = (k & 2) != 0;
            pose.holds = (k & 4) != 0;
            pose.angle = i * 0.01f;
            pose.metres = 0.2f + (i + 314) * 0.002f;
            pose.lean = i / 314.0f;
            const Told sent = told(7, pose);
            const Pose got = poseFrom(sent);
            CHECK(got.wall == pose.wall && got.right == pose.right && got.holds == pose.holds);
            CHECK(std::fabs(wrappedAngle(got.angle - pose.angle)) < 0.0125f && std::fabs(got.metres - pose.metres) < 0.0051f && std::fabs(got.lean - pose.lean) < 0.0051f);
            CHECK(told(7, got).same(sent));                 // what comes out goes in again
        }
    Pose wild;
    wild.lean = 9.0f;
    wild.metres = 90.0f;
    wild.angle = 40.0f;
    CHECK(poseFrom(told(3, wild)).lean == 1.0f && poseFrom(told(3, wild)).metres <= 2.55f);
    // Without a wall it does not matter where one was.
    Pose none, other;
    other.angle = 2.0f;
    other.metres = 1.0f;
    CHECK(told(1, none).same(told(1, other)) && !told(1, none).same(told(1, atWall(0.0f, false))));

    std::vector<Told> all;
    for (int i = 0; i < 25; ++i)
    {
        Told one = told(200 + i, atWall(i * 0.2f, (i & 1) != 0));
        one.lean = static_cast<signed char>(i - 15);
        all.push_back(one);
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
        CHECK(got[i].player == all[i].player && got[i].same(all[i]));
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
    shows();
    withoutThem();
    travels();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
