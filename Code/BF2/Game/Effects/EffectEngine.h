// [CHOSEN, not recovered] docs/effects.md. The fx. lines of the effects of a mod, one effect in the place of another, and a file of effects that is read into the running match.
#ifndef GAME_EFFECTS_EFFECTENGINE_H
#define GAME_EFFECTS_EFFECTENGINE_H

#include <string>

namespace dice {
namespace hfe {
namespace world { class IObjectTemplate; }

namespace effects {

// What makes the objects of this effect: itself, or the one that openbf2.effects.replace puts in its place. 0: itself. `meshes`: whether its models fly all the same.
world::IObjectTemplate* insteadOf(const world::IObjectTemplate& effect, bool& meshes);
std::string             script(const std::string& thing);           // the fx. lines of a template, for a file
float                   scaleOf(const std::string& effect);         // fx.scale: 1 without it
struct Habits;
const Habits*           habits(const std::string& weapon);          // fx.play and fx.heat, EffectStore.h; 0: it has none
unsigned                habitsVersion();                            // another one: what habits() said is old

#if !DEDICATED
// For as long as this one is there, the renderer makes its sources so large.
class Large
{
public:
    explicit Large(float scale);
    ~Large();

private:
    Large(const Large&);
    Large& operator=(const Large&);
    const float m_before;
};
std::string load(const std::string& file);      // openbf2.effects.load; what became of it
void        settle(float seconds);              // once a picture: the effects that others have asked for begin, and a file that was written since is read again
void        levelGone();
#endif

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTENGINE_H
