#include "../BF2/Animation/BoneAnimation/EquipmentState.h"
#include <cassert>
#include <cstdio>
using namespace dice::anim::equipment;
int main() {
    EquipmentState state{};
    const Policy bipod{6,Aim|Fire|Reload,.3f,.6f,.2f,1.3f,.5f,.25f,true};
    Command c{1,0,0,.4f,1,true,false};
    state.advance(bipod,c,.1f);
    assert(state.phase==Deploy && state.busy() && !state.permitted);
    c.fraction=.4f;
    state.advance(bipod,c,.2f);
    assert(state.fraction==.4f);
    c.fraction=0; state.advance(bipod,c,.05f);
    assert(state.phase==Undeploy && state.fraction>.19f);
    c.fraction=1; state.advance(bipod,c,.25f); state.advance(bipod,c,.25f);
    assert(state.phase==Deployed && state.permitted==(Aim|Fire|Reload));
    for (int i=0;i<6;i++) {
        Command fail=c;
        if(i==0) fail.interrupted=true;
        if(i==1) fail.supported=false;
        if(i==2) fail.speed=1;
        if(i==3) fail.yaw=.7f;
        if(i==4) fail.posture=0;
        if(i==5) fail.height=2;
        state.advance(bipod,fail,.1f);
        assert(state.phase==Undeploy && !state.permitted);
        state.advance(bipod,fail,.2f);
        assert(state.phase==Undeployed);
        state.advance(bipod,c,.25f); state.advance(bipod,c,.25f);
    }
    state.observe(Undeploy,.25f,1,true);
    assert(state.fraction==.75f && state.supported);
    state.observe(Deploy,.75f,1,false);
    assert(state.fraction==.75f && !state.supported && !state.permitted);
    std::puts("5.4 full and partial deployment, support, constraints, interrupt OK");
}
