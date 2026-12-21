// Version-8 BSP construction and collision traversal. Preserve floating-point branch order
// when deciding near/far split-plane searches. Source path is attested by anonymous-namespace symbols.

#include "Bsp.h"
#include "BspBuilder.h"

#include <cmath>
#include <cstring>
#include <float.h>

#include "../IO/Stream/IStream.h"
#include "../Math/Intersect.h"
#include "CollisionGeometry.h"
#include "GeomUtil.h"
#include "../Platform/X87Compat.h"

namespace dice {
namespace hfe {
namespace world {

namespace {
inline void readBytes(io::IStream* s, void* dst, unsigned int n) { s->read(dst, n); }
#if DEDICATED && !defined(_MSC_VER)
bf2x87::Real queryRoot(bf2x87::Real value)
{
    const auto root=bf2x87::squareRoot(value);
    return bf2x87::isNaN(root) ? bf2x87::wide(::sqrtf(bf2x87::store(value))) : root;
}
#endif
} // namespace

// every word but +0x3C zeroed (the ELF stores nothing to m_vertices; load and
// build both assign it before any read).
BspV8::BspV8()
    : m_vertices(0), m_queryCounter(0)
{
    m_min.x = m_min.y = m_min.z = 0.0f;
    m_max.x = m_max.y = m_max.z = 0.0f;
}

// the three vectors' storage. Nothing else is owned.
BspV8::~BspV8()
{
}

// copyFaces - 0x8395310, 564 B.
void BspV8::copyFaces(const std::vector<CollisionFace>* faces)
{
    const unsigned int n = static_cast<unsigned int>(faces->size());
    BspNode::Face blank;
    blank.lastQueryStamp = 0;
    blank.normal.x = blank.normal.y = blank.normal.z = 0.0f;
    blank.material = 0;
    blank.v0 = blank.v1 = blank.v2 = 0;
    m_faces.resize(n, blank);                    // grow with blanks / shrink, as the ELF's
                                                 //   _M_fill_insert / erase pair
    const Vec3* verts = m_vertices->empty() ? 0 : &(*m_vertices)[0];
#if DEDICATED && !defined(_MSC_VER)
    for (unsigned int i = 0; i < faces->size(); ++i)
#else
    for (unsigned int i = 0; i < n; ++i)
#endif
    {
        const CollisionFace& src = (*faces)[i];
        BspNode::Face& f = m_faces[i];
        f.v0 = static_cast<unsigned short>(src.v0);
        f.v1 = static_cast<unsigned short>(src.v1);
        f.v2 = static_cast<unsigned short>(src.v2);
        f.material = src.material;

        const Vec3& a = verts[f.v0];
        const Vec3& b = verts[f.v1];
        const Vec3& c = verts[f.v2];
        // e1 = c - b, e2 = b - a; normal = cross(e1, e2)
#if DEDICATED && !defined(_MSC_VER)
        // ELF 083953EF..0839551C: only e1.x spills before the first cross lane.
        // Later lanes reload the stored edges; only normal.x spills before its square.
        using namespace bf2x87;
        const Real e1x=sub(wide(c.x),wide(b.x)),e1y=sub(wide(c.y),wide(b.y)),
            e1z=sub(wide(c.z),wide(b.z));
        const Vec3 e1{store(e1x),store(e1y),store(e1z)};
        const Real e2x=sub(wide(b.x),wide(a.x)),e2y=sub(wide(b.y),wide(a.y)),
            e2z=sub(wide(b.z),wide(a.z));
        const Vec3 e2{store(e2x),store(e2y),store(e2z)};
        f.normal.x=store(sub(mul(e1y,e2z),mul(e1z,e2y)));
        const Real ny=sub(mul(wide(e2.x),wide(e1.z)),mul(wide(e2.z),wide(e1.x)));
        f.normal.y=store(ny);
        const Real nz=sub(mul(wide(e2.y),wide(e1.x)),mul(wide(e2.x),wide(e1.y)));
        f.normal.z=store(nz);
        const Real square=add(add(mul(ny,ny),mul(wide(f.normal.x),wide(f.normal.x))),mul(nz,nz));
        if (!less(wide(std::fabs(store(sub(square,wide(1))))),wide(FLT_EPSILON))) {
            if (less(bf2x87::abs(square),wide(FLT_EPSILON))) f.normal={0,0,0};
            else {
                const Real inverse=div(wide(1),queryRoot(square));
                f.normal.x=store(mul(wide(f.normal.x),inverse));
                f.normal.y=store(mul(wide(f.normal.y),inverse));
                f.normal.z=store(mul(inverse,wide(f.normal.z)));
            }
        }
#else
        const float e1x = c.x - b.x, e1y = c.y - b.y, e1z = c.z - b.z;
        const float e2x = b.x - a.x, e2y = b.y - a.y, e2z = b.z - a.z;
        f.normal.x = e1y * e2z - e1z * e2y;
        f.normal.y = e2x * e1z - e2z * e1x;
        f.normal.z = e2y * e1x - e2x * e1y;
        const float len2 = f.normal.y * f.normal.y + f.normal.x * f.normal.x + f.normal.z * f.normal.z;
        if (fabsf(len2 - 1.0f) >= 1.1920929e-7f)             // already unit? leave it
        {
            if (fabsf(len2) >= 1.1920929e-7f)
            {
                const float inv = 1.0f / sqrtf(len2);
                f.normal.x *= inv;
                f.normal.y *= inv;
                f.normal.z *= inv;
            }
            else
            {
                f.normal.x = f.normal.y = f.normal.z = 0.0f;  // degenerate face
            }
        }
#endif
        f.lastQueryStamp = 0;
    }
}

// load - 0x8394D40, 463 B. See Bsp.h for the byte format.
bool BspV8::load(io::IStream* stream, const std::vector<Vec3>* vertices,
                 const std::vector<CollisionFace>* faces)
{
    m_vertices = vertices;
    copyFaces(faces);

    readBytes(stream, &m_min, 12);
    readBytes(stream, &m_max, 12);

    unsigned int count = 0;
    readBytes(stream, &count, 4);
    Node blank;
    memset(&blank, 0, sizeof(blank));
    m_nodes.resize(count, blank);
    if (count)
        readBytes(stream, &m_nodes[0], count * sizeof(Node));   // (end - begin) & ~15

    readBytes(stream, &count, 4);
    m_faceIndices.resize(count, 0);
    if (count)
        readBytes(stream, &m_faceIndices[0], count * 2);        // (end - begin) & ~1
    return true;
}

// ELF 0x08394C50. Zero-length pools still issue writes; transfer counts are ignored.
bool BspV8::save(io::IStream* stream) const
{
    stream->write(&m_min, 12);
    stream->write(&m_max, 12);
    const unsigned int nodeCount = static_cast<unsigned int>(m_nodes.size());
    stream->write(&nodeCount, 4);
    stream->write(m_nodes.data(), static_cast<unsigned int>(m_nodes.size()) * 16);
    const unsigned int indexCount = static_cast<unsigned int>(m_faceIndices.size());
    stream->write(&indexCount, 4);
    stream->write(m_faceIndices.data(), static_cast<unsigned int>(m_faceIndices.size()) * 2);
    return true;
}

// ELF 83948F0 / dedicated PE 6C38A0. Native builder pointers are consumed here;
// only the fixed 16-byte Node and u16 face indices enter the stored/query format.
bool BspV8::build(const std::vector<Vec3>* vertices, const std::vector<CollisionFace>* faces, int mode)
{
    BspBuilder builder(*vertices, *faces, mode);
    m_vertices = vertices;
    copyFaces(faces);
    m_min = builder.getMins();
    m_max = builder.getMaxs();
    const std::vector<BspSimpleNode>& nodes = builder.getNodes();
    if (nodes.empty()) return false;
    const Node blank = {};
    m_nodes.resize(nodes.size(), blank);
    // Retail does not clear this pool on a second build; offsets append to the old pool.
    m_faceIndices.reserve(builder.getNumFaceReferences());
    for (unsigned int i = 0; i < nodes.size(); ++i)
    {
        m_nodes[i].split = nodes[i].split;
        m_nodes[i].flags = static_cast<unsigned int>(nodes[i].axis) & 3;
        for (unsigned int side = 0; side < 2; ++side)
        {
            if (nodes[i].children[side]) m_nodes[i].child[side] = nodes[i].children[side];
            else
            {
                m_nodes[i].flags |= nodes[i].faceCount[side] << (16 + 8 * side);
                m_nodes[i].flags |= 4u << side;
                m_nodes[i].child[side] = static_cast<unsigned int>(m_faceIndices.size());
                for (unsigned int j = 0; j < nodes[i].faceCount[side]; ++j)
                    m_faceIndices.push_back(static_cast<unsigned short>(nodes[i].faceIndices[side][j]));
            }
        }
    }
    return true;
}

// Collects collision faces along the requested segment.
bool BspV8::getCollidingFaces(std::vector<const BspNode::Face*>& out, const Vec3& p0,
                              const Vec3& p1, float radius, bool backFaces) const
{
    ++m_queryCounter;                            // inc [eax+40h] - before the empty test
    if (!m_nodes.empty())
    {
        SearchContext ctx;
        ctx.collectAll = 1;
        ctx.done = false;
        ctx.origin = p0;
        ctx.dir.x = p1.x - p0.x;
        ctx.dir.y = p1.y - p0.y;
        ctx.dir.z = p1.z - p0.z;
        ctx.radius = radius;
        ctx.backFaces = backFaces;
        ctx.noFacingFilter = false;
        ctx.firstHit = false;
        ctx.result = &out;
        ctx.closestFace = 0;                     // (the ELF leaves +0x30 unset in this mode)
        ctx.closestPoint.x = ctx.closestPoint.y = ctx.closestPoint.z = 0.0f;
        ctx.closestT = 0.0f;
        ctx.closestPlaneDist = 0.0f;
        ctx.counted = true;

#if DEDICATED && !defined(_MSC_VER)
        // ELF 08394F81..08394FF7: direction copies spill, norm and root remain live.
        using namespace bf2x87;
        const Real dx=sub(wide(p1.x),wide(p0.x)),dy=sub(wide(p1.y),wide(p0.y)),
            dz=sub(wide(p1.z),wide(p0.z));
        const Real len2=add(add(mul(dy,dy),mul(dx,dx)),mul(dz,dz));
        const bool sphereQuery=!greater(len2,wide(1.4210855e-14f));
#else
        const float len2 = ctx.dir.z * ctx.dir.z + ctx.dir.y * ctx.dir.y + ctx.dir.x * ctx.dir.x;
        const bool sphereQuery=len2 <= 1.4210855e-14f;
#endif
        if (sphereQuery)                       // a point: the sphere walk
        {
            ctx.noFacingFilter = true;
            ctx.epsilon = 0.001f;
            if (sphereIntersectsAABB(p0, radius, m_min, m_max))
                getSphereCollidingFaces(m_nodes[0], &ctx);
        }
        else                                     // the swept ray
        {
#if DEDICATED && !defined(_MSC_VER)
            ctx.epsilon=store(div(wide(0.000099999997f),queryRoot(len2)));
#else
            ctx.epsilon = 0.000099999997f / sqrtf(len2);        // 1e-4 in units of |dir|
#endif
            float tMin, tMax;
            if (rayRadiusIntersectsAABB(p0, ctx.dir, radius, m_min, m_max, tMin, tMax))
                getCollidingFaces(m_nodes[0], tMin, tMax, &ctx);
        }
    }
    return !out.empty();
}

// Traverses near then far children using a padded, clamped segment window. Near-child
// recursion retains the original window; far traversal starts at the radius-offset split
// and is skipped when unreachable or a first-hit query has finished.
bool BspV8::getCollidingFaces(const Node& node, float tMin, float tMax, SearchContext* ctx) const
{
    bool result = false;
    const unsigned int flags = node.flags;
    const int axis = static_cast<int>(flags & 3);

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0839555E..0839559B: live window, unordered lower selects zero;
    // unordered window comparison continues into traversal.
    using namespace bf2x87;
    Real t0=sub(wide(tMin),wide(ctx->epsilon));
    if (!greater(t0,wide(0))) t0=wide(0);
    Real t1=add(wide(ctx->epsilon),wide(tMax));
    if (greater(t1,wide(1))) t1=wide(1);
    if (greaterEqual(t0,t1)) return result;
#else
    float t0 = tMin - ctx->epsilon;  if (t0 <= 0.0f) t0 = 0.0f;
    float t1 = ctx->epsilon + tMax;  if (t1 >  1.0f) t1 = 1.0f;
    if (!(t0 < t1))
        return result;
#endif

    const float* dir = &ctx->dir.x;
    const float* org = &ctx->origin.x;
    float p[3], seg[3];
#if DEDICATED && !defined(_MSC_VER)
    const Real interval=sub(t1,t0);
#endif
    for (int i = 0; i < 3; ++i)
    {
#if DEDICATED && !defined(_MSC_VER)
        p[i]=store(add(mul(wide(dir[i]),t0),wide(org[i])));
        seg[i]=store(mul(wide(dir[i]),interval));
#else
        p[i]   = dir[i] * t0 + org[i];
        seg[i] = dir[i] * (t1 - t0);
#endif
    }
    const float split = node.split;
    const unsigned int near = (p[axis] >= split) ? 1u : 0u;

    // The near child, with the original window
    if (flags & (4u << near))
    {
        const unsigned int count = (flags >> (8 * near + 16)) & 0xFF;
        result = ctx->collectAll
               ? copyCollidingFaces(ctx, node.child[near], count)
               : findClosestFace(node, near, ctx, node.child[near], count);
    }
    else
    {
        result = getCollidingFaces(m_nodes[node.child[near]], tMin, tMax, ctx);
    }

    if (ctx->done)
        return result;

    // The far child
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08395667..083957EF: offset planes/quotients stay live; callback
    // completion precedes fresh split/radius/flags reads for the far child.
    Real tSplit=wide(tMin);
    if (near==0) {
        const Real plane=sub(wide(node.split),wide(ctx->radius));
        if (greater(plane,wide(p[axis]))) {
            if (greaterEqual(wide(0),wide(dir[axis]))) return result;
            if (greater(sub(plane,wide(p[axis])),wide(seg[axis]))) return result;
            tSplit=div(sub(plane,wide(org[axis])),wide(dir[axis]));
        }
    } else {
        const Real plane=add(wide(ctx->radius),wide(node.split));
        if (greaterEqual(wide(p[axis]),plane)) {
            if (greaterEqual(wide(dir[axis]),wide(0))) return result;
            if (greaterEqual(wide(seg[axis]),sub(plane,wide(p[axis])))) return result;
            tSplit=div(sub(plane,wide(org[axis])),wide(dir[axis]));
        }
    }
#else
    float tSplit = tMin;
    if (near == 0)
    {
        const float plane = split - ctx->radius;
        if (plane > p[axis])                     // p is short of the offset plane
        {
            if (dir[axis] <= 0.0f)  return result;          // moving away from it
            if (plane - p[axis] > seg[axis]) return result; // segment does not reach it
            tSplit = (plane - org[axis]) / dir[axis];
        }
    }
    else
    {
        const float plane = ctx->radius + split;
        if (!(p[axis] < plane))                  // p is beyond the offset plane
        {
            if (!(dir[axis] < 0.0f)) return result;
            if (!(seg[axis] < plane - p[axis])) return result;
            tSplit = (plane - org[axis]) / dir[axis];
        }
    }
#endif

    const unsigned int far = 1u - near;
    if (node.flags & (4u << far))
    {
        const unsigned int count = (node.flags >> (8 * far + 16)) & 0xFF;
        result = ctx->collectAll
               ? copyCollidingFaces(ctx, node.child[far], count)
               : findClosestFace(node, far, ctx, node.child[far], count);
    }
    else
    {
#if DEDICATED && !defined(_MSC_VER)
        result = getCollidingFaces(m_nodes[node.child[far]],store(tSplit),tMax,ctx);
#else
        result = getCollidingFaces(m_nodes[node.child[far]], tSplit, tMax, ctx);
#endif
    }
    return result;
}

// getSphereCollidingFaces - 0x8395860, 348 B. Both children whose slab the sphere overlaps.
bool BspV8::getSphereCollidingFaces(const Node& node, SearchContext* ctx) const
{
    bool result = false;
    const unsigned int flags = node.flags;
    const int axis = static_cast<int>(flags & 3);
    const float c = (&ctx->origin.x)[axis];
    const float split = node.split;
    const unsigned int near = (c >= split) ? 1u : 0u;

    if (flags & (4u << near))
        result = copyCollidingFaces(ctx, node.child[near], (flags >> (8 * near + 16)) & 0xFF);
    else
        result = getSphereCollidingFaces(m_nodes[node.child[near]], ctx);

#if DEDICATED && !defined(_MSC_VER)
    // ELF 083958E3..083958F8 / 08395974..08395983: live offset and
    // ordered JA rejection, so unordered also descends into the far child.
    using namespace bf2x87;
    const bool overlapsFar=near ? !greater(wide(c),add(wide(ctx->radius),wide(node.split)))
                               : !greater(sub(wide(node.split),wide(ctx->radius)),wide(c));
#else
    const bool overlapsFar = near ? (c <= ctx->radius + split) : (split - ctx->radius <= c);
#endif
    if (overlapsFar)
    {
        const unsigned int far = 1u - near;
        if (node.flags & (4u << far))
            result = copyCollidingFaces(ctx, node.child[far], (node.flags >> (8 * far + 16)) & 0xFF);
        else
            result = getSphereCollidingFaces(m_nodes[node.child[far]], ctx);
    }
    return result;
}

// copyCollidingFaces - 0x83959C0, 243 B. A leaf's faces: each unstamped face is stamped, and
// pushed if (noFacingFilter || (dot(dir, n) >= 0) == backFaces).
bool BspV8::copyCollidingFaces(SearchContext* ctx, unsigned int start, unsigned int count) const
{
    bool pushed = false;
    for (unsigned int i = start; i < start + count; ++i)
    {
        BspNode::Face& f = m_faces[m_faceIndices[i]];             // m_faces is mutable
        if (f.lastQueryStamp == m_queryCounter)
            continue;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 08395A2A..08395A54: X/Y/Z dot remains live through SETAE.
        using namespace bf2x87;
        const bool facing=ctx->noFacingFilter || (greaterEqual(add(add(
            mul(wide(ctx->dir.x),wide(f.normal.x)),mul(wide(ctx->dir.y),wide(f.normal.y))),
            mul(wide(ctx->dir.z),wide(f.normal.z))),wide(0))==ctx->backFaces);
        if (facing)
#else
        if (ctx->noFacingFilter
            || ((ctx->dir.x * f.normal.x + ctx->dir.y * f.normal.y + ctx->dir.z * f.normal.z >= 0.0f)
                == ctx->backFaces))
#endif
        {
            ctx->result->push_back(&f);
            pushed = true;
        }
        f.lastQueryStamp = m_queryCounter;
    }
    return pushed;
}

// getClosestFace (public) - 0x8395100, 522 B.
const BspNode::Face* BspV8::getClosestFace(Vec3* outPoint, float* outT, float* outPlaneDist,
                                           const Vec3& p0, const Vec3& dir,
                                           bool noFacingFilter, bool backFaces, bool firstHit) const
{
    if (m_nodes.empty())
        return 0;

    SearchContext ctx;
    ctx.collectAll = 0;
    ctx.done = false;
    ctx.origin = p0;
    ctx.dir = dir;
    ctx.radius = 0.0f;
    ctx.backFaces = backFaces;
    ctx.noFacingFilter = noFacingFilter;
    ctx.firstHit = firstHit;
    ctx.result = 0;
    ctx.closestFace = 0;
    ctx.closestPoint.x = ctx.closestPoint.y = ctx.closestPoint.z = 0.0f;
    ctx.closestT = FLT_MAX;
    ctx.closestPlaneDist = 0.0f;
    ctx.counted = collisionChecksAreCounted();

#if DEDICATED && !defined(_MSC_VER)
    // ELF 08395173..083951E7: live norm, ordered point refusal, stored epsilon.
    using namespace bf2x87;
    const Real len2=add(add(mul(wide(dir.x),wide(dir.x)),mul(wide(dir.y),wide(dir.y))),
        mul(wide(dir.z),wide(dir.z)));
    if (lessEqual(len2,wide(1.4210855e-14f))) return 0;
    ctx.epsilon=store(div(wide(0.000099999997f),queryRoot(len2)));
#else
    const float len2 = dir.z * dir.z + dir.y * dir.y + dir.x * dir.x;
    if (len2 <= 1.4210855e-14f)
        return 0;
    ctx.epsilon = 0.000099999997f / sqrtf(len2);
#endif

    float tMin = 0.0f, tMax = 1.0f;
#if DEDICATED && !defined(_MSC_VER)
    const bool intersects=rayRadiusIntersectsAABB(ctx.origin,ctx.dir,ctx.radius,m_min,m_max,tMin,tMax);
#else
    const bool intersects=rayIntersectsAABB(p0, dir, m_min, m_max, tMin, tMax);
#endif
    if (intersects)
    {
        // clamp both to [0, 1] - the ELF's exact sequence
#if DEDICATED && !defined(_MSC_VER)
        float a=tMin;
        if (0.0f>a) a=0.0f; else if (a>1.0f) a=1.0f;
#else
        float a = 0.0f;
        if (tMin >= 0.0f) { a = tMin; if (tMin > 1.0f) a = 1.0f; }
#endif
        float b = tMax;
        if (tMax < 0.0f) b = 0.0f; else if (b > 1.0f) b = 1.0f;
        getCollidingFaces(m_nodes[0], a, b, &ctx);
    }

    if (ctx.closestFace)
    {
        if (outPoint)     *outPoint     = ctx.closestPoint;
        if (outT)         *outT         = ctx.closestT;
        if (outPlaneDist) *outPlaneDist = ctx.closestPlaneDist;
    }
    return ctx.closestFace;
}

// Keeps the closest leaf-face collision after optional facing checks, reversing normals
// for back-face queries. Accepts only hits on this node's side within 1e-4 tolerance;
// first-hit queries stop immediately.
bool BspV8::findClosestFace(const Node& node, unsigned int side, SearchContext* ctx,
                            unsigned int start, unsigned int count) const
{
    bool result = false;
    const int axis = static_cast<int>(node.flags & 3);
    Vec3 end;
    end.x = ctx->origin.x + ctx->dir.x;
    end.y = ctx->origin.y + ctx->dir.y;
    end.z = ctx->origin.z + ctx->dir.z;
    Vec3 hit;
    hit.x = hit.y = hit.z = 0.0f;
    const Vec3* verts = m_vertices->empty() ? 0 : &(*m_vertices)[0];

    for (unsigned int i = start; i < start + count; ++i)
    {
        const BspNode::Face& f = m_faces[m_faceIndices[i]];
#if DEDICATED && !defined(_MSC_VER)
        // ELF 08395BA3..08395BCD evaluates the dot even without a facing
        // filter; 08395BD8..08395BE3 compares its live value when filtered.
        using namespace bf2x87;
        const Real facing=add(add(mul(wide(f.normal.x),wide(ctx->dir.x)),
                                  mul(wide(f.normal.y),wide(ctx->dir.y))),
                              mul(wide(f.normal.z),wide(ctx->dir.z)));
        if (!ctx->noFacingFilter && ctx->backFaces!=greaterEqual(facing,wide(0)))
            continue;
#else
        if (!ctx->noFacingFilter)
        {
            const float dot = f.normal.y * ctx->dir.y + ctx->dir.x * f.normal.x + f.normal.z * ctx->dir.z;
            if (ctx->backFaces != (dot >= 0.0f))
                continue;
        }
#endif
        Vec3 n = f.normal;
        if (ctx->backFaces) { n.x = -n.x; n.y = -n.y; n.z = -n.z; }

        float along = 0.0f, planeDist = 0.0f;
        result = ctx->counted
               ? checkFaceAndEdgeCollision(verts[f.v0], verts[f.v1], verts[f.v2], n,
                                           ctx->origin, end, hit, planeDist, along,
                                           ctx->noFacingFilter, 0.0f)
               : faceAndEdgeCollision(verts[f.v0], verts[f.v1], verts[f.v2], n,
                                      ctx->origin, end, hit, planeDist, along,
                                      ctx->noFacingFilter);
        if (!result)
            continue;
        if (!(ctx->closestT > along))
            continue;

        // on this node's side of the split?
#if DEDICATED && !defined(_MSC_VER)
        // ELF 08395D33..08395D48 / 08395DA3..08395DB2 uses a binary64
        // tolerance but retains the sum/difference through the comparison.
        const auto h=bf2x87::wide((&hit.x)[axis]);
        const auto split=bf2x87::wide(node.split),epsilon=bf2x87::wide(0.0001);
        const bool onSide=side ? bf2x87::greater(h,bf2x87::sub(split,epsilon))
                              : bf2x87::greater(bf2x87::add(split,epsilon),h);
#else
        const double h = (&hit.x)[axis];
        const bool onSide = side ? (h > static_cast<double>(node.split) - 0.0001)
                                 : (static_cast<double>(node.split) + 0.0001 > h);
#endif
        if (!onSide)
            continue;

        ctx->closestFace      = &f;
        ctx->closestT         = along;
        ctx->closestPlaneDist = planeDist;
        ctx->closestPoint     = hit;
        if (ctx->firstHit)
        {
            ctx->done = true;
            return result;
        }
    }
    return result;
}

} // namespace world
} // namespace hfe
} // namespace dice
