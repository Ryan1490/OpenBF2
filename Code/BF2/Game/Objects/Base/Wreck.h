// [CHOSEN, not recovered] Ryan1490/OpenBF2#3. No engine object layout changes.
#pragma once
#include <cmath>
#include <unordered_map>
namespace dice { namespace hfe { namespace world { namespace wreck {
inline bool positive(float f) { return std::isfinite(f) && f>0; }
inline bool nonnegative(float f) { return std::isfinite(f) && f>=0; }

inline bool validDamping(float f) { return nonnegative(f) && f<=1; }

template<class V> struct Policy {
    float linearDamping=-1,angularDamping=-1;
    V inertia={0,0,0};
    float mass=-1,drag=-1,gravity=-1,linear=1,angular=1;
    bool preserve=false,inherit=false;
    bool modifiesBody() const {
        return preserve || inertia.x>0 || mass>0 || drag>=0 || gravity>=0 ||
               linearDamping>=0 || angularDamping>=0;
    }
};
template<class V> struct Snapshot {
    Policy<V> configured,original;
    V linear={},angular={};
    template<class Node> void capture(Node& n,const Policy<V>& p) {
        configured=p;
        if (p.mass>0) original.mass=n.getMass();
        if (p.drag>=0) original.drag=n.getDrag();
        if (p.gravity>=0) original.gravity=n.getGravityModifier();
        if (p.inertia.x>0) original.inertia=n.getInertiaModifier();
        if (p.preserve) { linear=n.getPositionalSpeed(); angular=n.getRotationalSpeed(); }
    }
    template<class Node> void properties(Node& n,const Policy<V>& p) const {
        if (configured.mass>0) n.setMass(p.mass);
        if (configured.drag>=0) n.setDrag(p.drag);
        if (configured.gravity>=0) n.setGravityModifier(p.gravity);
        if (configured.inertia.x>0) n.setInertiaModifier(p.inertia);
    }
    static V scale(const V& v,float k) { return V{v.x*k,v.y*k,v.z*k}; }
    static bool changed(const V& a,const V& b) { return a.x!=b.x || a.y!=b.y || a.z!=b.z; }
    template<class Node> void apply(Node& n) const {
        properties(n,configured);
        if (!configured.preserve) return;
        const V v=scale(linear,configured.linear),w=scale(angular,configured.angular);
        if (changed(v,n.getPositionalSpeed())) n.setPositionalSpeed(v);
        if (changed(w,n.getRotationalSpeed())) n.setRotationalSpeed(w);
    }
    template<class Node> void restore(Node& n) const { properties(n,original); }
};
template<class V> struct Motion {
    V origin,v,w;
    V at(const V& pos) const {
        const V r={pos.x-origin.x,pos.y-origin.y,pos.z-origin.z};
        return V{v.x+w.y*r.z-w.z*r.y,v.y+w.z*r.x-w.x*r.z,v.z+w.x*r.y-w.y*r.x};
    }
};
// Simulation-thread state. No reference into an object is retained across updates.
template<class V> struct Registry {
    std::unordered_map<const void*,Policy<V>> models;
    std::unordered_map<const void*,Snapshot<V>> bodies;
    std::unordered_map<const void*,Motion<V>> effects;
    // Same component key as IObject::m_armorComponent. Repair and teardown
    // remove the snapshot, so no additional physics state needs resetting.
    float damping(const void* armor,bool angular,float fallback) const {
        if (!armor || bodies.empty()) return fallback;
        const auto i=bodies.find(armor);
        if (i==bodies.end()) return fallback;
        const auto& p=i->second.configured;
        const float k=angular?p.angularDamping:p.linearDamping;
        return k>=0?k:fallback;
    }
    const Policy<V>* find(const void* model) const {
        auto i=models.find(model);
        return i==models.end()?nullptr:&i->second;
    }
};
template<class V> Registry<V>& registry() { static Registry<V> db; return db; }
} } } }
