#pragma once
// [CHOSEN, not recovered] Ryan1490/OpenBF2#11. Client-local snapshot.
#include <cmath>
namespace locomotion {
enum Gait : unsigned { Idle, Walk, Run, Sprint };
struct Edge { unsigned ms; bool stance; };
struct Graph {
    unsigned gaitMs[4][4];
    unsigned poseMs[3][3];
    unsigned stopCm, startCm;
};
constexpr Graph standard = {
    {{0,120,130,150},{110,0,140,160},{130,130,0,120},{150,150,130,0}},
    {{0,150,180},{150,0,170},{180,170,0}}, 12, 22
};
inline unsigned pack(unsigned pose, unsigned index, float speed)
{
    if (pose > 2 || index > 4 || !(speed >= 0 && speed < 100)) return 0;
    return 0x80000000u | pose | (index << 2) | (unsigned(speed*100) << 5);
}
struct State {
    Gait gait = Idle;
    unsigned pose = 0;
    bool ready = false;
    Edge advance(unsigned input, const Graph& graph = standard)
    {
        const unsigned p = input & 3, index = (input >> 2) & 7;
        if (!(input >> 31) || p > 2 || index > 4) {
            ready = false;
            return {};
        }
        const unsigned speed = (input & 0x7fffffffu) >> 5;
        const Gait next = speed < (!ready || gait == Idle ? graph.startCm : graph.stopCm)
            ? Idle : p || index <= 2 ? Walk : index == 4 ? Sprint : Run;
        Edge edge{};
        if (ready) edge = p != pose ? Edge{graph.poseMs[pose][p], true}
                                    : Edge{graph.gaitMs[gait][next], false};
        ready = true;
        pose = p;
        gait = next;
        return edge;
    }
};
}
