#pragma once
// [CHOSEN, not recovered] AIX: pure parts of the jet attack runs (AixAttackRun.h), tested by
// Code/Tests/attack_run_gun.cpp.

#include <cmath>

namespace dice { namespace hfe { namespace ai { namespace aixrun {

// The gun fired along with the bombs only when its line passes close to the target: the distance
// from the target to the nose line (forward, a unit vector) at most max(10 m, 3 % of the range), and
// the target in front. A level bomb run puts the target 10-15 deg under the nose: the 15 deg cone
// used before fired the gun 100 m over the target while the bombs fell (first fire log, Fantan).
inline bool gunOnTarget(float fx, float fy, float fz, float dx, float dy, float dz)
{
    const float along = fx * dx + fy * dy + fz * dz;
    if (along <= 0.0f)
        return false;
    const float cx = fy * dz - fz * dy, cy = fz * dx - fx * dz, cz = fx * dy - fy * dx;
    const float lateral = std::sqrt(cx * cx + cy * cy + cz * cz);
    const float range = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float allowed = 0.03f * range > 10.0f ? 0.03f * range : 10.0f;
    return lateral <= allowed;
}

}}}} // namespace dice::hfe::ai::aixrun
