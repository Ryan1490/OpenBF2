// [CHOSEN, not recovered] #11, #12. Standalone third-person display fixture.
#include "../BF2/Geom/LocomotionWeight.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace dice::hfe;
using namespace ground;
using namespace locomotion;

static void resetRig(Mat4* m) {
    for (int i=0;i<80;++i) {
        m[i]={};
        m[i].m[0]=m[i].m[5]=m[i].m[10]=m[i].m[15]=1;
    }
    put(m[0],{0,.9f,0});
    put(m[11],{0,1.05f,0});
    put(m[12],{0,1.20f,0});
    for (int i : {1,6}) {
        const float side=i==1 ? -.16f : .16f;
        put(m[i],{side,.9f,0}); put(m[i+1],{side,.5f,.1f});
        put(m[i+2],{side,.4f,.075f}); put(m[i+3],{side,.1f,0});
        put(m[i+4],{side,.05f,.12f});
    }
}
static unsigned sample(float x,float z,float speed,unsigned pose=0) {
    return pack(pose,speed>=5?4:speed>=2?3:2,speed) | direction(x,z) | local;
}
static void checkRig(const Mat4* original,WeightPose target) {
    Mat4 rig[80];
    std::memcpy(rig,original,sizeof(rig));
    assert(applyWeight(rig,target));
    assert(pos(rig[0]).y<.9f);
    for (int k : {1,6}) {
        assert(std::fabs(length(sub(pos(rig[k]),pos(rig[k+1])))-std::sqrt(.17f))<.0001f);
        assert(std::fabs(length(sub(pos(rig[k+1]),pos(rig[k+3])))-std::sqrt(.17f))<.0001f);
        assert(!std::memcmp(rig+k+3,original+k+3,2*sizeof(Mat4)));
    }
    assert(!std::memcmp(rig+13,original+13,67*sizeof(Mat4)));
}
int main() {
    Mat4 pose[80];
    resetRig(pose);
    Mat4 root=pose[0];
    put(root,{3600,150,-3720});
    for (int hz : {30,60,144,165}) {
        WeightState weight{};
        State state{};
        double time=1;
        unsigned frame=0;
        auto step=[&](unsigned input) {
            evaluate(preview,state,input,pose,80);
            return weight.advance(state,input,root,++frame,time+=1./hz);
        };
        const unsigned rest=sample(0,0,0), sprint=sample(0,1,6);
        for (int j=0;j<hz;++j) assert(step(rest).drop==0);
        float start=0,brake=0,side=0,compress=0;
        WeightPose prev{};
        for (int j=0;j<hz*4;++j) {
            unsigned input=j<hz ? sprint : j<2*hz ? sample(1,0,5) :
                           j<3*hz ? sample(-1,0,5) : rest;
            const WeightPose w=step(input);
            assert(length(w.shift)<=.0781f && w.drop<=.0801f);
            assert(length(sub(w.shift,prev.shift))<=1.301f/hz);
            assert(std::fabs(w.drop-prev.drop)<=.951f/hz);
            if (j<hz && -w.shift.z>start) start=-w.shift.z;
            if (j>=hz && j<2*hz && -w.shift.x>side) side=-w.shift.x;
            if (j>=3*hz) {
                if (-w.shift.x>brake) brake=-w.shift.x;
                if (w.drop>compress) compress=w.drop;
            }
            if (j%hz==hz/10) checkRig(pose,w);
            prev=w;
        }
        assert(start>.052f && side>.045f && brake>.028f && compress>.035f);
        assert(length(prev.shift)<.001f && prev.drop<.001f);
        const WeightPose first=step(sprint);
        const auto repeated=weight.advance(state,sprint,root,frame,time);
        assert(first.drop==repeated.drop && first.shift.z==repeated.shift.z);
        for (int j=0;j<hz;++j) step(sprint);
        const auto loaded=weight.pose;
        const auto fading=weight.advance(state,sprint,root,++frame,time+=1./hz,false);
        assert(length(fading.shift)>0 && length(fading.shift)<length(loaded.shift));
        assert(fading.drop<loaded.drop);
        for (int j=0;j<hz/3;++j)
            weight.advance(state,sprint,root,++frame,time+=1./hz,false);
        assert(length(weight.pose.shift)<.0001f && weight.pose.drop<.0001f);
        for (int j=0;j<hz;++j) step(sprint);
        root.m[12]+=5;
        assert(step(sprint).drop==0);
        time+=.25;
        assert(step(sprint).drop==0);
        assert(step(sprint & ~local).drop==0 && !weight.ready);
        assert(step(sample(0,1,2,2)).drop==0 && !weight.ready);
        std::printf("weight %d Hz launch=%.1f side=%.1f brake=%.1f compression=%.1f mm OK\n",
            hz,start*1000,side*1000,brake*1000,compress*1000);
    }
    Mat4 broken[80];
    std::memcpy(broken,pose,sizeof(broken));
    broken[7]=broken[6];
    Mat4 backup[80];
    std::memcpy(backup,broken,sizeof(backup));
    assert(!applyWeight(broken,{{.04f,0,.03f},.05f}));
    assert(!std::memcmp(broken,backup,sizeof(backup)));
    assert(!applyWeight(pose,{}));
    std::puts("rigid legs, exact feet and upper body, rejected rig, gaps and teleports OK");
}
