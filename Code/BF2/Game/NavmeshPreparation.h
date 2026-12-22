// [CHOSEN, not recovered] docs/navmesh.md. Gives the levels of a mod a navigation mesh of their own, AI/Navmesh.bin beside their
// archives. The dedicated server does it: `+prepareNavmeshes all`, or the names of some levels with commas between them. It starts
// itself once for each level, so that one that cannot be loaded does not stop the others. The menu and the editor start that server.

#ifndef GAME_NAVMESHPREPARATION_H
#define GAME_NAVMESHPREPARATION_H

#include <string>
#include <vector>

#include "NavmeshProgress.h"

namespace dice {
namespace hfe {
namespace ai { struct NavmeshPrepared; }
namespace navmesh {

// What the player of this machine has chosen in the menu: a mesh is made while the game loads a level that has none.
bool isChosen();
// Whether the mod goes by such a mesh at all: its AI/AIDefault.ai says so. The game never reads one otherwise.
bool isUsed();

// Whether this process was started for one level alone; `named` when that level gets another mesh in place of the one it has.
bool isChild();
bool isNamed();
void progress(int done, int count);
// Writes down what came of it, and ends this process.
void finish(const ai::NavmeshPrepared& result);

#if DEDICATED
// What the command line asks for.
void ask(const std::string& levels);            // +prepareNavmeshes
void become(const std::string& level);          // +navmeshLevel <name>:<size>:<0|1: named>, which the server gives itself
bool isAsked();
// Makes them all, one process after the other; what the server returns: 0, or 1 when one of them failed.
int run(const std::string& commandLine);
// In the process of one level, once the settings files have their names: whatever the server here is set up for, the level is loaded
// with none of it (a server for the internet does not even start without its services).
void leaveSettings();
// The same process, before it opens its port: that level alone, for nobody on the network.
void takeOver();
// Once a frame there: the mesh should have been made while the level was loaded.
void frame();
#endif

// ---- from the menu and the editor

// Whether the server that does it lies beside this program; `why` says what is missing.
bool canStart(std::string& why);
// "all", or names with commas between them; for the mod of this process.
bool start(const std::string& levels, std::string& why);
// By this program or another.
bool isRunning();
// Whoever started it. The levels that are done keep theirs.
void stop();
// How far it is, or how the last one ended. False when there is nothing to say.
bool look(Progress& progress);
// Those of the mod that bots play, in its own order. `hasMesh` says what lies beside their archives, which stay closed here.
std::vector<LevelFound> levels();
bool hasMesh(const std::string& level);

} // namespace navmesh
} // namespace hfe
} // namespace dice

#endif
