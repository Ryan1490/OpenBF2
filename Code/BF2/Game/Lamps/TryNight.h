// [CHOSEN, not recovered] docs/lamps.md. openbf2.lamps.night: the level without its sun, to try lamps, flashes and fires by, on this computer alone. It is not a night of the game: bots see as they did.
#ifndef GAME_LAMPS_TRYNIGHT_H
#define GAME_LAMPS_TRYNIGHT_H

#include <string>

namespace dice {
namespace hfe {
namespace lamps {

std::string tryNight(bool on);          // what is wrong, if anything
bool        nightIsTried();
void        nightGone();                // with its level

} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // GAME_LAMPS_TRYNIGHT_H
