// [CHOSEN, not recovered] docs/commander.md, "What the drone shows". Whom the server has measured for this player, for the map of the HUD and for those of our pages
// alike, with the beams that go over them (SweepShow.h).
#ifndef MENU_MAPCONTACTS_H
#define MENU_MAPCONTACTS_H

#include "SweepShow.h"

namespace dice {
namespace hfe {
namespace contacts {

const std::vector<Shown>& shown();              // at this moment; the same ones for a whole picture
const Shown* of(unsigned int key);              // 0: there is none
bool beam(int zone, double& degrees);           // where the beam of that zone (command::ZoneState::id) points now, clockwise from north; false: it has none that goes round
int  changes();                                 // grows when the list of them is another one

} // namespace contacts
} // namespace hfe
} // namespace dice

#endif // MENU_MAPCONTACTS_H
