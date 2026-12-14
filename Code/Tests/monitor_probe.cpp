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
        if (i==0 || i==10 || i==20) {
            const float xyz[]={float(i),0,0};
            obf2diag::OpenBF2MonitorBehaviour(9,7);
            obf2diag::bot(9,1,i<20,80,"test_bot",xyz);
        }
        if (!i && obf2diag::beginView()) {
            const float m[16] = {};
            const float controlled[] = {3,4,0};
            obf2diag::control(25,"sample",controlled);
            obf2diag::camera(m,1,controlled);
            obf2diag::renderRange(500,600);
            obf2diag::beginSelection(true);
            obf2diag::rejected(99,1);
            obf2diag::spatial(true,62,69,3,false);
            obf2diag::grid(true,0,0,0,500,66);
            obf2diag::vehicle(42,"test_pco",6,8,0,obf2diag::FadeZero);
            for (unsigned j=0; j<65; ++j)
                obf2diag::vehicle(43+j,"test",0,0,0,obf2diag::Accepted,0.5f);
            obf2diag::terrain(19);
            obf2diag::endView();
            obf2diag::control(25,"sample",controlled);
            obf2diag::control(0,"",nullptr);
        }
        if (i == 30) { OBF2_HIT(true); OBF2_HEALTH(0.15f, true, false); }
        if (i == 50) OBF2_DEATH();
        if (i == 75) { OBF2_SPAWN(); OBF2_HIT(false); OBF2_HEALTH(1.0f, false, false); }
        OBF2_FRAME(true);
        Sleep(10);
    }
    return 0;
}
