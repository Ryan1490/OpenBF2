// [CHOSEN, not recovered] Destructible projectiles: the damage rule, the in-flight test, the hit sphere.
#include "../BF2/Game/Objects/GameLogicComp/ArmorProjectile.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace dice::hfe::world::projectile_armor;
int main() {
    Policy p;                                   // defaults: destructible in flight, both sources, no friendly fire, detonate
    assert(p.destructibleInFlight && p.inFlightDamageFrom==3 && !p.friendlyDamageInFlight);
    assert(p.detonateOnDestroy);

    // At rest (laid, stuck) the game's own rules decide: always allowed here.
    assert(allowsDamage(p,false,true,true) && allowsDamage(p,false,false,true));
    Policy never=p; never.destructibleInFlight=false; never.inFlightDamageFrom=0;
    assert(allowsDamage(never,false,true,false));

    // In flight.
    assert(allowsDamage(p,true,true,false) && allowsDamage(p,true,false,false));
    assert(!allowsDamage(p,true,true,true) && !allowsDamage(p,true,false,true));    // own side ignored
    Policy ff=p; ff.friendlyDamageInFlight=true;
    assert(allowsDamage(ff,true,true,true));
    assert(!allowsDamage(never,true,true,false) && !allowsDamage(never,true,false,false));
    Policy direct=p; direct.inFlightDamageFrom=1;                                    // WASP bullets, not blasts
    assert(allowsDamage(direct,true,false,false) && !allowsDamage(direct,true,true,false));
    Policy blast=p; blast.inFlightDamageFrom=2;
    assert(!allowsDamage(blast,true,false,false) && allowsDamage(blast,true,true,false));
    Policy off=p; off.destructibleInFlight=false;
    assert(!allowsDamage(off,true,false,false) && allowsDamage(off,false,false,false));

    // In flight: never while attached to a host or with its physics stopped (stuck on the ground,
    // asleep), whatever speed it kept; otherwise moving faster than 1 m/s.
    assert(!inFlight(true,true,50));
    assert(!inFlight(false,false,50));
    assert(inFlight(false,true,1.5f) && !inFlight(false,true,1) && !inFlight(false,true,0));

    // Setters refuse nonsense.
    assert(validMask(0) && validMask(3) && !validMask(4) && !validMask(-1));

    // Segment against a sphere at the origin, then off-centre.
    const float r=1;
    assert(segmentHitsSphere(-5,0,0, 5,0,0, r));                 // straight through
    assert(segmentHitsSphere(-5,0.9f,0, 5,0.9f,0, r));           // grazing inside
    assert(!segmentHitsSphere(-5,1.1f,0, 5,1.1f,0, r));          // passes outside
    assert(!segmentHitsSphere(-5,0,0, -2,0,0, r));               // stops short
    assert(!segmentHitsSphere(2,0,0, 5,0,0, r));                 // already past
    assert(segmentHitsSphere(0.5f,0,0, 5,0,0, r));               // starts inside
    assert(segmentHitsSphere(3,0,0, 3,0,0, 4));                  // no motion, inside
    assert(!segmentHitsSphere(3,0,0, 3,0,0, r));                 // no motion, outside
    assert(!segmentHitsSphere(-5,0,0, 5,0,0, 0));                // radius 0 = off
    assert(segmentHitsSphere(0,0,0, 0,10,0, 1, 0.5f,6,0) && !segmentHitsSphere(0,0,0, 0,10,0, 1, 2,6,0));
    // A blast reaches an out-of-grid projectile whose centre is strictly inside its radius.
    assert(blastReaches(3,4,0, 5.1f) && !blastReaches(3,4,0, 5) && !blastReaches(0,0,0, 0));

    // Closest approach of a relative path to the origin: parameter and squared distance.
    float t=-1;
    assert(std::fabs(closestApproach(-5,1,0, 5,1,0, t)-1)<1e-5f && std::fabs(t-0.5f)<1e-5f);
    assert(std::fabs(closestApproach(2,0,0, 6,0,0, t)-4)<1e-5f && t==0);      // moving away
    assert(std::fabs(closestApproach(-6,0,0, -2,0,0, t)-4)<1e-5f && t==1);    // not there yet
    assert(std::fabs(closestApproach(3,0,0, 3,0,0, t)-9)<1e-5f && t==0);      // no relative motion

    // Proximity fuse against an armored projectile: both sides known and different, the target
    // flying at least at the victim speed.
    assert(fuseAccepts(1,2,true,25,20));
    assert(!fuseAccepts(1,1,true,25,20));                                     // own side
    assert(!fuseAccepts(0,2,true,25,20) && !fuseAccepts(1,0,true,25,20));     // side unknown
    assert(!fuseAccepts(1,2,false,25,20));                                    // laid or stuck
    assert(!fuseAccepts(1,2,true,19,20) && fuseAccepts(1,2,true,20,20));      // too slow
    Fuses fuseModels;
    int tpl=0;
    assert(!fuseModels.onProjectiles(&tpl));                                  // default: off
    fuseModels.models[&tpl]=true;
    assert(fuseModels.onProjectiles(&tpl) && !fuseModels.onProjectiles(0));
    // armor.aiTarget: 0 never, 1 always, and without the line what the radar component of a beacon says.
    {
        Policy says;
        assert(!wantedByBots(says, false) && wantedByBots(says, true));
        says.aiTarget = 1;
        assert(wantedByBots(says, false) && wantedByBots(says, true));
        says.aiTarget = 0;
        assert(!wantedByBots(says, false) && !wantedByBots(says, true));
    }
    std::puts("Projectile armor OK: rest, flight, sources, friendly, in-flight test, setters, sphere, blast, fuse");
}
