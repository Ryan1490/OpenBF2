// [CHOSEN, not recovered] docs/pages.md, "What is heard": the sounds that contents.con and a mod name for the pages, on the side of the engine.
#ifndef MENU_MODERN_HEARD_H
#define MENU_MODERN_HEARD_H

#include <string>

namespace dice {
namespace hfe {
namespace modern {
namespace heard {

// A name of Menu/MenuSounds.con or of GameSounds.con, a file of the mod or of ours (several with commas: another one each time), or none. What it is called for the
// engine, which has made it if it was a file; empty: there is nothing to play, and a mod that has named something else is told so once.
std::string known(const std::string& name, double volume, bool loops = false);

void play(const std::string& name, double volume);
void begin(const std::string& name, double volume);         // until end()
void end(const std::string& name);

} // namespace heard
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_HEARD_H
