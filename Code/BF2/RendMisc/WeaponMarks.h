// [CHOSEN, not recovered] docs/accessories.md, "Lasers and lamps". What one sees as light: the dot where a laser falls, the thin line of it near the
// weapon, and a lamp that shines into one's eyes. The renderer asks for it once the weapon in the player's hands is drawn, as for the mark of
// his sight (RendMisc/SightDot.h).
#ifndef RENDMISC_WEAPONMARKS_H
#define RENDMISC_WEAPONMARKS_H

#include "../Math/Vec3.h"

namespace dice {
namespace hfe {

// Of the renderer's events, category 11. Its data is a WeaponMarks, which the game fills in; what it points to stays until the next one.
const unsigned int kWeaponMarksEvent = 42;

struct WeaponMark
{
    enum Kind { Dot, Glow, Line };

    Kind  kind;
    Vec3  at;                                   // in the world; of a line, its end
    Vec3  from;                                 // of a line, its start
    bool  inHands;                              // and that is on the weapon in his own hands, which is drawn in a view of its own
    float size;                                 // half of it, metres
    float red, green, blue;                     // is added to what is there
};

struct WeaponMarks
{
    const WeaponMark* marks;
    int               count;
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_WEAPONMARKS_H
