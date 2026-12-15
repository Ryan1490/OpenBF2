// [CHOSEN, not recovered] Ryan1490/OpenBF2#1. Only compiled in the instrumented client.
#pragma once
#include "Hooks.h"

namespace obf2diag {
// Addresses are compared only inside the actual traversal. No extra tree walk or predicate calls.
struct QuadTrace {
    struct Block { const void* centre; int plane; float margin; };
    Block blocks[256];
    unsigned blockCount=0;
    unsigned rejectedBy[6]={};
    unsigned edges[6]={};
    unsigned ids[watchLimit]={};
    unsigned count=0;
    QuadState states[watchLimit]={};
    Visibility summary{};

    void reject(const void* centre,int plane,float margin) noexcept {
        ++summary.data[8];
        ++rejectedBy[plane];
        if (blockCount<256) blocks[blockCount++]={centre,plane,margin};
        else ++summary.data[15];
    }
    void mark(unsigned id,QuadState state) noexcept {
        for (unsigned i=0;i<count;++i) if (ids[i]==id) {
            if (state!=Duplicate || states[i]==Unvisited) states[i]=state;
            break;
        }
    }
    template<class Placements>
    QuadState explain(const Placements& placements,Visibility& v) noexcept {
        auto& d=v.data;
        unsigned examined=0;
        for (const auto& placement:placements) {
            if (++examined>16) { ++summary.data[15]; break; }
            const auto* node=placement.node;
            unsigned depth=0;
            for (; node && depth<32; ++depth,node=node->parent) {
                unsigned i=0;
                while (i<blockCount && blocks[i].centre!=&node->position) ++i;
                if (i==blockCount) continue;
                ++d[4];
                d[5]=float(blocks[i].plane); d[6]=blocks[i].margin;
                d[7]=node->position.x; d[8]=node->position.z; d[9]=node->radius;
                break;
            }
            if (node && depth==32) ++summary.data[15];
        }
        return d[3]>0 && d[3]==d[4] ? Pruned : Unvisited;
    }
    void setup() noexcept {
        count=watched(ids);
        for(unsigned i=0;i<count;++i) states[i]=Unvisited;
    }
};
static thread_local QuadTrace* activeQuad=nullptr;
struct QuadScope {
    QuadTrace* previous;
    explicit QuadScope(QuadTrace* current) : previous(activeQuad) { activeQuad=current; }
    ~QuadScope() { activeQuad=previous; }
};
}
