// [CHOSEN, not recovered] docs/effects.md. An effect of the mod before the player's eyes, once or again and again, standing or flying past like a missile: for whoever makes one.
// Only in a match of this computer. Nothing of it is saved or sent.
#ifndef GAME_EFFECTS_EFFECTBENCH_H
#define GAME_EFFECTS_EFFECTBENCH_H

#include "../../Math/Vec3.h"

#include <list>
#include <string>

namespace dice {
namespace hfe {
class ConsoleObject;

namespace effects {

struct Trial
{
    std::string effect;
    float ahead = 12.0f;                // metres from the eye, on the ground
    float speed = 0.0f;                 // metres a second; above 0 it comes from behind and flies past
    float every = 0.0f;                 // seconds until it is played again; 0: once
    bool  fixed = false;                // at `at` in the world, and those before it stay: a lamp here, a fire there
    float at[3] = { 0.0f, 0.0f, 0.0f };
};

std::string play(const Trial& trial);   // what became of it, for the console
// The smoke of a round (ObjectTemplate.smoke), so many metres before the eye or at a place, x/y/z.
std::string smoke(const std::string& round, const std::string& place);
void        stop();
void        again();                    // the last one once more, with what its files say now
bool        put(const std::string& effect, const Vec3& at, const Vec3& up);     // plays one there, once. False: there is none of the name
void        frame(float seconds);       // once a picture, when the view of it is known

std::list<ConsoleObject*>& consoleObjects();    // openbf2.effects.*, ObjectTemplate.fx.*: EffectEngine.cpp

} // namespace effects
} // namespace hfe
} // namespace dice

#endif // GAME_EFFECTS_EFFECTBENCH_H
