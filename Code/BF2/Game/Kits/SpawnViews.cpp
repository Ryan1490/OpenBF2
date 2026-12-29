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

// How far nothing stands in the way. The faces of the game stop a line from their front alone, so that a wall whose back is there is found
// by a line that comes from the other end.
float clear(const Point& from, const Point& way, float most, const Eye& eye)
{
    float far = (std::min)(most, eye(from, way, most).distance);
    const Point back = { -way.x, -way.y, -way.z };
    for (int turn = 0; turn < 6 && far > 0.05f; ++turn)
    {
        const float reach = far - 0.03f, met = eye(along(from, way, reach), back, reach).distance;
        if (met >= reach - 0.03f)
            return far;
        far = reach - met - 0.01f;          // the other side of that wall is there or before it
    }
    return (std::max)(0.0f, far);
}

// As far as `most`, less a hand's breadth where something is met before.
float room(const Point& from, const Point& way, float most, const Eye& eye)
{
    return (std::max)(0.0f, (std::min)(most, clear(from, way, most + kSkin, eye) - kSkin));
}

// In a wall, a rock or a house without rooms: what is around stops a line that comes, and none that goes.
bool buried(const Point& at, const Eye& eye)
{
    int shut = 0;
    for (int side = 0; side < 6; ++side)
    {
        const Point way = mapviews::directionOf(60.0f * side, 0.0f), back = { -way.x, -way.y, -way.z };
        const float out = eye(at, way, 30.0f).distance, reach = (std::min)(30.0f, out) - 0.03f;
        if (reach > 0.1f && eye(along(at, way, reach), back, reach).distance < reach - 0.06f)
            ++shut;
    }
    return shut >= 4;                       // a crate or a mast beside him shuts one or two
}

} // anonymous namespace

View place(const Point& ground, float ahead, const Eye& eye, float farthest, const Around& around)
{
    Point chest = { ground.x, ground.y + kChest, ground.z };
    if (buried(chest, eye))
        for (int ring = 0; ring < 24; ++ring)       // four, eight and twelve metres away, first the way that one looks
        {
            const Point near = along(chest, mapviews::directionOf(ahead + 45.0f * ((ring % 8 + 1) / 2) * (ring % 2 ? 1.0f : -1.0f), 0.0f), 4.0f * (ring / 8 + 1));
            if (buried(near, eye))
                continue;
            chest = near;
            break;
        }
    View best = { chest, ahead, 0.0f };
    float most = 0.0f;
    bool known = false;
    for (int i = 0; i < kWays; ++i)
    {
        // ahead, then more and more to either side of it
        const float aside = 360.0f / kWays * ((i + 1) / 2) * (i % 2 ? 1.0f : -1.0f), yaw = ahead + aside;
        if (std::fabs(aside) > farthest)
            break;
        const float whole = room(chest, mapviews::directionOf(yaw + 180.0f, kUp), kBehind, eye);
        for (const float part : { 1.0f, 0.6f, 0.35f })      // closer only where the full way ends in a tree: below its branches, perhaps
        {
            const float back = whole * part;
            const Point at = along(chest, mapviews::directionOf(yaw + 180.0f, kUp), back);
            const int within = around ? around(at) : 0;
            if (part < 1.0f && back < 1.5f)
                break;
            if (!(back > 0.5f && buried(at, eye)))
            {
                float seen = 0.0f;
                for (int ray = -2; ray <= 2; ++ray)
                    seen += (std::min)(60.0f, eye(at, mapviews::directionOf(yaw + 11.0f * ray, -4.0f), 60.0f).distance) / 5.0f;
                float worth = 60.0f * back / kBehind + seen - std::fabs(aside) * 0.12f - 45.0f * within;
                // what hangs before the view, a net or branches, fills the picture; further off it is a part of it
                const float ways[][2] = { { 2.0f, 20.0f }, { 4.0f, 18.0f }, { 7.0f, 12.0f }, { 11.0f, 8.0f }, { 16.0f, 6.0f }, { 22.0f, 4.0f } };
                for (const float (&one)[2] : ways)
                    worth -= around ? one[1] * around(along(at, mapviews::directionOf(yaw, 1.0f), one[0])) : 0.0f;
                if (!known || worth > most)
                {
                    known = true;
                    most = worth;
                    best.at = at;
                    best.yaw = yaw;
                    // the chest is in the lower part of the picture, what lies ahead above it
                    best.pitch = back > 1.0f ? -kUp * 0.72f : -4.0f;
                }
            }
            if (!within)
                break;
        }
    }
    return best;
}

View into(const View& eyes, const Eye& eye)
{
    const Point feet = { eyes.at.x, eyes.at.y - kChest, eyes.at.z };        // what place() looks at is his eyes, then
    return place(feet, eyes.yaw, eye, 45.0f);
}

View above(const Point& body, const View& from, const Eye& eye)
{
    const float steep = 68.0f, high = 7.0f;
    const Point low = { body.x, body.y + 0.5f, body.z }, way = mapviews::directionOf(from.yaw + 180.0f, steep);
    const View view = { along(low, way, room(low, way, high, eye)), from.yaw, -steep };
    return view;
}

View eyes(const Point& head, float yaw, float pitch, const Eye& eye)
{
    // Measured in the game: nearer, or further to the side, it stands inside the helmet.
    const Point side = along(head, mapviews::directionOf(yaw + 90.0f, 0.0f), 0.07f), on = { side.x, side.y + 0.03f, side.z };
    const Point ahead = mapviews::directionOf(yaw, pitch);
    View view = { along(on, ahead, room(on, ahead, 0.22f, eye)), yaw, pitch };
    return view;
}

float roofOver(const std::function<float(float high)>& under)
{
    // From just above him upwards: the first place that has air below it, and then the hull.
    for (const float high : { 0.6f, 1.0f, 1.5f, 2.2f, 3.0f, 4.0f })
    {
        const float down = under(high);
        if (down >= 0.25f && down < high)
            return high - down;
    }
    return 0.0f;
}

View mounted(const View& his, const Point& up, float roof, const Eye& eye)
{
    if (roof <= 0.0f)
        return eyes(his.at, his.yaw, his.pitch, eye);
    const Point over = along(his.at, up, room(his.at, up, roof + 0.32f, eye)), back = mapviews::directionOf(his.yaw + 180.0f, 0.0f);
    const View view = { along(over, back, room(over, back, 0.7f, eye)), his.yaw, his.pitch - 3.0f };
    return view;
}

View shoulder(const Point& head, float high, float yaw, float pitch, const Eye& eye, const Shoulder& size)
{
    // the back of who lies is behind his head: he is seen from a little higher
    const Point over = { head.x, head.y + size.up + 0.4f * (std::max)(0.0f, (std::min)(1.0f, 1.0f - high)), head.z };
    // first to the side, then back: neither goes through a wall
    const Point side = along(over, mapviews::directionOf(yaw + 90.0f, 0.0f), room(over, mapviews::directionOf(yaw + 90.0f, 0.0f), size.aside, eye));
    const float lean = (std::max)(-55.0f, (std::min)(35.0f, pitch));        // he looks to the sky: the view does not go into the ground
    const Point back = mapviews::directionOf(yaw + 180.0f, -lean);
    View view = { along(side, back, room(side, back, size.back, eye)), yaw, pitch };
    return view;
}

View fallen(const Point& body, float yaw, const Eye& eye)
{
    const float steep = 32.0f, far = 2.9f;
    const Point low = { body.x, body.y + 0.35f, body.z };
    View best = { low, yaw, -steep };
    float most = -1.0f;
    for (const float turn : { 0.0f, 35.0f, -35.0f, 80.0f, -80.0f })         // where there is room for it
    {
        const Point way = mapviews::directionOf(yaw + turn + 180.0f, steep);
        const float free = room(low, way, far, eye);
        if (free <= most + 0.4f)
            continue;
        most = free;
        best = View{ along(low, way, free), yaw + turn, -steep };
    }
    return best;
}

View behind(const Point& middle, float radius, float yaw, const Eye& eye)
{
    const Point back = mapviews::directionOf(yaw + 180.0f, 14.0f);
    View view = { along(middle, back, room(middle, back, (std::max)(5.0f, radius * 2.3f), eye)), yaw, -8.0f };
    return view;
}

View facing(const Point& feet, float tall, float radius, float toward, float field, const Eye& eye, float& aside)
{
    const float half = std::tan(0.5f * field), high = (std::max)(1.1f, tall), up = radius > 0.0f ? 12.0f : 5.0f;
    const float want = radius > 0.0f ? (std::max)(7.0f, radius / (0.9f * half)) : high / (2.0f * 0.5f * half);
    const Point middle = { feet.x, feet.y + (radius > 0.0f ? 0.45f * radius : 0.58f * high), feet.z };
    const auto free = [&](float turn) { return room(middle, mapviews::directionOf(toward + turn, up), want, eye); };
    const bool known = std::fabs(aside) <= 360.0f;
    float far = known ? free(aside) : 0.0f;
    if (!known || far < 0.7f * want)
    {
        // Another side has to be a good deal better, or the view would jump to and fro beside a wall.
        float most = known ? far / want + 0.25f : -1.0f;
        for (const float turn : { 26.0f, -26.0f, 50.0f, -50.0f, 80.0f, -80.0f, 115.0f, -115.0f, 150.0f, -150.0f })
        {
            const float one = free(turn), worth = one / want - 0.0016f * std::fabs(turn);
            if (worth <= most)
                continue;
            most = worth;
            far = one;
            aside = turn;
        }
    }
    View view;
    view.at = along(middle, mapviews::directionOf(toward + aside, up), (std::max)(0.5f, far));
    view.yaw = toward + aside + 180.0f;
    view.pitch = -up - std::atan(0.16f * half) * kDegree;       // the lower part of the picture belongs to the words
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
    if (clear(from.at, way, far, eye) < far - 0.05f)
        return false;
    if (far < 1.0f)
        return true;
    // What the picture has at its edges must not be cut by a corner either; not the last step, beside which a wall may well stand.
    const float turned = std::atan2(way.x, way.z) * kDegree, most = far - 0.6f;
    for (const float aside : { 90.0f, -90.0f })
    {
        const Point beside = along(from.at, mapviews::directionOf(turned + aside, 0.0f), 0.3f);
        if (clear(beside, way, most, eye) < most - 0.05f)
            return false;
    }
    return true;
}

} // namespace spawnviews
} // namespace hfe
} // namespace dice
