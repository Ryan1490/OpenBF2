// [CHOSEN, not recovered] #16. Compare an indexed search to the original reverse scan.
#include "../../BF2/Sound/SoundEngine/ZoneIndex.h"
#include <cassert>
#include <cstdio>
#include <random>

using namespace dice::hfe::acoustics;

int main() {
    Zone small = {{0,0,0},10,2,1};
    assert(!small.contains(10,0,0) && small.contains(0,2,0) && !small.contains(0,-2.01f,0));
    assert(!small.insideMargin(9.98f,0,0) && small.insideMargin(9,0,0));
    assert(!small.insideMargin(0,1.99f,0));
    Zone unrestricted = {{0,0,0},12,0,0};
    assert(small.weight(0,0,0)==1 && small.weight(0,2,0)==0);
    assert(small.weight(9,0,0)==0.5f && small.weight(11,0,0)==0);
    assert(small.weight(0,1.9f,0)<0.3f && unrestricted.weight(0,4,0)==1);
    assert(Zone{}.weight(0,0,0)==0);
    assert(unrestricted.insideMargin(0,4,0));
    assert(keepPrevious(0,1, true,false));
    assert(!keepPrevious(0,1,true,true));
    assert(!keepPrevious(0,1,false,false));
    assert(keepPrevious(-1,1,false,false));
    assert(!keepPrevious(-2,1,false,false));
    assert(!keepPrevious(1,-1,true,false));

    std::mt19937 rng(1701);
    std::uniform_real_distribution<float> where(-4096.0f,4096.0f);
    std::vector<Zone> zones;
    zones.push_back({{0,0,0},6000,0,0});
    for (int i=1;i<=10000;++i) {
        zones.push_back({{where(rng),float(i%31),where(rng)}, 140.0f-i*0.012f,
                         i%3==0 ? 8.0f : 0.0f,i});
    }
    zones.push_back({{10,10,10},3,0,10001});
    zones.push_back({{10,10,10},3,0,10002});
    ZoneIndex idx;
    idx.build(int(zones.size()),[&](int i){return zones[i];});
    assert(idx.ready() && idx.find(10,10,10)==10002);
    assert(idx.below(10,10,10,10002,0)==10001);
    assert(idx.below(10,10,10,1,1)==-1 && idx.below(10,10,10,1,0)==0);
    assert(idx.find(8000,0,0)==-1 && idx.bytes()<8*1024*1024);
    unsigned long long probes=0, full=0;
    for (int n=0;n<4096;++n) {
        const float x=where(rng), y=float(n%70), z=where(rng);
        int expected=-1;
        for (auto it=zones.rbegin();it!=zones.rend();++it) {
            ++full;
            if (it->contains(x,y,z)) { expected=it->rank; break; }
        }
        unsigned tests=0;
        assert(idx.find(x,y,z,&tests)==expected);
        int next=-1;
        for (int i=expected-1;i>=1;--i)
            if (zones[i].contains(x,y,z)) { next=i; break; }
        assert(idx.below(x,y,z,expected,1)==next);
        probes+=tests;
    }
    assert(probes<full/10);
    std::printf("OK zones: 8192m 10003 zones 4096 queries; tested=%llu linear=%llu bytes=%zu\n",
                probes,full,idx.bytes());
    idx.invalidate();
    assert(!idx.ready());
    idx.build(65536,[](int i){return Zone{{0,0,0},100,0,i};});
    assert(idx.find(0,0,0)==65535);
    assert(idx.below(0,0,0,1,0)==-1); // budget exhausted in a dense overlap
    assert(idx.bytes()<4*1024*1024);
    idx.build(1000000,[](int){return Zone{};});
    assert(!idx.ready());
}
