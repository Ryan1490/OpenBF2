// Tumbling-point response with separate reference count; header path [INFERRED].
// Overrides collision behavior while retaining PointResponsePhysics contact bookkeeping.

#ifndef PHYSICS_ROTATIONALPOINTRESPONSEPHYSICS_H     // [INFERRED] guard style
#define PHYSICS_ROTATIONALPOINTRESPONSEPHYSICS_H

#include "PointResponsePhysics.h"

namespace dice {
namespace hfe {
namespace world {

class ICollisionMesh;

class RotationalPointResponsePhysics : public PointResponsePhysics
{
public:
    RotationalPointResponsePhysics();
    virtual ~RotationalPointResponsePhysics();

    virtual void  addRef();                          // the +0x90 counter
    virtual int   getRef();
    virtual int   release();
    virtual void* queryInterface(unsigned int) const;

    virtual unsigned int getClassID() const;         // CID_RotationalPointResponsePhysics
    virtual void  checkObjectVsObject(IObject*, IObject*, float, bool);
    virtual void  checkVsTerrain(float);
    virtual void  solveImpulse(IPhysicsNode*);
    virtual void  setCollisionChecked(unsigned int); // +0x2C again
    virtual unsigned int getCollisionChecked() const;

protected:
    /* +0x90 */ int     m_refCount;                  // ctor 1

private:
    // [CHOSEN, not recovered] Ground contact for bouncing grenades: rolling, rest and support.
    // Applies to a GenericProjectile whose collision component bounces, unless the environment
    // variable BF2_GRENADE_CONTACT is "0"; other users of this response keep the retail paths.
    // See the section at the end of RotationalPointResponsePhysics.cpp.
    enum GrenadeState { GrenadeFlight, GrenadeGround, GrenadeRest };
    struct GrenadeContactState
    {
        float launchTime;          // the launch this state belongs to
        int   state;               // GrenadeState
        int   restTicks;           // consecutive ticks slow enough and held by rolling resistance
        bool  supportFound;        // a surface below the collision point was found this tick
        float supportDistance;     // collision point height above that surface, along its normal
        Vec3  supportNormal;
        int   supportMaterial;
        Vec3  groundNormal;        // the surface the grenade rolls or rests on
        int   groundMaterial;
    };
    GrenadeContactState m_grenade;

    bool grenadeContactActive();
    void grenadeProbeObject(IObject* object, IObject* other, IPhysicsNode* node,
                            ICollisionMesh* otherMesh);
    void grenadeSupportTerrain(IPhysicsNode* node, float depth, const Vec3& normal, int material);
    bool grenadeSolve(IPhysicsNode* node);
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_ROTATIONALPOINTRESPONSEPHYSICS_H
