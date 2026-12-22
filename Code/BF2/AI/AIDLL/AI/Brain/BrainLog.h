#pragma once
// [CHOSEN, not recovered] docs/bot-brain.md: one log per layer, in the game's working directory. A file is only
// created once something is written to it, so a round under Legacy leaves none.

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

enum LogFile { LogBot, LogSquad, LogCommander, LogVehicle, LogStats, kLogs };

void say(LogFile file, const char* format, ...);
bool sayDue(unsigned int key, double period);      // at most once per `period` seconds of game time

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
