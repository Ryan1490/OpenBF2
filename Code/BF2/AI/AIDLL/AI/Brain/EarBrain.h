#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md, "What they hear": what a bot has heard, and what a radar tells it. A clue is no contact: the
// place is a guess, nobody shoots at it, no cover is looked for against it and no way is planned round it. It turns his head.

#include <vector>

#include "HearingRules.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;
class Information;

namespace brain {

struct Clue
{
    unsigned int key = 0;                   // the same noise again: for his own book, says nothing about who it is
    Heard heard;
    Vec3 place = {0.0f, 0.0f, 0.0f};        // where he believes it to be, on the ground
    float off = 0.0f;                       // metres that may be wrong
    bool heavy = false;                     // the engine or the gun of a tank
};

float earshotOf(Bot* bot, bool shotAt = false);       // the share of what a noise carries at which he still hears it, now; `shotAt`: whatever he does himself
void listen(BotMain* bot, Information* own);
const std::vector<Clue>& cluesOf(Bot* bot);
// The one he looks to now, 0 without one; `steps`: the nearest that somebody on foot makes, whether he looks to it or not.
const Clue* clueFor(Bot* bot, bool steps = false);
void forgetClues();                         // a new map

struct EarStats { int heard = 0, startled = 0, found = 0, quiet = 0; };     // `quiet`: rounds that came in without a shot he could hear
EarStats& earStats(int side);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
