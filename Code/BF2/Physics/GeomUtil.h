// Primitive collision tests for mesh queries and BSP walkers; header path [INFERRED].
// Tests update shared collision statistics; closest-distance helpers do not.
// checkFaceAndSphereCollision reports the original unimplemented-operation error.

#ifndef PHYSICS_GEOMUTIL_H     // [INFERRED] guard style
#define PHYSICS_GEOMUTIL_H

#include <vector>

#include "../Math/Vec3.h"
#include "LiveScalar.h"

namespace dice {
namespace hfe {

struct Mat4;

namespace world {

// ELF 0x83A9830 / PE 0x6B5B20: point-to-segment distance; no zero-length guard in retail.
float getClosestDistanceToLine(const Vec3& point, const Vec3* start, const Vec3* end);
// Writes a unit vector from point toward the nearest segment point, with no zero-distance guard.
void getClosestDistanceToLine(const Vec3& point, const Vec3* start, const Vec3* end, Vec3& direction);
// Writes the unbounded projected distance; the interior distance calculation uses that distance
// directly as the multiplier of end-start, without dividing by the segment length again.
LiveScalar getClosestDistanceToLine(const Vec3& point, const Vec3& start, const Vec3& end, float& along);

// Tests segment p0->p1 against the triangle plane and projected edges; false on no accepted hit.
// Both sidedness modes require a front-to-back plane crossing. twoSided additionally admits coplanar
// segments, including the resulting 0/0 interpolation. Degenerate segments are rejected.
// outPlaneDist is the endpoint's signed plane distance; outAlong is signed distance from the endpoint
// back to outHit. unusedTolerance is ignored.
bool checkFaceAndEdgeCollision(const Vec3& v0, const Vec3& v1, const Vec3& v2, const Vec3& normal,
                               const Vec3& p0, const Vec3& p1, Vec3& outHit, float& outPlaneDist,
                               float& outAlong, bool twoSided, float unusedTolerance);

// [CHOSEN, not recovered] docs/jobs.md. The same test without the shared count of checks, and whether the calling thread counts them:
// the pieces of a job do not, because the count is one word for every thread.
bool faceAndEdgeCollision(const Vec3& v0, const Vec3& v1, const Vec3& v2, const Vec3& normal,
                          const Vec3& p0, const Vec3& p1, Vec3& outHit, float& outPlaneDist,
                          float& outAlong, bool twoSided);
bool collisionChecksAreCounted();
class UncountedCollisionChecks
{
public:
    UncountedCollisionChecks();
    ~UncountedCollisionChecks();
private:
    UncountedCollisionChecks(const UncountedCollisionChecks&);
    UncountedCollisionChecks& operator=(const UncountedCollisionChecks&);
    bool m_counted;
};

// checkFaceAndEdgeCollision(..., true, 0.0f).
bool checkFaceAndEdgeCollisionDoubleSided(const Vec3& v0, const Vec3& v1, const Vec3& v2,
                                          const Vec3& normal, const Vec3& p0, const Vec3& p1,
                                          Vec3& outHit, float& outPlaneDist, float& outAlong);

// The exported helper closure used by the swept-sphere edge fallback. These are external world
// symbols in the ELF, not TU-local implementation details.
LiveScalar getClosestDistanceBetweenLines(const Vec3&, const Vec3&, const Vec3&, const Vec3&,
                                     float&, float&);
void generateOrthonormalBasis(Vec3&, Vec3&, Vec3&, bool);
int getIntersectionOfCapsAndEdgeInternal(const Vec3&, const Vec3&, const Vec3&, const Vec3&,
                                         float, float*);
int getIntersectionOfCapsAndEdgeNew(const Vec3&, const Vec3&, const Vec3&, const Vec3&,
                                    float, float*, Vec3*);
unsigned int classifyPointToTriEdges(const Vec3**, const Vec3&, const Vec3&);
bool checkSphereLineCollision(const Vec3&, float, const Vec3*, const Vec3*, Vec3&, Vec3&,
                              float&, int&);
bool checkSpherePointCollision(const Vec3&, float, const Vec3*, Vec3&, Vec3&, float&);

// The volume tests - declared from their manglings
// Appends the original polynomial's roots satisfying root <= 0 and root <= 1.
void checkSphereAndEdgeCollision(const Vec3&, float, const Vec3&, const Vec3&, std::vector<float>&);
bool checkSweptSphereToSweptSphereCollision(const Vec3&, const Vec3&, const Vec3&, const Vec3&,
                                           float, float, float&, float&, float&);
bool capsuleVsCapsuleCollision(const Vec3&, const Vec3&, const Vec3&, const Vec3&, float,
                               Vec3&, Vec3&, float&);
bool checkFaceAndSphereCollision(const Vec3*, const Vec3*, const Vec3*, const Vec3&, const Vec3&,
                                 float, Vec3&, float&, float&, bool);
bool checkShiftedFaceCollision(const Vec3&, const Vec3&, const Vec3&, const Vec3&, const Vec3&,
                               const Vec3&, float, Vec3&, float&, float&, const Mat4&);
bool checkCapsuleEdgesCollision(const Vec3& v0, const Vec3& v1, const Vec3& v2,
                                const Vec3& faceNormal, const Vec3& start, const Vec3& end,
                                float radius, Vec3& outPosition, Vec3& outNormal,
                                float& outDistance);
bool checkSphereTriCollision(const Vec3**, const Vec3&, const Vec3&, float, Vec3&, Vec3&, float&);
bool checkExpandedEdgesCollision(unsigned int, const Vec3&, const Vec3&, const Vec3&, const Vec3&,
                                 const Vec3&, const Vec3&, float, Vec3&, Vec3&, float&, float&,
                                 const Mat4&);

} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_GEOMUTIL_H
