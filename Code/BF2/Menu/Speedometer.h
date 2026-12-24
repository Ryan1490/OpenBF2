// [CHOSEN, not recovered] docs/retail-fixes.md: The speed of a vehicle in kilometres an hour.

#ifndef MENU_SPEEDOMETER_H
#define MENU_SPEEDOMETER_H

namespace dice {
namespace hfe {
namespace speedometer {

// Kilometres an hour for metres a second. What stands on its springs moves by a few centimetres: that is no speed.
inline int shown(double speed)
{
    if (!(speed > 0.0) || speed > 1.0e5)
        return 0;
    return speed < 0.2 ? 0 : static_cast<int>(speed * 3.6 + 0.5);
}

} // namespace speedometer
} // namespace hfe
} // namespace dice

#endif // MENU_SPEEDOMETER_H
