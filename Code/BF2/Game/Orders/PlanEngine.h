// [CHOSEN, not recovered] docs/battle-plan.md. The plan of a commander in a match (BattlePlan.h). The server has it, one for each side: it takes it from who holds the
// post, begins its steps, sends each squad its part as an order of the commander and uses the assets under the rules that hold for him. It tells his side
// what it may know: the commander and the leaders all of it, everybody else the step that is on, the enemy nothing.
#ifndef GAME_ORDERS_PLANENGINE_H
#define GAME_ORDERS_PLANENGINE_H

#include "BattlePlan.h"

namespace dice {
namespace hfe {
namespace plan {

// ---- the server

void step();                                // with every step of the match
void received(int connection, const unsigned char* data, unsigned int size);
void roundBegins();
bool isOn();                                // openbf2.command.plans

// ---- this client

struct Shown
{
    bool   served = false;                  // the server knows of plans
    bool   whole = false;                   // all of it; else only the step that is on, which is then the first one
    int    step = -1;                       // -1: it waits for the signal, or there is none
    double since = 0.0;                     // the clock of this computer when that step began
    unsigned int number = 0;                // another one each time something new has come in
    Plan   plan;
    std::vector<Part> then;                 // what squads do after what they do now, in this order for each
};

const Shown& shown();
void shownReceived(const unsigned char* data, unsigned int size);
void leaves();                              // another server, or none

enum Word { Begin, Signal, Wrong, Stop };       // Begin: the plan, and its first step at once
void send(Word word, const Plan* plan = 0);
// An order for after the one that lies there. `now`: that one, for a server that has not given it itself; null: there is none, and this one begins at once.
void then(const Part& next, const Part* now);
void thenNothing(int squad);                // an order of now takes the place of all that was to come

} // namespace plan
} // namespace hfe
} // namespace dice

#endif // GAME_ORDERS_PLANENGINE_H
