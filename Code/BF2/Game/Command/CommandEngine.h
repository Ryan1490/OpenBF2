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
void send(const Order& order);

void received(const std::string& text);     // a kStateBlock
void leaves();                              // this client has left the server

} // namespace command
} // namespace hfe
} // namespace dice
