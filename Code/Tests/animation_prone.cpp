#include "../BF2/Geom/ProneDisplay.h"
// [TEMP] Ryan1490/OpenBF2#11. No game assets.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
using namespace dice::hfe;
using namespace dice::hfe::geom::body;
static void init(Mat4* m) {
    for (int i=0;i<80;i++) {
        for (auto& f:m[i].m) f=0;
        m[i].m[0]=m[i].m[5]=m[i].m[10]=m[i].m[15]=1;
        m[i].m[13]=.01f*i;
    }
}
int main() {
    struct B { int m_parentIndex; } bones[80];
    for(int i=0;i<80;i++) bones[i].m_parentIndex=parent(i);
    assert(accepts(bones,80) && !accepts(bones,79));
    bones[35].m_parentIndex=10;
    assert(!accepts(bones,80));
    for (int hz:{30,60,144,240}) for (unsigned p:{0u,1u}) {
        Rise rise{};
        Mat4 src[80],out[80]; init(src);
        assert(!rise.step(src,nullptr,compatible|2,1,1,out));
        for(auto& m:src) m.m[13]+=1;
        float y=.129f;
        for(int i=0;i<hz;++i) {
            src[35].m[12]=float(i)*.005f;
            if (!rise.step(src,nullptr,compatible|p,2+i,1+(i+1.)/hz,out)) {
                assert(i>=.155*hz);
                break;
            }
            assert(out[13].m[13]>=y && out[13].m[13]<=1.131f);
            assert(i || std::fabs(out[13].m[13]-.13f)<.00001f);
            assert(out[35].m[12]==src[35].m[12]);
            y=out[13].m[13];
        }
        assert(y>1.f);
        assert(!rise.step(src,nullptr,compatible|2,500,3,out));
        assert(!rise.step(src,nullptr,compatible,502,3.01,out));
        assert(!rise.step(src,nullptr,compatible|2,503,3.02,out));
        assert(!rise.step(src,nullptr,0,504,3.03,out));
    }
    Rise half{};
    Mat4 base[80],shown[80]; init(base);
    assert(!half.step(base,nullptr,compatible|2,1,1,shown));
    axes(base[13],{1,0,0,0});
    assert(half.step(base,nullptr,compatible,2,1.01,shown));
    assert(half.step(base,nullptr,compatible,3,1.0875,shown));
    assert(std::fabs(shown[13].m[5])<.001f);
    assert(std::fabs(std::fabs(shown[13].m[6])-1)<.001f);
    std::puts("4.5 stand/crouch, live grip, half turn, discontinuity, 30-240 Hz OK");
}
