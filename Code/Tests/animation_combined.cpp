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
    MailSet m{};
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
    // Four active soldiers colliding in the old direct-mapped tables.
    // Addresses are stable keys only, never dereferenced by the runtime.
    alignas(16) static unsigned char pool[16*8192];
    const void* soldiers[5]{};
    unsigned found=0;
    for (unsigned i=0;i<sizeof(pool) && found<5;i+=16)
        if (bucket(pool+i)==bucket(pool)) soldiers[found++]=pool+i;
    assert(found==5);
    for (unsigned i=0;i<4;i++) {
        State& state=lookup(soldiers[i]);
        state.gesture.start(i+1,0,1.0f,.1f,.1f);
        Frame body{};
        body.response.kick=float(i+1);
        assert(mail(soldiers[i]).publish(soldiers[i],19,body));
    }
    unsigned held=0, rendered=0;
    for (unsigned i=0;i<4;i++) {
        rendered+=mail(soldiers[i]).read(soldiers[i],19,out) && out.response.kick==float(i+1);
        held+=lookup(soldiers[i]).gesture.code==i+1;
    }
    std::printf("4 colliding soldiers: %u gestures, %u render frames\n",held,rendered);
    if (held!=4 || rendered!=4) return 7;
    // Keep only the four most recently updated soldiers. A read miss
    // must not evict anyone. Replacing a key never transfers its gesture.
    assert(!mail(soldiers[4]).read(soldiers[4],19,out));
    assert(lookup(soldiers[0]).gesture.code==1);
    assert(mail(soldiers[0]).publish(soldiers[0],20,f));
    assert(!lookup(soldiers[4]).gesture.code);
    assert(mail(soldiers[4]).publish(soldiers[4],20,f));
    assert(!mail(soldiers[1]).read(soldiers[1],19,out));
    assert(mail(soldiers[0]).read(soldiers[0],20,out));
    assert(lookup(soldiers[0]).gesture.code==1);
    assert(!lookup(soldiers[1]).gesture.code);
    // Simultaneous writers with different keys and an empty bucket.
    MailSet concurrent{};
    std::thread writers[4];
    for (unsigned i=0;i<4;i++) writers[i]=std::thread([&,i]() {
        Frame b{}; b.response.hit=float(i+1);
        assert(concurrent.publish(soldiers[i],21,b));
    });
    for (auto& th:writers) th.join();
    for (unsigned i=0;i<4;i++) {
        assert(concurrent.read(soldiers[i],21,out));
        assert(out.response.hit==float(i+1));
    }
    std::puts("5.1-5.5 stamped display copy, concurrent reads, inactive tracks OK");
}
