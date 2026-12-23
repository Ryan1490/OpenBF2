// [CHOSEN, not recovered] docs/kits.md, "The thing in three dimensions".
#ifndef RENDMISC_SHOWNTHING_H
#define RENDMISC_SHOWNTHING_H

namespace dice {
namespace hfe {

// How high the view is in which a thing stands on a page, radians: that of a weapon in hand, 0.82, but for a hair. No weapon has this very number, so the
// renderer knows the thing by it and gives it lamps of its own: the place behind the page may be dark, or have the sun behind the thing.
const float kShownField = 0.8203125f;

} // namespace hfe
} // namespace dice

#endif // RENDMISC_SHOWNTHING_H
