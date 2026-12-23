// [CHOSEN, not recovered] docs/modern-menu.md. How busy this computer is, for who sets the picture to what it can do. It is looked at once a
// second, by a thread of its own, and only as long as somebody asks.
#ifndef GAME_MACHINEWATCH_H
#define GAME_MACHINEWATCH_H

#include <string>

namespace dice {
namespace hfe {
namespace machinewatch {

struct Load
{
    std::string  processor;                 // "AMD Ryzen 7 5800X 8-Core Processor", without the blanks around it
    unsigned int threads = 0;
    int          processorUse = -1;         // percent, of all of it; -1: not known yet
    int          cardUse = -1;              // percent of its 3D part, by whatever program; -1: Windows does not tell
    unsigned int memory = 0, memoryUsed = 0, memoryOfGame = 0;      // megabytes
};

Load now();                                 // at once: what was seen last

} // namespace machinewatch
} // namespace hfe
} // namespace dice

#endif // GAME_MACHINEWATCH_H
