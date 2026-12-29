// [CHOSEN, not recovered] docs/retail-fixes.md, "A shot aimed through a camera leaves from the camera". A weapon with fire.fireInCameraDof, and that
// of a gunner who stands in his seat, launches its round from the eye of the camera, so that it goes where the crosshair is. It was drawn there as
// well: beside the barrel, out of the roof of a tank. The round stays where it is; what is drawn of it, its tracer and its trail begins at the
// muzzle and comes over to its path within some metres. The numbers here are without the game: Code/Tests/shown_muzzle.cpp.

#ifndef GAME_OBJECTS_WEAPONS_SHOWNMUZZLE_H
#define GAME_OBJECTS_WEAPONS_SHOWNMUZZLE_H

#include "../../../Math/Mat4.h"
#include "../../../Math/Vec3.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace world {

class GenericProjectile;
class IObject;

namespace shown_muzzle {

const float kOver = 60.0f;              // metres, for a round whose tracerConvergeDistance says nothing
const float kBeside = 0.02f;            // metres beside its path: less than that nobody sees
const float kFarthest = 15.0f;          // a camera that far from its gun is no sight on it
const float kSwift = 60.0f;             // metres a second: what a soldier throws is slower, and what he fires is faster

struct Way
{
    Vec3  from = {0.0f, 0.0f, 0.0f};    // where the round was launched
    Vec3  off = {0.0f, 0.0f, 0.0f};     // from there to the muzzle
    float over = 0.0f;                  // metres; 0: it is drawn where it is
};

// False: it is to be drawn where it is. Else `shown` is where, and it looks along the way that it seems to fly.
inline bool shownAt(const Way& way, const Mat4& at, Mat4& shown)
{
    if (!(way.over > 0.0f))
        return false;
    const float x = at.m[12] - way.from.x, y = at.m[13] - way.from.y, z = at.m[14] - way.from.z;
    const float left = 1.0f - std::sqrt(x * x + y * y + z * z) / way.over;
    if (!(left > 0.0f))
        return false;
    shown = at;
    const float share = left * left, turns = -2.0f * left / way.over;       // it eases onto its path, without a corner there
    shown.m[12] += way.off.x * share;
    shown.m[13] += way.off.y * share;
    shown.m[14] += way.off.z * share;
    float ahead[3] = {at.m[8] + way.off.x * turns, at.m[9] + way.off.y * turns, at.m[10] + way.off.z * turns};
    const float length = std::sqrt(ahead[0] * ahead[0] + ahead[1] * ahead[1] + ahead[2] * ahead[2]);
    float right[3] = {at.m[5] * ahead[2] - at.m[6] * ahead[1], at.m[6] * ahead[0] - at.m[4] * ahead[2], at.m[4] * ahead[1] - at.m[5] * ahead[0]};
    const float wide = std::sqrt(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
    if (!(length > 0.01f) || !(wide > 0.01f))
        return true;                    // it flies along its own upright axis: as it was
    for (int i = 0; i < 3; ++i)
    {
        shown.m[8 + i] = ahead[i] /= length;
        shown.m[i] = right[i] /= wide;
    }
    shown.m[4] = ahead[1] * right[2] - ahead[2] * right[1];
    shown.m[5] = ahead[2] * right[0] - ahead[0] * right[2];
    shown.m[6] = ahead[0] * right[1] - ahead[1] * right[0];
    return true;
}

// The way for a round that starts at `origin` out of a gun whose muzzle is there. Not one: they are in a line already, or too far apart.
inline Way wayOf(const Mat4& origin, const Vec3& muzzle, float converges)
{
    Way way;
    const Vec3 off = {muzzle.x - origin.m[12], muzzle.y - origin.m[13], muzzle.z - origin.m[14]};
    const float along = off.x * origin.m[8] + off.y * origin.m[9] + off.z * origin.m[10], all = off.x * off.x + off.y * off.y + off.z * off.z;
    if (!(all < kFarthest * kFarthest) || !(all - along * along > kBeside * kBeside))
        return way;
    way.from = {origin.m[12], origin.m[13], origin.m[14]};
    way.off = off;
    way.over = converges > 0.0f ? converges : kOver;
    return way;
}

// The mesh of most tracers lies behind the place where the tracer is, stretched to several metres. So right before the barrel it would reach back through whoever fires, and out of his back.
// How much of its length it has, 0 to 1, `flown` metres from the muzzle: it comes out of there.
inline float outOfTheBarrel(float flown, float reaches)
{
    if (!(reaches > 0.0f) || !(flown < reaches))
        return 1.0f;
    return flown > 0.02f * reaches ? flown / reaches : 0.02f;       // never nothing: a mesh without a length has no way to look
}

#if !DEDICATED
// False: in the hands of a soldier. Such a weapon is drawn somewhere else than it is: Game/Effects/EffectMoments.h, muzzleAt.
bool isMounted(IObject& part);
// `part` is the weapon, or its barrel. Its muzzle is where its flash is; without one the part itself.
void give(GenericProjectile& round, IObject& part, const Mat4& origin);
#endif

} // namespace shown_muzzle
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_SHOWNMUZZLE_H
