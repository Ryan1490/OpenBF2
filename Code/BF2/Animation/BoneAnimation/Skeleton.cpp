// Bone hierarchy, animation blending, inverse kinematics, and collision poses.
// Native arrays use actual element size/alignment; file widths remain fixed.


#include <cctype>        // tolower - the .ske parser lowercases every bone name
#include <cmath>        // fabsf - the parser's epsilon scrub
#include <cfloat>       // FLT_EPSILON - collision-normal normalisation
#include <cstdio>
#include <cstdlib>
#include <string>
#include <new>          // placement new - operator= constructs the bone array

#include "Skeleton.h"
#include "AnimationMemory.h"
#include "IkProjectionArithmetic.h"
#include "BoneTickArithmetic.h"
#include "BoneManager.h"    // bone names are interned, not stored
#include "BoneAnimation.h"
#include "Ik2bSolver/Ik2bSolver.h"

#include "../../Core/Debug.h"
#include "../../IO/File/File.h"          // the .ske parser opens its own file
#include "../../IO/Stream/IStream.h"     // ... or takes a stream it is handed
#include "../../Math/Quat.h"             // Quat::toMat / fromMat / slerp
#include "../../Math/Vec3.h"             // Quat::toMat - one call per bone
#include "../../Platform/X87Compat.h"
#include "../../Physics/GeomUtil.h"       // getIntersectionOfCapsAndEdgeNew
#include "../../Core/SmartItf.h"
#include "../../GeomMisc/DebugRenderer.h"
#include "../../Game/Utility/Vars.h"

namespace dice {
namespace anim {

namespace {
// [CHOSEN, not recovered] Align native arrays while retaining a four-byte count before the first element.
// Allocate with sizeof(T); x86 keeps the original sizes. This storage is separate from the .ske format.
template<class T>
constexpr std::size_t skeletonArrayPrefix()
{
    return alignof(T) > sizeof(int) ? alignof(T) : sizeof(int);
}

template<class T>
T* newSkeletonArray(int count)
{
    unsigned char* block = static_cast<unsigned char*>(
        operator new[](sizeof(T) * count + skeletonArrayPrefix<T>()));
    unsigned char* first = block + skeletonArrayPrefix<T>();
    *reinterpret_cast<int*>(first - sizeof(int)) = count;
    T* values = reinterpret_cast<T*>(first);
    // Construct array elements in forward order.
    for (int i = 0; i < count; ++i)
        new (static_cast<void*>(&values[i])) T();
    return values;
}

template<class T>
void deleteSkeletonArray(T* values)
{
    unsigned char* first = reinterpret_cast<unsigned char*>(values);
    const int count = *reinterpret_cast<const int*>(first - sizeof(int));
    for (int i = count - 1; i >= 0; --i)
        values[i].~T();
    operator delete[](first - skeletonArrayPrefix<T>());
    BF2_ANIM_RECORD(Release, 0, 0, 1, 0, 0);
}

static_assert(sizeof(int) == 4, "Skeleton array count is four bytes");
static_assert(sizeof(Skeleton::BoneTemplate) == 36, "Skeleton metadata layout");
static_assert(sizeof(hfe::Mat4) == 64, "Skeleton transform layout");
#if defined(_WIN64) || defined(__LP64__)
static_assert(sizeof(Skeleton::Bone) == 80 && alignof(Skeleton::Bone) == 8,
              "Native x64 Skeleton bone storage");
#else
static_assert(sizeof(Skeleton::Bone) == 72 && alignof(Skeleton::Bone) == 4,
              "Retail x86 Skeleton bone layout");
#endif
}


// Memory lifecycle hooks are empty in this implementation.

void Skeleton::initMemory()
{
}

void Skeleton::closeMemory()
{
}

// ELF 0x0834D7A0: the original body is only a prologue and return.
void Skeleton::addHitPoint(int, const hfe::Vec3&)
{
}

// ELF 0x0834FCA0: the original body is only a prologue and return.
void Skeleton::debugDrawBlendInfo()
{
}

namespace {
// The geometry interface has no complete native C++ declaration. Keep these two calls narrow:
// ELF Skeleton calls +0x6C (0x083501FA/0x08350252) and +0xFC (0x0834FBA0/0x0834FBF9).
// PE RendDX9 DebugCylinderMesh table 0x1020BD00 uses +0x68 (0x10082D30) and +0xF8 (0x10090480).
void skeletonDebugGeometryName(void* geometry, const std::string& name)
{
    typedef void (__thiscall* SetName)(void*, const std::string&);
    void* const* table = *static_cast<void* const* const*>(geometry);
#if defined(_MSC_VER) || defined(BF2_STATIC_PLUGINS)
    // [CHOSEN, not recovered] Native static renderer providers publish explicit PE-order tables.
    reinterpret_cast<SetName>(table[0x68 / 4])(geometry, name);
#else
    reinterpret_cast<SetName>(table[0x6C / 4])(geometry, name);
#endif
}

void skeletonDebugGeometryColour(void* geometry, const hfe::Vec4& colour)
{
    typedef void (__thiscall* SetColour)(void*, const hfe::Vec4&);
    void* const* table = *static_cast<void* const* const*>(geometry);
#if defined(_MSC_VER) || defined(BF2_STATIC_PLUGINS)
    // [CHOSEN, not recovered] Native static renderer providers publish explicit PE-order tables.
    reinterpret_cast<SetColour>(table[0xF8 / 4])(geometry, colour);
#else
    reinterpret_cast<SetColour>(table[0xFC / 4])(geometry, colour);
#endif
}

// [INFERRED] Packaging of the inlined matrix/vector operations in the two drawing bodies.
hfe::Vec3 skeletonDebugRotate(const hfe::Mat4& transform, const float* vector)
{
    return hfe::Vec3{transform.m[0] * vector[0] + transform.m[4] * vector[1] + transform.m[8] * vector[2],
                      transform.m[1] * vector[0] + transform.m[5] * vector[1] + transform.m[9] * vector[2],
                      vector[0] * transform.m[2] + vector[1] * transform.m[6] + vector[2] * transform.m[10]};
}

hfe::Mat4 skeletonDebugBasis(const hfe::Vec3& direction, const hfe::Vec3& position)
{
    hfe::Mat4 basis = {{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
    hfe::Vec3 x = {1.0f, 0.0f, 0.0f}, y = {0.0f, 1.0f, 0.0f}, z = direction;
    y.makeOrthonormalBasis(z, x);
    basis.m[0] = x.x; basis.m[1] = x.y; basis.m[2] = x.z;
    basis.m[4] = y.x; basis.m[5] = y.y; basis.m[6] = y.z;
    basis.m[8] = z.x; basis.m[9] = z.y; basis.m[10] = z.z;
    basis.m[12] = position.x; basis.m[13] = position.y; basis.m[14] = position.z;
    return basis;
}
}

// ELF 0x0834EFD0. Only the acquired mesh's colour interface is checked for null.
void Skeleton::debugDraw(const hfe::Mat4& transformation) const
{
    hfe::geom::IDebugRenderer* renderer = static_cast<hfe::geom::IDebugRenderer*>(
        hfe::classManager->getSingleton(std::string("DebugRenderer")));
    for (int i = 0; i < m_boneCount; ++i)
    {
        const int parent = m_boneTemplates[i].m_parentIndex;
        hfe::Vec3 start = {0.0f, 0.0f, 0.0f};
        if (parent == -1)
            start = hfe::Vec3{transformation.m[12], transformation.m[13], transformation.m[14]};
        else
        {
            const hfe::Mat4& transform = parent < 0 ? hfe::Mat4::getIdentity() : m_transforms[parent];
            start = skeletonDebugRotate(transformation, transform.m + 12);
            start.x += transformation.m[12];
            start.y += transformation.m[13];
            start.z += transformation.m[14];
        }
        const hfe::Mat4& transform = i < 0 ? hfe::Mat4::getIdentity() : m_transforms[i];
        hfe::Vec3 end = skeletonDebugRotate(transformation, transform.m + 12);
        end.x += transformation.m[12]; end.y += transformation.m[13]; end.z += transformation.m[14];
        const hfe::Vec3 delta = {end.x - start.x, end.y - start.y, end.z - start.z};
        hfe::Mat4 cylinder = {{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
        cylinder.scale(hfe::Vec3{0.005f, 0.005f,
            sqrtf(delta.z * delta.z + delta.y * delta.y + delta.x * delta.x)});
        const hfe::Vec3 midpoint = {delta.x * 0.5f + start.x, delta.y * 0.5f + start.y, delta.z * 0.5f + start.z};
        const hfe::Mat4 basis = skeletonDebugBasis(delta, midpoint);
        const hfe::Mat4 scaled = cylinder;
        cylinder.mult(scaled, basis);
        renderer->queueGeometry(81016u, cylinder, std::string(""));
        hfe::IBase* geometry = static_cast<hfe::IBase*>(renderer->acquireGeometry(81016u));
        void* colour = geometry->queryInterface(80007u);
        if (colour) skeletonDebugGeometryColour(colour, hfe::Vec4{0.0f, 0.0f, 1.0f, 1.0f});
        if (parent != -1)
        {
            const int axes[3] = {2, 1, 0};
            const float lengths[3] = {0.1f, 2.0f, 0.2f};
            for (int axis = 0; axis < 3; ++axis)
            {
                if (axis == 1) continue;
                const hfe::Mat4& parentTransform = parent < 0 ? hfe::Mat4::getIdentity() : m_transforms[parent];
                const hfe::Vec3 direction = skeletonDebugRotate(transformation, parentTransform.m + axes[axis] * 4);
                hfe::Mat4 axisCylinder = {{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
                axisCylinder.scale(hfe::Vec3{0.002f, 0.002f, lengths[axis]});
                const hfe::Vec3 position = {direction.x * lengths[axis] * 0.5f + start.x,
                    direction.y * lengths[axis] * 0.5f + start.y, direction.z * lengths[axis] * 0.5f + start.z};
                const hfe::Mat4 axisBasis = skeletonDebugBasis(direction, position);
                const hfe::Mat4 axisScaled = axisCylinder;
                axisCylinder.mult(axisScaled, axisBasis);
                renderer->queueGeometry(81016u, axisCylinder, std::string(""));
                geometry = static_cast<hfe::IBase*>(renderer->acquireGeometry(81016u));
                colour = geometry->queryInterface(80007u);
                if (colour) skeletonDebugGeometryColour(colour, hfe::Vec4{1.0f, 1.0f, 1.0f, 1.0f});
            }
        }
    }
}

// ELF 0x08350150. The five float variables are registered, but their values are never read.
void Skeleton::debugDrawCollisionBones(const hfe::Mat4& transformation) const
{
    hfe::geom::IDebugRenderer* renderer = static_cast<hfe::geom::IDebugRenderer*>(
        hfe::classManager->getSingleton(std::string("DebugRenderer")));
    skeletonDebugGeometryName(renderer->acquireGeometry(81010u), std::string(""));
    skeletonDebugGeometryName(renderer->acquireGeometry(81016u), std::string(""));
    hfe::Vars::getFloat("cskel-len", 0.0f);
    hfe::Vars::getFloat("cskel-rad", -1.0f);
    hfe::Vars::getFloat("cskel-ofsx", 0.0f);
    hfe::Vars::getFloat("cskel-ofsy", 0.0f);
    hfe::Vars::getFloat("cskel-ofsz", 0.0f);
    const int requested = *hfe::Vars::getInt("cskel-bone", -1);
    const int selected = requested < static_cast<int>(m_vector24.size()) ? requested : -1;
    for (unsigned int i = selected >= 0 ? static_cast<unsigned int>(selected) : 0; i < m_vector24.size(); ++i)
    {
        hfe::Mat4 boneTransform = {{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
        const int bone = m_vector24[i];
        const BoneTemplate& metadata = m_boneTemplates[bone];
        getCollisionBoneTransform(&boneTransform, transformation, bone, m_bones[bone]);
        const float radius = metadata.m_float1C;
        const float length = std::fabs(metadata.m_float18);
        hfe::Mat4 cylinder = hfe::Mat4::getIdentity();
        cylinder.m[14] = 0.5f;
        cylinder.scale(hfe::Vec3{radius, radius, length});
        const hfe::Mat4 scaled = cylinder;
        cylinder.mult(scaled, boneTransform);
        renderer->queueGeometry(81016u, cylinder, std::string(""));
        hfe::Vec3 direction = {cylinder.m[8], cylinder.m[9], cylinder.m[10]};
        const float squared = direction.z * direction.z + direction.x * direction.x + direction.y * direction.y;
        if (FLT_EPSILON <= std::fabs(squared - 1.0f))
        {
            if (FLT_EPSILON <= std::fabs(squared))
            {
                const float inverse = 1.0f / sqrtf(squared);
                direction.x *= inverse; direction.y *= inverse; direction.z *= inverse;
            }
            else direction = hfe::Vec3{0.0f, 0.0f, 0.0f};
        }
        hfe::Mat4 sphere = {{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
        sphere.scale(hfe::Vec3{radius, radius, radius});
        const hfe::Vec3 half = {length * direction.x * 0.5f, length * direction.y * 0.5f,
                                length * direction.z * 0.5f};
        const hfe::Vec3 start = {cylinder.m[12] - half.x, cylinder.m[13] - half.y, cylinder.m[14] - half.z};
        sphere.m[12] += start.x; sphere.m[13] += start.y; sphere.m[14] += start.z;
        renderer->queueGeometry(81010u, sphere, std::string(""));
        sphere.m[12] += length * direction.x;
        sphere.m[13] += length * direction.y;
        sphere.m[14] += length * direction.z;
        renderer->queueGeometry(81010u, sphere, std::string(""));
        if (selected >= 0) break;
    }
}


// ELF 0x08339960: preserve translation across toMat and retain the asymmetric product spills.
void Skeleton::setRelativeBoneTransform(int boneIndex, const hfe::Quat& rotation,
                                        const hfe::Vec3* position, float weight)
{
    hfe::Mat4& transform = m_bones[boneIndex].m_transform;
    const hfe::Vec3 previous = {transform.m[12], transform.m[13], transform.m[14]};
    // FUCOMIP/JB also takes the blend path for an unordered weight.
    if (!(weight >= 1.0f))
    {
        hfe::Quat current = {0.0f, 0.0f, 0.0f, 1.0f};
        current.fromMat(transform);
        hfe::Quat blended = {0.0f, 0.0f, 0.0f, 1.0f};
        blended.slerp(current, rotation, weight);
        blended.toMat(transform);
        transform.m[12] = previous.x;
        transform.m[13] = previous.y;
        transform.m[14] = previous.z;
        if (position)
        {
#if !defined(_MSC_VER)
            const auto dx = bf2x87::sub(bf2x87::wide(position->x), bf2x87::wide(previous.x));
            const auto dy = bf2x87::sub(bf2x87::wide(position->y), bf2x87::wide(previous.y));
            const auto dz = bf2x87::sub(bf2x87::wide(position->z), bf2x87::wide(previous.z));
            // FSTS writes temporary floats but leaves the extended differences live.
            bf2x87::store(dx);
            bf2x87::store(dy);
            bf2x87::store(dz);
            const auto x = bf2x87::mul(dx, bf2x87::wide(weight));
            bf2x87::store(x);
            const float y = bf2x87::store(bf2x87::mul(dy, bf2x87::wide(weight)));
            const float z = bf2x87::store(bf2x87::mul(dz, bf2x87::wide(weight)));
            transform.m[12] = bf2x87::store(bf2x87::add(x, bf2x87::wide(transform.m[12])));
            transform.m[13] = bf2x87::store(bf2x87::add(bf2x87::wide(y), bf2x87::wide(transform.m[13])));
            transform.m[14] = bf2x87::store(bf2x87::add(bf2x87::wide(z), bf2x87::wide(transform.m[14])));
#else
            // [CHOSEN, not recovered] MSVC keeps native float expressions here, including
            // the binary32 client; this branch does not use bf2x87::Real.
            const float dx = position->x - previous.x;
            const float dy = position->y - previous.y;
            const float dz = position->z - previous.z;
            const float y = dy * weight, z = dz * weight;
            transform.m[12] += dx * weight;
            transform.m[13] += y;
            transform.m[14] += z;
#endif
        }
    }
    else
    {
        rotation.toMat(transform);
        const hfe::Vec3 next = position ? *position : previous;
        transform.m[12] = next.x;
        transform.m[13] = next.y;
        transform.m[14] = next.z;
    }
}

// Creates an empty skeleton with animation weight one.

Skeleton::Skeleton()
    : m_float00(1.0f)
    , m_bones(0)
    , m_boneTemplates(0)
    , m_hasLoadedArrays(false)
    , m_transforms(0)
    , m_byte3C(false)
{
}


// Initializes through +0x1C; leaves +0x20 untouched.

Skeleton::BoneTemplate::BoneTemplate()
    : m_index(-1)
    , m_nameId(-1)
    , m_parentIndex(-1)
    , m_depth(0)
    , m_float18(1.0f)
    , m_float1C(-1.0f)
{
    m_collisionOffset.x = 0.0f;       // +0x0C..+0x14 - three zero stores
    m_collisionOffset.y = 0.0f;
    m_collisionOffset.z = 0.0f;
    // m_dword20 deliberately left alone - the ELF does not touch it.
}

// Loads a version-2 skeleton from stream, or opens name when stream is null.
// Reports success through loaded after evaluating the initial pose; other versions leave it false.
// Names are trimmed/lowercased, mesh bones use identity transforms, and components below 0.001
// Magnitude become zero. This implementation bounds the name read, unlike the retail loader.
Skeleton::Skeleton(const std::string& name, bool* loaded, hfe::io::IStream* stream)
    : m_float00(1.0f)
    , m_bones(0)
    , m_boneTemplates(0)
    , m_hasLoadedArrays(false)
    , m_transforms(0)
    , m_byte3C(false)
{

    hfe::io::File file;
    *loaded = false;

    if (!stream)
    {
        if (!file.open(name, hfe::io::IFileSystem::FileMode(2),
                       hfe::io::IFileSystem::FileAccess(0), 0))
            return;                                  // *loaded stays false; the skeleton is blank
        stream = file.getStream();
    }

    int version = 0;
    stream->read(&version, 4);
    if (version != 2)                                // the only accepted version
        return;

    int boneCount = 0;
    stream->read(&boneCount, 4);
    m_boneCount = boneCount;

    // The two parallel arrays, each with its own leading count cookie
    m_bones = newSkeletonArray<Bone>(boneCount);
    m_boneTemplates = newSkeletonArray<BoneTemplate>(boneCount);
    m_hasLoadedArrays = true;

    // One identity transform per bone, written twice, exactly as operator= does
    m_transforms = static_cast<hfe::Mat4*>(operator new[](boneCount * 64));
    BF2_ANIM_RECORD(Load, 1, 3, 0, skeletonArrayPrefix<Bone>() + skeletonArrayPrefix<BoneTemplate>() +
                    (sizeof(Bone) + sizeof(BoneTemplate) + 64) * boneCount, 0);
    for (int i = 0; i < boneCount; ++i)
    {
        hfe::Mat4& t = m_transforms[i];
        for (int k = 0; k < 16; ++k)
            t.m[k] = 0.0f;
        t.m[0] = 1.0f; t.m[5] = 1.0f; t.m[10] = 1.0f; t.m[15] = 1.0f;
    }
    for (int i = 0; i < boneCount; ++i)
    {
        hfe::Mat4& t = m_transforms[i];
        t.m[0]  = 1.0f; t.m[1]  = 0.0f; t.m[2]  = 0.0f; t.m[3]  = 0.0f;
        t.m[4]  = 0.0f; t.m[5]  = 1.0f; t.m[6]  = 0.0f; t.m[7]  = 0.0f;
        t.m[8]  = 0.0f; t.m[9]  = 0.0f; t.m[10] = 1.0f; t.m[11] = 0.0f;
        t.m[12] = 0.0f; t.m[13] = 0.0f; t.m[14] = 0.0f; t.m[15] = 1.0f;
    }

    // The bones
    for (int i = 0; i < boneCount; ++i)
    {
        unsigned short nameLength = 0;
        stream->read(&nameLength, 2);

        // [CHOSEN, not recovered] Retail fix "The skeleton loader keeps a bone name inside its
        // 256-byte buffer" (docs/retail-fixes.md), the only divergence in this body: the ELF reads
        // straight into a 256-byte stack buffer with no bound on the file's 16-bit length.
        char nameBuffer[256];
        const unsigned int toRead = nameLength < sizeof(nameBuffer) - 1
                                        ? nameLength : sizeof(nameBuffer) - 1;
        stream->read(nameBuffer, toRead);
        if (toRead < nameLength)
            stream->skip(nameLength - toRead);       // keep the stream in step
        nameBuffer[toRead] = '\0';

        // trailing spaces OFF, then lowercase - in that order.
        for (int t = static_cast<int>(toRead) - 1; t >= 0 && nameBuffer[t] == ' '; --t)
            nameBuffer[t] = '\0';
        for (char* c = nameBuffer; *c; ++c)
            *c = static_cast<char>(tolower(static_cast<unsigned char>(*c)));

        m_boneTemplates[i].m_index = i;
        // Intern the bone name and narrow its index to the stored short.
        m_boneTemplates[i].m_nameId = static_cast<short>(
            BoneManager::getInstance().addBoneName(std::string(nameBuffer)));

        unsigned short parent = 0;
        stream->read(&parent, 2);
        m_boneTemplates[i].m_parentIndex = static_cast<short>(parent);   // 0xFFFF -> -1

        // A "mesh" bone gets the identity and its 28 bytes thrown away.
        if (std::string(nameBuffer).find("mesh") != std::string::npos)
        {
            hfe::Mat4& t = m_bones[i].m_transform;
            t.m[0]  = 1.0f; t.m[1]  = 0.0f; t.m[2]  = 0.0f; t.m[3]  = 0.0f;
            t.m[4]  = 0.0f; t.m[5]  = 1.0f; t.m[6]  = 0.0f; t.m[7]  = 0.0f;
            t.m[8]  = 0.0f; t.m[9]  = 0.0f; t.m[10] = 1.0f; t.m[11] = 0.0f;
            t.m[12] = 0.0f; t.m[13] = 0.0f; t.m[14] = 0.0f; t.m[15] = 1.0f;
            stream->skip(28);                        // IStream +0x18
            continue;
        }

        hfe::Quat q;
        q.x = 0.0f; q.y = 0.0f; q.z = 0.0f; q.w = 1.0f;
        stream->read(&q.x, 12);                      // x, y, z - w is read separately below
        if (fabsf(q.x) < 0.001f) q.x = 0.0f;         // the epsilon scrub, every component
        if (fabsf(q.y) < 0.001f) q.y = 0.0f;
        if (fabsf(q.z) < 0.001f) q.z = 0.0f;
        stream->read(&q.w, 4);
        if (fabsf(q.w) < 0.001f) q.w = 0.0f;

        float pos[3] = { 0.0f, 0.0f, 0.0f };
        stream->read(pos, 12);
        if (fabsf(pos[0]) < 0.001f) pos[0] = 0.0f;
        if (fabsf(pos[1]) < 0.001f) pos[1] = 0.0f;
        if (fabsf(pos[2]) < 0.001f) pos[2] = 0.0f;

        // order matters: toMat zeroes the translation row, so the position goes in after.
        q.toMat(m_bones[i].m_transform);
        m_bones[i].m_transform.m[12] = pos[0];
        m_bones[i].m_transform.m[13] = pos[1];
        m_bones[i].m_transform.m[14] = pos[2];
    }

    // The depth pass: hops to a root, per bone. Quadratic, done once.
    for (int i = 0; i < boneCount; ++i)
    {
        int depth = 0;
        for (short p = m_boneTemplates[i].m_parentIndex; p != -1;
             p = m_boneTemplates[p].m_parentIndex)
            ++depth;
        m_boneTemplates[i].m_depth = depth;
    }

    transform(0, -1);
    *loaded = true;
}


// Initializes bone transform and animation state.

Skeleton::Bone::Bone()
    : m_override(0)
    , m_ikHandleIndex(-1)
    , m_transformEnabled(true)
{
    for (int i = 0; i < 16; ++i)
        m_transform.m[i] = 0.0f;                 // redundant - see the note

    m_transform.m[0]  = 1.0f;  m_transform.m[1]  = 0.0f;  m_transform.m[2]  = 0.0f;  m_transform.m[3]  = 0.0f;
    m_transform.m[4]  = 0.0f;  m_transform.m[5]  = 1.0f;  m_transform.m[6]  = 0.0f;  m_transform.m[7]  = 0.0f;
    m_transform.m[8]  = 0.0f;  m_transform.m[9]  = 0.0f;  m_transform.m[10] = 1.0f;  m_transform.m[11] = 0.0f;
    m_transform.m[12] = 0.0f;  m_transform.m[13] = 0.0f;  m_transform.m[14] = 0.0f;  m_transform.m[15] = 1.0f;
}

// Deletes the bone's owned override storage.
Skeleton::Bone::~Bone()
{
    operator delete(m_override);
}


// Releases owned arrays and per-bone state. Shared template data is released only by its owner.

Skeleton::~Skeleton()
{
    BF2_ANIM_RECORD(Queue, 0, 0, m_pendingStages.capacity() != 0, 0, m_pendingStages.capacity());
    if (m_hasLoadedArrays)
    {
        if (m_boneTemplates)
        {
            deleteSkeletonArray(m_boneTemplates);
        }
    }

    if (m_transforms)
    {
        operator delete[](m_transforms);
        BF2_ANIM_RECORD(Release, 0, 0, 1, 0, 0);
    }

    if (m_bones)
    {
        deleteSkeletonArray(m_bones);
    }
}


// Copies the source rig into newly allocated bone and transform arrays.
// Per-bone m_owned40 pointers are copied shallowly; nonnull values create shared ownership and risk double deletion.
// Other destination playback state remains unchanged.

Skeleton& Skeleton::operator=(Skeleton& other)
{
    if (this == &other)
        return *this;

    m_boneCount = other.m_boneCount;

    // Free the old bone array, destructing backwards from the cookie's count
    if (m_bones)
    {
        deleteSkeletonArray(m_bones);
    }
    m_bones = 0;

    if (m_transforms)
    {
        operator delete[](m_transforms);
        BF2_ANIM_RECORD(Release, 0, 0, 1, 0, 0);
    }
    m_transforms = 0;

    // The new bone array, count cookie first, elements constructed forwards
    const int count = other.m_boneCount;
    m_bones = newSkeletonArray<Bone>(count);

    // A pointer, copied verbatim - shared with the source, not cloned.
    m_boneTemplates = other.m_boneTemplates;

    // One transform per bone, identity
    m_transforms = static_cast<hfe::Mat4*>(operator new[](count * 64));
    BF2_ANIM_RECORD(Create, 1, 2, 0, skeletonArrayPrefix<Bone>() + (sizeof(Bone) + 64) * count, 0);
    for (int i = 0; i < count; ++i)
    {
        hfe::Mat4& t = m_transforms[i];
        for (int k = 0; k < 16; ++k)
            t.m[k] = 0.0f;
        t.m[0] = 1.0f; t.m[5] = 1.0f; t.m[10] = 1.0f; t.m[15] = 1.0f;
    }
    // and again, in a second pass - both are in the shipped code.
    for (int i = 0; i < count; ++i)
    {
        hfe::Mat4& t = m_transforms[i];
        t.m[0]  = 1.0f; t.m[1]  = 0.0f; t.m[2]  = 0.0f; t.m[3]  = 0.0f;
        t.m[4]  = 0.0f; t.m[5]  = 1.0f; t.m[6]  = 0.0f; t.m[7]  = 0.0f;
        t.m[8]  = 0.0f; t.m[9]  = 0.0f; t.m[10] = 1.0f; t.m[11] = 0.0f;
        t.m[12] = 0.0f; t.m[13] = 0.0f; t.m[14] = 0.0f; t.m[15] = 1.0f;
    }

    // And the bones themselves: 16 dwords, one dword, two bytes
    for (int i = 0; i < count; ++i)
    {
        Bone& dst = m_bones[i];
        const Bone& src = other.m_bones[i];
        for (int k = 0; k < 16; ++k)
            dst.m_transform.m[k] = src.m_transform.m[k];
        dst.m_override = src.m_override;         // shallow - see the defect note above
        dst.m_ikHandleIndex  = src.m_ikHandleIndex;
        dst.m_transformEnabled = src.m_transformEnabled;
    }

    m_vector24 = other.m_vector24;
    return *this;
}


// The collision-bone authoring chain. Stock SoldierTemplate tweaks call the string overload; the
// name is resolved through the process-wide BoneManager and narrowed to the short id stored in each
// BoneTemplate. The indexed overload rejects unknown and root bones through retail's fatal Error
// diagnostic, writes the authored capsule fields, then appends the bone index without de-duplication.

short Skeleton::getBoneIndex(short nameId) const
{
    short index = 0;
    for (int i = 0; i < m_boneCount; ++i, ++index)
    {
        if (m_boneTemplates[i].m_nameId == nameId)
            return index;
    }
    return -1;
}

void Skeleton::setSkeletonCollisionBone(short nameId, int material, const hfe::Vec3& offset,
                                         float radius, float length)
{
    const int boneIndex = getBoneIndex(nameId);
    if (boneIndex < 0 || m_boneTemplates[boneIndex].m_parentIndex < 0)
    {
        hfe::Debug(hfe::DEBUGTYPE_6, "Animation/BoneAnimation/Skeleton.cpp", 462, "")
            << "setSkeletonCollisionBone, bone not found.";
        return;
    }

    BoneTemplate& bone = m_boneTemplates[boneIndex];
    bone.m_collisionOffset = offset;
    bone.m_float18 = length;
    bone.m_float1C = radius;
    bone.m_dword20 = material;
    m_vector24.push_back(boneIndex);
}

void Skeleton::setSkeletonCollisionBone(const std::string& name, int material,
                                         const hfe::Vec3& offset, float radius, float length)
{
    const short nameId = static_cast<short>(
        BoneManager::getInstance().getBoneNameIndex(name));
    setSkeletonCollisionBone(nameId, material, offset, radius, length);
}


// Tests a ray against the skeleton's collision bones and writes hit information when found.

void Skeleton::collisionCapsules(const hfe::Mat4& transformation, std::vector<float>& out) const
{
    for (std::size_t i = 0; i < m_vector24.size(); ++i)
    {
        const int           bone = m_vector24[i];
        const BoneTemplate& its = m_boneTemplates[bone];
        hfe::Mat4 at = hfe::Mat4::getIdentity();
        getCollisionBoneTransform(&at, transformation, bone, m_bones[bone]);
        const float length = std::fabs(its.m_float18);
        const float one[8] = { at.m[12], at.m[13], at.m[14], its.m_float1C, at.m[12] + at.m[8] * length, at.m[13] + at.m[9] * length, at.m[14] + at.m[10] * length, 0.0f };
        out.insert(out.end(), one, one + 8);
    }
}

bool Skeleton::checkRayVsSkeleton(hfe::Vec3* hitPosition, hfe::Vec3* hitNormal,
                                  int* hitPart, int* hitBone, float* fraction,
                                  const hfe::Vec3& start, const hfe::Vec3& end,
                                  const hfe::Mat4& transformation)
{
    hfe::Vec3 hitPoints[2] = {};
    float hitTimes[2];
    int intersectionCount = 0;
    int boneIndex = 0;
    BoneTemplate* collisionTemplate = 0;
    hfe::Mat4 boneTransform;

    for (unsigned int i = 0; i < m_vector24.size(); ++i)
    {
        boneTransform = hfe::Mat4::getIdentity();
        boneIndex = m_vector24[i];
        collisionTemplate = &m_boneTemplates[boneIndex];
        getCollisionBoneTransform(
            &boneTransform, transformation, boneIndex, m_bones[boneIndex]);

        const float capsuleLength = fabsf(collisionTemplate->m_float18);
        hfe::Vec3 capsuleAxis;
        capsuleAxis.x = boneTransform.m[8] * capsuleLength;
        capsuleAxis.y = boneTransform.m[9] * capsuleLength;
        capsuleAxis.z = boneTransform.m[10] * capsuleLength;

        hfe::Vec3 rayAxis;
        rayAxis.x = end.x - start.x;
        rayAxis.y = end.y - start.y;
        rayAxis.z = end.z - start.z;

        hfe::Vec3 capsuleStart;
        capsuleStart.x = boneTransform.m[12];
        capsuleStart.y = boneTransform.m[13];
        capsuleStart.z = boneTransform.m[14];

        intersectionCount = hfe::world::getIntersectionOfCapsAndEdgeNew(
            start, rayAxis, capsuleStart, capsuleAxis, collisionTemplate->m_float1C,
            hitTimes, hitPoints);
        if (intersectionCount > 0)
            break;
    }

    if (intersectionCount <= 0)
        return false;

    int selected = 0;
    if (intersectionCount == 2)
        selected = hitTimes[1] <= hitTimes[0];

    if (hitPosition)
        *hitPosition = hitPoints[selected];

    if (hitNormal)
    {
        const float dx = hitPoints[selected].x - boneTransform.m[12];
        const float dy = hitPoints[selected].y - boneTransform.m[13];
        const float dz = hitPoints[selected].z - boneTransform.m[14];

        const float firstProjection =
            dx * boneTransform.m[0] + dy * boneTransform.m[1] + dz * boneTransform.m[2];
        const float secondProjection =
            dx * boneTransform.m[4] + dy * boneTransform.m[5] + dz * boneTransform.m[6];

        hitNormal->x = boneTransform.m[0] * firstProjection
                     + boneTransform.m[4] * secondProjection;
        hitNormal->y = boneTransform.m[1] * firstProjection
                     + boneTransform.m[5] * secondProjection;
        hitNormal->z = boneTransform.m[2] * firstProjection
                     + boneTransform.m[6] * secondProjection;

        const float lengthSq = hitNormal->z * hitNormal->z
                             + hitNormal->y * hitNormal->y
                             + hitNormal->x * hitNormal->x;
        if (lengthSq <= 0.00001f)
        {
            hitNormal->x = 0.0f;
            hitNormal->y = 1.0f;
            hitNormal->z = 0.0f;
        }
        else if (fabsf(lengthSq - 1.0f) >= FLT_EPSILON)
        {
            if (fabsf(lengthSq) >= FLT_EPSILON)
            {
                const float inverseLength = 1.0f / sqrtf(lengthSq);
                hitNormal->x *= inverseLength;
                hitNormal->y *= inverseLength;
                hitNormal->z *= inverseLength;
            }
            else
            {
                hitNormal->x = 0.0f;
                hitNormal->y = 0.0f;
                hitNormal->z = 0.0f;
            }
        }

        if (fraction)
        {
#if DEDICATED && !defined(_MSC_VER)
            // ELF 0834FFF7..08350043: the dot product is a wide sum, clamped wide
            // (an unordered value passes), stored once as the ACOSF argument.
            const bf2x87::Real dot = bf2x87::add(bf2x87::add(
                bf2x87::mul(bf2x87::wide(boneTransform.m[1]), bf2x87::wide(hitNormal->y)),
                bf2x87::mul(bf2x87::wide(boneTransform.m[0]), bf2x87::wide(hitNormal->x))),
                bf2x87::mul(bf2x87::wide(boneTransform.m[2]), bf2x87::wide(hitNormal->z)));
            const float cosine = bf2x87::store(bf2x87::quietGreater(bf2x87::wide(-1.0f), dot) ? bf2x87::wide(-1.0f)
                : (bf2x87::quietGreater(dot, bf2x87::wide(1.0f)) ? bf2x87::wide(1.0f) : dot));
#else
            float cosine = boneTransform.m[0] * hitNormal->x
                         + boneTransform.m[1] * hitNormal->y
                         + boneTransform.m[2] * hitNormal->z;
            if (cosine < -1.0f)
                cosine = -1.0f;
            else if (cosine > 1.0f)
                cosine = 1.0f;
#endif

#if DEDICATED && !defined(_MSC_VER)
            // ELF 08350046..08350082: FSTS publishes the angle without popping;
            // the opposite-quadrant subtraction consumes the same live value.
            const bf2x87::Real angle = bf2x87::mul(bf2x87::libAcosf(cosine), bf2x87::wide(57.295776f)); // ELF calls 08350046
            *fraction = bf2x87::store(angle);
#else
            const float angle = acosf(cosine) * 57.295776f;
            *fraction = angle;
#endif
#if DEDICATED && !defined(_MSC_VER)
            // ELF 08350059..08350078: the quadrant test reads the unstored dot product.
            using namespace bf2x87;
            const Real side = add(add(mul(wide(boneTransform.m[5]), wide(hitNormal->y)),
                mul(wide(boneTransform.m[4]), wide(hitNormal->x))), mul(wide(boneTransform.m[6]), wide(hitNormal->z)));
            if (quietGreater(side, wide(0.0f)))
                *fraction = store(sub(wide(360), angle));
#else
            if (boneTransform.m[4] * hitNormal->x
                + boneTransform.m[5] * hitNormal->y
                + boneTransform.m[6] * hitNormal->z > 0.0f)
            {
                *fraction = 360.0f - angle;
            }
#endif
        }
    }

    if (hitPart)
        *hitPart = collisionTemplate->m_dword20;
    if (hitBone)
        *hitBone = boneIndex;
    return true;
}


#if !DEDICATED
void (*g_beforeSkeletonTransform)(Skeleton* skeleton) = 0;
#endif

bool Skeleton::pendingStagesDrawRandom() const
{
    for (std::size_t i = 0; i < m_pendingStages.size(); ++i)
    {
        const ApplyStage& stage = m_pendingStages[i];
        if ((stage.m_animA && stage.m_animA->m_jitterChance != 0)
            || (stage.m_animB && stage.m_animB->m_jitterChance != 0))
            return true;
    }
    return false;
}

// Evaluates a pose for usedBones and their ancestors under the optional parent transform.
// Indices must be valid and parents must precede children in the bone array.
// Re-enables every bone after evaluation; previous enable flags are not restored.
void Skeleton::transformUsedBones(const hfe::Mat4* parent, const std::vector<int>& usedBones)
{
    for (int i = 0; i < m_boneCount; ++i)
        m_bones[i].m_transformEnabled = false;

    for (std::vector<int>::const_iterator it = usedBones.begin(); it != usedBones.end(); ++it)
        m_bones[*it].m_transformEnabled = true;

    // Backwards, so one pass carries every used bone's whole ancestry up to its root.
    for (int i = m_boneCount - 1; i >= 0; --i)
    {
        if (m_bones[i].m_transformEnabled)
        {
            const int parentIndex = m_boneTemplates[i].m_parentIndex;   // a short; -1 is a root
            if (parentIndex >= 0)
                m_bones[parentIndex].m_transformEnabled = true;
        }
    }

    transform(parent, -1);

    for (int i = 0; i < m_boneCount; ++i)
        m_bones[i].m_transformEnabled = true;
}

// Evaluates animations and propagates bone transforms under the optional parent matrix.
// MaxDepth < 0 includes all depths. Parents must precede children in the bone array.
// Disabled/excluded bones retain orientation but inherit parent translation; child overrides
// Change rotation only, while root overrides may also translate.
void Skeleton::transform(const hfe::Mat4* parent, int maxDepth)
{
#if !DEDICATED
    if (g_beforeSkeletonTransform)                   // [CHOSEN, not recovered] docs/jobs.md
        g_beforeSkeletonTransform(this);
#endif
    executeAnimations();

    // Preserve the accumulated overrides even though this path never consumes the result.
    hfe::Mat4 accum;
    for (int k = 0; k < 16; ++k)
        accum.m[k] = 0.0f;
    accum.m[0] = 1.0f; accum.m[5] = 1.0f; accum.m[10] = 1.0f; accum.m[15] = 1.0f;

    for (int i = 0; i < m_boneCount; ++i)
    {
        Bone& bone = m_bones[i];
        BoneTemplate& tmpl = m_boneTemplates[i];
        hfe::Mat4& out = m_transforms[i];

        const bool takePart = bone.m_transformEnabled
                              && (maxDepth < 0 || tmpl.m_depth <= maxDepth);

        if (!takePart)
        {
            // not A no-OP: inherit the parent's position and keep the existing orientation.
            if (tmpl.m_parentIndex >= 0)
            {
                const hfe::Mat4& p = m_transforms[tmpl.m_parentIndex];
                out.m[12] = p.m[12];
                out.m[13] = p.m[13];
                out.m[14] = p.m[14];
            }
            continue;
        }

        // Skip to the solver's last posed bone so the hierarchy walk cannot overwrite its requested matrix.
        if (bone.m_ikHandleIndex != -1)
        {
            i = applyIkSolver(m_ikHandles[static_cast<size_t>(bone.m_ikHandleIndex)]);
            continue;
        }

        if (bone.m_override)
        {
            hfe::Mat4 prev = accum;
            accum.rotMult(*bone.m_override, prev);        // the accumulator nothing reads
        }

        if (tmpl.m_parentIndex < 0)
        {
            // A root bone: the caller's matrix is the parent, or the bone stands alone
            if (parent)
                out.mult(bone.m_transform, *parent);
            else
                out = bone.m_transform;

            // the root ARM uses A full mult - an override here does reach the translation.
            if (bone.m_override)
            {
                hfe::Mat4 tmp;
                for (int k = 0; k < 16; ++k)
                    tmp.m[k] = 0.0f;
                tmp.m[0] = 1.0f; tmp.m[5] = 1.0f; tmp.m[10] = 1.0f; tmp.m[15] = 1.0f;
                tmp.mult(out, *bone.m_override);
                out = tmp;
            }
        }
        else
        {
            // A child bone: local * the parent's already-finished absolute matrix
            const hfe::Mat4& parentTransform = m_transforms[tmpl.m_parentIndex];

            if (!bone.m_override)
            {
                out.mult(bone.m_transform, parentTransform);
            }
            else
            {
                hfe::Mat4 tmp;
                for (int k = 0; k < 16; ++k)
                    tmp.m[k] = 0.0f;
                tmp.m[0] = 1.0f; tmp.m[5] = 1.0f; tmp.m[10] = 1.0f; tmp.m[15] = 1.0f;
                tmp.mult(bone.m_transform, parentTransform);

                // rotation from the override, translation from the product - an override on a child
                // turns the limb, it does not move it.
                out.rotMult(tmp, *bone.m_override);
                out.m[12] = tmp.m[12];
                out.m[13] = tmp.m[13];
                out.m[14] = tmp.m[14];
            }
        }
    }
}


// Converts absolute bone poses to local transforms relative to transformation.

void Skeleton::calculateRelativeTransforms(const hfe::Mat4& transformation)
{
    if (m_boneCount == 0)
        return;

    removeAllPostAbsoluteBoneTransforms();

    for (int i = 0; i < m_boneCount; ++i)
    {
        Bone& bone = m_bones[i];
        const short parentIndex = m_boneTemplates[i].m_parentIndex;

        if (parentIndex < 0)
        {
            bone.m_transform = m_transforms[i];
        }
        else
        {
            // The retail source shape retains the signed parent guard in the transform selection,
            // even though this arm is reached only for a non-negative parent index.
            const hfe::Mat4& selectedParent = parentIndex < 0
                                               ? hfe::Mat4::getIdentity()
                                               : m_transforms[parentIndex];
            hfe::Mat4 parentTransform = selectedParent;
            hfe::Mat4 inverseParent = parentTransform;
            inverseParent.setInverse(parentTransform);
            bone.m_transform.mult(m_transforms[i], inverseParent);
        }
    }

    for (int i = 0; i < m_boneCount; ++i)
    {
        if (m_boneTemplates[i].m_parentIndex < 0)
        {
            hfe::Mat4 oldTransform = m_bones[i].m_transform;
            m_bones[i].m_transform.mult(oldTransform, transformation);
        }
    }
}


// Process-wide staging table for 256 bones; not reentrant. Each bone holds at most five stages.
// A full-weight stage clears earlier stages; a sixth stage evicts the oldest.
// Bone IDs and the skeleton bone count must stay within this 256-entry table.

namespace {

const int kMaxStagesPerBone = 5;                     // 140 / 28, attested by the arithmetic
const int kStagingTableBones = 256;                  // attested - 0x9000 of .bss / 144

struct BoneStaging
{
    Skeleton::ApplyStage m_stages[kMaxStagesPerBone];
    int                  m_count;
};

// [CHOSEN, not recovered] One table a thread in the client, where jobs pose skeletons side by side (docs/jobs.md). A pose leaves
// every count at zero, so nothing is carried from one pose to the next.
#if !DEDICATED
thread_local
#endif
BoneStaging g_boneStaging[kStagingTableBones];

// [TEMP] [CHOSEN, not recovered] Preserve the existing invalid-index stop while
// animation lifetime/loading remains unvalidated. The ELF accesses are unguarded.
// [RETIRE-WHEN: bone-staging-index] Fix and validate animation lifetime/loading and
// staging index/count bounds in the client before restoring the unguarded accesses.
void failStagingIndex(const char* caller, unsigned int index)
{
    std::fprintf(stderr, "[FRONTIER] %s: staging index/count %u exceeds the 256-entry table\n",
                 caller, index);
    std::fflush(stderr);
    std::abort();
}
} // namespace


// Selects a staging slot, replacing prior full-weight stages or evicting the oldest when full.

namespace {
int stagingSlotFor(BoneStaging& staging, float weight)
{
    int count = staging.m_count;

    // full weight wipes what came before.
    if (weight >= 1.0f && count > 0)
    {
        count = 0;
        staging.m_count = 0;
    }

    // A sixth stage evicts the oldest.
    if (count > kMaxStagesPerBone - 1)
    {
        for (int i = 1; i < staging.m_count; ++i)
            staging.m_stages[i - 1] = staging.m_stages[i];
        count = staging.m_count - 1;
        staging.m_count = count;
    }

    staging.m_count = count + 1;
    return count;
}
} // namespace


// Stages one animation on every bone it contains.

void Skeleton::applySimpleAnimationStage(const ApplyStage& stage)
{
    const int boneCount = stage.m_animA->m_boneCount;
    const unsigned short* indices = stage.m_animA->m_boneIds;

    for (int i = 0; i < boneCount; ++i)
    {
        const unsigned short boneIndex = indices[i];      // no 0xFFFF test - see above

        const int baseBone = stage.m_animA->m_baseBone;
        if (baseBone && boneIndex < baseBone)
            continue;


        // [FRONTIER] Retained native loading/lifetime boundary; see bone-staging-index.
        if (boneIndex >= static_cast<unsigned>(kStagingTableBones))
            failStagingIndex("dice::anim::Skeleton::applySimpleAnimationStage", boneIndex);
        BoneStaging& staging = g_boneStaging[boneIndex];
        const int slot = stagingSlotFor(staging, stage.m_weight);

        ApplyStage& out = staging.m_stages[slot];
        out.m_weight       = stage.m_weight;
        out.m_animA        = stage.m_animA;
        out.m_timeA        = stage.m_timeA;
        out.m_weightFactor = stage.m_weightFactor;
        out.m_animB        = 0;                            // the single-animation marker
    }
}


// Queues a two-animation blend for each mapped bone, skipping 0xFFFF entries.

void Skeleton::applyBlendedAnimationStage(const ApplyStage& stage)
{
    const int boneCount = stage.m_animA->m_boneCount;
    const unsigned short* indices = stage.m_animA->m_boneIds;

    for (int i = 0; i < boneCount; ++i)
    {
        const unsigned short boneIndex = indices[i];
        if (boneIndex == 0xFFFF)                           // the sentinel, tested only here
            continue;

        const int baseBone = stage.m_animA->m_baseBone;
        if (baseBone && boneIndex < baseBone)
            continue;


        // [FRONTIER] Retained native loading/lifetime boundary; see bone-staging-index.
        if (boneIndex >= static_cast<unsigned>(kStagingTableBones))
            failStagingIndex("dice::anim::Skeleton::applyBlendedAnimationStage", boneIndex);
        BoneStaging& staging = g_boneStaging[boneIndex];
        const int slot = stagingSlotFor(staging, stage.m_weight);

        ApplyStage& out = staging.m_stages[slot];
        out.m_weight       = stage.m_weight;
        out.m_animA        = stage.m_animA;
        out.m_timeA        = stage.m_timeA;
        out.m_blend        = stage.m_blend;
        out.m_weightFactor = stage.m_weightFactor;
        out.m_animB        = stage.m_animB;
        out.m_timeB        = stage.m_timeB;
    }
}


// Builds the per-bone staging table from queued animations; optionally clears the queue.
// BF2.exe 0x007F4D80; dedicated PE 0x00716F30; ELF 0x0834E6D0.
void Skeleton::buildApplyAnimationData(bool clearQueue)
{
    // [FRONTIER] Retained native loading/lifetime boundary; see bone-staging-index.
    if (static_cast<unsigned>(m_boneCount) > static_cast<unsigned>(kStagingTableBones))
        failStagingIndex("dice::anim::Skeleton::buildApplyAnimationData",
                         static_cast<unsigned>(m_boneCount));
    for (int i = 0; i < m_boneCount; ++i)
        g_boneStaging[i].m_count = 0;

    // the end is re-read each time round - see the note above
    for (size_t i = 0; i < m_pendingStages.size(); ++i)
    {
        const ApplyStage& stage = m_pendingStages[i];
        if (stage.m_animB)
            applyBlendedAnimationStage(stage);
        else
            applySimpleAnimationStage(stage);
    }

    if (clearQueue)
    {
        BF2_ANIM_WATCH(m_pendingStages);
#if defined(_WIN32) && !DEDICATED && defined(BF2_ANIM_REUSE_STAGES) && BF2_ANIM_REUSE_STAGES
        // [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/8
        // Staging has copied all contributions. Retain the storage for this rig only.
        m_pendingStages.clear();
#elif defined(_WIN32)
        // [PLATFORM] Both PEs release the backing allocation and zero all three pointers;
        // the ELF instead calls vector::erase and keeps capacity.
        std::vector<ApplyStage>().swap(m_pendingStages);
#else
        m_pendingStages.erase(m_pendingStages.begin(), m_pendingStages.end());
#endif
    }
}


// Blends staged rotations and positions into each bone's local pose, then clears its stage count.
// Partial total weight blends with the existing pose; full-weight stages replace earlier results.

void Skeleton::executeAnimations()
{
    BF2_ANIM_RECORD(Pose, 1, 0, 0, 0, 0);
    buildApplyAnimationData(true);                   // fans the queue into the table

    for (int boneIndex = 0; boneIndex < m_boneCount; ++boneIndex)
    {
        Bone& bone = m_bones[boneIndex];
        BoneStaging& staging = g_boneStaging[boneIndex];

        if (!bone.m_transformEnabled)
        {
            staging.m_count = 0;                     // cleared even when skipped
            continue;
        }

        const int stageCount = staging.m_count;
        if (stageCount == 0)
            continue;                                // note: the count is not cleared on this path

        // The accumulator: identity rotation, zero translation.
        hfe::Quat accRotation;
        accRotation.x = 0.0f; accRotation.y = 0.0f; accRotation.z = 0.0f; accRotation.w = 1.0f;
        hfe::Vec3 accPosition;
        accPosition.x = 0.0f; accPosition.y = 0.0f; accPosition.z = 0.0f;

        // the skeleton-wide base weight, multiplied by every stage's own factor.
        float runningWeight = m_float00;

#if DEDICATED && !defined(_MSC_VER)
        // ELF 0834E840..0834E888 initializes the samples once per bone.
        hfe::Quat stageRotation={0,0,0,1},rotA={0,0,0,1},rotB={0,0,0,1};
        hfe::Vec3 stagePosition={0,0,0},posA={0,0,0},posB={0,0,0};
        for (int stageIndex=0;stageIndex<staging.m_count;++stageIndex)
#else
        for (int stageIndex = 0; stageIndex < stageCount; ++stageIndex)
#endif
        {
            const ApplyStage& stage = staging.m_stages[stageIndex];
            const float stageWeight = stage.m_weight;
#if DEDICATED && !defined(_MSC_VER)
            runningWeight=bf2x87::store(bf2x87::mul(bf2x87::wide(runningWeight),bf2x87::wide(stage.m_weightFactor)));
#else
            runningWeight *= stage.m_weightFactor;
#endif

#if !DEDICATED || defined(_MSC_VER)
            hfe::Quat stageRotation;
            stageRotation.x = 0.0f; stageRotation.y = 0.0f; stageRotation.z = 0.0f;
            stageRotation.w = 1.0f;
            hfe::Vec3 stagePosition;
            stagePosition.x = 0.0f; stagePosition.y = 0.0f; stagePosition.z = 0.0f;
#endif

            if (stage.m_animB)
            {
                // Two animations cross-faded by m_blend
#if !DEDICATED || defined(_MSC_VER)
                hfe::Quat rotA, rotB;
                hfe::Vec3 posA, posB;
                rotA.x = 0.0f; rotA.y = 0.0f; rotA.z = 0.0f; rotA.w = 1.0f;
                rotB.x = 0.0f; rotB.y = 0.0f; rotB.z = 0.0f; rotB.w = 1.0f;
                posA.x = 0.0f; posA.y = 0.0f; posA.z = 0.0f;
                posB.x = 0.0f; posB.y = 0.0f; posB.z = 0.0f;
#endif

                stage.m_animA->getValue(boneIndex, stage.m_timeA, rotA, posA,
                                      stage.m_weight);
                stage.m_animB->getValue(boneIndex, stage.m_timeB, rotB, posB,
                                      stageWeight);

                const float blend = stage.m_blend;
                stageRotation.slerp(rotA, rotB, blend);
#if DEDICATED && !defined(_MSC_VER)
                stagePosition=bone_tick_arithmetic::blend(posA,posB,blend);
#else
                stagePosition.x = posA.x + (posB.x - posA.x) * blend;   // a lerp, not a slerp
                stagePosition.y = posA.y + (posB.y - posA.y) * blend;
                stagePosition.z = posA.z + (posB.z - posA.z) * blend;
#endif
            }
            else
            {
                // one animation. A bone that is the animation's base bone takes a different
                // path entirely - calculateTransformed rather than a plain sample.
                if (stage.m_animA->m_baseBone == boneIndex)
                    calculateTransformed(boneIndex, stage.m_animA, stage.m_timeA,
                                         stageRotation, stagePosition);
                else
                    stage.m_animA->getValue(boneIndex, stage.m_timeA,
                                          stageRotation, stagePosition, stageWeight);
            }

            // the first stage always replaces; a later one at full weight replaces too.
            if (stageIndex > 0 && stageWeight < 1.0f)
            {
                hfe::Quat previous = accRotation;
                accRotation.slerp(previous, stageRotation, stageWeight);
#if DEDICATED && !defined(_MSC_VER)
                accPosition=bone_tick_arithmetic::blend(accPosition,stagePosition,stageWeight);
#else
                accPosition.x += (stagePosition.x - accPosition.x) * stageWeight;
                accPosition.y += (stagePosition.y - accPosition.y) * stageWeight;
                accPosition.z += (stagePosition.z - accPosition.z) * stageWeight;
#endif
            }
            else
            {
                accRotation = stageRotation;
                accPosition = stagePosition;
            }
        }

        // under full weight, blend against what the bone already was.
        if (runningWeight < 1.0f)
        {
            hfe::Quat current;
            current.x = 0.0f; current.y = 0.0f; current.z = 0.0f; current.w = 0.0f;
            current.fromMat(bone.m_transform);

            // the same 0.001 scrub the .ske parser uses, on three of the four components.
            if (fabsf(current.x) < 0.001f) current.x = 0.0f;
            if (fabsf(current.y) < 0.001f) current.y = 0.0f;
            if (fabsf(current.z) < 0.001f) current.z = 0.0f;

            hfe::Quat animated = accRotation;
            accRotation.slerp(current, animated, runningWeight);

            const float bx = bone.m_transform.m[12];
            const float by = bone.m_transform.m[13];
            const float bz = bone.m_transform.m[14];
#if DEDICATED && !defined(_MSC_VER)
            accPosition=bone_tick_arithmetic::blend({bx,by,bz},accPosition,runningWeight);
#else
            accPosition.x = bx + (accPosition.x - bx) * runningWeight;
            accPosition.y = by + (accPosition.y - by) * runningWeight;
            accPosition.z = bz + (accPosition.z - bz) * runningWeight;
#endif
        }

        // toMat owns the whole matrix, so the translation goes in afterwards - the same ordering
        // the .ske parser depends on.
        accRotation.toMat(bone.m_transform);
        bone.m_transform.m[12] = accPosition.x;
        bone.m_transform.m[13] = accPosition.y;
        bone.m_transform.m[14] = accPosition.z;

        staging.m_count = 0;
    }
}


// Clears inverse-kinematics state before skeleton reuse.

void Skeleton::clearAllIk()
{
    if (m_ikHandles.empty())
        return;

    for (std::vector<IkHandle>::iterator it = m_ikHandles.begin(); it != m_ikHandles.end(); ++it)
    {
        const int boneIndex = it->m_boneIndex;
        m_bones[boneIndex].m_ikHandleIndex = -1;      // unchecked - see above
    }

    m_ikHandles.clear();
}

namespace {

// The inline hfe::Vec3 normalisation emitted twice in both shipped applyIkSolver bodies. It leaves
// an already-unit vector alone and zeroes a vector whose squared length is below FLT_EPSILON.
void normalizeIkVector(hfe::Vec3& value)
{
    const float squaredLength = value.x * value.x + value.y * value.y + value.z * value.z;
    if (fabsf(squaredLength - 1.0f) >= FLT_EPSILON)
    {
        if (fabsf(squaredLength) >= FLT_EPSILON)
        {
            const float scale = 1.0f / sqrtf(squaredLength);
            value.x *= scale;
            value.y *= scale;
            value.z *= scale;
        }
        else
        {
            value.x = 0.0f;
            value.y = 0.0f;
            value.z = 0.0f;
        }
    }
}

void rebuildIkTranslation(hfe::Mat4& absolute,
                          const hfe::Mat4& local,
                          const hfe::Mat4& parent)
{
    const float x = local.m[12];
    const float y = local.m[13];
    const float z = local.m[14];
#if DEDICATED && !defined(_MSC_VER)
    absolute.m[12]=bone_tick_arithmetic::translation(x,y,z,parent.m[0],parent.m[4],parent.m[8],parent.m[12]);
    absolute.m[13]=bone_tick_arithmetic::translation(x,y,z,parent.m[1],parent.m[5],parent.m[9],parent.m[13]);
    absolute.m[14]=bone_tick_arithmetic::translation(x,y,z,parent.m[2],parent.m[6],parent.m[10],parent.m[14]);
#else
    absolute.m[12] = x * parent.m[0] + y * parent.m[4] + z * parent.m[8] + parent.m[12];
    absolute.m[13] = x * parent.m[1] + y * parent.m[5] + z * parent.m[9] + parent.m[13];
    absolute.m[14] = x * parent.m[2] + y * parent.m[6] + z * parent.m[10] + parent.m[14];
#endif
}

} // namespace


// Solves the three-joint chain driven by handle.

int Skeleton::applyIkSolver(const IkHandle& handle)
{
#if DEDICATED && !defined(_MSC_VER)
#include "SkeletonIk.inl"
#else
    const int boneIndex = handle.m_boneIndex;
    hfe::Mat4& startJoint = m_transforms[boneIndex - 3];
    hfe::Mat4& middleJoint = m_transforms[boneIndex - 2];
    hfe::Mat4& endJoint = m_transforms[boneIndex - 1];
    hfe::Mat4& drivenBone = m_transforms[boneIndex];

    drivenBone.mult(m_bones[boneIndex].m_transform, endJoint);

    hfe::Vec3 currentEffector;
    if (handle.m_effectorBoneIndex == boneIndex)
    {
        currentEffector.x = drivenBone.m[12];
        currentEffector.y = drivenBone.m[13];
        currentEffector.z = drivenBone.m[14];
    }
    else
    {
        hfe::Mat4& child = m_transforms[boneIndex + 1];
        child.mult(m_bones[boneIndex + 1].m_transform, drivenBone);
        currentEffector.x = child.m[12];
        currentEffector.y = child.m[13];
        currentEffector.z = child.m[14];
    }

    const float segmentX = endJoint.m[12] - middleJoint.m[12];
    const float segmentY = endJoint.m[13] - middleJoint.m[13];
    const float segmentZ = endJoint.m[14] - middleJoint.m[14];
    const float segmentLength = sqrtf(segmentX * segmentX
                                    + segmentY * segmentY
                                    + segmentZ * segmentZ);

    hfe::Vec3 projectedHandle;
    projectedHandle.x = startJoint.m[12] - handle.m_transform.m[12];
    projectedHandle.y = startJoint.m[13] - handle.m_transform.m[13];
    projectedHandle.z = startJoint.m[14] - handle.m_transform.m[14];
    normalizeIkVector(projectedHandle);
    projectedHandle.x = handle.m_transform.m[12] + projectedHandle.x * segmentLength;
    projectedHandle.y = handle.m_transform.m[13] + projectedHandle.y * segmentLength;
    projectedHandle.z = handle.m_transform.m[14] + projectedHandle.z * segmentLength;

    hfe::Vec3 projectedEffector;
    projectedEffector.x = startJoint.m[12] - currentEffector.x;
    projectedEffector.y = startJoint.m[13] - currentEffector.y;
    projectedEffector.z = startJoint.m[14] - currentEffector.z;
    normalizeIkVector(projectedEffector);
    projectedEffector.x = currentEffector.x + projectedEffector.x * segmentLength;
    projectedEffector.y = currentEffector.y + projectedEffector.y * segmentLength;
    projectedEffector.z = currentEffector.z + projectedEffector.z * segmentLength;

    hfe::Vec3 startPosition;
    startPosition.x = startJoint.m[12];
    startPosition.y = startJoint.m[13];
    startPosition.z = startJoint.m[14];
    hfe::Vec3 middlePosition;
    middlePosition.x = middleJoint.m[12];
    middlePosition.y = middleJoint.m[13];
    middlePosition.z = middleJoint.m[14];

    hfe::Mat4 startRotation = hfe::Mat4::getIdentity();
    hfe::Mat4 bendRotation = hfe::Mat4::getIdentity();
    maya::applyIK2BoneSolver(handle.m_target, startPosition, middlePosition,
                             projectedEffector, projectedHandle,
                             startRotation, bendRotation);

    hfe::Mat4 previous = startJoint;
    startJoint.rotMult(previous, startRotation);

    previous = middleJoint;
    middleJoint.rotMult(previous, bendRotation);
    previous = middleJoint;
    middleJoint.rotMult(previous, startRotation);
    rebuildIkTranslation(middleJoint, m_bones[boneIndex - 2].m_transform, startJoint);

    previous = endJoint;
    endJoint.rotMult(previous, bendRotation);
    previous = endJoint;
    endJoint.rotMult(previous, bendRotation);
    previous = endJoint;
    endJoint.rotMult(previous, startRotation);
    rebuildIkTranslation(endJoint, m_bones[boneIndex - 1].m_transform, middleJoint);

    if (handle.m_effectorBoneIndex != boneIndex)
        drivenBone.mult(m_bones[boneIndex].m_transform, endJoint);

    m_transforms[handle.m_effectorBoneIndex] = handle.m_transform;
    return handle.m_effectorBoneIndex;
#endif
}


// Removes all per-bone absolute-transform overrides.

void Skeleton::removeAllPostAbsoluteBoneTransforms()
{
    for (int i = 0; i < m_boneCount; ++i)                  // +0x14
    {
        ::operator delete(m_bones[i].m_override);          // +0x04 + 0x48 * i, then +0x40
        m_bones[i].m_override = 0;
    }
}


// Queues animation stages for later skeleton evaluation.

void Skeleton::applyAnimation(BoneAnimation* animation, float time, float weight, float weightFactor)
{
    if (weight > 0.0f)
    {
        ApplyStage stage;
        stage.m_animA        = animation;
        stage.m_animB        = 0;
        stage.m_weight       = (weight >= 1.0f) ? 1.0f : weight;
        stage.m_timeA        = time;
        stage.m_weightFactor = weightFactor;
        stage.m_blend        = 0.0f;                     // unread for a single stage - see above
        stage.m_timeB        = 0.0f;
        BF2_ANIM_WATCH(m_pendingStages);
        m_pendingStages.push_back(stage);
    }
}

void Skeleton::applyAnimations(BoneAnimation* animationA, BoneAnimation* animationB,
                               float timeA, float timeB, float blend, float weight,
                               float weightFactor)
{
    if (weight > 0.0f)
    {
        ApplyStage stage;
        stage.m_animA        = animationA;
        stage.m_animB        = animationB;
        stage.m_timeA        = timeA;
        stage.m_timeB        = timeB;
        stage.m_weight       = (weight >= 1.0f) ? 1.0f : weight;
        stage.m_blend        = blend;
        stage.m_weightFactor = weightFactor;
        BF2_ANIM_WATCH(m_pendingStages);
        m_pendingStages.push_back(stage);
    }
}


// Samples and transforms an animation pose along the bone's parent chain.

void Skeleton::calculateTransformed(int boneIndex, BoneAnimation* animation, float time,
                                    hfe::Quat& outRotation, hfe::Vec3& outPosition)
{
    hfe::Quat accumulated;
    accumulated.x = 0.0f; accumulated.y = 0.0f; accumulated.z = 0.0f; accumulated.w = 1.0f;
    hfe::Mat4 hierarchy = hfe::Mat4::getIdentity();
    hfe::Quat sample;
    sample.x = 0.0f; sample.y = 0.0f; sample.z = 0.0f; sample.w = 1.0f;
    hfe::Vec3 position;
    position.x = 0.0f; position.y = 0.0f; position.z = 0.0f;

    if (boneIndex != -1)
    {
        int bone = boneIndex;
        do
        {
            animation->getValue(bone, time, sample, position, 1.0f);

            // accumulated = accumulated * sample
            const float ax = accumulated.x, ay = accumulated.y, az = accumulated.z, aw = accumulated.w;
            const float w = sample.w * aw - (az * sample.z + ay * sample.y + ax * sample.x);
            const float x = sample.w * ax + (ay * sample.z - az * sample.y) + sample.x * aw;
            const float y = sample.y * aw + sample.x * az - ax * sample.z + ay * sample.w;
            const float z = ax * sample.y - sample.x * ay + sample.z * aw + az * sample.w;
            accumulated.x = x;
            accumulated.y = y;
            accumulated.z = z;
            accumulated.w = w;

            if (bone == boneIndex)
            {
                outPosition = position;
            }
            else
            {
                hfe::Mat4 product = hfe::Mat4::getIdentity();
                product.rotMult(hierarchy, m_bones[bone].m_transform);
                hierarchy = product;
            }
            bone = m_boneTemplates[bone].m_parentIndex;
        }
        while (bone != -1);
    }

    hfe::Quat inverse;
    inverse.x = 0.0f; inverse.y = 0.0f; inverse.z = 0.0f; inverse.w = 1.0f;
    inverse.fromMat(hierarchy);
    const float lengthSq = inverse.x * inverse.x + inverse.y * inverse.y
                         + inverse.z * inverse.z + inverse.w * inverse.w;
    inverse.x = -inverse.x;
    inverse.y = -inverse.y;
    inverse.z = -inverse.z;
    if (fabsf(lengthSq) <= FLT_EPSILON)
    {
        inverse.x = 0.0f; inverse.y = 0.0f; inverse.z = 0.0f; inverse.w = 0.0f;
    }
    else
    {
        const float scale = 1.0f / lengthSq;
        inverse.w = inverse.w * scale;
        inverse.x = inverse.x * scale;
        inverse.y = inverse.y * scale;
        inverse.z = inverse.z * scale;
    }

    // outRotation = accumulated * inverse
    const float ax = accumulated.x, ay = accumulated.y, az = accumulated.z, aw = accumulated.w;
    outRotation.w = inverse.w * aw - (ay * inverse.y + ax * inverse.x + az * inverse.z);
    outRotation.y = az * inverse.x - ax * inverse.z;
    outRotation.z = ax * inverse.y - ay * inverse.x;
    outRotation.x = (inverse.x * aw + (ay * inverse.z - az * inverse.y)) + inverse.w * ax;
    outRotation.y = inverse.y * aw + outRotation.y;
    outRotation.z = inverse.z * aw + outRotation.z;
    outRotation.y = inverse.w * ay + outRotation.y;
    outRotation.z = inverse.w * az + outRotation.z;
}


// Writes the requested collision-bone transform relative to transformation.

void Skeleton::getCollisionBoneTransform(hfe::Mat4* out, const hfe::Mat4& transformation,
                                         int boneIndex, const Bone& /*bone*/) const
{
    const BoneTemplate& collisionTemplate = m_boneTemplates[boneIndex];        // +0x08 each
    const bool flipped = collisionTemplate.m_float18 < 0.0f;

    *out = hfe::Mat4::getIdentity();
    const hfe::Vec3& offset = collisionTemplate.m_collisionOffset;             // +0x0C
    if (flipped)
    {
        out->m[12] = offset.x + out->m[12];
        out->m[13] = offset.y + out->m[13];
        out->m[14] = offset.z + out->m[14];
    }
    else
    {
        out->m[12] = offset.x + out->m[12];
        out->m[13] = offset.y + out->m[13];
        out->m[14] = -offset.z + out->m[14];
    }

    hfe::Mat4 rotation = hfe::Mat4::getIdentity();
    if (flipped)
        hfe::setRotateXDeg(rotation, -90.0f);
    else
        hfe::setRotateXDeg(rotation, 90.0f);

    {
        hfe::Mat4 copy = *out;
        out->mult(copy, rotation);
    }
    {
        const hfe::Mat4& boneTransform = (boneIndex < 0) ? hfe::Mat4::getIdentity()
                                                         : m_transforms[boneIndex];     // +0x10
        hfe::Mat4 copy = *out;
        out->mult(copy, boneTransform);
    }
    {
        hfe::Mat4 copy = *out;
        out->mult(copy, transformation);
    }
}


// Creates or updates the inverse-kinematics handle for the requested bone.

void Skeleton::applyIk(int boneIndex, int effectorBoneIndex,
                       const hfe::Vec3& target, const hfe::Mat4& transform)
{
    const char existing = m_bones[boneIndex].m_ikHandleIndex;                 // +0x04 + 72n + 0x44
    int handleIndex;
    if (existing == -1)
    {
        handleIndex = static_cast<int>(m_ikHandles.size());
        IkHandle blank;
        blank.m_target.x = 0.0f;
        blank.m_target.y = 0.0f;
        blank.m_target.z = 0.0f;
        blank.m_transform = hfe::Mat4::getIdentity();
        blank.m_boneIndex = 0;
        blank.m_effectorBoneIndex = 0;
        m_ikHandles.push_back(blank);                    // resize(size + 1, blank), as compiled
        m_ikHandles[handleIndex].m_boneIndex = boneIndex;                     // +0x4C
        m_bones[boneIndex].m_ikHandleIndex = static_cast<char>(handleIndex); // +0x44 narrowed
    }
    else
    {
        handleIndex = existing;
    }

    IkHandle& handle = m_ikHandles[handleIndex];
    handle.m_target.x = target.x;
    handle.m_target.y = target.y;
    handle.m_target.z = target.z;
    handle.m_effectorBoneIndex = effectorBoneIndex;                           // +0x50
    handle.m_transform = transform;                                           // +0x0C
}

} // namespace anim
} // namespace dice
