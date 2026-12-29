// [CHOSEN, not recovered] docs/effects.md. The fx. lines of the effects of a mod, one effect in the place of another, and a file of effects that is read into the running match.
#ifndef GAME_EFFECTS_EFFECTENGINE_H
#define GAME_EFFECTS_EFFECTENGINE_H

#include <string>

namespace dice {
namespace hfe {
struct EffectLines;
namespace world { class IObject; class IObjectTemplate; }

namespace effects {

// What makes the objects of this effect: itself, or the one that openbf2.effects.replace puts in its place. 0: itself. `meshes`: whether its models fly all the same. `unseen`: itself, for its
// sounds and for what it does alone, since another one shows what there is to see of this explosion.
world::IObjectTemplate* insteadOf(const world::IObjectTemplate& effect, bool& meshes, bool& unseen);
std::string             script(const std::string& thing);           // the fx. lines of a template, for a file
float                   scaleOf(const std::string& effect);         // fx.scale: 1 without it
struct Habits;
const Habits*           habits(const std::string& weapon);          // fx.play and fx.heat, EffectStore.h; 0: it has none
unsigned                habitsVersion();                            // another one: what habits() said is old
struct Tracer;
struct Marked;
const Tracer*           tracerOf(const std::string& round);         // the lines tracer. of it, 0: none; EffectStore.h
const Marked*           markOf(const std::string& effect);          // fx.mark, 0: none
struct Hides;
const Hides*            hidesOf(const std::string& effect);         // fx.hides, 0: what its particles say
struct Dust;
const Dust*             dustOf(const std::string& effect);          // fx.cloud, 0: none
bool                    anyDust();                                  // some effect of the mod has some
const std::string*      insteadOfBoth(const std::string& round, const std::string& ground);     // the one that the mod has for the effects of a round and of the ground, 0: none
const EffectLines*      linesOf(const std::string& source);         // the fx. lines of a source of particles, 0: none
bool                    anyHeat();                                  // some effect goes by the heat of the barrel that it hangs on

#if !DEDICATED
// Where a round explodes two effects begin: that of the ground (MaterialManager) and its own (detonation.endEffectTemplate). For as long as one of these is there, the next effect that is made is the
// one or the other of `round`, and "openbf2.effects.replace <its own>+<that of the ground> <new>" may put one in the place of both. `round`: 0 or no round at all is well too.
class Explosion
{
public:
    enum Part { Ground, Own };
    Explosion(const world::IObject* round, Part part);
    ~Explosion();

private:
    Explosion(const Explosion&);
    Explosion& operator=(const Explosion&);
};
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
void        carried(const void* source, world::IObject& by);        // a source of particles that this effect has made: fx.beam does not end at what carries it
std::string load(const std::string& file);      // openbf2.effects.load; what became of it
void        settle(float seconds);              // once a picture: the effects that others have asked for begin, and a file that was written since is read again
void        levelGone();
#endif

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTENGINE_H
