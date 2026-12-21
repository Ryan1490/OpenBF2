// [TEMP] Ryan1490/OpenBF2#12. Measure the rendered ankle, including
// unpinned frames and contact changes, not just error against a valid lock.
#include "../BF2/Geom/GroundPose.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace dice::hfe;
using namespace ground;

static void setup(Mat4* pose) {
    for (int i=0;i<13;++i) {
        pose[i]={};
        pose[i].m[0]=pose[i].m[5]=pose[i].m[10]=pose[i].m[15]=1;
    }
    for (int k : {1,6}) {
        const float x=k==1?-.19f:.19f;
        put(pose[k],{x,.9f,0}); put(pose[k+1],{x,.5f,.1f});
        put(pose[k+2],{x,.4f,.075f}); put(pose[k+3],{x,.1f,0});
        put(pose[k+4],{x,.05f,.12f});
    }
}
static float maximum(float a,float b) { return a>b?a:b; }
int main() {
    bool ok=true;
    for (int hz : {30,60,144,165}) {
        float worst[6]{}, lockError=0;
        for (int scene=0;scene<6;++scene) {
            PlantState plant{};
            Mat4 root{};
            root.m[5]=root.m[15]=1;
            put(root,{141,8,90});
            V previous[2]{};
            float previousDrop=0;
            previous[0]={-.19f,.1f,0}; previous[1]={.19f,.1f,0};
            for (int j=0;j<=2*hz;++j) {
                Mat4 rig[13];
                setup(rig);
                const float t=float(j)/hz;
                float angle=t>.5f ? t-.5f : 0;
                if (scene==2) angle*=4.5f;
                else if (scene==3) angle=angle>.34f?.34f:angle;
                else if (scene==4) angle*=1.6f;
                else if (scene==5) angle=t<.8f?0.f:1.55f;
                else angle=0;
                root.m[0]=root.m[10]=std::cos(angle);
                root.m[8]=std::sin(angle); root.m[2]=-root.m[8];
                Contact feet[2]={{-.13f,0,1,0},{.08f,0,1,0}};
                if (scene<2 && t>=.6f && t<.9f) {
                    feet[0]={};
                    if (scene==1) feet[1]={};
                }
                if (scene==4 && t>.5f) feet[0].height=(int(t*9)%2)?.08f:-.13f;
                if (scene==5 && t>=.5f && t<.80f) feet[0]={};
                float drop=0;
                plant.apply(rig,root,feet,scene==3 && t>=.92f,1.+double(j)/hz,drop);
                for (int i=0;i<2;++i) {
                    const V ankle=pos(rig[4+5*i]);
                    if (plant.locked[i])
                        lockError=maximum(lockError,length(sub(worldPoint(root,ankle),plant.anchor[i])));
                    if (scene==5 && j==2*hz) assert(plant.locked[i]);
                    assert(std::isfinite(length(ankle)));
                    worst[scene]=maximum(worst[scene],length(sub(ankle,previous[i])));
                    previous[i]=ankle;
                }
                worst[scene]=maximum(worst[scene],std::fabs(drop-previousDrop));
                previousDrop=drop;
                if (scene<2 && j==2*hz) assert(std::fabs(previous[0].y+.03f)<.002f);
            }
        }
        std::printf("%d Hz max mm/frame: single=%.2f both=%.2f fast=%.2f walk=%.2f riser=%.2f\n",
            hz,1000*worst[0],1000*worst[1],1000*worst[2],1000*worst[3],1000*worst[4]);
        std::printf("replant max %.2f mm/frame, locked residual %.3f mm\n",worst[5]*1000,lockError*1000);
        if (lockError>.002f) ok=false;
        for (float d:worst) if (d>2.1f/hz+.001f) ok=false;
    }
    return ok?0:1;
}
