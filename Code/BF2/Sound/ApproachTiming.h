// [CHOSEN, not recovered] Sounds timed on an approach (docs/retail-fixes.md): when a shell lands,
// when a vehicle is at its closest, and how early a recording has to start for its loudest moment
// to fall there. Plain arithmetic without engine types; test Code/Tests/approach_timing.cpp.

#ifndef SOUND_APPROACHTIMING_H
#define SOUND_APPROACHTIMING_H

#include <cmath>

namespace dice {
namespace hfe {
namespace approach {

// Seconds a sound needs over `distance` metres, as the sound engine schedules it.
inline float travelDelay(float distance, float threshold, float factor)
{
    return distance > threshold ? (distance - threshold) * factor / 343.0f : 0.0f;
}

// Seconds until a recording has to start so that `peak` seconds into it fall `event` seconds from
// now. Negative: it should be running already, and that far into the file.
inline float startsIn(float event, float peak, float eventDelay, float soundDelay)
{
    return event + eventDelay - soundDelay - peak;
}

// Closest approach of a point at `position` moving at `velocity`, both relative to the listener.
// False while it stands still or moves away.
template<class Vector>
bool closest(const Vector& position, const Vector& velocity, float& seconds, float& distance)
{
    const float speed2 = velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z;
    if (!(speed2 > 1.0f))
        return false;
    seconds = -(position.x * velocity.x + position.y * velocity.y + position.z * velocity.z) / speed2;
    if (!(seconds > 0.0f))
        return false;
    const float x = position.x + velocity.x * seconds;
    const float y = position.y + velocity.y * seconds;
    const float z = position.z + velocity.z * seconds;
    distance = std::sqrt(x * x + y * y + z * z);
    return true;
}

// Follows a free fall in steps of a tenth of a second until `hit(from, to, where)` reports a
// contact on one of them. `gravity` is the signed vertical acceleration.
template<class Vector, class Hit>
bool impact(Vector position, Vector velocity, float gravity, float horizon, Hit hit,
            float& seconds, Vector& where)
{
    const float step = 0.1f;
    for (float t = 0.0f; t < horizon; t += step)
    {
        Vector next = position;
        next.x += velocity.x * step;
        next.y += velocity.y * step + 0.5f * gravity * step * step;
        next.z += velocity.z * step;
        velocity.y += gravity * step;
        if (hit(position, next, where))
        {
            const float ax = next.x - position.x, ay = next.y - position.y, az = next.z - position.z;
            const float bx = where.x - position.x, by = where.y - position.y, bz = where.z - position.z;
            const float whole = std::sqrt(ax * ax + ay * ay + az * az);
            const float part  = std::sqrt(bx * bx + by * by + bz * bz);
            seconds = t + (whole > 0.0f ? step * part / whole : 0.0f);
            return true;
        }
        position = next;
    }
    return false;
}

// Whether a pass announced to be `expected` seconds away will not happen any more: the vehicle turned
// off, stopped or slowed down. Never while it is near the radius, where it is passing.
template<class Vector>
bool strays(const Vector& position, const Vector& velocity, float expected, float radius)
{
    const float now = std::sqrt(position.x * position.x + position.y * position.y + position.z * position.z);
    if (now <= radius * 1.25f)
        return false;
    float seconds = 0.0f, distance = 0.0f;
    return !closest(position, velocity, seconds, distance) || distance > radius * 1.5f
        || seconds > expected + 1.0f;
}

// Whether a listener travels with a projectile, as the projectile camera does. `offset` is listener
// minus projectile now, `before` the same `seconds` ago.
template<class Vector>
bool travelsAlong(const Vector& offset, const Vector& before, float speed, float seconds)
{
    if (!(speed > 20.0f) || !(seconds > 0.0f))
        return false;
    const float x = offset.x - before.x, y = offset.y - before.y, z = offset.z - before.z;
    const float allowed = 0.4f * speed * seconds;
    return offset.x * offset.x + offset.y * offset.y + offset.z * offset.z < 100.0f * 100.0f
        && x * x + y * y + z * z < allowed * allowed;
}

// Whether a recording that should start in `wait` seconds is to be started now. One that is late, as
// its listener only just came close, starts inside the file, but not right before its peak.
inline bool startsNow(float wait, float peak)
{
    return wait <= 0.0f && -wait <= peak * 0.8f;
}

// A gain moving linearly to 0 or 1; no duration = at once.
inline float fade(float gain, bool up, float seconds, float dt)
{
    const float step = seconds > 0.0f ? dt / seconds : 1.0f;
    gain += up ? step : -step;
    return gain < 0.0f ? 0.0f : gain > 1.0f ? 1.0f : gain;
}

} // namespace approach
} // namespace hfe
} // namespace dice

#endif // SOUND_APPROACHTIMING_H
