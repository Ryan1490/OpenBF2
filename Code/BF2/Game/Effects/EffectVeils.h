// [CHOSEN, not recovered] docs/effects.md, "What hides": openbf2.effects.hide 1. An explosion hides who is behind its dust from bots, and his name from players, for as long as that hangs there.
#ifndef GAME_EFFECTS_EFFECTVEILS_H
#define GAME_EFFECTS_EFFECTVEILS_H

#include "EffectVeil.h"
#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world {
class IObjectTemplate;
namespace smoke { struct Depth; }
}
namespace effects {

// What the lines of a source of particles say, kept beside its template: a dedicated server has no renderer that would know. `made`: the template.
Cards& cardsOf(const void* made);
void   cardsGone(const void* made);             // it begins, or ends

// An explosion begins two effects: its own, and that of the ground (MaterialManager: what explodes, what is there).
struct Explodes
{
    const world::IObjectTemplate* own;          // 0: none
    Vec3                          at, up;
    bool                          onGround;     // it has one of the ground
    int                           material, ground;
    Vec3                          groundAt, groundUp;
};
// openbf2.effects.cover: how deep the picture of a particle is over its whole card, 0.14 for one that nobody has said.
void cover(const std::string& picture, float depth);
bool throwsUp();                                // what an explosion throws up counts here: as a veil that hides, or as dust of its own (fx.cloud)
void explodes(const Explodes& one);
bool blowsUp(unsigned object, bool gone);       // something with armour: true once, when it has just gone
bool anyVeil();
void addVeils(world::smoke::Depth& depth, const Vec3& from, const Vec3& to);
void veilsGone();                               // another level

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTVEILS_H
