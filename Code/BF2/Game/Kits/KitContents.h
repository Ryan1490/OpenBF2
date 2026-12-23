// [CHOSEN, not recovered] docs/kits.md. Other things in the places of a kit. The kit stays the one of the mod, with its template, its
// class and its id: whoever asks for those gets what he always got. The things of the mod whose places are taken wait in the
// recycle bin of the kit, where retail puts what an unlock replaces.
#ifndef GAME_KITS_KITCONTENTS_H
#define GAME_KITS_KITCONTENTS_H

#include <vector>

namespace dice {
namespace hfe {
namespace world { class IObject; class IObjectTemplate; class Kit; }
namespace kits {

struct Thing
{
    int                           slot;         // 1 to 9; another one than the template's own is right too
    const world::IObjectTemplate* objectTemplate;
};

// Before somebody picks the kit up. None: as the mod has it.
void dress(world::Kit& kit, const std::vector<Thing>& things);
const std::vector<Thing>& contentsOf(const world::IObject* kit);

// Lasers and lamps on what is in it (WeaponRays.h): on until somebody turns them off, and then as long as the kit is there.
bool shines(const world::IObject* kit);
void setShines(const world::IObject* kit, bool on);

// ---- for Kit alone
void placed(world::Kit& kit, world::IObject* recycleBin);       // updateUnlockStatus has put in what the mod says
void undress(world::Kit& kit);                                  // it goes back into the object cache: as the mod made it
void forget(const world::Kit& kit);                             // it is being deleted, and what is in it with it

// ---- for the things: where this one is, when it is not where its template says
int slotOf(const world::IObject* thing, int own);

} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_KITCONTENTS_H
