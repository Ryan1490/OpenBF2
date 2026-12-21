// [CHOSEN, not recovered] Not in Battlefield 2 1.50: the mouse through Windows' raw input (WM_INPUT) instead of retail's
// DirectInput buffer of 128 events, which loses a whole poll when a fast mouse overflows it. docs/controls.md
//
// From BF2CE's MouseDevice.cpp (AndreasLauvhjell/OpenBF2CE, 0b8434853, GPL-3.0). New here: it can be switched while the
// game runs, and a refusal of Windows leaves the player on DirectInput.

#ifndef IO_INPUT_RAWMOUSE_H
#define IO_INPUT_RAWMOUSE_H

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include <list>

namespace dice {
namespace hfe {
namespace io {
namespace raw_mouse {

bool wanted();
void want(bool on);

} // namespace raw_mouse
} // namespace io
} // namespace hfe
} // namespace dice

#if defined(_WIN32) && defined(DIRECTINPUT_VERSION)     // for MouseDevice.cpp, which has both headers

namespace dice {
namespace hfe {
namespace io {
namespace raw_mouse {

bool usable();                              // wanted, and Windows has not refused it
bool begin(bool exclusive);                 // on the window of the game; false when Windows refuses
void end();
bool active();
void setExclusive(bool exclusive);

// The reports since the last call, as DirectInput would have given them. `time` is that of the poll, on the clock of the
// reports. False when the window lost the focus since: the state of the buttons is then unknown.
bool take(std::list<DIDEVICEOBJECTDATA>& events, unsigned long& time);

} // namespace raw_mouse
} // namespace io
} // namespace hfe
} // namespace dice

#endif

#endif // !DEDICATED

#endif // IO_INPUT_RAWMOUSE_H
