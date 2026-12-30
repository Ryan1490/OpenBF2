// [TEMP] [CHOSEN, not recovered] Content-free checks of how long ago a click was (IO/Input/ClickMoment.h).
#include "../BF2/IO/Input/ClickMoment.h"

#include <cmath>
#include <cstdio>

using dice::hfe::io::clickAge;

namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}
bool steps(float age, float wanted) { return std::fabs(age * 30.0f - wanted) < 0.0001f; }
}

int main()
{
    check(steps(clickAge(1.0f, 0), 0.0f), "clicked right before the step: he saw the last one");
    check(steps(clickAge(0.0f, 0), 1.0f), "clicked right after a step");
    check(steps(clickAge(0.25f, 0), 0.75f), "in between");
    check(steps(clickAge(1.08f, 0), 0.0f), "a late frame does not see the future");
    check(steps(clickAge(-0.1f, 0), 1.0f), "nor an early one more than a step back");
    check(steps(clickAge(0.5f, 1), 1.5f), "the second click of one step waits for the next");
    check(steps(clickAge(0.0f, 7), 2.0f), "never more than two");
    check(steps(clickAge(0.5f, -3), 0.5f), "a counter that began again counts for nothing");
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
