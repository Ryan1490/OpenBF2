// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Only used by the instrumented client.
#pragma once
#include "Hooks.h"
namespace obf2diag {
enum MotionPhase { Enter, Dragged, Impulse, Integrated, Damped };
bool motionDue(unsigned owner, unsigned tick) noexcept;
void motion(unsigned owner, MotionPhase phase, const Visibility& data) noexcept;
}
