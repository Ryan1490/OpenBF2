#include "TrueRandom.h"

#include "SimulatedClock.h"   // [CHOSEN] BF2_SIM_CLOCK, server measurements only

#include <cstdlib>
#include <ctime>

namespace dice { namespace hfe {

// Local BSS symbol in the original ELF.
static bool trueRandom_initialized = false;

// ELF 0x083AF610.
void TrueRandom::init()
{
    std::srand(simclock::running() ? simclock::state().seed + 1u : static_cast<unsigned int>(std::time(0)));
    trueRandom_initialized = true;
}

// ELF 0x083AF640.
bool TrueRandom::random(unsigned char* bytes, int count)
{
    for (int i = 0; i < count; ++i)
        bytes[i] = static_cast<unsigned char>(between(0, 255));
    return true;
}

// ELF 0x083AF690. The ELF's scale is exactly 2^-31, the float-rounded 1/RAND_MAX.
float TrueRandom::random()
{
    if (!trueRandom_initialized)
        init();
    return static_cast<float>(std::rand()) * (1.0f / static_cast<float>(RAND_MAX));
}

// ELF 0x083AF6D0. An unordered probability still samples, then compares false.
bool TrueRandom::doIt(float probability)
{
    if (probability <= 0.00001f)
        return false;
    return probability >= random();
}

// ELF 0x083AF710. Truncates the scaled difference before adding the lower endpoint.
int TrueRandom::between(int minimum, int maximum)
{
    const float difference = static_cast<float>(maximum - minimum);
    return static_cast<int>(random() * difference) + minimum;
}

// ELF 0x083AF750.
float TrueRandom::between(float minimum, float maximum)
{
    const float difference = maximum - minimum;
    return random() * difference + minimum;
}

} }
