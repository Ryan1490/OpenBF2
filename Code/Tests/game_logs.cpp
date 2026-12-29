// [CHOSEN, not recovered] Core/GameLogs.h: a log of the game has an end, however long a server runs.
#undef NDEBUG                   // these checks are asserts, also in an optimized build
#include "../BF2/Core/GameLogs.h"

#include <cassert>
#include <cstdio>
#include <string>

using namespace dice::hfe;

int main()
{
    const char* const name = "game_logs_check.log";
    std::FILE* const file = std::fopen(name, "w");
    assert(file && logHasRoom(file) && !logHasRoom(0));

    const std::string line(1000, 'x');
    long lines = 0;
    for (; logHasRoom(file) && lines < 200000; ++lines)
    {
        std::fputs(line.c_str(), file);
        endLogLine(file);
    }
    const long full = std::ftell(file);
    assert(lines < 200000 && full >= kMostOfLog && full < kMostOfLog + 2000);
    assert(!logHasRoom(file));                  // and it stays so
    std::fclose(file);

    std::FILE* const again = std::fopen(name, "r");
    int said = 0;
    char read[1200];
    while (std::fgets(read, sizeof read, again))
        said += std::string(read) == "==== this file is full\n";
    std::fclose(again);
    std::remove(name);
    assert(said == 1);
    std::puts("game logs: ok");
    return 0;
}
