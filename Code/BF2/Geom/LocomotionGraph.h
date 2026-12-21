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
// V2: speed occupies bits 5..18. Two signed direction components use
// 19..28, local player bit 29. Upper word counts simulation publications.
constexpr unsigned local = 1u<<29;
inline unsigned component(float v)
{
    return v >= -1.001f && v <= 1.001f ? unsigned(15.5f+15.f*v) : 15;
}
inline unsigned direction(float x, float z)
{
    return component(x)<<19 | component(z)<<24;
}
struct Cadence {
    unsigned key = 0, repeats = 0;
    double stamp = 0;
    bool ready = false;
    unsigned step(unsigned next, double now)
    {
        const double gap = now-stamp;
        if (ready && gap >= 0 && gap < .075 && key == next) {
            ++repeats;
            return 0;
        }
        const unsigned ms = ready && repeats && gap >= .008 && gap <= .05
            ? unsigned((gap > .034 ? .034 : gap)*1000+.5) : 0;
        ready = true; repeats = 0; stamp = now; key = next;
        return ms;
    }
};
struct State {
    int x = 0, z = 0;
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
        const unsigned speed = (input >> 5) & 16383;
        const int dx = int((input>>19)&31)-15, dz = int((input>>24)&31)-15;
        const Gait next = speed < (!ready || gait == Idle ? graph.startCm : graph.stopCm)
            ? Idle : p || index <= 2 ? Walk : index == 4 ? Sprint : Run;
        Edge edge{};
        if (ready) edge = p != pose ? Edge{graph.poseMs[pose][p], true}
                                    : Edge{graph.gaitMs[gait][next], false};
        // Blend duration scales continuously with the change in heading.
        // Ignore small deviations and invalid directions, preserve stance priority.
        if (ready && !edge.ms && next != Idle && x*x+z*z > 160 && dx*dx+dz*dz > 160) {
            const int dot = x*dx+z*dz;
            if (dot < 160) edge.ms = unsigned(45+(160-dot)*65/385);
        }
        x = dx; z = dz;
        ready = true;
        pose = p;
        gait = next;
        return edge;
    }
};
}
