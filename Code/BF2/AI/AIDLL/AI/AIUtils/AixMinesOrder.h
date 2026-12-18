#pragma once
// [CHOSEN, not recovered] AIX build: the place of the mine AI (to be written). The Advanced
// commander routes the engine's "mines" order (SquadOrder id 9) here, after the squad has taken it
// as a defend order on the point (AixCommandMath.h routeLostOrder): until this is written the squad
// only holds the point, and Commander.log says so.
#include "../../../../Math/Vec3.h"

namespace dice { namespace hfe { namespace ai {
class SquadCoordinator;
namespace aixmines {

// A squad got a mines order at `position`. Return true once the mine AI handles it (engineers lay
// their mines); false keeps the placeholder: the squad holds the point.
inline bool onMinesOrder(SquadCoordinator* /*squad*/, const Vec3& /*position*/)
{
    return false;
}

} } } }
