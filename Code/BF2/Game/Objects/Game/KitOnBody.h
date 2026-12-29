// [CHOSEN, not recovered] docs/kits.md, "On who has fallen". In the original the server puts the kit of a man on the ground as soon as his body lies still, though a medic can
// still help him: his pack, his helmet and most of what he wears are gone at once. With openbf2.kits.staysOn the kit lies there as ever, for whoever takes it, but is seen on the
// body until somebody has taken it or the body is away. A picture and nothing else: the server knows nothing of it, and neither does a client of the original game.
#ifndef GAME_OBJECTS_GAME_KITONBODY_H
#define GAME_OBJECTS_GAME_KITONBODY_H

namespace dice {
namespace hfe {
namespace world {

class IObject;
class Kit;
class Soldier;

namespace onbody {

// Kit::handleDrop, before the kit is a bag: what `from` wears is drawn on him from now on, if he has fallen. True: the bag is not to be seen meanwhile.
bool stays(Kit* kit, IObject* from);

void taken(Kit* kit);                       // somebody has it: the body is without
void expired(Kit* kit);                     // nobody has taken it, and its time on the ground is over: the body stays as it is

void gone(IObject* body);                   // or he has stood up and has a kit again. One that still lies there is a bag from now on
void follow(Soldier* body);                 // before every picture

} // namespace onbody
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_KITONBODY_H
