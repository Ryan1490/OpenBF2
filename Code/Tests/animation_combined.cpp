#define BF2_ANIM_ADDITIVE 1
#include "../BF2/Animation/BoneAnimation/LayerRuntime.h"
#include <thread>
#include <atomic>
// [TEMP] Ryan1490/OpenBF2#17. No game assets.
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
using namespace dice::anim::layers;
int main() {
    Mail m{};
    int key,other;
    Frame f{},out{};
    f.action.mask=Support; f.action.weight=1;
    assert(f.action.add(15,{0,0,.5f,.8660254f}));
    assert(m.publish(&key,5,f) && !m.read(&other,5,out) && !m.read(&key,4,out));
    assert(m.read(&key,5,out) && out.action.weight==1);
    Mat4 baseline[80],shown[80]; init(baseline);
    std::memcpy(shown,baseline,sizeof(shown));
    assert(compose(shown,out));
    assert(!std::memcmp(shown+30,baseline+30,15*sizeof(Mat4)));
    f.action.count=0; f.response.kick=1;
    assert(m.publish(&key,6,f) && m.read(&key,6,out) && !out.action.count);
    std::atomic<bool> done{false};
    std::thread writer([&]() {
        for (unsigned i=1;i<20000;++i) {
            Frame frame{};
            frame.response.kick=frame.response.hit=float(i);
            frame.action.count=(i&1);
            frame.action.weight=float(i);
            m.publish(&key,7,frame);
        }
        done=true;
    });
    do {
        if (m.read(&key,7,out)) {
            assert(out.response.hit==out.response.kick);
            assert(out.action.count==(unsigned(out.response.hit)&1));
            if (out.action.count) assert(out.action.weight==out.response.hit);
        }
    } while(!done);
    writer.join();
    Input in{&key,&other,&key,1ull<<32,.033f,0,false,false,false,nullptr,nullptr};
    hit(&key); update(in);
    assert(mail(&key).read(&key,in.stamp,out) && out.response.hit==1);
    std::puts("5.1-5.5 stamped display copy, concurrent reads, inactive tracks OK");
}
