// [CHOSEN, not recovered] Scaffolding for Ryan1490/OpenBF2#1. No game required.
#include "../Instrumentation/Hooks.h"
#include "../Instrumentation/Motion.h"
#include "../Instrumentation/HudWatch.h"
#include "../Instrumentation/QuadTrace.h"
#include "../Instrumentation/SoundTrace.h"
#include <windows.h>
#include <cstring>

int main(int argc, char** argv)
{
    if (argc == 2 && !std::strcmp(argv[1], "burst")) {
        for (int i = 0; i < 20000; ++i) OBF2_FRAME(true);
        return 0;
    }
    // [CHOSEN, not recovered] Test both filters and the distinction between
    // allocation and a positive source level without a device or any game data.
    if (auto* audio = soundtrace::channel()) {
        InterlockedIncrement(&audio->generation);
        int count = 0, used = 0;
        for (int i = 0; i < 3; ++i) {
            soundtrace::Entry e{};
            e.key = &audio->entries[i];
            soundtrace::copy(e.name, i == 0 ? "Test_Fire1P" : i == 1 ? "Test_Fire3P" : "Unrelated");
            soundtrace::copy(e.family, i == 1 ? "weapon" : "heavy");
            soundtrace::copy(e.automatic, "weapon");
            soundtrace::copy(e.role, "shot");
            e.flags = soundtrace::Path;
            if (!soundtrace::publish(audio, e, count, used)) return 4;
        }
        audio->count = count;
        audio->textBytes = used;
        InterlockedIncrement(&audio->generation);
        for (auto* e : {&audio->entries[0], &audio->entries[1], &audio->entries[2]}) {
            for (auto stage : {soundtrace::Request, soundtrace::NoVoice, soundtrace::Request,
                               soundtrace::Voice, soundtrace::Level})
                soundtrace::emit(stage, 10, e, nullptr, 0, "test/shot.wav", 2, 25, 0.4f, 0.7f);
        }
    }
    obf2diag::Visibility sample={};
    std::memcpy(sample.name,"demo_vehicle",12);
    sample.data[0]=80; sample.data[1]=-120; sample.data[2]=-1;
    sample.data[3]=42; sample.data[4]=512; sample.data[5]=85;
    sample.data[15]=77;
    obf2diag::armor(123,obf2diag::BeforeWreck,sample);
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Synthetic chassis in critical state.
    obf2diag::Visibility functional={{.3f,.3f,1,2,.5f,0,77,1,15,1,0},{}};
    obf2diag::functionalDamage(123,0,functional);
    if (obf2diag::motionDue(123,77)!=obf2diag::armorEnabled() ||
        obf2diag::motionDue(123,80)!=obf2diag::armorEnabled() ||
        obf2diag::motionDue(123,81) || obf2diag::motionDue(379,77)) return 3;
    if (obf2diag::motionDue(123,77)) {
        obf2diag::Visibility state={};
        state.data[0]=2.125f; state.data[9]=-2.f; state.data[15]=77;
        obf2diag::motion(123,obf2diag::Enter,state);
        state.data[0]=0.125f;
        obf2diag::motion(123,obf2diag::Impulse,state);
    }
    obf2diag::armor(123,obf2diag::SelectGroup,sample);
    obf2diag::armor(123,obf2diag::Started,sample);
    OBF2_SPAWN();
    OBF2_HEALTH(1.0f, false, false);
    OBF2_HIT(false);
    bool flag=false;
    int number=-16777217;
    float angle=0.25f;
    std::map<std::string,int> names={{"DemoFlag",1},{"DemoInt",2},{"DemoAngle",3},{"DemoText",4}};
    std::map<int,bool*> flags={{1,&flag}};
    std::map<int,int*> numbers={{2,&number}};
    std::map<int,float*> angles={{3,&angle}};
    for (int i = 0; i < 120; ++i) {
        if (i==30) { flag=true; angle=1.5f; }
        if (i==80) obf2diag::forgetHud(&names);
        obf2diag::watchHud(&names,names,flags,numbers,angles,nullptr,nullptr);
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
            const bool quad=obf2diag::quadEnabled();
            struct Cell { struct { float x,z; } position; float radius; Cell* parent; };
            Cell parent={{70,0},8,nullptr}, leaf={{71,0},2,&parent}, other={{0,0},1,nullptr};
            struct Placement { Cell* node; };
            const Placement path[]={{&leaf}};
            const Placement partial[]={{&leaf},{&other}};
            obf2diag::QuadTrace sample;
            sample.reject(&parent.position,0,12);
            Cell distant={{90,0},8,nullptr};
            sample.reject(&distant.position,0,32);
            sample.summary.data[2]=1; sample.summary.data[3]=17; sample.summary.data[5]=1;
            obf2diag::quadRecord(23,0,sample.summary);
            obf2diag::Visibility edge{};
            edge.data[3]=1; edge.data[4]=4; edge.data[5]=5; edge.data[15]=500;
            obf2diag::quadRecord(26,0,edge);
            obf2diag::Visibility plane{};
            plane.data[3]=1; plane.data[6]=-50; plane.data[7]=float(sample.rejectedBy[0]);
            obf2diag::quadRecord(24,0,plane);
            obf2diag::rejected(99,1);
            obf2diag::spatial(true,62,69,3,false);
            obf2diag::grid(true,0,0,0,500,66);
            obf2diag::vehicle(42,"test_pco",6,8,0,obf2diag::FadeZero);
            for (unsigned j=0; j<65; ++j)
                obf2diag::vehicle(43+j,"test",0,0,0,obf2diag::Accepted,0.5f);
            unsigned ids[obf2diag::watchLimit]={};
            if (quad) {
                obf2diag::beginSelection(false);
                if (obf2diag::watched(ids)!=obf2diag::watchLimit) return 2;
                obf2diag::Visibility tracked{};
                tracked.data[3]=1;
                tracked.data[2]=float(sample.explain(path,tracked));
                obf2diag::quadRecord(25,43,tracked);
                obf2diag::Visibility mixed{};
                mixed.data[3]=2;
                if (sample.explain(partial,mixed)!=obf2diag::Unvisited || mixed.data[4]!=1) return 3;
                obf2diag::spatial(false,0,0,0,false);
            }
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
