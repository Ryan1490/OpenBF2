// [CHOSEN, not recovered] docs/combat.md. What our pages show of a fight, on the engine's side: the numbers over whom he hits, what he has just lost
// himself, and who has killed him. pages/field.rml draws it; Game/Combat knows it.
#ifndef MENU_MODERN_FIGHTING_H
#define MENU_MODERN_FIGHTING_H

#include "ModernMenuGame.h"
#include "ModernMenuSpawning.h"

namespace dice {
namespace hfe {
namespace modern {
namespace fighting {

bool shows();                                   // something of it is to be seen now
bool covers();                                  // who has killed him is told: the HUD, which would say it again, makes room
bool holds();                                   // the page of the spawn waits until he has read it
int  watches();                                 // the player whom he wants to look at; -1: nobody
bool key(const std::string& name);              // of the keyboard, once when it goes down; true: it was for this
void skips();                                   // he opens the page of the spawn
modernmenu::RecordScreen record(const spawning::Help& help);            // of whoever he looks at: docs/records.md
modernmenu::FieldKiller killer(const spawning::Help& help);
modernmenu::FieldMoves  moves();                // asked for every picture

} // namespace fighting
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_FIGHTING_H
