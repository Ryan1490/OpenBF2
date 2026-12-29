#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: the two statements of the brain's own plans. They last as long as the
// brain has the bot and ask it every frame where he walks to and where he looks, so that a new decision neither
// stops him nor turns his head.

#include "../AIBotActionPlan/BAPAMoveToFinding.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotScript;

namespace brain {

const int kPattern = 9001;                  // no plan generator has these ids; 9000 is gadget's
const int kLookPattern = 9002;

// Walks to walksTo(bot): by the mesh, the last metres straight, so that he ends up behind the corner and not a
// step before it. While he is told to stand he stands, and the statement goes on.
class WalkAsTold : public BAPAMoveToFinding
{
public:
    WalkAsTold(Bot* bot, const Vec3& from, float speed, unsigned long long controls, int patternId);
    virtual int update(Vec2& point, bool& reached, bool& stop, float slice);
    int goes(Vec2& point, bool& stop, float slice);
    virtual bool isFinished(Bot*) { return false; }
    virtual bool getIsSprinting() { return false; }      // drives() says it

private:
    Bot* m_who;
    Vec2 m_way;                             // the direction of his last step
    double m_refused;                       // when the mesh last had no way
    const char* m_how;                      // by what he goes
    double m_edge;                          // since when he waits before a drop, < 0: he does not
};

WalkAsTold* walkAsTold(Bot* bot, int patternId);
bool overTheEdge(Bot* bot, const Vec2& way);         // one step more that way and he falls, and it is not what his way asks for
const char* feetSay(Bot* bot);              // for the statistics: by what his feet went lately
// Puts the gun back in his hands after a medikit, a grenade or a charge. Never ends.
BAPStatement* keepGun(int patternId);
// Presses what his tool wants while he is at work (WorkBrain.h). Never ends.
BAPStatement* useTools(int patternId);
// For his eyes while no plan of his aims: looks where gaze(bot) says.
BotScript* lookAsTold(Bot* bot);

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
