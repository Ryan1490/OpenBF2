// [CHOSEN, not recovered] docs/retail-fixes.md: The speed of a vehicle in kilometres an hour.
#undef NDEBUG                   // these checks are asserts, also in an optimized build
#include "../BF2/Menu/Speedometer.h"

#include <cassert>
#include <cstdio>
#include <limits>

using namespace dice::hfe;

int main()
{
    assert(speedometer::shown(10.0) == 36);             // retail says 100
    assert(speedometer::shown(13.8) == 50);             // a tank of AIX at its fastest, 130 in retail
    assert(speedometer::shown(0.0) == 0 && speedometer::shown(0.15) == 0 && speedometer::shown(0.3) == 1);
    assert(speedometer::shown(125.0) == 450);
    assert(speedometer::shown(std::numeric_limits<double>::quiet_NaN()) == 0 && speedometer::shown(-1.0) == 0);
    std::puts("Speedometer OK: km/h, and 0 at rest");
    return 0;
}
