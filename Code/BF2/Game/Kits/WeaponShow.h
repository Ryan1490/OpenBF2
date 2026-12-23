// [CHOSEN, not recovered] docs/kits.md, "The thing in three dimensions". What he has pressed on the page of the spawn stands before the camera of that
// page. It is drawn as the weapon in the hands of a soldier is: after the world and in front of it, in the light of the place. An object of this
// computer alone, which does nothing and which nothing touches.
#ifndef GAME_KITS_WEAPONSHOW_H
#define GAME_KITS_WEAPONSHOW_H

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "WeaponStand.h"
#include "../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace world { class IObjectTemplate; }
namespace kits {
namespace weaponshow {

// From the next picture on; 0: nothing. `aspect`: width by height of the window.
void show(const world::IObjectTemplate* thing, const Region& region, const Turned& turned, float aspect);

void stand(const Mat4& camera);                 // the camera of the picture that is made now
void gone();                                    // the level ends, and its templates with it

} // namespace weaponshow
} // namespace kits
} // namespace hfe
} // namespace dice

#endif // !DEDICATED

#endif // GAME_KITS_WEAPONSHOW_H
