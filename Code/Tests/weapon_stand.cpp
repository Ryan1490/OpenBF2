// How a weapon stands before the camera of the page: docs/kits.md, "The thing in three dimensions".
#include "../BF2/Game/Kits/WeaponStand.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace dice::hfe::kits;

namespace {

int s_failed = 0;

void check(bool right, const char* what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("weapon stand: %s\n", what);
}

bool near(float a, float b, float by = 1e-3f) { return std::fabs(a - b) < by; }

struct Seen { float left, right, low, high, nearest; };      // in the window, -1 to 1

// Of the eight corners of its box
Seen seen(const Bounds& bounds, const float (&rows)[12], float half, float aspect)
{
    Seen all = { 9.0f, -9.0f, 9.0f, -9.0f, 9.0f };
    for (int i = 0; i < 8; ++i)
    {
        const float corner[3] = { i & 1 ? bounds.most[0] : bounds.least[0], i & 2 ? bounds.most[1] : bounds.least[1], i & 4 ? bounds.most[2] : bounds.least[2] };
        float at[3];
        for (int k = 0; k < 3; ++k)
            at[k] = corner[0] * rows[k] + corner[1] * rows[3 + k] + corner[2] * rows[6 + k] + rows[9 + k];
        const float x = at[0] / (at[2] * half * aspect), y = at[1] / (at[2] * half);
        all.left = std::min(all.left, x);
        all.right = std::max(all.right, x);
        all.low = std::min(all.low, y);
        all.high = std::max(all.high, y);
        all.nearest = std::min(all.nearest, at[2]);
    }
    return all;
}

} // anonymous namespace

int main()
{
    // A rifle whose space begins at its grip, in a region left of the middle of a 16:9 window
    const Bounds rifle = { { -0.03f, -0.12f, -0.30f }, { 0.03f, 0.14f, 0.60f } };
    const Region region = { 0.2f, 0.2f, 0.4f, 0.3f };
    const float half = 0.4346f, aspect = 16.0f / 9.0f;
    float rows[12];
    standing(rifle, region, Turned{ 0.0f, 0.0f, 1.0f }, half, aspect, rows);
    check(near(rows[6], 1.0f) && near(rows[4], 1.0f) && near(rows[2], -1.0f), "the nose to the right, the right side to him");
    Seen all = seen(rifle, rows, half, aspect);
    check(all.left > -0.6f && all.right < 0.2f && all.low > 0.0f && all.high < 0.6f, "inside its region");
    check(all.right - all.left > 0.6f, "and large in it");
    check(near(all.left + all.right, 2.0f * -0.2f, 0.02f) && near(all.low + all.high, 2.0f * 0.3f, 0.02f), "in the middle of it");
    for (int turn = -180; turn <= 180; turn += 15)
        for (int tilt = -60; tilt <= 60; tilt += 20)
        {
            standing(rifle, region, Turned{ static_cast<float>(turn), static_cast<float>(tilt), 1.0f }, half, aspect, rows);
            float cross[3] = { rows[1] * rows[5] - rows[2] * rows[4], rows[2] * rows[3] - rows[0] * rows[5], rows[0] * rows[4] - rows[1] * rows[3] };
            check(near(cross[0], rows[6]) && near(cross[1], rows[7]) && near(cross[2], rows[8]), "it is turned, never mirrored");
            all = seen(rifle, rows, half, aspect);
            check(all.nearest > 0.05f, "never at his eye");
        }
    standing(rifle, region, Turned{ 0.0f, 0.0f, 2.0f }, half, aspect, rows);
    const Seen larger = seen(rifle, rows, half, aspect);
    check(larger.right - larger.left > 1.2f, "larger by the wheel");
    const Bounds grenade = { { -0.03f, -0.05f, -0.03f }, { 0.03f, 0.05f, 0.03f } };
    standing(grenade, region, Turned{ 0.0f, 0.0f, 1.0f }, half, aspect, rows);
    all = seen(grenade, rows, half, aspect);
    standing(rifle, region, Turned{ 0.0f, 0.0f, 1.0f }, half, aspect, rows);
    const Seen gun = seen(rifle, rows, half, aspect);
    const float across = (all.right - all.left) / (gun.right - gun.left);
    check(across < 0.3f && across > 0.08f, "a small thing is small beside a gun, and can still be seen");
    const Bounds pistol = { { -0.02f, -0.08f, -0.05f }, { 0.02f, 0.06f, 0.16f } }, sniper = { { -0.04f, -0.12f, -0.5f }, { 0.04f, 0.16f, 0.8f } };
    standing(pistol, region, Turned{ 0.0f, 0.0f, 1.0f }, half, aspect, rows);
    const Seen small = seen(pistol, rows, half, aspect);
    check(small.right - small.left < 0.5f * (gun.right - gun.left) && small.right - small.left > all.right - all.left, "a pistol lies between the two");
    standing(sniper, region, Turned{ 0.0f, 0.0f, 1.0f }, half, aspect, rows);
    const Seen long_ = seen(sniper, rows, half, aspect);
    check(long_.left > -0.62f && long_.right < 0.22f && long_.right - long_.left >= gun.right - gun.left - 0.02f, "what is longer than a metre fills the region and no more");
    standing(grenade, region, Turned{ 0.0f, 0.0f, 5.0f }, half, aspect, rows);
    check(seen(grenade, rows, half, aspect).nearest > 0.02f, "and from very near it is not at his eye");
    std::printf(s_failed ? "weapon stand: %d check(s) failed\n" : "weapon stand: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
