// [CHOSEN, not recovered] docs/smoke-volume.md
#include "SmokeWalls.h"

#include "../IGameLogic.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Core/Ids.h"
#include "../../Math/Mat4.h"
#include "../../Physics/CollisionGeometry.h"
#include "../../Physics/CollisionMeshTemplate.h"
#include "../../Physics/Heightmap.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Physics/ICollisionMesh.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../Physics/IResponsePhysics.h"
#include "../../Physics/Material.h"
#include "../../Physics/MaterialManager.h"
#include "../../Scene/Object/ObjectManager.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace dice {
namespace hfe {
namespace world {

extern IBase* heightmapCluster;         // Core/Globals.cpp, as the next one
extern IBase* materialManager;

namespace smoke {

namespace {

typedef object_detail::LayoutAccess Layout;

const float kFlat = 0.5f * kAcross * kCell + 0.5f, kDown = kBelow * kCell + 0.5f, kUp = (kHigh - kBelow) * kCell + 0.5f;

struct Region { float low[3], high[3]; };

bool reaches(const Region& region, const Vec3& a, const Vec3& b, const Vec3& c)
{
    const float x[3] = { a.x, b.x, c.x }, y[3] = { a.y, b.y, c.y }, z[3] = { a.z, b.z, c.z };
    const float* const all[3] = { x, y, z };
    for (int axis = 0; axis < 3; ++axis)
        if ((std::max)(all[axis][0], (std::max)(all[axis][1], all[axis][2])) < region.low[axis] || (std::min)(all[axis][0], (std::min)(all[axis][1], all[axis][2])) > region.high[axis])
            return false;
    return true;
}

void add(const Region& region, const Vec3& a, const Vec3& b, const Vec3& c, std::vector<Vec3>& corners)
{
    if (!reaches(region, a, b, c))
        return;
    corners.push_back(a);
    corners.push_back(b);
    corners.push_back(c);
}

// Leaves and wire let it through.
bool stops(unsigned int number, std::map<unsigned int, bool>& known)
{
    const std::map<unsigned int, bool>::const_iterator found = known.find(number);
    if (found != known.end())
        return found->second;
    const Material* const material = static_cast<MaterialManager*>(materialManager)->getMaterialPtr(number);
    return known[number] = !material || !material->getIsSeeThrough();
}

bool stands(IObject* object)
{
    if (!object->getTemplate() || !(Layout::flags(object) & 0x100u) || !Layout::responsePhysics(object))
        return false;
    const unsigned int kind = object->getTemplate()->getClassID();
    if (kind == CID_ZiplineTemplate || kind == CID_ZiplineRopeTemplate || kind == CID_SoldierTemplate || kind == CID_KitTemplate || object->queryInterface(IID_IProjectileObject))
        return false;
    const IPhysicsNode* const node = static_cast<const IPhysicsNode*>(Layout::physicsNode(object));
    return !node || !node->getIsMobile();
}

// Without a region: all of them. `materials`: of each, if anybody wants to know.
void facesOf(const Region* region, IObject* object, std::map<unsigned int, bool>& known, std::vector<Vec3>& corners, std::vector<unsigned int>* materials)
{
    ICollisionMesh* const mesh = static_cast<ICollisionMesh*>(Layout::collisionMesh(object));
    if (!mesh || (Layout::flags(object) & 1u) || !object->hasCollisionLod(0))
        return;
    const int                  count = mesh->getFaceCount(0);
    const unsigned int         size = mesh->getVertexCount(0);
    const CollisionFace* const faces = static_cast<const CollisionFace*>(mesh->getFaceVector(0));
    const Vec3* const          points = static_cast<const Vec3*>(mesh->getVertexVector(0));
    if (count <= 0 || !size || !faces || !points)
        return;
    const CollisionMeshTemplate* const source = mesh->getTemplate();
    const float* const m = object->getAbsoluteTransformation().m;
    std::vector<Vec3>  placed(size);
    for (unsigned int i = 0; i < size; ++i)
    {
        const Vec3& p = points[i];
        placed[i].x = p.x * m[0] + p.y * m[4] + p.z * m[8] + m[12];
        placed[i].y = p.x * m[1] + p.y * m[5] + p.z * m[9] + m[13];
        placed[i].z = p.x * m[2] + p.y * m[6] + p.z * m[10] + m[14];
    }
    for (int i = 0; i < count; ++i)
    {
        const CollisionFace& face = faces[i];
        if (static_cast<unsigned int>(face.v0) >= size || static_cast<unsigned int>(face.v1) >= size || static_cast<unsigned int>(face.v2) >= size)
            continue;
        const unsigned short own = face.material;
        const unsigned int   material = !source || !source->m_materialIndex ? own : own < source->m_materialCount ? source->m_materialIndex[own] : 0;
        if (!stops(material, known))
            continue;
        if (region)
        {
            add(*region, placed[face.v0], placed[face.v1], placed[face.v2], corners);
            continue;
        }
        corners.push_back(placed[face.v0]);
        corners.push_back(placed[face.v1]);
        corners.push_back(placed[face.v2]);
        if (materials) materials->push_back(material);
    }
}

void groundOf(const Region& region, const Vec3& middle, std::vector<Vec3>& corners)
{
    IHeightmapCluster* const cluster = static_cast<IHeightmapCluster*>(heightmapCluster);
    IHeightmap* const        map = cluster ? cluster->getPrimaryHeightmap() : 0;
    if (!map)
        return;
    int width, depth, x, z;
    map->getSize(width, depth);
    map->getPos(x, z);
    const Vec3& scale = map->getScale();
    const int   halfX = width / 2, halfZ = depth / 2;
    const float originX = static_cast<float>(x) - halfX * scale.x, originZ = static_cast<float>(z) - halfZ * scale.z;
    const int   fromI = (std::max)(static_cast<int>(std::floor((region.low[0] - originX) / scale.x)), 0), toI = (std::min)(static_cast<int>(std::ceil((region.high[0] - originX) / scale.x)), width - 1);
    const int   fromJ = (std::max)(static_cast<int>(std::floor((region.low[2] - originZ) / scale.z)), 0), toJ = (std::min)(static_cast<int>(std::ceil((region.high[2] - originZ) / scale.z)), depth - 1);
    const auto  point = [&](int i, int j) {
        const Vec3 at = { originX + i * scale.x, static_cast<float>(map->getHeightFromGrid(i - halfX, j - halfZ)) * scale.y, originZ + j * scale.z };
        return at;
    };
    for (int j = fromJ; j < toJ; ++j)
        for (int i = fromI; i < toI; ++i)
        {
            const Vec3 a = point(i, j), b = point(i + 1, j), c = point(i + 1, j + 1), d = point(i, j + 1);
            add(region, a, b, c, corners);
            add(region, a, c, d, corners);
        }
    const float water = map->getWaterLevelInWorldCoords(middle.x, middle.z);
    if (water > region.low[1] && water < region.high[1])
    {
        const Vec3 a = { region.low[0], water, region.low[2] }, b = { region.high[0], water, region.low[2] }, c = { region.high[0], water, region.high[2] }, d = { region.low[0], water, region.high[2] };
        add(region, a, b, c, corners);
        add(region, a, c, d, corners);
    }
}

// Every part of it that stands still, or `all` of them.
void partsOf(const Region* region, IObject* object, std::map<unsigned int, bool>& known, std::vector<Vec3>& corners, std::vector<unsigned int>* materials, bool all = false)
{
    for (IResponsePhysics* part = static_cast<IResponsePhysics*>(Layout::responsePhysics(object)); part; part = part->getNextToCheck())
    {
        const unsigned int kind = part->getClassID();
        if (part->getObject() && (all || kind == CID_ResponsePhysics || kind == CID_StaticResponsePhysics))
            facesOf(region, part->getObject(), known, corners, materials);
    }
}

// A vehicle that nobody drives just now, or a wreck.
bool isParked(IObject* object, const Vec3& source)
{
    if (!object->getTemplate() || !Layout::responsePhysics(object) || !Layout::collisionMesh(object))
        return false;
    const unsigned int kind = object->getTemplate()->getClassID();
    const IPhysicsNode* const node = static_cast<const IPhysicsNode*>(Layout::physicsNode(object));
    if (kind == CID_SoldierTemplate || kind == CID_KitTemplate || !node || !node->getIsMobile() || object->queryInterface(IID_IProjectileObject))
        return false;
    const Vec3& speed = node->getPositionalSpeed();
    if (speed.x * speed.x + speed.y * speed.y + speed.z * speed.z > 0.25f)
        return false;
    // Its own exhaust, or a round that has come to lie in it.
    Vec3 low, high;
    if (!static_cast<ICollisionMesh*>(Layout::collisionMesh(object))->getBoundingBoxMinMax(low, high))
        return false;
    const float* const m = object->getAbsoluteTransformation().m;
    const float x = source.x - m[12], y = source.y - m[13], z = source.z - m[14];
    const float its[3] = { x * m[0] + y * m[1] + z * m[2], x * m[4] + y * m[5] + z * m[6], x * m[8] + y * m[9] + z * m[10] };
    return its[0] < low.x - 0.2f || its[0] > high.x + 0.2f || its[1] < low.y - 0.2f || its[1] > high.y + 0.2f || its[2] < low.z - 0.2f || its[2] > high.z + 0.2f;
}

const void* facesNow(IObject* object)
{
    ICollisionMesh* const mesh = static_cast<ICollisionMesh*>(Layout::collisionMesh(object));
    return mesh && !(Layout::flags(object) & 1u) && object->hasCollisionLod(0) ? mesh->getFaceVector(0) : 0;
}

bool gather(const Vec3& middle, std::vector<Vec3>& corners, float metres, std::vector<Stood>* stood)
{
    if (!objectManager || !materialManager)
        return false;
    const float  flat = (std::min)(kFlat, metres), down = (std::min)(kDown, metres), up = (std::min)(kUp, metres);
    const Region region = { { middle.x - flat, middle.y - down, middle.z - flat }, { middle.x + flat, middle.y + up, middle.z + flat } };
    groundOf(region, middle, corners);
    const std::size_t ground = corners.size();
    std::vector<IObject*> objects;
    objectManager->getObjectsFromGrid(middle, std::sqrt(2.0f * flat * flat + up * up), objects, 0);
    std::map<unsigned int, bool> known;
    for (IObject* const object : objects)
    {
        const bool still = object && stands(object), parked = object && stood && !still && isParked(object, middle);
        if (!still && !parked)
            continue;
        const std::size_t before = corners.size();
        partsOf(&region, object, known, corners, 0, parked);
        if (stood && corners.size() > before)
        {
            const Stood one = { object->getWeakPtr(), facesNow(object), object->getAbsolutePosition() };
            stood->push_back(one);
        }
    }
    return corners.size() > ground;
}

} // namespace

bool standsStill(IObject* object) { return object && stands(object); }

void facesOfObject(IObject* object, std::map<unsigned int, bool>& known, std::vector<Vec3>& corners, std::vector<unsigned int>& materials)
{
    partsOf(0, object, known, corners, &materials);
}

bool wallsAbout(const Vec3& middle, std::vector<Vec3>& corners, float metres) { return gather(middle, corners, metres, 0); }
bool wallsAbout(const Vec3& middle, std::vector<Vec3>& corners, std::vector<Stood>& stood) { return gather(middle, corners, 1000.0f, &stood); }

bool haveChanged(const std::vector<Stood>& stood)
{
    for (const Stood& one : stood)
    {
        IObject* const object = const_cast<Stood&>(one).object.get();
        if (!object || facesNow(object) != one.faces)
            return true;
        const Vec3& at = object->getAbsolutePosition();
        const float x = at.x - one.at.x, y = at.y - one.at.y, z = at.z - one.at.z;
        if (x * x + y * y + z * z > 0.16f)
            return true;
    }
    return false;
}

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice
