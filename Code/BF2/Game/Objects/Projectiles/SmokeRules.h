// [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots.
// Plain arithmetic, tested by Code/Tests/smoke_rules.cpp.
#ifndef GAME_OBJECTS_PROJECTILES_SMOKERULES_H
#define GAME_OBJECTS_PROJECTILES_SMOKERULES_H

#include <cmath>
#include <string>

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

// Metres of smoke as thick as in the middle of a cloud of density 1 that a bot sees through.
const float kClearMetres = 5.0f;

// ObjectTemplate.smoke.* of a projectile. Without a radius it makes no smoke.
struct Settings
{
    Settings() : radius(0.0f), startDelay(1.5f), growTime(3.0f), duration(25.0f), fadeTime(6.0f), density(1.0f),
                 fromImpact(false), gas(false), volume(0.0f), clear(2.5f), heat(-0.3f), blocks(Names), holeBlast(4.0f), holeShot(0.4f)
    {
        colour[0] = colour[1] = colour[2] = 0.8f;
    }
    bool used() const { return radius > 0.0f; }
    float lifetime() const { return startDelay + duration + (fadeTime > 0.0f ? fadeTime : 0.0f); }
    float radius;       // metres, full grown
    float startDelay;   // seconds from the launch, or the impact, until the smoke comes out
    float growTime;     // seconds until it is full grown
    float duration;     // seconds from the first smoke until it starts to thin out
    float fadeTime;     // seconds it takes to be gone
    float density;      // 2 hides twice as well
    bool  fromImpact;   // a shell: no smoke in flight, the cloud begins where it lands
    bool  gas;          // tear gas: whoever stands in it sees nothing and shoots at nobody (docs/bot-soldiers.md)

    // openbf2.smoke.volume: smoke that fills the room it is in (docs/smoke-volume.md).
    enum Blocks { Names = 1, Laser = 2, Lock = 4, Heat = 8 };
    float cubic() const { return volume > 0.0f ? volume : 2.0943951f * radius * radius * radius; }      // half a ball
    float       volume;     // cubic metres of it; 0: as much as half a ball of `radius`
    float       clear;      // metres that one sees into it
    float       heat;       // -1: along the floor and down the stairs; 1: up, and along the ceiling
    float       colour[3];
    unsigned    blocks;     // what it stops, besides eyes
    float       holeBlast, holeShot;        // seconds that a hole of an explosion and of a round stays open; 0: none
    std::string insteadOf;  // the effect that it takes the place of on the screen
};

// `age` is the time since the launch, or the impact.
inline float radiusAt(const Settings& s, float age)
{
    const float out = age - s.startDelay;
    if (!(out > 0.0f) || age >= s.lifetime())
        return 0.0f;
    return out < s.growTime ? s.radius * std::sqrt(out / s.growTime) : s.radius;
}

inline float densityAt(const Settings& s, float age)
{
    const float thinning = age - s.startDelay - s.duration;
    if (thinning <= 0.0f)
        return s.density;
    return thinning < s.fadeTime ? s.density * (1.0f - thinning / s.fadeTime) : 0.0f;
}

// Metres of full smoke on the way from a to b. The cloud is a ball, thick in the middle and nothing
// at its edge: 1 - r^2 / radius^2.
inline float smokeBetween(float ax, float ay, float az, float bx, float by, float bz,
                          float cx, float cy, float cz, float radius)
{
    const float dx = bx - ax, dy = by - ay, dz = bz - az;
    const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!(radius > 0.0f) || !(length > 0.001f))
        return 0.0f;
    const float ox = cx - ax, oy = cy - ay, oz = cz - az;
    const float middle = (ox * dx + oy * dy + oz * dz) / length;      // where the way is closest to the centre
    const float offSq = ox * ox + oy * oy + oz * oz - middle * middle;
    const float halfSq = radius * radius - offSq;
    if (!(halfSq > 0.0f))
        return 0.0f;
    const float half = std::sqrt(halfSq);
    float from = -middle, to = length - middle;
    if (from < -half) from = -half;
    if (to > half) to = half;
    if (!(to > from))
        return 0.0f;
    return (halfSq * (to - from) - (to * to * to - from * from * from) / 3.0f) / (radius * radius);
}

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_PROJECTILES_SMOKERULES_H
