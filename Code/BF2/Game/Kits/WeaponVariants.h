// [CHOSEN, not recovered] docs/accessories.md. Weapons with accessories on them, made while the game runs: the files of the weapon are read
// again under another name, with what the accessories change in them (Accessories.h).
#ifndef GAME_KITS_WEAPONVARIANTS_H
#define GAME_KITS_WEAPONVARIANTS_H

#include "Accessories.h"
#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
class SoundObjectTemplate;
namespace world { class IObject; class IObjectTemplate; }
namespace kits {

const Rack& rack();                             // of the mod: Menu/Accessories/*.con, in the order of their names

// This weapon with those: one that the mod has, or one that is made now. Null when that cannot be: then the weapon as it is.
const world::IObjectTemplate* variantOf(const std::string& weapon, const std::vector<std::string>& accessories);

// While a level loads, after its scripts. The engine reads the meshes and the sounds of what has been made by then, and forgets all others: what
// only a file of ours or an accessory brings would be neither seen nor heard. Each accessory is made once on each weapon that takes it; what a
// weapon with several of them needs is there then.
void preCache(const world::IObjectTemplate* thing);
void preCacheVariants(const std::vector<std::string>& weapons);

// Of a weapon that was made here the one that it was made from; any other is its own. For whoever counts hits, tells other computers
// which weapon it was, or asks a script of the mod.
const world::IObjectTemplate* baseOf(const world::IObjectTemplate* weapon);

const std::vector<std::string>& accessoriesOn(const world::IObjectTemplate* weapon);     // that was made here

// The game looks for the sounds of a weapon by its name, S_<weapon>_Fire1P. One that was made here has those of the weapon it was made from, or of the
// accessory that changes them. Null: none, or it was not made here.
SoundObjectTemplate* soundOf(const world::IObjectTemplate* weapon, const std::string& which);

// Of any weapon, also of a variant that the mod has: which one it is, with what on it, and the weapon of the mod whose mesh one sees.
struct What
{
    std::string              weapon;
    std::vector<std::string> with;
    std::string              mesh;
};
What whatIs(const world::IObjectTemplate* weapon);

// How a weapon that was made here moves in the view when he aims, because he looks through something else than its own sights: right, up and
// ahead in metres, and round his eye with the nose down, in degrees. False: not at all.
bool aimOf(const world::IObjectTemplate* weapon, float (&shift)[4]);

// A part of a weapon that was made here, on the mesh of the weapon that is drawn now: his own, or that of the `others`, which lies elsewhere in its
// space. By how much is measured once.
void standOn(const world::IObject& weapon, world::IObject& part, void* weaponGeometry, void* partGeometry, bool others);

// How far the mesh of a weapon for the others lies from the one in his own hands, in its space. False: they are not loaded yet.
bool othersAway(const world::IObject& weapon, Vec3& away);

// Once a level is loaded: from then on the renderer gets the dot in the sight of the weapon in the player's hands (RendMisc/SightDot.h).
void dotsBegin();

void variantsEnd();                             // the templates of the level go, and these with them

} // namespace kits
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_WEAPONVARIANTS_H
