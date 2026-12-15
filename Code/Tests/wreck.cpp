// [CHOSEN, not recovered] Ryan1490/OpenBF2#3
#include "../BF2/Game/Objects/Base/Wreck.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace dice::hfe::world;
struct V { float x,y,z; };
struct Node {
    float mass=300,drag=.3f,gravity=1;
    V inertia={3,4,5},v={40,10,0},w={0,2,0};
    int writes=0;
#define ACCESS(T,n,f) T get##n() const { return f; } void set##n(T a){f=a;++writes;}
    ACCESS(float,Mass,mass)
    ACCESS(float,Drag,drag)
    ACCESS(float,GravityModifier,gravity)
    ACCESS(V,InertiaModifier,inertia)
    ACCESS(V,PositionalSpeed,v)
    ACCESS(V,RotationalSpeed,w)
#undef ACCESS
};
int main(){
    wreck::Policy<V> cfg;
    wreck::Registry<V> db;
    int id=0,other=0;
    assert(!cfg.modifiesBody());
    assert(!wreck::validDamping(-.1f) && !wreck::validDamping(1.01f));
    assert(!wreck::validDamping(std::numeric_limits<float>::quiet_NaN()));
    assert(wreck::validDamping(0) && wreck::validDamping(1));
    assert(db.damping(&id,false,.99f)==.99f);
    cfg.linearDamping=.999f;
    assert(cfg.modifiesBody());
    db.bodies[&id].configured=cfg;
    assert(db.damping(&id,false,.99f)==.999f && db.damping(&id,true,.99f)==.99f);
    assert(db.damping(&other,false,.99f)==.99f);
    cfg.linearDamping=-1;
    cfg.angularDamping=.995f;
    assert(cfg.modifiesBody());
    db.bodies[&id].configured=cfg;
    assert(db.damping(&id,false,.99f)==.99f && db.damping(&id,true,.99f)==.995f);
    db.bodies.erase(&id);
    assert(db.damping(&id,true,.99f)==.99f);
    Node n;
    wreck::Policy<V> p;
    wreck::Snapshot<V> s;
    s.capture(n,p);s.apply(n);s.restore(n);
    assert(!n.writes);
    assert(!wreck::positive(0) && !wreck::nonnegative(-1));
    assert(!wreck::positive(std::numeric_limits<float>::infinity()));
    p.mass=200;p.drag=0;p.gravity=.5f;p.inertia={2,2,2};
    p.preserve=true;p.linear=.5f;p.angular=1;
    s.capture(n,p);
    n.w={0,0,0};
    s.apply(n);
    assert(n.v.x==20 && n.w.y==2 && n.mass==200 && n.drag==0 && n.gravity==.5f && n.inertia.x==2);
    n.v.x=17;
    s.restore(n);
    assert(n.v.x==17 && n.mass==300 && n.drag==.3f && n.gravity==1 && n.inertia.z==5);
    wreck::Motion<V> m={{1,2,3},{10,0,0},{0,2,0}};
    V tangent=m.at(V{1,2,7});
    assert(tangent.x==18 && tangent.y==0 && tangent.z==0);
    std::puts("Wreck OK: damping, defaults, validation, transition, repair, tangential speed");
}
