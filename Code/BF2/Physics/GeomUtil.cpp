// Primitive collision tests; Physics/GeomUtil.cpp is attested by a diagnostic source path.

#include "GeomUtil.h"
#include "MomentArithmetic.h"
#include "ResponseArithmetic.h"

#include <cfloat>
#include <cmath>

#include "CollisionStats.h"
#include "../Math/Mat4.h"
#include "../Math/Polynom.h"

namespace dice {
namespace hfe {
namespace world {

// Returns the closest distance to a segment. Preserve both endpoint comparisons and
// the separate conversion of along-distance into a segment fraction.
float getClosestDistanceToLine(const Vec3& point, const Vec3* start, const Vec3* end)
{
#if DEDICATED && !defined(_MSC_VER)
    return bf2x87::store(moment_arithmetic::closestDistance(point,start,end));
#else
    const Vec3 direction = {end->x - start->x, end->y - start->y, end->z - start->z};
    Vec3 offset = {point.x - start->x, point.y - start->y, point.z - start->z};
    const float length = sqrtf(direction.z * direction.z + direction.y * direction.y + direction.x * direction.x);
    const float inverseLength = 1.0f / length;
    const float along = (direction.z * offset.z + offset.y * direction.y + offset.x * direction.x) * inverseLength;
    if (along < 0.0f)
        return sqrtf(offset.z * offset.z + offset.y * offset.y + offset.x * offset.x);
    if (along > length)
        offset = Vec3{point.x - end->x, point.y - end->y, point.z - end->z};
    else
        offset = Vec3{point.x - (direction.x * along * inverseLength + start->x),
                      point.y - (direction.y * along * inverseLength + start->y),
                      point.z - (direction.z * along * inverseLength + start->z)};
    return sqrtf(offset.z * offset.z + offset.y * offset.y + offset.x * offset.x);
#endif
}

// ELF 0x083A99F0. The output is a direction, not the distance returned by the other overloads.
void getClosestDistanceToLine(const Vec3& point, const Vec3* start, const Vec3* end, Vec3& direction)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083A9A08..083A9C3B: root uses live differences, projection uses
    // saved differences, and normalization consumes live output lanes.
    using namespace response_arithmetic;
    using bf2x87::add;
    using response_arithmetic::dot;
    const Vector liveDelta=difference(*end,*start);
    const Vec3 delta=stored(liveDelta),offset=stored(difference(point,*start));
    const Real length=root(squaredXYZ(liveDelta)),inverse=div(wide(1),length);
    const Real along=mul(dot(response_arithmetic::load(offset),response_arithmetic::load(delta)),inverse);
    Vector value;
    if (greater(wide(0),along))
        value={-wide(offset.x),-wide(offset.y),-wide(offset.z)};
    else if (greater(along,length)) value=difference(*end,point);
    else {
        const auto lane=[&](float d,float origin,float p) {
            return sub(add(wide(origin),mul(mul(wide(d),along),inverse)),wide(p));
        };
        value={lane(delta.x,start->x,point.x),lane(delta.y,start->y,point.y),lane(delta.z,start->z,point.z)};
    }
    direction=stored(value);
    const Real scale=div(wide(1),root(squaredXYZ(value)));
    direction=stored(times(response_arithmetic::load(direction),scale));
#else
    const Vec3 delta = {end->x - start->x, end->y - start->y, end->z - start->z};
    const Vec3 offset = {point.x - start->x, point.y - start->y, point.z - start->z};
    const float length = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    const float inverse = 1.0f / length;
    const float along = (offset.z * delta.z + offset.x * delta.x + offset.y * delta.y) * inverse;
    if (along < 0.0f)
        direction = Vec3{-offset.x, -offset.y, -offset.z};
    else if (along > length)
        direction = Vec3{end->x - point.x, end->y - point.y, end->z - point.z};
    else
        direction = Vec3{(start->x + delta.x * along * inverse) - point.x,
                         (start->y + delta.y * along * inverse) - point.y,
                         (start->z + delta.z * along * inverse) - point.z};
    const float scale = 1.0f / sqrtf(direction.x * direction.x + direction.y * direction.y
                                    + direction.z * direction.z);
    direction.x *= scale;
    direction.y *= scale;
    direction.z *= scale;
#endif
}

// ELF 0x083AA450. The missing second length division in the interior arm is shipped behavior.
LiveScalar getClosestDistanceToLine(const Vec3& point, const Vec3& start, const Vec3& end, float& along)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083AA462..083AA5F1: the parameter store does not narrow its live
    // comparison/interpolation value. Interior projection omits the second division.
    using namespace response_arithmetic;
    using bf2x87::add;
    using response_arithmetic::dot;
    const Vector liveDelta=difference(end,start);
    const Vec3 delta=stored(liveDelta),offset=stored(difference(point,start));
    const Real length=root(squaredXYZ(liveDelta));
    const Real projected=div(dot(response_arithmetic::load(offset),response_arithmetic::load(delta)),length);
    along=store(projected);
    Vector distance=response_arithmetic::load(offset);
    if (less(wide(0),projected) || isNaN(projected)) {
        if (less(projected,length) || isNaN(projected) || isNaN(length)) {
            const auto lane=[&](float d,float origin,float p) {
                return sub(wide(p),add(mul(wide(d),projected),wide(origin)));
            };
            distance={lane(delta.x,start.x,point.x),lane(delta.y,start.y,point.y),lane(delta.z,start.z,point.z)};
        } else distance=difference(point,end);
    }
    return root(squaredXYZ(distance));
#else
    const Vec3 delta = {end.x - start.x, end.y - start.y, end.z - start.z};
    const Vec3 offset = {point.x - start.x, point.y - start.y, point.z - start.z};
    const float length = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    const float projected = (offset.z * delta.z + delta.x * offset.x + offset.y * delta.y) / length;
    along = projected;
    Vec3 difference = offset;
    if (!(projected <= 0.0f))
    {
        if (!(projected >= length))
            difference = Vec3{point.x - (delta.x * projected + start.x),
                              point.y - (delta.y * projected + start.y),
                              point.z - (projected * delta.z + start.z)};
        else
            difference = Vec3{point.x - end.x, point.y - end.y, point.z - end.z};
    }
    return sqrtf(difference.x * difference.x + difference.y * difference.y + difference.z * difference.z);
#endif
}

// ELF 0x083AA210. The quadratic uses (end-start)-centre rather than end-start.
void checkSphereAndEdgeCollision(const Vec3& centre, float radius, const Vec3& start,
                                 const Vec3& end, std::vector<float>& intersections)
{
    ++collisionStatsData->sphereChecks;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083AA234..083AA31D: differences and coefficient chains remain live;
    // only the three coefficients spill across the vector allocation.
    using namespace response_arithmetic;
    using bf2x87::add;
    const Vector delta=difference(end,start),offset=difference(start,centre);
    stored(delta); stored(offset);
    const Vector direction=minus(delta,response_arithmetic::load(centre));
    stored(direction);
    const Real square=add(add(mul(offset.y,offset.y),mul(offset.x,offset.x)),mul(offset.z,offset.z));
    const Real product=add(add(mul(offset.y,direction.y),mul(offset.x,direction.x)),mul(offset.z,direction.z));
    const float a=store(sub(square,mul(wide(radius),wide(radius))));
    const float b=store(add(product,product));
    const float c=store(add(add(mul(direction.y,direction.y),mul(direction.x,direction.x)),mul(direction.z,direction.z)));
    Polynom polynomial(3);
    polynomial[0]=a; polynomial[1]=b; polynomial[2]=c;
#else
    const Vec3 delta = {end.x - start.x, end.y - start.y, end.z - start.z};
    const Vec3 offset = {start.x - centre.x, start.y - centre.y, start.z - centre.z};
    const Vec3 direction = {delta.x - centre.x, delta.y - centre.y, delta.z - centre.z};
    const float product = offset.x * direction.x + offset.y * direction.y + offset.z * direction.z;
    Polynom polynomial(3);
    polynomial[0] = offset.x * offset.x + offset.y * offset.y + offset.z * offset.z - radius * radius;
    polynomial[1] = product + product;
    polynomial[2] = direction.x * direction.x + direction.y * direction.y + direction.z * direction.z;
#endif
    std::vector<float> roots;
    polynomial.findRoots(roots);
    for (unsigned int i = 0; i < roots.size(); ++i)
        if (roots[i] <= 0.0f && roots[i] <= 1.0f)
            intersections.push_back(roots[i]);
}

// ELF 0x083AAE50. Outputs the two segment parameters and their distance before testing radii.
bool checkSweptSphereToSweptSphereCollision(const Vec3& p0, const Vec3& p1,
    const Vec3& q0, const Vec3& q1, float radius0, float radius1,
    float& along0, float& along1, float& distance)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083AAE7F..083AAE95 stores a copy and compares the live callee return.
    const auto closest=getClosestDistanceBetweenLines(p0,p1,q0,q1,along0,along1);
    distance=bf2x87::store(closest);
    return bf2x87::greaterEqual(bf2x87::add(bf2x87::wide(radius0),bf2x87::wide(radius1)),closest);
#else
    const float closest = static_cast<float>(getClosestDistanceBetweenLines(p0, p1, q0, q1, along0, along1));
    distance = closest;
    return closest <= radius0 + radius1;
#endif
}

// ELF 0x083AAEA0. Retail reports an error and returns false if that diagnostic is filtered.
bool checkFaceAndSphereCollision(const Vec3*, const Vec3*, const Vec3*, const Vec3&, const Vec3&,
                                 float, Vec3&, float&, float&, bool)
{
    Debug(DebugTypeError, "Physics/GeomUtil.cpp", 0x2F2, "") << "not impleneted yet";
    return false;
}

namespace { thread_local bool t_collisionChecksAreCounted = true; }     // [CHOSEN, not recovered] docs/jobs.md

bool collisionChecksAreCounted() { return t_collisionChecksAreCounted; }
UncountedCollisionChecks::UncountedCollisionChecks() : m_counted(t_collisionChecksAreCounted)
{
    t_collisionChecksAreCounted = false;
}
UncountedCollisionChecks::~UncountedCollisionChecks() { t_collisionChecksAreCounted = m_counted; }

// checkFaceAndEdgeCollision - 0x83A9C40, 1,364 B.
bool checkFaceAndEdgeCollision(const Vec3& v0, const Vec3& v1, const Vec3& v2, const Vec3& normal,
                               const Vec3& p0, const Vec3& p1, Vec3& outHit, float& outPlaneDist,
                               float& outAlong, bool twoSided, float /*unusedTolerance*/)
{
    ++collisionStatsData->faceAndEdgeChecks;                            // inc [edx+28h]
    return faceAndEdgeCollision(v0, v1, v2, normal, p0, p1, outHit, outPlaneDist, outAlong, twoSided);
}

// The body of the function above, after its count.
bool faceAndEdgeCollision(const Vec3& v0, const Vec3& v1, const Vec3& v2, const Vec3& normal,
                          const Vec3& p0, const Vec3& p1, Vec3& outHit, float& outPlaneDist,
                          float& outAlong, bool twoSided)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083A9C40..083AA193: endpoint distance and direction XY sum spill;
    // start distance stays live. Projected second hit lane is live for edges 1/2.
    using namespace bf2x87;
    const response_arithmetic::Vector delta=response_arithmetic::difference(p1,p0);
    const Vec3 direction=response_arithmetic::stored(delta);
    if (!isNaN(delta.x) && !isNaN(delta.y) && !isNaN(delta.z) &&
        delta.x==wide(0) && delta.y==wide(0) && delta.z==wide(0)) return false;
    const Real ex=sub(wide(p1.x),wide(v0.x)),ey=sub(wide(p1.y),wide(v0.y)),ez=sub(wide(p1.z),wide(v0.z));
    store(ex); store(ey); store(ez);
    const float endDistance=store(add(add(mul(ex,wide(normal.x)),mul(ey,wide(normal.y))),mul(ez,wide(normal.z))));
    if (endDistance>0) return false;
    const Real sx=sub(wide(p0.x),wide(v0.x)),sy=sub(wide(p0.y),wide(v0.y)),sz=sub(wide(p0.z),wide(v0.z));
    store(sx); store(sy); store(sz);
    const Real startDistance=add(add(mul(sy,wide(normal.y)),mul(sx,wide(normal.x))),mul(sz,wide(normal.z)));
    if (greater(wide(0),startDistance)) return false;
    const float xy=store(add(mul(wide(normal.x),wide(direction.x)),mul(wide(direction.y),wide(normal.y))));
    const Real directionDistance=add(mul(wide(direction.z),wide(normal.z)),wide(xy));
    const float savedDistance=store(directionDistance);
    if (!twoSided && greaterEqual(directionDistance,wide(0))) return false;
    const float t=store(div(startDistance,wide(-savedDistance)));
    int i0,i1,i2;
    if (!(std::fabs(normal.y)<0.7f)) { i0=0; i1=2; i2=1; }
    else if (!(std::fabs(normal.z)>0.3f)) { i0=1; i1=2; i2=0; }
    else { i0=0; i1=1; i2=2; }
    const float* P=&p0.x; const float* D=&direction.x;
    const float* A=&v0.x; const float* B=&v1.x; const float* C=&v2.x;
    float* H=&outHit.x;
    H[i0]=store(add(mul(wide(t),wide(D[i0])),wide(P[i0])));
    const Real hit1=add(mul(wide(t),wide(D[i1])),wide(P[i1]));
    H[i1]=store(hit1);
    const Real h0=wide(H[i0]);
    const Real c1=sub(mul(sub(wide(B[i1]),wide(A[i1])),sub(h0,wide(A[i0]))),
        mul(sub(wide(B[i0]),wide(A[i0])),sub(hit1,wide(A[i1]))));
    const Real c2=sub(mul(sub(h0,wide(B[i0])),sub(wide(C[i1]),wide(B[i1]))),
        mul(sub(hit1,wide(B[i1])),sub(wide(C[i0]),wide(B[i0]))));
    const Real epsilon=wide(FLT_EPSILON),negativeEpsilon=wide(-FLT_EPSILON);
    if (less(c1,negativeEpsilon) && greater(c2,epsilon)) return false;
    if (greater(c1,epsilon) && less(c2,negativeEpsilon)) return false;
    const Real c3=sub(mul(sub(wide(H[i0]),wide(C[i0])),sub(wide(A[i1]),wide(C[i1]))),
        mul(sub(wide(H[i1]),wide(C[i1])),sub(wide(A[i0]),wide(C[i0]))));
    if (less(c1,negativeEpsilon) && greater(c3,epsilon)) return false;
    if (greater(c1,epsilon) && less(c3,negativeEpsilon)) return false;
    H[i2]=store(add(mul(wide(t),wide(D[i2])),wide(P[i2])));
    outPlaneDist=endDistance;
    const float fraction=store(sub(wide(t),wide(1)));
    const Real lengthSquared=add(add(mul(wide(direction.y),wide(direction.y)),
        mul(wide(direction.x),wide(direction.x))),mul(wide(direction.z),wide(direction.z)));
    Real length=squareRoot(lengthSquared);
    if (isNaN(length)) length=wide(::sqrtf(store(lengthSquared)));
    outAlong=store(mul(length,wide(fraction)));
    return true;
#else

    // d = p1 - p0; a zero-length segment is no hit.
    const float d[3] = { p1.x - p0.x, p1.y - p0.y, p1.z - p0.z };
    const float dx = d[0], dy = d[1], dz = d[2];
    if (dx == 0.0f && dy == 0.0f && dz == 0.0f)
        return false;

    // The end point's signed plane distance - must be on or behind the plane.
    const float dEnd = (p1.x - v0.x) * normal.x + (p1.y - v0.y) * normal.y + (p1.z - v0.z) * normal.z;
    if (dEnd > 0.0f)
        return false;

    // The start point's - must be on or in front of it.
    const float dStart = (p0.x - v0.x) * normal.x + (p0.y - v0.y) * normal.y + (p0.z - v0.z) * normal.z;
    if (dStart < 0.0f)
        return false;

    // The direction's - unless twoSided, it must point into the plane.
    const float dDir = dx * normal.x + dy * normal.y + dz * normal.z;
    if (!twoSided && dDir >= 0.0f)
        return false;

    const float t = dStart / -dDir;                                     // fdivp

    // The projection axes: drop the normal's dominant component. i0/i1 = the tested pair,
    // i2 = the one filled in last.
    int i0, i1, i2;
    if (fabsf(normal.y) >= 0.7f)          { i0 = 0; i1 = 2; i2 = 1; }  // mostly horizontal face
    else if (fabsf(normal.z) <= 0.3f)     { i0 = 1; i1 = 2; i2 = 0; }  // x-dominant
    else                                  { i0 = 0; i1 = 1; i2 = 2; }  // z-dominant

    const float* P0 = &p0.x;
    const float* D  = d;
    const float* V0 = &v0.x;
    const float* V1 = &v1.x;
    const float* V2 = &v2.x;
    float*       H  = &outHit.x;

    H[i0] = t * D[i0] + P0[i0];
    H[i1] = t * D[i1] + P0[i1];

    // The three edge sides in the (i0, i1) plane, each the ELF's own operand order.
    const float eps = 1.1920929e-7f;                                    // FLT_EPSILON
    const float c1 = (V1[i1] - V0[i1]) * (H[i0] - V0[i0]) - (V1[i0] - V0[i0]) * (H[i1] - V0[i1]);
    const float c2 = (H[i0] - V1[i0]) * (V2[i1] - V1[i1]) - (H[i1] - V1[i1]) * (V2[i0] - V1[i0]);
    if (c1 < -eps && c2 > eps)  return false;
    if (c1 >  eps && c2 < -eps) return false;
    const float c3 = (H[i0] - V2[i0]) * (V0[i1] - V2[i1]) - (H[i1] - V2[i1]) * (V0[i0] - V2[i0]);
    if (c1 < -eps && c3 > eps)  return false;
    if (c1 >  eps && c3 < -eps) return false;
    // c2 vs c3 is never compared - as shipped.

    H[i2] = t * D[i2] + P0[i2];
    outPlaneDist = dEnd;
    outAlong     = sqrtf(dz * dz + dy * dy + dx * dx) * (t - 1.0f);
    return true;
#endif
}


bool checkFaceAndEdgeCollisionDoubleSided(const Vec3& v0, const Vec3& v1, const Vec3& v2,
                                          const Vec3& normal, const Vec3& p0, const Vec3& p1,
                                          Vec3& outHit, float& outPlaneDist, float& outAlong)
{
    return checkFaceAndEdgeCollision(v0, v1, v2, normal, p0, p1, outHit, outPlaneDist, outAlong,
                                     true, 0.0f);
}

namespace {

static Vec3 add(const Vec3& a, const Vec3& b)
{
    Vec3 result;
    result.x = a.x + b.x;
    result.y = a.y + b.y;
    result.z = a.z + b.z;
    return result;
}

static Vec3 subtract(const Vec3& a, const Vec3& b)
{
    Vec3 result;
    result.x = a.x - b.x;
    result.y = a.y - b.y;
    result.z = a.z - b.z;
    return result;
}

static Vec3 scaled(const Vec3& value, float scale)
{
    Vec3 result;
    result.x = value.x * scale;
    result.y = value.y * scale;
    result.z = value.z * scale;
    return result;
}

static float dot(const Vec3& a, const Vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static float lengthSquared(const Vec3& value)
{
    return value.z * value.z + value.y * value.y + value.x * value.x;
}

// The common engine normalise sequence: vectors already within FLT_EPSILON of unit length are
// left bit-identical; degenerate vectors become zero.
static Vec3 normalizedLikeEngine(const Vec3& value)
{
    Vec3 result = value;
    const float lengthSq = lengthSquared(value);
    if (fabsf(lengthSq - 1.0f) >= FLT_EPSILON)
    {
        if (fabsf(lengthSq) >= FLT_EPSILON)
        {
            const float inverseLength = 1.0f / sqrtf(lengthSq);
            result.x *= inverseLength;
            result.y *= inverseLength;
            result.z *= inverseLength;
        }
        else
        {
            result.x = result.y = result.z = 0.0f;
        }
    }
    return result;
}

} // anonymous namespace

// All three axes are non-const references in the ELF mangling; the target calls
// this with an already-normalised z axis.
void generateOrthonormalBasis(Vec3& x, Vec3& y, Vec3& z, bool alreadyNormalized)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083AAF90..083AB16C: live normalization, reciprocal and cross products.
    using namespace response_arithmetic;
    if (!alreadyNormalized) normalize(z); // ELF SQRTF 083AB14B
    if (!greaterEqual(wide(std::fabs(z.x)),wide(std::fabs(z.y)))) {
        const Real inverse=div(wide(1),root(bf2x87::add(mul(wide(z.y),wide(z.y)),mul(wide(z.z),wide(z.z))))); // ELF SQRTF 083AB105
        x.x=0;
        x.y=store(mul(wide(z.z),inverse));
        x.z=store(mul(-wide(z.y),inverse));
    } else {
        const Real inverse=div(wide(1),root(bf2x87::add(mul(wide(z.x),wide(z.x)),mul(wide(z.z),wide(z.z))))); // ELF SQRTF 083AB0AA
        const Real negativeZ=-wide(z.z);
        x.y=0;
        x.x=store(mul(negativeZ,inverse));
        x.z=store(mul(wide(z.x),inverse));
    }
    y.x=store(sub(mul(wide(z.y),wide(x.z)),mul(wide(z.z),wide(x.y))));
    y.y=store(sub(mul(wide(z.z),wide(x.x)),mul(wide(z.x),wide(x.z))));
    y.z=store(sub(mul(wide(z.x),wide(x.y)),mul(wide(z.y),wide(x.x))));
#else
    if (!alreadyNormalized)
        z = normalizedLikeEngine(z);

    if (fabsf(z.x) < fabsf(z.y))
    {
        const float inverseLength = 1.0f / sqrtf(z.y * z.y + z.z * z.z);
        x.x = 0.0f;
        x.y = z.z * inverseLength;
        x.z = -z.y * inverseLength;
    }
    else
    {
        const float inverseLength = 1.0f / sqrtf(z.x * z.x + z.z * z.z);
        x.x = -z.z * inverseLength;
        x.y = 0.0f;
        x.z = z.x * inverseLength;
    }

    y.x = z.y * x.z - z.z * x.y;
    y.y = z.z * x.x - z.x * x.z;
    y.z = z.x * x.y - z.y * x.x;
#endif
}

// Closest distance between two finite line segments. This is the target's
// complete nine-region solver; its unusually broad 0.001 determinant threshold is present in both
// the ELF and PE (PE 0x6B6260).
LiveScalar getClosestDistanceBetweenLines(const Vec3& p0, const Vec3& p1,
                                     const Vec3& q0, const Vec3& q1,
                                     float& outP, float& outQ)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083AA8A3..083AA9CB: selective component and coefficient spills.
    using namespace bf2x87;
    using bf2x87::add;
    using DistanceScalar=Real;
    const Real dx=sub(wide(p1.x),wide(p0.x)),dy=sub(wide(p1.y),wide(p0.y)),dz=sub(wide(p1.z),wide(p0.z));
    store(dx); store(dy); store(dz);
    const Real ex=sub(wide(q1.x),wide(q0.x));
    const float ey=store(sub(wide(q1.y),wide(q0.y))),ez=store(sub(wide(q1.z),wide(q0.z)));
    store(ex);
    const Real x=sub(wide(p0.x),wide(q0.x)),y=sub(wide(p0.y),wide(q0.y)),z=sub(wide(p0.z),wide(q0.z));
    store(x); store(y); store(z);
    const auto accumulate=[](Real first,Real second,Real third) {
        const float a=store(first),b=store(add(second,wide(a)));
        return wide(store(add(third,wide(b))));
    };
    const Real a00=accumulate(mul(dx,dx),mul(dy,dy),mul(dz,dz));
    const Real a01=-accumulate(mul(dx,ex),mul(wide(ey),dy),mul(wide(ez),dz));
    const Real a11=accumulate(mul(ex,ex),mul(wide(ey),wide(ey)),mul(wide(ez),wide(ez)));
    const Real b0=add(add(mul(dx,x),mul(dy,y)),mul(dz,z));
    const Real c=wide(store(add(mul(z,z),wide(store(add(mul(x,x),mul(y,y)))))));
    const Real determinant=wide(std::fabs(store(sub(mul(a00,a11),mul(a01,a01)))));
    const auto otherProduct=[&]() { return -add(mul(z,wide(ez)),add(mul(y,wide(ey)),mul(ex,x))); };
#else
    using DistanceScalar=float;
    const Vec3 direction0 = subtract(p1, p0);
    const Vec3 direction1 = subtract(q1, q0);
    const Vec3 difference = subtract(p0, q0);
    const float a00 = dot(direction0, direction0);
    const float a01 = -dot(direction0, direction1);
    const float a11 = dot(direction1, direction1);
    const float b0 = dot(difference, direction0);
    const float c = dot(difference, difference);
    const float determinant = fabsf(a00 * a11 - a01 * a01);
    const auto otherProduct=[&]() { return -dot(difference,direction1); };
#endif
    DistanceScalar b1;
    DistanceScalar s;
    DistanceScalar t;
    DistanceScalar squaredDistance;

    if (determinant >= 0.001f)
    {
        b1 = otherProduct();
        const DistanceScalar sNumerator = a01 * b1 - a11 * b0;
        const DistanceScalar tNumerator = a01 * b0 - a00 * b1;
        if (sNumerator >= 0.0f)
        {
            if (sNumerator <= determinant)
            {
                if (tNumerator >= 0.0f)
                {
                    if (tNumerator <= determinant)                         // region 0
                    {
                        const DistanceScalar inverseDeterminant = 1.0f / determinant;
                        s = sNumerator * inverseDeterminant;
                        t = tNumerator * inverseDeterminant;
                        squaredDistance = s * (a00 * s + a01 * t + 2.0f * b0)
                                        + t * (a01 * s + a11 * t + 2.0f * b1) + c;
                    }
                    else                                                    // region 3
                    {
                        t = 1.0f;
                        const DistanceScalar temporary = a01 + b0;
                        if (temporary >= 0.0f)
                        {
                            s = 0.0f;
                            squaredDistance = a11 + 2.0f * b1 + c;
                        }
                        else if (-temporary >= a00)
                        {
                            s = 1.0f;
                            squaredDistance = a00 + a11 + c
                                            + 2.0f * (b1 + temporary);
                        }
                        else
                        {
                            s = -temporary / a00;
                            squaredDistance = temporary * s + a11 + 2.0f * b1 + c;
                        }
                    }
                }
                else                                                        // region 7
                {
                    t = 0.0f;
                    if (b0 >= 0.0f)
                    {
                        s = 0.0f;
                        squaredDistance = c;
                    }
                    else if (-b0 >= a00)
                    {
                        s = 1.0f;
                        squaredDistance = a00 + 2.0f * b0 + c;
                    }
                    else
                    {
                        s = -b0 / a00;
                        squaredDistance = b0 * s + c;
                    }
                }
            }
            else
            {
                if (tNumerator >= 0.0f)
                {
                    if (tNumerator <= determinant)                         // region 1
                    {
                        s = 1.0f;
                        const DistanceScalar temporary = a01 + b1;
                        if (temporary >= 0.0f)
                        {
                            t = 0.0f;
                            squaredDistance = a00 + 2.0f * b0 + c;
                        }
                        else if (-temporary >= a11)
                        {
                            t = 1.0f;
                            squaredDistance = a00 + a11 + c
                                            + 2.0f * (b0 + temporary);
                        }
                        else
                        {
                            t = -temporary / a11;
                            squaredDistance = temporary * t + a00 + 2.0f * b0 + c;
                        }
                    }
                    else                                                    // region 2
                    {
                        const DistanceScalar temporary = a01 + b0;
                        if (-temporary <= a00)
                        {
                            t = 1.0f;
                            if (temporary >= 0.0f)
                            {
                                s = 0.0f;
                                squaredDistance = a11 + 2.0f * b1 + c;
                            }
                            else
                            {
                                s = -temporary / a00;
                                squaredDistance = temporary * s + a11 + 2.0f * b1 + c;
                            }
                        }
                        else
                        {
                            s = 1.0f;
                            const DistanceScalar side = a01 + b1;
                            if (side >= 0.0f)
                            {
                                t = 0.0f;
                                squaredDistance = a00 + 2.0f * b0 + c;
                            }
                            else if (-side >= a11)
                            {
                                t = 1.0f;
                                squaredDistance = a00 + a11 + c
                                                + 2.0f * (b0 + side);
                            }
                            else
                            {
                                t = -side / a11;
                                squaredDistance = side * t + a00 + 2.0f * b0 + c;
                            }
                        }
                    }
                }
                else                                                        // region 8
                {
                    if (-b0 < a00)
                    {
                        t = 0.0f;
                        if (b0 >= 0.0f)
                        {
                            s = 0.0f;
                            squaredDistance = c;
                        }
                        else
                        {
                            s = -b0 / a00;
                            squaredDistance = b0 * s + c;
                        }
                    }
                    else
                    {
                        s = 1.0f;
                        const DistanceScalar temporary = a01 + b1;
                        if (temporary >= 0.0f)
                        {
                            t = 0.0f;
                            squaredDistance = a00 + 2.0f * b0 + c;
                        }
                        else if (-temporary >= a11)
                        {
                            t = 1.0f;
                            squaredDistance = a00 + a11 + c
                                            + 2.0f * (b0 + temporary);
                        }
                        else
                        {
                            t = -temporary / a11;
                            squaredDistance = temporary * t + a00 + 2.0f * b0 + c;
                        }
                    }
                }
            }
        }
        else
        {
            if (tNumerator >= 0.0f)
            {
                if (tNumerator <= determinant)                             // region 5
                {
                    s = 0.0f;
                    if (b1 >= 0.0f)
                    {
                        t = 0.0f;
                        squaredDistance = c;
                    }
                    else if (-b1 >= a11)
                    {
                        t = 1.0f;
                        squaredDistance = a11 + 2.0f * b1 + c;
                    }
                    else
                    {
                        t = -b1 / a11;
                        squaredDistance = b1 * t + c;
                    }
                }
                else                                                        // region 4
                {
                    const DistanceScalar temporary = a01 + b0;
                    if (temporary < 0.0f)
                    {
                        t = 1.0f;
                        if (-temporary >= a00)
                        {
                            s = 1.0f;
                            squaredDistance = a00 + a11 + c
                                            + 2.0f * (b1 + temporary);
                        }
                        else
                        {
                            s = -temporary / a00;
                            squaredDistance = temporary * s + a11 + 2.0f * b1 + c;
                        }
                    }
                    else
                    {
                        s = 0.0f;
                        if (b1 >= 0.0f)
                        {
                            t = 0.0f;
                            squaredDistance = c;
                        }
                        else if (-b1 >= a11)
                        {
                            t = 1.0f;
                            squaredDistance = a11 + 2.0f * b1 + c;
                        }
                        else
                        {
                            t = -b1 / a11;
                            squaredDistance = b1 * t + c;
                        }
                    }
                }
            }
            else                                                            // region 6
            {
                if (b0 < 0.0f)
                {
                    t = 0.0f;
                    if (-b0 >= a00)
                    {
                        s = 1.0f;
                        squaredDistance = a00 + 2.0f * b0 + c;
                    }
                    else
                    {
                        s = -b0 / a00;
                        squaredDistance = b0 * s + c;
                    }
                }
                else
                {
                    s = 0.0f;
                    if (b1 >= 0.0f)
                    {
                        t = 0.0f;
                        squaredDistance = c;
                    }
                    else if (-b1 >= a11)
                    {
                        t = 1.0f;
                        squaredDistance = a11 + 2.0f * b1 + c;
                    }
                    else
                    {
                        t = -b1 / a11;
                        squaredDistance = b1 * t + c;
                    }
                }
            }
        }
    }
    else
    {
        // Almost-parallel segment pair: retail selects one of two direction-dependent boundary
        // trees instead of dividing by the small determinant.
        if (a01 > 0.0f)
        {
            t = 0.0f;
            if (b0 >= 0.0f)
            {
                s = 0.0f;
                squaredDistance = c;
            }
            else if (-b0 <= a00)
            {
                s = -b0 / a00;
                squaredDistance = b0 * s + c;
            }
            else
            {
                b1 = otherProduct();
                s = 1.0f;
                const DistanceScalar temporary = a00 + b0;
                if (-temporary >= a01)
                {
                    t = 1.0f;
                    squaredDistance = a00 + a11 + c
                                    + 2.0f * (a01 + b0 + b1);
                }
                else
                {
                    t = -temporary / a01;
                    squaredDistance = a00 + 2.0f * b0 + c
                                    + t * (a11 * t + 2.0f * (a01 + b1));
                }
            }
        }
        else
        {
            t = 0.0f;
            if (-b0 >= a00)
            {
                s = 1.0f;
                squaredDistance = a00 + 2.0f * b0 + c;
            }
            else if (b0 <= 0.0f)
            {
                s = -b0 / a00;
                squaredDistance = b0 * s + c;
            }
            else
            {
                s = 0.0f;
                b1 = otherProduct();
                if (b0 >= -a01)
                {
                    t = 1.0f;
                    squaredDistance = a11 + 2.0f * b1 + c;
                }
                else
                {
                    t = -b0 / a01;
                    squaredDistance = c + t * (2.0f * b1 + a11 * t);
                }
            }
        }
    }

#if DEDICATED && !defined(_MSC_VER)
    const Real magnitude=bf2x87::abs(squaredDistance);
    const Real distance=squareRoot(magnitude);
    outP=store(s); outQ=store(t);
    // ELF 083AAAA5..083AAACC stores both parameters before the sqrtf fallback.
    return isNaN(distance) ? wide(sqrtf(store(magnitude))) : distance; // ELF SQRTF 083AAACC
#else
    outP = s;
    outQ = t;
    return sqrtf(fabsf(squaredDistance));
#endif
}

// Times are fractions of `axis`, not world distances.
int getIntersectionOfCapsAndEdgeInternal(const Vec3& start, const Vec3& axis,
                                         const Vec3& edgeStart, const Vec3& edgeAxis,
                                         float radius, float* times)
{
#if DEDICATED && !defined(_MSC_VER)
#include "CapsuleEdgeIntersection.inl"
#else
    const float edgeLength = sqrtf(lengthSquared(edgeAxis));
    if (edgeLength <= FLT_EPSILON)
        return 0;

    Vec3 z = scaled(edgeAxis, 1.0f / edgeLength);
    Vec3 x, y;
    generateOrthonormalBasis(x, y, z, true);

    const float speed = sqrtf(lengthSquared(axis));
    if (speed <= FLT_EPSILON)
        return 0;
    const Vec3 direction = scaled(axis, 1.0f / speed);
    const Vec3 relative = subtract(start, edgeStart);
    const float nx = dot(direction, x);
    const float ny = dot(direction, y);
    const float nz = dot(direction, z);
    const float px = dot(relative, x);
    const float py = dot(relative, y);
    const float pz = dot(relative, z);
    const float radiusSquared = radius * radius;
    // Retail treats an almost-parallel sweep as exactly parallel. This is not just an optimisation:
    // its parallel arm uses the fixed radial offset and the unnormalised axis dot to order the two
    // end-cap intersections.
    if (!(fabsf(nz) < 0.99999988f))            // target is `if (<) general; else parallel`
    {
        const float axialDirection = dot(axis, edgeAxis);
        const float radialRemainder = radiusSquared - px * px - py * py;
        if (axialDirection < 0.0f && radialRemainder >= 0.0f)
        {
            const float capHeight = sqrtf(radialRemainder);
            times[0] = (pz + capHeight) / speed;
            times[1] = -(edgeLength - pz + capHeight) / speed;
            return 2;
        }
        if (axialDirection <= 0.0f || radialRemainder < 0.0f)
            return 0;
        else
        {
            const float capHeight = sqrtf(radialRemainder);
            times[0] = -(pz + capHeight) / speed;
            times[1] = (edgeLength - pz + capHeight) / speed;
        }
        return 2;
    }

    int count = 0;
    const float cylinderA = nx * nx + ny * ny;
    const float cylinderB = px * nx + py * ny;
    const float cylinderC = px * px + py * py - radiusSquared;
    const float cylinderDiscriminant = cylinderB * cylinderB - cylinderA * cylinderC;
    if (cylinderDiscriminant < 0.0f)
        return 0;
    if (cylinderDiscriminant == 0.0f)
    {
        const float root = -cylinderB / cylinderA;
        const float edgeCoordinate = pz + nz * root;
        if (edgeCoordinate >= 0.0f && edgeCoordinate <= edgeLength)
        {
            times[0] = root / speed;
            return 1;
        }
    }
    else
    {
        const float squareRoot = sqrtf(cylinderDiscriminant);
        const float roots[2] = {
            (-cylinderB - squareRoot) / cylinderA,
            ( squareRoot - cylinderB) / cylinderA
        };
        for (int i = 0; i < 2; ++i)
        {
            const float edgeCoordinate = pz + nz * roots[i];
            if (edgeCoordinate >= 0.0f && edgeCoordinate <= edgeLength)
                times[count++] = roots[i] / speed;
        }
        if (count == 2)
            return 2;
    }

    // Start hemispherical cap.
    const float startB = cylinderB + pz * nz;
    const float startC = cylinderC + pz * pz;
    const float startDiscriminant = startB * startB - startC;
    if (startDiscriminant >= 0.0f)
    {
        const float squareRoot = sqrtf(startDiscriminant);
        const float roots[2] = { -startB - squareRoot, squareRoot - startB };
        const int rootCount = startDiscriminant == 0.0f ? 1 : 2;
        for (int i = 0; i < rootCount && count < 2; ++i)
        {
            if (pz + nz * roots[i] <= 0.0f)
                times[count++] = roots[i] / speed;
        }
        if (count == 2)
            return 2;
    }

    // End hemispherical cap.
    const float endB = startB - edgeLength * nz;
    const float endC = startC + (edgeLength - (pz + pz)) * edgeLength;
    const float endDiscriminant = endB * endB - endC;
    if (endDiscriminant >= 0.0f)
    {
        const float squareRoot = sqrtf(endDiscriminant);
        const float roots[2] = { -endB - squareRoot, squareRoot - endB };
        const int rootCount = endDiscriminant == 0.0f ? 1 : 2;
        for (int i = 0; i < rootCount && count < 2; ++i)
        {
            if (pz + nz * roots[i] >= edgeLength)
                times[count++] = roots[i] / speed;
        }
    }
    return count;
#endif
}


int getIntersectionOfCapsAndEdgeNew(const Vec3& start, const Vec3& axis,
                                    const Vec3& edgeStart, const Vec3& edgeAxis,
                                    float radius, float* times, Vec3* points)
{
    const Vec3 end = add(start, axis);
    const Vec3 edgeEnd = add(edgeStart, edgeAxis);
    float firstParameter = 0.0f;
    float secondParameter = 0.0f;
    if (getClosestDistanceBetweenLines(start, end, edgeStart, edgeEnd,
                                       firstParameter, secondParameter) > radius)
        return 0;

    float candidateTimes[2];
    const int candidateCount = getIntersectionOfCapsAndEdgeInternal(
        start, axis, edgeStart, edgeAxis, radius, candidateTimes);
    int count = 0;
    for (int i = 0; i < candidateCount; ++i)
    {
        const float time = candidateTimes[i];
        if (time >= 0.0f && time <= 1.0f)
        {
#if DEDICATED && !defined(_MSC_VER)
            // ELF 083ABAC9..083ABB23: live products, point stores, then the time store.
            using namespace bf2x87;
            using bf2x87::add;
            const Real x=mul(wide(axis.x),wide(time)),y=mul(wide(axis.y),wide(time)),z=mul(wide(time),wide(axis.z));
            store(x); store(y); store(z);
            const Real px=add(x,wide(start.x)),py=add(y,wide(start.y)),pz=add(z,wide(start.z));
            store(px); store(py); store(pz);
            points[count]={store(px),store(py),store(pz)};
            times[count]=candidateTimes[i];
#else
            times[count] = time;
            points[count] = add(start, scaled(axis, time));
#endif
            ++count;
        }
    }
    return count;
}

static float projectedComponent(const Vec3& value, int component)
{
    return component == 0 ? value.x : (component == 1 ? value.y : value.z);
}

// Bits correspond to edges (v2,v0), (v0,v1), (v1,v2).
unsigned int classifyPointToTriEdges(const Vec3** vertices, const Vec3& normal,
                                     const Vec3& point)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083AD610..083AD7AB: unordered Y selects XZ; unordered Z selects YZ.
    // Edge determinants and the V0/V2/V1 centroid remain live through their tests.
    using namespace bf2x87;
    using bf2x87::add;
    const int a=!greater(wide(.7f),wide(std::fabs(normal.y))) ? 0 :
                !greater(wide(std::fabs(normal.z)),wide(.3f)) ? 1 : 0;
    const int b=!greater(wide(.7f),wide(std::fabs(normal.y))) ? 2 :
                !greater(wide(std::fabs(normal.z)),wide(.3f)) ? 2 : 1;
    const auto lane=[](const Vec3& v,int i) { return wide(projectedComponent(v,i)); };
    unsigned int mask=0;
    const int starts[]={2,0,1},ends[]={0,1,2};
    for (int edge=0;edge<3;++edge) {
        const Vec3& p=*vertices[starts[edge]],q=*vertices[ends[edge]];
        const Real px=sub(lane(point,a),lane(p,a)),py=sub(lane(point,b),lane(p,b));
        const Real ex=sub(lane(q,a),lane(p,a)),ey=sub(lane(q,b),lane(p,b));
        store(px); store(py); store(ex); store(ey);
        if (greaterEqual(sub(mul(px,ey),mul(py,ex)),wide(0))) mask|=1u<<edge;
    }
    const auto centre=[&](int i) {
        return mul(add(add(lane(*vertices[0],i),lane(*vertices[2],i)),lane(*vertices[1],i)),wide(1.0f/3.0f));
    };
    const Real cx=sub(centre(a),lane(*vertices[1],a)),cy=sub(centre(b),lane(*vertices[1],b));
    const Real ex=sub(lane(*vertices[2],a),lane(*vertices[1],a)),ey=sub(lane(*vertices[2],b),lane(*vertices[1],b));
    if (less(sub(mul(cx,ey),mul(cy,ex)),wide(0))) mask^=7u;
    return mask;
#else
    int firstAxis;
    int secondAxis;
    if (fabsf(normal.y) >= 0.7f)
    {
        firstAxis = 0;
        secondAxis = 2;
    }
    else if (fabsf(normal.z) <= 0.3f)
    {
        firstAxis = 1;
        secondAxis = 2;
    }
    else
    {
        firstAxis = 0;
        secondAxis = 1;
    }

    const Vec3 centroid = scaled(add(add(*vertices[0], *vertices[1]), *vertices[2]), 1.0f / 3.0f);
    const int starts[3] = { 2, 0, 1 };
    const int ends[3] = { 0, 1, 2 };
    unsigned int mask = 0;
    for (int edge = 0; edge < 3; ++edge)
    {
        const Vec3& edgeStart = *vertices[starts[edge]];
        const Vec3& edgeEnd = *vertices[ends[edge]];
        const float px = projectedComponent(point, firstAxis) - projectedComponent(edgeStart, firstAxis);
        const float py = projectedComponent(point, secondAxis) - projectedComponent(edgeStart, secondAxis);
        const float ex = projectedComponent(edgeEnd, firstAxis) - projectedComponent(edgeStart, firstAxis);
        const float ey = projectedComponent(edgeEnd, secondAxis) - projectedComponent(edgeStart, secondAxis);
        if (px * ey - py * ex >= 0.0f)
            mask |= 1u << edge;
    }

    const Vec3& orientationStart = *vertices[1];
    const Vec3& orientationEnd = *vertices[2];
    const float cx = projectedComponent(centroid, firstAxis)
                   - projectedComponent(orientationStart, firstAxis);
    const float cy = projectedComponent(centroid, secondAxis)
                   - projectedComponent(orientationStart, secondAxis);
    const float ox = projectedComponent(orientationEnd, firstAxis)
                   - projectedComponent(orientationStart, firstAxis);
    const float oy = projectedComponent(orientationEnd, secondAxis)
                   - projectedComponent(orientationStart, secondAxis);
    if (cx * oy - cy * ox < 0.0f)
        mask ^= 7u;
    return mask;
#endif
}

// An endpoint miss reports which endpoint the caller should test as a sphere.
bool checkSphereLineCollision(const Vec3& center, float radius, const Vec3* lineStart,
                              const Vec3* lineEnd, Vec3& outPosition, Vec3& outNormal,
                              float& outDistance, int& outEndpoint)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083AD7F1..083ADA21 computes two lengths: the first from live
    // differences only guards the query; the second reloads the saved line.
    using namespace response_arithmetic;
    using response_arithmetic::dot;
    const Vector liveLine=difference(*lineEnd,*lineStart);
    const Vec3 line=stored(liveLine);
    if (!greater(root(squaredXYZ(liveLine)),wide(0))) return false;
    const Vec3 offset=stored(difference(center,*lineStart));
    const Vector savedLine=response_arithmetic::load(line);
    const Real length=root(squaredXYZ(savedLine)),inverse=div(wide(1),length);
    const Real projection=mul(dot(response_arithmetic::load(offset),savedLine),inverse);
    if (greater(wide(0),projection)) { outEndpoint=0; return false; }
    if (greater(projection,length)) { outEndpoint=1; return false; }
    const Vector scaledLine=times(times(savedLine,projection),inverse);
    stored(scaledLine);
    const Vector position=plus(response_arithmetic::load(*lineStart),scaledLine);
    outPosition=stored(position);
    const Vector delta=minus(response_arithmetic::load(center),position);
    outNormal=stored(delta);
    const Real square=dot(delta,delta);
    if (greater(square,mul(wide(radius),wide(radius)))) return false;
    const Real magnitude=root(square),scale=div(wide(1),magnitude);
    outNormal=stored(times(response_arithmetic::load(outNormal),scale));
    outDistance=store(sub(magnitude,wide(radius)));
    return true;
#else
    const Vec3 line = subtract(*lineEnd, *lineStart);
    const float lineLength = sqrtf(lengthSquared(line));
    if (lineLength <= 0.0f)
        return false;
    const float projection = dot(subtract(center, *lineStart), line) / lineLength;
    if (projection < 0.0f)
    {
        outEndpoint = 0;
        return false;
    }
    if (projection > lineLength)
    {
        outEndpoint = 1;
        return false;
    }

    outPosition = add(*lineStart, scaled(line, projection / lineLength));
    outNormal = subtract(center, outPosition);
    const float normalLengthSquared = lengthSquared(outNormal);
    if (normalLengthSquared > radius * radius)
        return false;
    const float normalLength = sqrtf(normalLengthSquared);
    const float inverseLength = 1.0f / normalLength; // zero-length division is shipped behavior
    outNormal.x *= inverseLength;
    outNormal.y *= inverseLength;
    outNormal.z *= inverseLength;
    outDistance = normalLength - radius;
    return true;
#endif
}


bool checkSpherePointCollision(const Vec3& center, float radius, const Vec3* point,
                               Vec3& outPosition, Vec3& outNormal, float& outDistance)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083ADA43..083ADAD8: norm uses live differences, normalization reloads copies.
    using namespace bf2x87;
    const Vec3 position=*point;
    const Real dx=sub(wide(center.x),wide(position.x)),dy=sub(wide(center.y),wide(position.y)),
        dz=sub(wide(center.z),wide(position.z));
    const Vec3 normal{store(dx),store(dy),store(dz)};
    const Real square=bf2x87::add(bf2x87::add(mul(dy,dy),mul(dx,dx)),mul(dz,dz));
    if (greater(square,mul(wide(radius),wide(radius)))) return false;
    outPosition.z=position.z;
    Real length=squareRoot(square);
    outPosition.x=position.x; outPosition.y=position.y;
    if (isNaN(length)) length=wide(::sqrtf(store(square)));
    const Real inverse=div(wide(1),length);
    outNormal={store(mul(wide(normal.x),inverse)),store(mul(wide(normal.y),inverse)),
        store(mul(inverse,wide(normal.z)))};
    outDistance=store(sub(length,wide(radius)));
    return true;
#else
    const Vec3 normal = subtract(center, *point);
    const float normalLengthSquared = lengthSquared(normal);
    if (normalLengthSquared > radius * radius)
        return false;
    outPosition = *point;
    outNormal = normal;
    const float normalLength = sqrtf(normalLengthSquared);
    const float inverseLength = 1.0f / normalLength; // zero-length division is shipped behavior
    outNormal.x *= inverseLength;
    outNormal.y *= inverseLength;
    outNormal.z *= inverseLength;
    outDistance = normalLength - radius;
    return true;
#endif
}


bool checkShiftedFaceCollision(const Vec3& v0, const Vec3& v1, const Vec3& v2, const Vec3& normal,
                               const Vec3& start, const Vec3& end, float radius,
                               Vec3& outPosition, float& outDistanceA, float& outDistanceB,
                               const Mat4& /*objectToWorld*/)
{
    ++collisionStatsData->shiftedFaceChecks;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083ABBF7..083ABE16 keeps the shared normal offset live while
    // shifting the vertices, then reloads its saved copy after collision dispatch.
    using namespace response_arithmetic;
    const Vector offset=times(response_arithmetic::load(normal),wide(radius));
    const Vec3 savedOffset=stored(offset);
    if (greater(wide(FLT_EPSILON),squaredXYZ(difference(end,start)))) return false;
    const Vec3 shifted0=stored(plus(response_arithmetic::load(v0),offset));
    const Vec3 shifted1=stored(plus(response_arithmetic::load(v1),offset));
    const Vec3 shifted2=stored(plus(response_arithmetic::load(v2),offset));
    float distanceA,distanceB;
    if (!checkFaceAndEdgeCollision(shifted0,shifted1,shifted2,normal,start,end,
        outPosition,distanceA,distanceB,false,0)) return false;
    outDistanceA=distanceA; outDistanceB=distanceB;
    outPosition=stored(difference(outPosition,savedOffset));
    return true;
#else
    const Vec3 shifted0 = add(v0, scaled(normal, radius));
    const Vec3 shifted1 = add(v1, scaled(normal, radius));
    const Vec3 shifted2 = add(v2, scaled(normal, radius));
    if (lengthSquared(subtract(end, start)) < FLT_EPSILON)
        return false;
    if (!checkFaceAndEdgeCollision(shifted0, shifted1, shifted2, normal, start, end,
                                   outPosition, outDistanceA, outDistanceB, false, 0.0f))
        return false;
    outPosition = subtract(outPosition, scaled(normal, radius));
    return true;
#endif
}


bool checkSphereTriCollision(const Vec3** vertices, const Vec3& normal, const Vec3& center,
                             float radius, Vec3& outPosition, Vec3& outNormal, float& outDistance)
{
    ++collisionStatsData->sphereChecks;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083ADB3D..083ADBF2 tests the stored plane distance, but projects
    // with its live value. FCHS precedes the normal products and centre additions.
    using namespace response_arithmetic;
    using response_arithmetic::dot;
    const Real liveDistance=dot(difference(center,*vertices[0]),response_arithmetic::load(normal));
    const float planeDistance=store(liveDistance);
    if (std::fabs(planeDistance)>radius) return false;
    const Vec3 projected=stored(plus(response_arithmetic::load(center),times(response_arithmetic::load(normal),-liveDistance)));
#else
    const float planeDistance = dot(subtract(center, *vertices[0]), normal);
    if (fabsf(planeDistance) > radius)
        return false;
    const Vec3 projected = subtract(center, scaled(normal, planeDistance));
#endif
    const unsigned int edgeMask = classifyPointToTriEdges(vertices, normal, projected);
    if (edgeMask == 7u)
    {
        outPosition = projected;
        outNormal = normal;
        outDistance = planeDistance - radius;
        return true;
    }

    int rememberedVertex = -1;
    int previous = 2;
    for (int current = 0; current < 3; ++current)
    {
        if ((edgeMask & (1u << current)) == 0)
        {
            int endpoint = -1;
            if (checkSphereLineCollision(center, radius, vertices[current], vertices[previous],
                                         outPosition, outNormal, outDistance, endpoint))
                return true;
            if (endpoint == 0)
                rememberedVertex = current;
            else if (endpoint == 1)
                rememberedVertex = previous;
        }
        previous = current;
    }
    return rememberedVertex >= 0
        && checkSpherePointCollision(center, radius, vertices[rememberedVertex],
                                     outPosition, outNormal, outDistance);
}

// The large middle arm in retail draws the candidate capsules when the
// global debug toggle is enabled; it has no effect on the collision result and the server tree has
// no recovered DebugRenderer cylinder surface yet.
bool checkExpandedEdgesCollision(unsigned int /*edgeMask*/, const Vec3& v0, const Vec3& v1,
                                 const Vec3& v2, const Vec3& /*faceNormal*/, const Vec3& start,
                                 const Vec3& end, float radius, Vec3& outPosition,
                                 Vec3& outNormal, float& outDistanceA, float& outDistanceB,
                                 const Mat4& /*objectToWorld*/)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083ABE30..083ACFE4: candidate calls store vectors; selected-edge
    // normalization, projection and remaining travel retain live differences.
    using namespace response_arithmetic;
    using bf2x87::add;
    const Vec3* vertices[]={&v0,&v1,&v2};
    const Vec3 velocity=stored(difference(end,start));
    float bestTime=FLT_MAX;
    Vec3 center{};
    const Vec3* first=nullptr; const Vec3* last=nullptr;
    int previous=2;
    for (int current=0;current<3;previous=current++) {
        float times[2]; Vec3 points[2]={{0,0,0},{0,0,0}};
        const Vec3 edge=stored(difference(*vertices[previous],*vertices[current]));
        const int count=getIntersectionOfCapsAndEdgeNew(start,velocity,*vertices[current],edge,radius,times,points);
        if (count<=0) continue;
        const int selected=count==2 && !greater(wide(times[1]),wide(times[0])) ? 1 : 0;
        if (!greaterEqual(wide(times[selected]),wide(bestTime))) {
            bestTime=times[selected]; center=points[selected];
            first=vertices[current]; last=vertices[previous];
        }
    }
    if (!first) return false;
    const Vector liveEdge=difference(*last,*first);
    Vec3 direction=stored(liveEdge);
    Real edgeSquare=squaredXYZ(liveEdge);
    if (!less(bf2x87::abs(sub(edgeSquare,wide(1))),wide(FLT_EPSILON))) {
        if (less(bf2x87::abs(edgeSquare),wide(FLT_EPSILON))) direction={0,0,0};
        else {
            Real length=squareRoot(edgeSquare);
            if (isNaN(length)) { edgeSquare=wide(store(edgeSquare)); length=wide(::sqrtf(store(edgeSquare))); }
            direction=stored(times(load(direction),div(wide(1),length)));
        }
    }
    const Real projection=dot(load(direction),difference(center,*first));
    if (greaterEqual(wide(0),projection)) outPosition=*first;
    else if (!greaterEqual(mul(projection,projection),edgeSquare))
        outPosition=stored(plus(times(load(direction),projection),load(*first)));
    else outPosition=*last;
    const Vector separation=difference(center,outPosition);
    outNormal=stored(separation);
    const Real square=squaredXYZ(separation);
    if (!less(wide(std::fabs(store(sub(square,wide(1))))),wide(FLT_EPSILON))) {
        if (less(bf2x87::abs(square),wide(FLT_EPSILON))) outNormal={0,0,0};
        else outNormal=stored(times(load(outNormal),div(wide(1),root(square))));
    }
    const Vector remaining=difference(end,center);
    outDistanceA=store(dot(remaining,load(outNormal)));
#if defined(BF2X87_SOFT_EXTENDED)
    const Real depth=-root(squaredXYZ(remaining));
#else
    // [CHOSEN, not recovered] Host barrier preserves ELF 083AC99E's
    // FCHS before FSTP under directed rounding.
    volatile Real depth=-root(squaredXYZ(remaining));
#endif
    outDistanceB=store(depth);
    return true;
#else
    const Vec3* vertices[3] = { &v0, &v1, &v2 };
    const Vec3 velocity = subtract(end, start);
    float bestTime = FLT_MAX;
    Vec3 bestCenter;
    int bestCurrent = -1;
    int bestPrevious = -1;
    int previous = 2;
    for (int current = 0; current < 3; ++current)
    {
        const Vec3 edgeAxis = subtract(*vertices[previous], *vertices[current]);
        float times[2];
        Vec3 points[2];
        const int count = getIntersectionOfCapsAndEdgeNew(start, velocity, *vertices[current],
                                                          edgeAxis, radius, times, points);
        if (count > 0)
        {
            int selected = 0;
            if (count == 2 && times[1] <= times[0])
                selected = 1;
            if (times[selected] < bestTime)
            {
                bestTime = times[selected];
                bestCenter = points[selected];
                bestCurrent = current;
                bestPrevious = previous;
            }
        }
        previous = current;
    }
    if (bestCurrent < 0)
        return false;

    const Vec3 edge = subtract(*vertices[bestPrevious], *vertices[bestCurrent]);
    const float edgeLengthSquared = lengthSquared(edge);
    const Vec3 edgeDirection = normalizedLikeEngine(edge);
    const float edgeProjection = dot(subtract(bestCenter, *vertices[bestCurrent]), edgeDirection);
    if (edgeProjection <= 0.0f)
        outPosition = *vertices[bestCurrent];
    else if (edgeProjection * edgeProjection < edgeLengthSquared)
        outPosition = add(*vertices[bestCurrent], scaled(edgeDirection, edgeProjection));
    else
        outPosition = *vertices[bestPrevious];

    outNormal = normalizedLikeEngine(subtract(bestCenter, outPosition));
    const Vec3 remainingTravel = subtract(end, bestCenter);
    outDistanceA = dot(remainingTravel, outNormal);
    outDistanceB = -sqrtf(lengthSquared(remainingTravel));
    return true;
#endif
}

// checkCapsuleEdgesCollision - /

// Tests the moving capsule axis against the three finite triangle-edge capsules, remembers one
// edge candidate, then projects that candidate's centre onto the selected triangle edge. The face
// normal argument is not read. Preserve two unusual retail choices: a two-intersection edge
// replaces every earlier candidate without comparing times, and a downward result normal is
// flipped while the radius is added back to the reported distance.
bool checkCapsuleEdgesCollision(const Vec3& v0, const Vec3& v1, const Vec3& v2,
                                const Vec3& /*faceNormal*/, const Vec3& start, const Vec3& end,
                                float radius, Vec3& outPosition, Vec3& outNormal,
                                float& outDistance)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace response_arithmetic;
    using bf2x87::add;
    // ELF 083ACFF0..083AD5E2: candidates are float call arguments/results;
    // the chosen edge and projection retain extended intermediates.
    const Vec3* vertices[]={&v0,&v1,&v2};
    const Vec3 velocity=stored(difference(end,start));
    const Vec3* first=nullptr; const Vec3* last=nullptr;
    Vec3 center{};
    float bestTime=FLT_MAX;
    int previous=2;
    for (int current=0;current<3;previous=current++) {
        float edgeTimes[2]; Vec3 points[2]={{0,0,0},{0,0,0}};
        const Vec3 edge=stored(difference(*vertices[previous],*vertices[current]));
        const int count=getIntersectionOfCapsAndEdgeNew(start,velocity,*vertices[current],edge,radius,edgeTimes,points);
        if (count==2 || (count>0 && !greaterEqual(wide(edgeTimes[0]),wide(bestTime)))) {
            if (count==2) center=stored(plus(load(points[0]),times(difference(points[1],points[0]),wide(0.5f))));
            else center=points[0];
            bestTime=edgeTimes[0]; first=vertices[current]; last=vertices[previous];
        }
    }
    if (!first) return false;
    const Vector liveEdge=difference(*last,*first);
    Vec3 direction=stored(liveEdge);
    Real edgeSquare=squaredXYZ(liveEdge);
    if (!less(bf2x87::abs(sub(edgeSquare,wide(1))),wide(FLT_EPSILON))) {
        if (less(bf2x87::abs(edgeSquare),wide(FLT_EPSILON))) direction={0,0,0};
        else {
            Real length=squareRoot(edgeSquare);
            if (isNaN(length)) { length=wide(::sqrtf(store(edgeSquare))); edgeSquare=wide(store(edgeSquare)); }
            direction=stored(times(load(direction),div(wide(1),length)));
        }
    }
    const Vector offset=difference(center,*first);
    const Real projection=dot(load(direction),offset);
    if (greaterEqual(wide(0),projection)) outPosition=*first;
    else if (!greaterEqual(mul(projection,projection),edgeSquare))
        outPosition=stored(plus(times(load(direction),projection),load(*first)));
    else outPosition=*last;
    const Vector separation=difference(center,outPosition);
    outNormal=stored(separation);
    const Vec3 saved=outNormal;
    Vector mixed={separation.x,wide(saved.y),wide(saved.z)};
    const Real square=squaredXYZ(mixed);
    if (!less(wide(std::fabs(store(sub(square,wide(1))))),wide(FLT_EPSILON))) {
        if (less(bf2x87::abs(square),wide(FLT_EPSILON))) outNormal={0,0,0};
        else {
            Real length=squareRoot(square);
            if (isNaN(length)) { length=wide(::sqrtf(store(square))); mixed=load(outNormal); }
            outNormal=stored(times(mixed,div(wide(1),length)));
        }
    }
    // Distance reloads all three original separation stores after normalization.
#if defined(BF2X87_SOFT_EXTENDED)
    const Real depth=-sub(wide(radius),root(squaredXYZ(load(saved))));
#else
    // [CHOSEN, not recovered] Keep FCHS before the host float conversion.
    volatile Real depth=-sub(wide(radius),root(squaredXYZ(load(saved))));
#endif
    outDistance=store(depth);
    if (less(wide(outNormal.y),wide(0))) {
        outNormal={-outNormal.x,-outNormal.y,-outNormal.z};
        outDistance=store(add(wide(radius),wide(outDistance)));
    }
    return true;
#else
    const Vec3* vertices[3] = { &v0, &v1, &v2 };
    const Vec3 velocity = subtract(end, start);

    const Vec3* bestEdgeStart = 0;
    const Vec3* bestEdgeEnd = 0;
    Vec3 bestCenter = {};
    float bestTime = FLT_MAX;
    bool found = false;

    int previous = 2;
    for (int current = 0; current < 3; ++current)
    {
        float times[2];
        Vec3 points[2] = {};
        const Vec3 edgeAxis = subtract(*vertices[previous], *vertices[current]);
        const int count = getIntersectionOfCapsAndEdgeNew(start, velocity, *vertices[current],
                                                          edgeAxis, radius, times, points);
        if (count > 0)
        {
            if (count == 2)
            {
                found = true;
                bestCenter = add(points[0], scaled(subtract(points[1], points[0]), 0.5f));
                bestTime = times[0];
                bestEdgeStart = vertices[current];
                bestEdgeEnd = vertices[previous];
            }
            else if (times[0] < bestTime)
            {
                found = true;
                bestCenter = points[0];
                bestTime = times[0];
                bestEdgeStart = vertices[current];
                bestEdgeEnd = vertices[previous];
            }
        }
        previous = current;
    }

    if (!found)
        return false;

    const Vec3 edge = subtract(*bestEdgeEnd, *bestEdgeStart);
    const float edgeLengthSquared = lengthSquared(edge);
    const Vec3 edgeDirection = normalizedLikeEngine(edge);
    const float projection = dot(subtract(bestCenter, *bestEdgeStart), edgeDirection);
    if (projection <= 0.0f)
        outPosition = *bestEdgeStart;
    else if (projection * projection < edgeLengthSquared)
        outPosition = add(*bestEdgeStart, scaled(edgeDirection, projection));
    else
        outPosition = *bestEdgeEnd;

    const Vec3 separation = subtract(bestCenter, outPosition);
    outNormal = normalizedLikeEngine(separation);
    outDistance = sqrtf(lengthSquared(separation)) - radius;
    if (outNormal.y < 0.0f)
    {
        outNormal.x = -outNormal.x;
        outNormal.y = -outNormal.y;
        outNormal.z = -outNormal.z;
        outDistance += radius;
    }
    return true;
#endif
}

// Tests two equal-radius capsules using their axis closest points. Reports only
// nondegenerate axis separation and nonpositive overlap depth. The normal points from
// the second axis toward the first; closest points are recomputed from the returned parameters.
bool capsuleVsCapsuleCollision(const Vec3& p0, const Vec3& p1, const Vec3& q0, const Vec3& q1,
                               float radius, Vec3& outContact, Vec3& outNormal, float& outDepth)
{
    float s = 0.0f;
    float t = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083AA66A..083AA67D: store the returned distance before its consumers.
    const float d = bf2x87::store(getClosestDistanceBetweenLines(p0, p1, q0, q1, s, t));
#else
    const float d = static_cast<float>(getClosestDistanceBetweenLines(p0, p1, q0, q1, s, t));
#endif

#if DEDICATED && !defined(_MSC_VER)
    // ELF 083AA67D..083AA85B: distance is binary32, but axis differences,
    // closest points, depth, normal and the contact correction remain live.
    using namespace response_arithmetic;
    using bf2x87::add;
    const Vector p=difference(p1,p0),q=difference(q1,q0);
    stored(p); stored(q);
    if (greater(wide(FLT_EPSILON),wide(std::fabs(d)))) return false;
    const Vector a=plus(times(p,wide(s)),response_arithmetic::load(p0));
    const Vec3 savedA=stored(a);
    const Vector b=plus(times(q,wide(t)),response_arithmetic::load(q0));
    stored(b);
    const Real overlap=sub(add(wide(radius),wide(radius)),wide(d)),depth=-overlap;
    if (greater(depth,wide(0))) return false;
    const Vector normal=times(minus(b,a),div(wide(-1),wide(d)));
    outNormal=stored(normal);
    const Real correction=sub(wide(radius),overlap);
    outContact=stored(minus(response_arithmetic::load(savedA),times(normal,correction)));
    outDepth=store(depth);
    return true;
#else
    const float px = p1.x - p0.x;
    const float py = p1.y - p0.y;
    const float pz = p1.z - p0.z;
    const float qx = q1.x - q0.x;
    const float qy = q1.y - q0.y;
    const float qz = q1.z - q0.z;

    if (fabsf(d) >= FLT_EPSILON)
    {
        const float ax = px * s + p0.x;
        const float ay = py * s + p0.y;
        const float az = s * pz + p0.z;
        const float bx = qx * t + q0.x;
        const float by = qy * t + q0.y;
        const float bz = qz * t + q0.z;
        const float depth = -(radius + radius - d);
        if (depth <= 0.0f)
        {
            const float inv = -1.0f / d;
            const float ny = (by - ay) * inv;
            const float nz = (bz - az) * inv;
            const float nx = (bx - ax) * inv;
            outNormal.x = nx;
            outNormal.y = ny;
            const float k = radius - (radius + radius - d);
            outNormal.z = nz;
            outContact.x = ax - nx * k;
            outContact.y = ay - ny * k;
            outContact.z = az - k * nz;
            outDepth = depth;
            return true;
        }
    }
    return false;
#endif
}

} // namespace world
} // namespace hfe
} // namespace dice
