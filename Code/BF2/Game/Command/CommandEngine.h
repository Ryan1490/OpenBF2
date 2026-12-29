#pragma once
// [CHOSEN, not recovered] docs/bot-commander.md: the command of a team as this client knows it, for the pages. Ask
// state() each time a page is drawn; send() what the player asks for. Without a server that speaks, both do nothing.

#include "CommandLink.h"

namespace dice {
namespace hfe {
namespace command {

const State& state();                       // `speaks` is false until the server has said something
unsigned int stateNumber();                 // another one each time something new has come in
int secondsLeft(int told);                  // of a countdown in state(): the server says it once, and again when it is over
double stateAge();                          // seconds since the server has said it, to the fraction of a picture
// Of its own side, where that craft is when this picture is drawn: ZoneState::id. False: it stands still, or is not there.
bool zoneNow(int id, double& x, double& z);
bool droneNow(float& x, float& z, float& metres);          // droneCircle, likewise
void send(const Order& order);

void received(const std::string& text);     // a kStateBlock
void leaves();                              // this client has left the server

// Where the game draws its small map, in parts of the screen, for what a page of ours writes over it. False: it has not for a while.
void mapDrawn(float x, float y, float wide, float high);
// What the game writes on that map itself while somebody jams it, in the language of the pages.
const std::wstring& mapWord();
void setMapWord(const std::wstring& word);
bool mapDrawnAt(float& x, float& y, float& wide, float& high);

} // namespace command
} // namespace hfe
} // namespace dice
