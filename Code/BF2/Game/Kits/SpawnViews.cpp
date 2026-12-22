// [CHOSEN, not recovered] See SpawnViews.h.
#include "SpawnViews.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace spawnviews {

namespace {

const float kDegree = 57.29578f;
const float kChest = 1.2f;                  // what is looked at, above the ground
const float kBehind = 7.5f, kUp = 17.0f;    // metres and degrees, from the chest
const float kSkin = 0.35f;                  // so far from what is met
// Over a shoulder: head and shoulder fill the left of the picture, and what he aims at is in its middle. Further back it is a view of his back.
const float kAside = 0.34f, kNear = 0.66f, kOver = 0.05f;
const int   kWays = 12;

Point along(const Point& from, const Point& way, float far)
{
    const Point to = { from.x + way.x * far, from.y + way.y * far, from.z + way.z * far };
    return to;
}

float apart(const Point& a, const Point& b)
{
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

// As far as `most`, less a hand's breadth where something is met before.
float room(const Point& from, const Point& way, float most, const Eye& eye)
{
    const float met = eye(from, way, most + kSkin).distance;
    return (std::max)(0.0f, (std::min)(most, met - kSkin));
}

} // anonymous namespace

View place(const Point& ground, float ahead, const Eye& eye, float farthest)
{
    const Point chest = { ground.x, ground.y + kChest, ground.z };
    View best = { chest, ahead, 0.0f };
    float most = -1.0f;
    for (int i = 0; i < kWays; ++i)
    {
        // ahead, then more and more to either side of it
        const float aside = 360.0f / kWays * ((i + 1) / 2) * (i % 2 ? 1.0f : -1.0f), yaw = ahead + aside;
        if (std::fabs(aside) > farthest)
            break;
        const float back = room(chest, mapviews::directionOf(yaw + 180.0f, kUp), kBehind, eye);
        const Point at = along(chest, mapviews::directionOf(yaw + 180.0f, kUp), back);
        float seen = 0.0f;
        for (int ray = -2; ray <= 2; ++ray)
            seen += (std::min)(60.0f, eye(at, mapviews::directionOf(yaw + 11.0f * ray, -4.0f), 60.0f).distance) / 5.0f;
        const float worth = 60.0f * back / kBehind + seen - std::fabs(aside) * 0.12f;
        if (worth <= most)
            continue;
        most = worth;
        best.at = at;
        best.yaw = yaw;
        // the chest is in the lower part of the picture, what lies ahead above it
        best.pitch = back > 1.0f ? -kUp * 0.72f : -4.0f;
    }
    return best;
}

View shoulder(const Point& head, float high, float yaw, float pitch, const Eye& eye)
{
    // the back of who lies is behind his head: he is seen from a little higher
    const Point over = { head.x, head.y + kOver + 0.4f * (std::max)(0.0f, (std::min)(1.0f, 1.0f - high)), head.z };
    // first to the side, then back: neither goes through a wall
    const Point side = along(over, mapviews::directionOf(yaw + 90.0f, 0.0f), room(over, mapviews::directionOf(yaw + 90.0f, 0.0f), kAside, eye));
    const float lean = (std::max)(-55.0f, (std::min)(35.0f, pitch));        // he looks to the sky: the view does not go into the ground
    const Point back = mapviews::directionOf(yaw + 180.0f, -lean);
    View view = { along(side, back, room(side, back, kNear, eye)), yaw, pitch };
    return view;
}

View behind(const Point& middle, float radius, float yaw, const Eye& eye)
{
    const Point back = mapviews::directionOf(yaw + 180.0f, 14.0f);
    View view = { along(middle, back, room(middle, back, (std::max)(5.0f, radius * 2.3f), eye)), yaw, -8.0f };
    return view;
}

View between(const View& from, const View& to, float part)
{
    const float turn = std::remainder(to.yaw - from.yaw, 360.0f);
    View view;
    view.at.x = from.at.x + (to.at.x - from.at.x) * part;
    view.at.y = from.at.y + (to.at.y - from.at.y) * part;
    view.at.z = from.at.z + (to.at.z - from.at.z) * part;
    view.yaw = from.yaw + turn * part;
    view.pitch = from.pitch + (to.pitch - from.pitch) * part;
    return view;
}

void follow(float target, float seconds, float& at, float& speed)
{
    if (seconds <= 0.0f)
        return;
    const float share = 1.0f - std::exp(-14.0f * seconds), expected = at + speed * seconds, miss = target - expected;
    at = expected + share * miss;
    speed += share * share / (2.0f - share) * miss / seconds;
}

float eased(float part)
{
    const float x = (std::max)(0.0f, (std::min)(1.0f, part));
    return x * x * (3.0f - 2.0f * x);
}

bool glides(const View& from, const View& to, const Eye& eye)
{
    const float far = apart(from.at, to.at);
    if (far < 0.05f)
        return true;
    if (far > 80.0f)
        return false;
    const Point way = { (to.at.x - from.at.x) / far, (to.at.y - from.at.y) / far, (to.at.z - from.at.z) / far };
    return eye(from.at, way, far).distance >= far - 0.02f;
}

} // namespace spawnviews
} // namespace hfe
} // namespace dice
