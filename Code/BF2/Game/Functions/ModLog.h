// [CHOSEN, not recovered] docs/mod-functions.md. OpenBF2.log: what the mod has said to OpenBF2, and what of it could not be used, for whoever makes the mod.
// It lies beside the other logs of the program (OpenBF2_server.log is that of a dedicated server), or in Documents/Battlefield 2 where that folder cannot
// be written. The console of Battlefield 2 throws away what is wrong with a line of a script, and nobody who starts the game with a double click sees the
// error output. Both images.
#ifndef GAME_FUNCTIONS_MODLOG_H
#define GAME_FUNCTIONS_MODLOG_H

#include <string>

namespace dice {
namespace hfe {
namespace modlog {

// Something in a file of the mod that could not be used; as printf, and it begins with what it is about: "Pages: ". On the error output each time, in the file once.
void wrong(const char* format, ...);

std::string where();                        // of the line that a script is at, "openbf2.con(12)"
void chapter(const std::string& title);     // of the file alone: the start of the program, a level
void note(const std::string& lines);        // likewise: what there is

// Lines of scripts that are only OpenBF2's (openbf2.*, pageBuilder.*, ObjectTemplate.asset.*, aiSettings.*, ...) and that the console has refused are told from
// now on, with the one that was probably meant. `silent`: the script that runs will run again when more of the engine is there.
void listen();
void silent(bool now);

} // namespace modlog
} // namespace hfe
} // namespace dice

#endif // GAME_FUNCTIONS_MODLOG_H
