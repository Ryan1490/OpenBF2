// [CHOSEN, not recovered] docs/orders.md. The game's side of the radio: what waits for an answer of a leader or of a commander, the two keys that give
// it, what he is told, and the line in which two letters of a squad and of a place are an order. Which message a key answers: Game/Orders/RadioList.h.
#ifndef MENU_MODERN_MODERNMENURADIO_H
#define MENU_MODERN_MODERNMENURADIO_H

#include "ModernMenuGame.h"
#include "ModernMenuSpawning.h"
#include "../../Math/Vec3.h"
#include "../../Game/Orders/AskBook.h"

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

// What a leader asks his commander for, by the name of the asset: docs/squads.md, "What he asks for".
void asked(const std::string& what, const Vec3& at);           // he has just done so
void stands(const std::string& what, bool there, bool used);    // the request of the game for it: on the map, or gone; used: the commander has used one since
std::map<std::string, orders::AskTold> asks();                  // all that there is to say of them
void overheard(world::IPlayer& player, const std::string& text);        // by radio, somebody of his side
// Somebody of his side has told of an enemy, as the event has it: numbers of the network, 0: nobody that this client knows; type: as the rose of the game counts them.
void spotted(int spotter, int target, int type, const Vec2& at);
struct Spot { int number; double x, z, at; };                   // at: seconds, as since()
const std::vector<Spot>& spots();                               // of the last seconds
double since(double at);
double timeLeft();                                              // seconds until this round is over; 0: it has no end

modernmenu::FieldRadio shown();
std::vector<modernmenu::FieldMessage> log();    // what he has been told in this match, the last one at the end
void words(const std::vector<std::string>& deeds, const std::vector<std::string>& means);          // in his language: what the line knows

} // namespace radio
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_MODERNMENURADIO_H
