// docs/bot-soldiers.md, "The pose": the bones of a soldier at a wall, on a man made of round numbers.
// Build: see the head of bot_brain_rules.cpp.

#include <cstdio>
#include <cstdlib>

#include "../BF2/Game/Objects/Game/CoverRig.h"

using namespace dice::hfe::coverpose::rig;

static int checks = 0, failures = 0;
#define CHECK(what) do { ++checks; if (!(what)) { if (++failures < 12) std::printf("FAILED %d: %s\n", __LINE__, #what); } } while (0)

static float some(float from, float to) { return from + (to - from) * static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); }
static V3 v(float x, float y, float z) { const V3 r = {x, y, z}; return r; }
static float apart(const V3& a, const V3& b) { return length(a - b); }
static float turned(const M3& a, const M3& b)          // radians from one to the other
{
    const M3 d = within(a, b);
    return std::acos(held((d.x.x + d.y.y + d.z.z - 1.0f) * 0.5f, -1.0f, 1.0f));
}
static bool sound(const Body& body)
{
    for (int i = 0; i < kBones; ++i)
        if (!(std::fabs(dot(body.r[i].x, body.r[i].x) - 1.0f) < 0.002f && std::fabs(dot(body.r[i].x, body.r[i].y)) < 0.002f && length(body.p[i]) < 10.0f))
            return false;
    return true;
}
static float longestChange(const Body& a, const Body& b)       // of a bone
{
    float most = 0.0f;
    for (int i = 1; i < kBones; ++i)
        most = std::fmax(most, std::fabs(apart(a.p[i], a.p[parentOf(i)]) - apart(b.p[i], b.p[parentOf(i)])));
    return most;
}

// Arms along x with their hinge along z, legs along -y with theirs along -x, as those of the game have it.
static Body standing(float low, float yaw, const V3& gun)
{
    Body body;
    for (int i = 0; i < kBones; ++i)
        body.r[i] = kStraight;
    body.r[Chest] = kChestUpright;
    body.p[Hips] = v(0.0f, low, 0.0f);
    for (int i = 1; i < kBones; ++i)
    {
        const int parent = parentOf(i);
        V3 at = v(0.0f, 0.03f, 0.0f);
        if (i <= RightFoot + 1)
        {
            const float side = i < RightThigh ? -1.0f : 1.0f;
            const int k = (i - 1) % 5;
            at = k == 0 ? v(0.1f * side, -0.05f, 0.0f) : k == 1 ? v(0.0f, -0.38f, 0.01f) : k == 2 ? v(0.0f, -0.07f, 0.0f) : k == 3 ? v(0.0f, -0.39f, -0.01f) : v(0.0f, -0.1f, 0.1f);
        }
        else if (i <= Chest)
            at = v(0.0f, 0.13f, 0.0f);
        else if (i == LeftCollar || i == RightCollar)
            at = v(i == LeftCollar ? -0.07f : 0.07f, 0.03f, 0.0f);
        else if ((i > LeftCollar && i <= LeftHand) || (i > RightCollar && i <= RightHand))
        {
            const bool left = i < RightCollar;
            const int k = i - (left ? LeftCollar : RightCollar);
            const float l = k == 1 ? 0.09f : k == 2 ? 0.21f : k == 3 ? 0.06f : left ? (k == 6 ? 0.0f : 0.11f) : 0.22f;
            at = v(left ? -l : l, 0.0f, 0.0f);
        }
        body.p[i] = body.p[parent] + out(body.r[parent], at);
    }
    turn(body, Hips, about(kUp, yaw));
    // Hands on what he holds, whichever way they come to it.
    const M3 barrel = about(kUp, 0.0f);
    Grip grip = {about(kUp, -1.3f), about(kUp, 1.2f), v(0.02f, -0.05f, -0.2f), v(-0.03f, 0.0f, 0.1f)};
    const V3 poles[2] = {v(-0.6f, -1.0f, 0.0f), v(0.6f, -1.0f, 0.0f)};
    hold(body, barrel, gun, grip, poles, 0.0f);
    return body;
}

static void turns()
{
    for (int i = 0; i < 400; ++i)
    {
        const M3 a = about(v(some(-1, 1), some(-1, 1), some(-1, 1)), some(-3.1f, 3.1f)), b = about(v(some(-1, 1), some(-1, 1), some(-1, 1)), some(-3.1f, 3.1f));
        CHECK(turned(matrixOf(quatOf(a)), a) < 0.002f);
        CHECK(turned(over(a, within(a, b)), b) < 0.002f && turned(over(a, back(a)), kStraight) < 0.002f);
        CHECK(turned(mix(a, b, 0.0f), a) < 0.001f && turned(mix(a, b, 1.0f), b) < 0.001f);
        const float all = turned(a, b);
        CHECK(std::fabs(turned(a, mix(a, b, 0.3f)) - 0.3f * all) < 0.004f);
        const V3 from = unit(v(some(-1, 1), some(-1, 1), some(-1, 1)), kUp), to = unit(v(some(-1, 1), some(-1, 1), some(-1, 1)), kUp);
        CHECK(apart(out(between(from, to), from), to) < 0.002f);
    }
    CHECK(apart(out(between(kUp, kUp * -1.0f), kUp), kUp * -1.0f) < 0.002f);
    CHECK(out(about(kUp, 0.5f), kAhead).x > 0.0f);         // to his right
    int last = 0;
    for (int bone = 0; bone < kBones; ++bone)
        for (int i = bone + 1; i < kBones; ++i)
        {
            int up = i;
            while (up > bone)
                up = parentOf(up);
            last += (up == bone) != (i <= lastUnder(bone));
        }
    CHECK(last == 0);
}

static void limbs()
{
    const Body body = standing(0.95f, 0.0f, v(0.05f, 1.25f, 0.4f));
    CHECK(sound(body));
    for (int i = 0; i < 600; ++i)
    {
        Body one = body;
        const bool leg = (i & 1) != 0;
        const int first = leg ? (i & 2 ? LeftThigh : RightThigh) : (i & 2 ? LeftArm : RightArm);
        const int end = leg ? first + 3 : i & 2 ? 19 : RightHand;
        const float most = leg ? 0.80f : 0.46f;
        V3 way = unit(v(some(-1, 1), some(-1, 0.3f), some(-0.3f, 1)), kAhead);
        const V3 to = one.p[first] + way * some(0.2f, most);
        const V3 pole = leg ? v(some(-0.4f, 0.4f), 0.2f, 1.0f) : v(some(-1, 1), -1.0f, some(-0.5f, 0.2f));
        reach(one, first, end, to, pole, leg ? kKneeAxis : kElbowAxis);
        CHECK(apart(one.p[end], to) < 0.004f);
        CHECK(longestChange(body, one) < 0.0005f && sound(one));
        V3 aside = pole - way * dot(pole, way);
        if (length(aside) > 0.3f && apart(one.p[first], to) < most * 0.95f)
            CHECK(dot(bulge(one, first, end), aside) > 0.0f);           // the knee where it is asked to be
    }
    // Further off than it is long: straight towards it.
    Body one = body;
    reach(one, RightArm, RightHand, one.p[RightArm] + v(0.0f, 0.0f, 3.0f), v(0.0f, -1.0f, 0.0f), kElbowAxis);
    CHECK(sound(one) && one.p[RightHand].z > one.p[RightArm].z + 0.45f && std::fabs(one.p[RightHand].y - one.p[RightArm].y) < 0.02f);
}

static void between()
{
    const Body stands = standing(0.93f, 0.6f, v(0.12f, 1.26f, 0.32f));
    Body back = standing(0.90f, 0.1f, v(0.03f, 1.20f, 0.27f));
    {
        // What he holds upright before his chest.
        const Grip grip = gripOf(back);
        const V3 poles[2] = {v(-0.7f, -0.6f, 0.1f), v(0.7f, -0.6f, 0.0f)};
        hold(back, about(kRight, -1.25f), v(0.02f, 1.16f, 0.25f), grip, poles, 0.0f);
    }
    place(back, -1.5f, v(0.1f, 0.0f, 0.0f));
    const Grip grip = gripOf(stands);
    Body last = stands;
    for (int i = 0; i <= 100; ++i)
    {
        Body now;
        blend(stands, back, i * 0.01f, i * 0.01f, now);
        CHECK(sound(now) && longestChange(stands, now) < 0.0005f);
        CHECK(now.p[LeftFoot].y > 0.0f && now.p[RightFoot].y > 0.0f);
        const Grip held_ = gripOf(now);
        CHECK(turned(held_.rightR, grip.rightR) < 0.01f && turned(held_.leftR, grip.leftR) < 0.01f);
        CHECK(apart(held_.rightP, grip.rightP) < 0.02f && apart(held_.leftP, grip.leftP) < 0.03f);
        if (i > 0)
            for (int bone = 0; bone < kBones; ++bone)
                CHECK(apart(now.p[bone], last.p[bone]) < 0.05f);         // no bone jumps
        last = now;
        if (i == 0)
            for (int bone = 0; bone < kBones; ++bone)
                CHECK(apart(now.p[bone], stands.p[bone]) < 0.012f);
        if (i == 100)
        {
            CHECK(apart(now.p[Hips], back.p[Hips]) < 0.001f && turned(now.r[Chest], back.r[Chest]) < 0.01f);
            CHECK(apart(now.p[LeftFoot], back.p[LeftFoot]) < 0.004f && apart(now.p[RightFoot], back.p[RightFoot]) < 0.004f);
            CHECK(turned(now.gunR, back.gunR) < 0.01f && apart(now.gunP, back.gunP) < 0.004f);
        }
    }
    // With his hands left to themselves they stay as they were on his chest.
    Body busy;
    blend(stands, back, 1.0f, 0.0f, busy);
    const V3 had = in(stands.r[Chest], stands.p[LeftHand] - stands.p[Chest]), has = in(busy.r[Chest], busy.p[LeftHand] - busy.p[Chest]);
    CHECK(apart(had, has) < 0.001f);
}

static void leans()
{
    const Body stands = standing(0.90f, 0.5f, v(0.12f, 1.26f, 0.32f));
    for (int side = -1; side <= 1; side += 2)
    {
        Body out_ = stands;
        lean(out_, static_cast<float>(side));
        CHECK(sound(out_) && longestChange(stands, out_) < 0.0005f);
        const float head = (out_.p[Head].x - stands.p[Head].x) * side;
        CHECK(head > 0.2f && head < 0.45f && out_.p[Head].y < stands.p[Head].y);
        const int inner = side > 0 ? LeftFoot : RightFoot, outer = side > 0 ? RightFoot : LeftFoot;
        CHECK(apart(out_.p[inner], stands.p[inner]) < 0.005f && turned(out_.r[inner], stands.r[inner]) < 0.01f);
        CHECK(apart(out_.p[outer], stands.p[outer]) < 0.12f && std::fabs(out_.p[outer].y - stands.p[outer].y) < 0.005f);
        CHECK(dot(out_.gunR.z, stands.gunR.z) > 0.999f);                 // it points where it did
        const Grip a = gripOf(stands), b = gripOf(out_);
        CHECK(apart(a.leftP, b.leftP) < 0.001f && apart(a.rightP, b.rightP) < 0.001f);
        const V3 chest = out_.p[Chest] + out(out_.r[Chest], in(stands.r[Chest], stands.gunP - stands.p[Chest]));
        CHECK(std::fabs(out_.gunP.x - chest.x + (side < 0 ? kGunAcross : 0.0f)) < 0.001f);      // to his left it comes before his face
        Body half = stands;
        lean(half, 0.5f * side);
        CHECK((half.p[Head].x - stands.p[Head].x) * side > 0.08f && (half.p[Head].x - stands.p[Head].x) * side < head);
    }
    Body none = stands;
    lean(none, 0.0f);
    CHECK(apart(none.p[Head], stands.p[Head]) == 0.0f);
}

static void stands()
{
    const Body flat = standing(0.90f, 0.2f, v(0.05f, 1.2f, 0.35f));
    const float heights[][2] = {{0.2f, 0.0f}, {0.0f, 0.3f}, {-0.2f, 0.0f}, {-0.1f, 0.15f}, {0.35f, 0.35f}, {-0.3f, -0.3f}};
    for (std::size_t i = 0; i < sizeof(heights) / sizeof(heights[0]); ++i)
    {
        Body on = flat;
        standOn(on, heights[i][0], heights[i][1]);
        CHECK(sound(on) && longestChange(flat, on) < 0.0005f);
        CHECK(std::fabs(on.p[LeftFoot].y - flat.p[LeftFoot].y - heights[i][0]) < 0.02f);
        CHECK(std::fabs(on.p[RightFoot].y - flat.p[RightFoot].y - heights[i][1]) < 0.02f);
        CHECK(apart(v(on.p[LeftFoot].x, 0, on.p[LeftFoot].z), v(flat.p[LeftFoot].x, 0, flat.p[LeftFoot].z)) < 0.01f);
        CHECK(turned(on.r[LeftFoot], flat.r[LeftFoot]) < 0.01f && on.p[Hips].y <= flat.p[Hips].y + 0.001f);
        const Grip a = gripOf(flat), b = gripOf(on);
        CHECK(apart(a.leftP, b.leftP) < 0.001f && apart(a.rightP, b.rightP) < 0.001f);
    }
    Body same = flat;
    standOn(same, 0.0f, 0.0f);
    CHECK(apart(same.p[LeftFoot], flat.p[LeftFoot]) == 0.0f);
}

static void looks()
{
    const Body stands = standing(0.95f, 0.0f, v(0.05f, 1.25f, 0.4f));
    for (int i = -30; i <= 30; ++i)
        for (int k = -3; k <= 3; ++k)
        {
            const float aside = i * 0.1f, up = k * 0.15f;
            const V3 to = v(std::sin(aside) * std::cos(up), std::sin(up), std::cos(aside) * std::cos(up));
            Body one = stands;
            look(one, to, 1.0f);
            CHECK(sound(one));
            if (std::fabs(aside) < 1.39f)
                CHECK(dot(one.r[Head].z, to) > 0.998f);
            else
                CHECK(std::fabs(std::atan2(one.r[Head].z.x, one.r[Head].z.z)) < 1.45f);       // no owl
            CHECK(one.r[Head].y.y > 0.7f);
        }
}

int main()
{
    std::srand(4);
    turns();
    limbs();
    between();
    leans();
    stands();
    looks();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
