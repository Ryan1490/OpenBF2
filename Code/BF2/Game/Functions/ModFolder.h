// [CHOSEN, not recovered] docs/mod-functions.md, "The folder OpenBF2". All that a mod has for this engine alone can stand in one folder of it, <mod>/OpenBF2. The original game
// never opens it, and no file of the mod needs a line for it: without the folder the mod is what it was.
#ifndef GAME_FUNCTIONS_MODFOLDER_H
#define GAME_FUNCTIONS_MODFOLDER_H

#include <string>

namespace dice {
namespace hfe {
namespace modfolder {

// Its scripts. Each runs right after the one of the mod that is named here, and has the last word therefore.
enum Script
{
    Functions,          // openbf2.con: which functions the mod has, a line each. One beside Init.con, from before there was this folder, runs after it
    GameLogic,          // GameLogic.con, after GameLogicInit.con
    Bots,               // Bots.ai, after AI/AIDefault.ai
    Sound,              // Sound.con, after Settings/Sound.con
    kScripts
};

const char* nameOf(Script script);          // "OpenBF2/Bots.ai": for who has to write a line there
// Where it is, from the folder of the game: "mods/bf2/OpenBF2/Bots.ai". Empty: there is none.
std::string pathOf(Script script);
std::string olderFunctions();               // likewise the openbf2.con beside Init.con
void        run(Script script);             // nothing where it is not there
std::string textOf(Script script);          // of the folder alone; empty: it is not there

// Its archives: Objects_server.zip, Objects_client.zip, Menu_server.zip and the like, by what stands before the _. After those of the mod, whose files go before.
void mountArchives();

} // namespace modfolder
} // namespace hfe
} // namespace dice

#endif // GAME_FUNCTIONS_MODFOLDER_H
