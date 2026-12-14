// [CHOSEN, not recovered] Scaffolding for Ryan1490/OpenBF2#1. No game required.
#include "../Instrumentation/Hooks.h"
#include <windows.h>
#include <cstring>

int main(int argc, char** argv)
{
    if (argc == 2 && !std::strcmp(argv[1], "burst")) {
        for (int i = 0; i < 20000; ++i) OBF2_FRAME(true);
        return 0;
    }
    OBF2_SPAWN();
    OBF2_HEALTH(1.0f, false, false);
    OBF2_HIT(false);
    for (int i = 0; i < 120; ++i) {
        if (i == 30) { OBF2_HIT(true); OBF2_HEALTH(0.15f, true, false); }
        if (i == 50) OBF2_DEATH();
        if (i == 75) { OBF2_SPAWN(); OBF2_HIT(false); OBF2_HEALTH(1.0f, false, false); }
        OBF2_FRAME(true);
        Sleep(10);
    }
    return 0;
}
