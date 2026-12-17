#pragma once
// [CHOSEN, not recovered] AIX: pure parts of the bot helicopter flight (AixHeli.h), tested by
// Code/Tests/heli_flight.cpp. Units: metres, seconds, radians; a tilt is the vertical component of a
// body axis (the retail controls hold the nose axis' y for pitch and the right axis' y for roll).

#include <cmath>

namespace dice { namespace hfe { namespace ai { namespace aixheli {

inline float clampf(float value, float low, float high)
{
    return value < low ? low : (value > high ? high : value);
}

// Fastest speed from which the helicopter still stops within `distance`, braking at 70 % of its
// estimated deceleration; never more than the cruise.
inline float brakeSpeed(float distance, float decel, float cruise)
{
    if (!(distance > 0.0f))
        return 0.0f;
    const float speed = std::sqrt(2.0f * decel * 0.7f * distance);
    return speed < cruise ? speed : cruise;
}

// Tilt giving a horizontal acceleration: sin(atan(a / (g * gain))), where `gain` is the airframe's
// measured acceleration per tilt relative to a plain rotor (1); signed, within +-maxTilt.
inline float tiltFor(float accel, float gain, float maxTilt)
{
    const float g = 9.81f * (gain > 0.2f ? gain : 0.2f);
    const float tilt = accel / std::sqrt(accel * accel + g * g);
    return clampf(tilt, -maxTilt, maxTilt);
}

// Height needed now so that, climbing at 70 % of the climb rate, every ground sample ahead (reached
// at times[i] seconds) is passed with `clearance` to spare.
inline float requiredAltitude(const float* times, const float* grounds, int count, float clearance, float climbRate)
{
    float need = -1.0e9f;
    for (int i = 0; i < count; ++i)
    {
        const float value = grounds[i] + clearance - 0.7f * climbRate * times[i];
        if (value > need)
            need = value;
    }
    return need;
}

// Share of the wanted speed kept while the helicopter is under the height it needs: full up to 5 m
// low, then down to a quarter at 35 m low.
inline float terrainSpeedFactor(float required, float altitude)
{
    const float deficit = required - altitude;
    if (deficit <= 5.0f)
        return 1.0f;
    return clampf(1.0f - (deficit - 5.0f) / 40.0f, 0.25f, 1.0f);
}

// Vertical speed wanted for a height error (positive: below the wanted height).
inline float wantedClimb(float heightError, float climbRate, float descentRate)
{
    return clampf(0.5f * heightError, -descentRate, climbRate);
}

// Collective: the learned hover trim plus a share of the vertical speed error.
inline float throttleFor(float wantedVy, float vy, float trim)
{
    return clampf(trim + 0.35f * (wantedVy - vy), -1.0f, 1.0f);
}

// An estimate moved towards a sample by `rate` (0..1), kept within its bounds.
inline float learn(float estimate, float sample, float rate, float low, float high)
{
    return clampf(estimate + (sample - estimate) * rate, low, high);
}

// Point `distance` from the target on a bearing (0 = +x, pi/2 = +z).
inline void standoff(float targetX, float targetZ, float bearing, float distance, float& x, float& z)
{
    x = targetX + std::cos(bearing) * distance;
    z = targetZ + std::sin(bearing) * distance;
}

// Ground even enough to land: the samples spread no more than `tolerance`.
inline bool flat(const float* heights, int count, float tolerance)
{
    float low = 1.0e9f, high = -1.0e9f;
    for (int i = 0; i < count; ++i)
    {
        if (heights[i] < low) low = heights[i];
        if (heights[i] > high) high = heights[i];
    }
    return count > 0 && high - low <= tolerance;
}

// Shortest signed angle from `from` to `to`, in (-pi, pi].
inline float angleBetween(float from, float to)
{
    const float pi = 3.1415927f;
    float difference = to - from;
    while (difference > pi) difference -= 2.0f * pi;
    while (difference <= -pi) difference += 2.0f * pi;
    return difference;
}

}}}} // namespace dice::hfe::ai::aixheli
