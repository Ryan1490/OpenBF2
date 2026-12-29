// [CHOSEN, not recovered] docs/commander.md, "What the drone shows". Whom the server has measured for this player, for the map of the HUD and for those of our pages
// alike, with the beams that go over them (SweepShow.h).
#ifndef MENU_MAPCONTACTS_H
#define MENU_MAPCONTACTS_H

#include "SweepShow.h"
#include "../Game/Command/ScanLine.h"

namespace dice {
namespace hfe {
namespace contacts {

const std::vector<Shown>& shown();              // at this moment; the same ones for a whole picture
const Shown* of(unsigned int key);              // 0: there is none
bool beam(int zone, double& degrees);           // where the beam of that zone (command::ZoneState::id) points now, clockwise from north; false: it has none that goes round
bool swing(int zone, double& degrees);          // likewise of a cone: how far it is from the middle of it, clockwise
bool pulse(int zone, double& way, double& rest);        // of one that looks in pulses: how far its wave has come, 0 to 1, and once it is at the edge how much of the wait is over
// The line of a scan that the server sends over the level for him: where it stands now, and whether it is on its way back. False: there is none.
bool scan(command::scan::Line& line, double& at, bool& returns);
int  changes();                                 // grows when the list of them is another one

} // namespace contacts
} // namespace hfe
} // namespace dice

#endif // MENU_MAPCONTACTS_H
