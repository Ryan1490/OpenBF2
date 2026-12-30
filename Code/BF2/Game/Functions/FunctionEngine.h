// [CHOSEN, not recovered] docs/mod-functions.md. Where the functions of OpenBF2 are asked for, and the lines that make them be there: openbf2.con beside the other files
// of a mod, its GameLogicInit.con, the Init.con of a level. Both images.
#ifndef GAME_FUNCTIONS_FUNCTIONENGINE_H
#define GAME_FUNCTIONS_FUNCTIONENGINE_H

#include "FunctionBook.h"

namespace dice {
namespace hfe {
namespace functions {

const Book& book();
inline bool   has(Id id) { return book().has(id); }                 // the mod, or this level, has written it
inline bool   on(Id id) { return book().on(id); }
inline double number(Id id) { return book().value(id); }

// Once its archives are there: runs openbf2.con of the mod, and looks for the folders that say it all by themselves.
void readMod(bool last = true);         // last: false when the renderer has yet to bring its own lines, and the file will be read again
bool readsMod();                                                // it is being read now: for the lines that stand nowhere else
void means(Id id, double value);                                // the script that is being read has a line that can mean nothing else. One for the function itself goes before it
void complain(const std::string& line, const std::string& what);    // about a line "openbf2.<line>" of the file that is being read, once
void modScripts(bool run);                  // GameLogicInit.con
void levelBegins();                         // what is said until levelScriptsRan() holds as long as the level
void levelScriptsRan();
void levelEnds();

// The host of a match on this computer: what has been chosen on the page. A dedicated server speaks with its settings and its console.
void host(Id id, double value);
void hostIsGone();

// Whether a line that changes the rules counts now: from a file of the mod or of a level, from a dedicated server, or in a trial of the engine (OPENBF2_CONSOLE_LINES=1).
bool listens();

} // namespace functions
} // namespace hfe
} // namespace dice

#endif // GAME_FUNCTIONS_FUNCTIONENGINE_H
