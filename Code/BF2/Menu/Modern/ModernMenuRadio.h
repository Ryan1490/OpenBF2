// [CHOSEN, not recovered] docs/orders.md. The game's side of the radio: what waits for an answer of a leader or of a commander, the two keys that give
// it, what he is told, and the line in which two letters of a squad and of a place are an order. Which message a key answers: Game/Orders/RadioList.h.
#ifndef MENU_MODERN_MODERNMENURADIO_H
#define MENU_MODERN_MODERNMENURADIO_H

#include "ModernMenuGame.h"
#include "ModernMenuSpawning.h"

namespace dice {
namespace hfe {
namespace modern {
namespace radio {

void begins();                                  // the HUD asks us from now on
void frame(const std::shared_ptr<const modernmenu::MapCard>& card, const spawning::Help& help);     // once for each picture
bool key(const std::string& name);              // yes, no, the next one, the line
bool offered();                                 // there may be something to show: the page of the match is asked for it
bool writes();                                  // the line is open: every key is for it
void typed(int key);                            // a virtual key: enter, escape, backspace, the arrows
void character(wchar_t letter);
void closes();
void answered(int squad, bool yes);             // its leader, to the commander: he takes the order, or he does not
void sent(int squad);                           // the commander has just given it one
bool agreed(int squad);                         // its leader has taken the last one

modernmenu::FieldRadio shown();
std::vector<modernmenu::FieldMessage> log();    // what he has been told in this match, the last one at the end
void words(const std::vector<std::string>& deeds, const std::vector<std::string>& means);          // in his language: what the line knows

} // namespace radio
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_MODERNMENURADIO_H
