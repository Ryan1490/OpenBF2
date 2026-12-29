// [CHOSEN, not recovered] Ryan1490/OpenBF2#19
#include "../BF2/Geom/HybridBody.h"
#include "../BF2/Geom/BodyStride.h"
#include <vector>
#include <cassert>
#include <array>
#include <cstdio>

int main() {
    using namespace dice::hfe::hybrid;
    struct Part { int partId; };
    const std::array<Part,5> parts={{{2},{9},{13},{47},{34}}};
    unsigned char v[52]{};
    auto test=[&](unsigned a,unsigned b,float weight) {
        v[28]=(unsigned char)a; v[29]=(unsigned char)b;
        std::memcpy(v+24,&weight,4);
        return corner(v,parts);
    };
    assert(test(0,1,.5f)==1 && test(2,1,.9f)==1);
    assert(test(3,4,.7f)==0 && test(2,3,.6f)==0 && test(2,4,1)==1);
    assert(test(2,9,1)==-1 && test(8,3,0)==-1 && test(1,2,NAN)==-1);
    assert(!format(v,7) && !format(nullptr,7));
    assert(!range(~0u,2,10) && !range(1,~0u,10) && range(2,8,10));
    locomotion::State graph{};
    auto drive=[&](unsigned index,float speed) {
        return graph.advance(locomotion::pack(0,index,speed)|locomotion::direction(0,1));
    };
    drive(4,0);
    assert(select(0,graph.gait,{0,1,0}).gait==0);
    drive(3,.19f); assert(graph.gait==locomotion::Idle);
    assert(drive(3,.23f).ms==130 && graph.gait==locomotion::Run);
    drive(3,.16f); assert(graph.gait==locomotion::Run);
    drive(2,3.f); assert(graph.gait==locomotion::Walk);
    drive(4,5.f); assert(graph.gait==locomotion::Sprint);
    assert(drive(4,0).ms==150 && graph.gait==locomotion::Idle);
    for (unsigned pose=0;pose<3;++pose) {
        auto walk=select(pose,locomotion::Walk,{-1,-1,1});
        assert(walk.primary==1 && walk.secondary==3 && walk.side==.5f);
        assert(walk.gait==(pose==0 ? 1 : pose==1 ? 5 : 7));
    }
    assert(select(0,locomotion::Run,{1,0,3}).gait==2);
    assert(select(0,locomotion::Sprint,{1,0,5}).gait==3);
    assert(select(0,locomotion::Walk,{.01f,1,1}).side==0);
    assert(clearance(1,0,0,0)==0);
    assert(std::fabs(clearance(0,0,0,0)-.37f)<.001f);
    assert(std::fabs(clearance(.1f,0,0,.2f)-.47f)<.001f);
    assert(clearance(0,-.8f,-.5f,-.4f)==0);
    for (int fps : {30,60,144}) {
        float last=0;
        for (int i=0;i<fps;++i) {
            float t=fade(float(i)/fps,.18f);
            assert(t>=last && t<=1);
            last=t;
        }
        assert(last==1);
    }
    // [TEMP] Model only the binding contract. No names or active 3P player.
    namespace bs=locomotion::bodystride;
    namespace st=locomotion::stride;
    struct Node {
        enum Kind { TRIGGERTYPE_BASE, TRIGGERTYPE_POSE, TRIGGERTYPE_MOVEMENT };
        Kind kind;
        std::vector<Node*> children;
        float speed;
        bool forward;
        Kind getType() const { return kind; }
        const std::vector<Node*>& getChildren() const { return children; }
    };
    Node walk{Node::TRIGGERTYPE_MOVEMENT,{},1.6f},run{Node::TRIGGERTYPE_MOVEMENT,{},3.4f};
    Node dash{Node::TRIGGERTYPE_MOVEMENT,{},5.f,true},idle{},duck{Node::TRIGGERTYPE_MOVEMENT,{},1.f};
    Node stand{Node::TRIGGERTYPE_BASE,{&idle,&run,&dash,&walk}};
    Node low{Node::TRIGGERTYPE_BASE,{&idle,&duck}};
    Node poses{Node::TRIGGERTYPE_POSE,{&stand,&low,&low}};
    Node root{Node::TRIGGERTYPE_BASE,{&poses}};
    auto describe=[](Node* n) {
        return st::Candidate{n,n,n->speed,n->forward?4.f:0.f,7.f,n->forward};
    };
    st::Roles roles{},crawl{};
    assert(bs::stance(&root,0)==&stand && bs::stance(&root,1)==&low && bs::stance(&root,2)==&low);
    assert(!bs::stance(&root,3) && !bs::stance<Node>(nullptr,0));
    assert(bs::movements(stand,0,describe,roles) && roles.gait[0].bundle==&walk);
    assert(bs::movements(low,2,describe,crawl));
    root.children[0]=&root;
    assert(!bs::stance(&root,0));
    st::Roles invalid{};
    stand.children.push_back(&duck);
    assert(!bs::movements(stand,0,describe,invalid));
    stand.children.pop_back();
    stand.children[2]=nullptr;
    invalid={};
    assert(!bs::movements(stand,0,describe,invalid));
    for (int fps : {30,60,144,240}) {
        const float dt=1.f/fps;
        bs::Cycle c{};
        st::Plan p{};
        float phase=0;
        for (int i=0;i<fps;++i) {
            assert(c.select(roles,0,&root,2.5f,.7071f,.7071f,dt,p) && p.count==4);
            for (unsigned j=0;j<p.count;++j) assert(std::fabs(p.samples[j].weight-.25f)<.0001f);
            assert(c.advance(phase,.5f,dt) && phase>=0 && phase<1);
        }
        assert(std::fabs(phase-.25f)<.0001f);
        for (int i=0;i<fps;++i) {
            assert(c.select(roles,0,&root,5,0,-1,dt,p));
            float sum=0;
            for (unsigned j=0;j<p.count;++j) {
                auto s=p.samples[j];
                assert(s.gait<3 && s.axis<4 && (s.gait!=2 || s.axis==0));
                sum+=s.weight;
            }
            assert(std::fabs(sum-1)<.0001f);
        }
        assert(p.count==1 && p.samples[0].axis==1 && p.samples[0].gait==1);
        assert(c.select(roles,0,&stand,5,0,1,dt,p) && p.count==1 && p.samples[0].gait==2);
        for (unsigned pose : {1u,2u}) {
            c={};
            assert(c.select(crawl,pose,&root,1,-.7071f,-.7071f,dt,p) && p.count==2);
            assert(p.samples[0].axis==1 && p.samples[1].axis==3 && p.samples[1].gait==0);
        }
        assert(!c.select(roles,0,&root,2,NAN,0,dt,p) && !c.select(roles,0,&root,2,0,0,dt,p));
        assert(!c.select(roles,0,&root,2,1,0,.2f,p) && !c.advance(phase,INFINITY,dt));
        const float held=phase;
        assert(c.advance(phase,1,0) && phase==held);
    }
    std::puts("OK animation_body: mask, bounds, roles, cadence, reversal, low poses 30/60/144/240");
}
