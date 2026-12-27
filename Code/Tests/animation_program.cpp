// [TEMP] Standalone scaffolding for Ryan1490/OpenBF2#11.
#include "../BF2/Geom/LocomotionProgram.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#if defined(BF2_ORIGINAL_GRAPH_TEST)
// For differential testing only. Supply the pre-compiler header as
// original11.h on the test include path (see the renderer guide).
#define locomotion original11
#include "original11.h"
#undef locomotion
#else
namespace original11 = locomotion;
#endif

using namespace locomotion;
using Op = NodeKind;
struct Matrix { unsigned bits[16]; };

int main()
{
    // Forward references, a shared source and two legal state cycles.
    constexpr Node nodes[] = {
        {Op::Output,1}, {Op::Priority,2,3}, {Op::GaitBlend,4},
        {Op::StanceBlend,4}, {Op::LegacyPose}
    };
    constexpr auto custom = compile(nodes,5,standard);
    static_assert(custom.error == GraphError::None, "valid graph");
    static_assert(custom.count == 2, "shared pose");
    static_assert(standard.gaitMs[1][2] && standard.gaitMs[2][1], "reversible gait");
    static_assert(standard.poseMs[1][2] && standard.poseMs[2][1], "reversible posture");
    Node bad[5]{};
    std::memcpy(bad,nodes,sizeof bad);
    bad[3].a=1;
    const auto cycle=compile(bad,5,standard);
    assert(cycle.error==GraphError::Cycle);
    bad[3].a=5;
    assert(compile(bad,5,standard).error==GraphError::Reference);
    bad[3].a=4;
    bad[1].b=2;
    assert(compile(bad,5,standard).error==GraphError::Unused);
    bad[1].b=3;
    bad[3].kind=Op::Output;
    assert(compile(bad,5,standard).error==GraphError::Output);
    bad[3].kind=Op(255);
    assert(compile(bad,5,standard).error==GraphError::Kind);
    bad[3]=nodes[3];
    bad[4].a=0;
    assert(compile(bad,5,standard).error==GraphError::Reference);
    assert(compile(nullptr,0,standard).error==GraphError::Size);
    assert(compile(nodes,65,standard).error==GraphError::Size);
    Graph config=standard;
    config.stopCm=config.startCm;
    assert(compile(nodes,5,config).error==GraphError::Settings);
    config=standard;
    config.poseMs[1][0]=~0u;
    assert(compile(nodes,5,config).error==GraphError::Settings);

    Matrix pose[80], saved[80];
    for (unsigned i=0;i<80;++i)
        for (unsigned j=0;j<16;++j) pose[i].bits[j]=0x80000000u+i*16+j;
    pose[79].bits[15]=0x7fc00042u;
    std::memcpy(saved,pose,sizeof saved);
    const auto run=pack(0,3,4), crouch=pack(1,1,1);
    State s{};
    evaluate(custom,s,run,pose,80);
    auto result=evaluate(custom,s,crouch,pose,80);
    assert(!result.edge.stance && result.edge.ms==standard.gaitMs[Run][Walk]);
    result=evaluate(cycle,s,run,pose,80);
    assert(!s.ready && !result.edge.ms && result.pose==pose);
    assert(!evaluate(preview,s,run,pose,80).edge.ms && s.ready);
    assert(evaluate(preview,s,crouch,pose,80).edge.stance);
    assert(!evaluate(preview,s,run,pose,79).edge.ms && !s.ready);
    assert(!evaluate(preview,s,run,static_cast<Matrix*>(nullptr),80).pose && !s.ready);
    assert(!evaluate(preview,s,0,pose,80).edge.ms && !s.ready);
    constexpr Node passthrough[]={{Op::Output,1},{Op::LegacyPose}};
    constexpr auto legacy=compile(passthrough,2,standard);
    static_assert(legacy.error==GraphError::None && !legacy.count,"identity");
    assert(evaluate(legacy,s,run,pose,80).pose==pose && !s.ready);

    // Independent reference is the existing #11 state machine. Sweep all
    // postures, gaits, hysteresis boundaries, missing snapshots and turns.
    original11::State reference{};
    State actual{};
    unsigned seed=42, transitions=0;
    const float speeds[]={0,.11f,.12f,.15f,.21f,.22f,.23f,1,4,6};
    for (unsigned i=0;i<100000;++i) {
        seed=1664525u*seed+1013904223u;
        const unsigned input=i%101 ? pack((seed>>8)%3,(seed>>12)%5,speeds[(seed>>18)%10])
            | direction(float(int(seed%3)-1),float(int((seed>>4)%3)-1)) : 0;
        const auto expected=reference.advance(input);
        const auto step=evaluate(preview,actual,input,pose,80);
        assert(step.edge.ms==expected.ms && step.edge.stance==expected.stance);
        assert(actual.ready==reference.ready && unsigned(actual.gait)==unsigned(reference.gait) &&
               actual.pose==reference.pose && actual.x==reference.x && actual.z==reference.z);
        assert(step.pose==pose && !std::memcmp(step.pose,saved,sizeof saved));
        transitions+=step.edge.ms!=0;
    }
    std::printf("graph validation OK, 100000 snapshots, %u transitions, 80 bones bit-identical\n",transitions);
}
