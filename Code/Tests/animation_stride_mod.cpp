// [CHOSEN, not recovered] #11. No game files or BF2 naming convention.
#include "../BF2/Geom/StrideMap.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace locomotion::stride;
struct Node {
    enum { TRIGGERTYPE_BASE,TRIGGERTYPE_POSE,TRIGGERTYPE_MOVEMENT };
    int kind;
    std::vector<Node*> children;
    Candidate info{};
    int getType() const { return kind; }
    const std::vector<Node*>& getChildren() const { return children; }
};
int main() {
    struct Bone { int m_parentIndex; };
    Bone rig[11]{};
    for (int i=0;i<11;++i) rig[i].m_parentIndex=i==6?0:i-1;
    assert(compatible(rig,80) && compatible(rig,66) && compatible(rig,116));
    assert(!compatible(rig,10) && !compatible(rig,257));
    rig[8].m_parentIndex=0;
    assert(!compatible(rig,80));
    int clips[4]{};
    Node slow{2}, fast{2}, dash{2}, posture{1}, standing{0}, seated{0}, root{0}, extra{2};
    slow.info={&slow,&clips[0],1.2f,.2f,2.1f,false};
    fast.info={&fast,&clips[1],3.2f,.2f,5.f,false};
    dash.info={&dash,&clips[2],6.8f,5.f,9.f,true};
    extra.info={&extra,&clips[3],2.7f,.2f,5.f,false};
    standing.children={&dash,&fast,&slow};
    seated.children={&extra};
    posture.children={&standing,&seated}; root.children={&posture};
    Mix mix{};
    auto lookup=[&](Node* active,float speed) {
        Roles roles{};
        unsigned budget=64;
        return collect(&root,roles,[](const Node* n){return n->info;},budget)
            && roles.resolve(active,speed,0,1,mix);
    };
    assert(lookup(&fast,2.2f) && mix.first==0 && std::fabs(mix.t-.5f)<.00001f);
    assert(lookup(&dash,5.f) && mix.first==1 && std::fabs(mix.t-.5f)<.00001f);
    assert(!lookup(&extra,2.2f));
    standing.children={&slow,&fast};
    assert(lookup(&fast,6.f) && !mix.first && mix.t==1);
    standing.children.push_back(&extra);
    assert(!lookup(&slow,1.3f));
    standing.children={&fast};
    assert(!lookup(&fast,2.2f));
    standing.children={&fast,&slow,&root};
    assert(!lookup(&fast,2.2f));
    standing.children={&slow,&fast};
    fast.info.normal=1.2f;
    assert(!lookup(&slow,1.2f));
    std::puts("name-free roles: shuffled triggers, custom speeds, optional sprint, foreign action, ambiguous/missing/cyclic tree OK");
}
