// [CHOSEN, not recovered] See MoverShapes.h.
#include "MoverShapes.h"

#if !DEDICATED

#include "../Objects/Game/Soldier.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Animation/BoneAnimation/Skeleton.h"
#include "../../Core/Ids.h"
#include "../../Math/Mat4.h"
#include "../../Math/Vec3.h"
#include "../../Physics/CollisionGeometry.h"
#include "../../Physics/CollisionMeshTemplate.h"
#include "../../Physics/ICollisionMesh.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../Physics/IResponsePhysics.h"
#include "../../Physics/Material.h"
#include "../../Physics/MaterialManager.h"
#include "../../RendMisc/LampViews.h"
#include "../../Scene/Object/ObjectManager.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace dice {
namespace hfe {
namespace world { extern IBase* materialManager; }      // Core/Globals.cpp
namespace lamps {
namespace movershapes {

namespace {

typedef world::object_detail::LayoutAccess Layout;

const std::size_t kMost = 48, kMostParts = 256;         // of one question

// The faces that a part has now: an object that is destroyed has others.
struct Shape
{
    const world::CollisionFace* faces = 0;
    const Vec3*                 points = 0;
    int                         count = 0;
    unsigned int                size = 0;
    const world::CollisionMeshTemplate* made = 0;
    float                       middle[3] = {}, radius = 0.0f;          // of a ball about it, in its own space
};
std::map<const void*, Shape> s_shapes;                  // by the address of their faces
std::vector<Mover>           s_movers;
std::vector<float>           s_capsules;                // MoverCapsule
std::vector<MoverPart>       s_parts;
std::vector<float>           s_corners;

const Shape* shapeOf(world::IObject& object)
{
    world::ICollisionMesh* const mesh = static_cast<world::ICollisionMesh*>(Layout::collisionMesh(&object));
    if (!mesh || (Layout::flags(&object) & 1u) || !object.hasCollisionLod(0))
        return 0;
    const world::CollisionFace* const faces = static_cast<const world::CollisionFace*>(mesh->getFaceVector(0));
    if (!faces)
        return 0;
    const std::map<const void*, Shape>::iterator known = s_shapes.find(faces);
    if (known != s_shapes.end())
        return known->second.count ? &known->second : 0;
    Shape& shape = s_shapes[faces];
    shape.faces = faces;
    shape.points = static_cast<const Vec3*>(mesh->getVertexVector(0));
    shape.size = mesh->getVertexCount(0);
    shape.count = shape.points && shape.size ? mesh->getFaceCount(0) : 0;
    shape.made = mesh->getTemplate();
    if (shape.count <= 0)
    {
        shape.count = 0;
        return 0;
    }
    Vec3 low = shape.points[0], high = low;
    for (unsigned int i = 1; i < shape.size; ++i)
    {
        const Vec3& p = shape.points[i];
        low = Vec3{ (std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z) };
        high = Vec3{ (std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z) };
    }
    shape.middle[0] = 0.5f * (low.x + high.x);
    shape.middle[1] = 0.5f * (low.y + high.y);
    shape.middle[2] = 0.5f * (low.z + high.z);
    shape.radius = 0.5f * std::sqrt((high.x - low.x) * (high.x - low.x) + (high.y - low.y) * (high.y - low.y) + (high.z - low.z) * (high.z - low.z));
    return &shape;
}

bool addSoldier(world::IObject& object, Mover& mover)
{
    const anim::Skeleton* const skeleton = static_cast<const world::Soldier&>(object).skeletonOthersSee();
    if (!skeleton)
        return false;
    const std::size_t from = s_capsules.size();
    skeleton->collisionCapsules(object.getVisualAbsoluteTransformation(), s_capsules);
    mover.first = static_cast<int>(from / 8);
    mover.capsules = static_cast<int>((s_capsules.size() - from) / 8);
    if (!mover.capsules)
        return false;
    float low[3], high[3];
    for (int k = 0; k < 3; ++k) { low[k] = 1.0e9f; high[k] = -1.0e9f; }
    for (std::size_t i = from; i < s_capsules.size(); i += 8)
        for (int end = 0; end < 2; ++end)
            for (int k = 0; k < 3; ++k)
            {
                low[k] = (std::min)(low[k], s_capsules[i + 4 * end + k] - s_capsules[i + 3]);
                high[k] = (std::max)(high[k], s_capsules[i + 4 * end + k] + s_capsules[i + 3]);
            }
    float wide = 0.0f;
    for (int k = 0; k < 3; ++k)
    {
        mover.middle[k] = 0.5f * (low[k] + high[k]);
        wide += (high[k] - low[k]) * (high[k] - low[k]);
    }
    mover.radius = 0.5f * std::sqrt(wide);
    return mover.radius < 4.0f;                         // one that is taken apart by an explosion throws its limbs anywhere
}

bool addParts(world::IObject& object, Mover& mover)
{
    mover.first = static_cast<int>(s_parts.size());
    for (world::IResponsePhysics* part = static_cast<world::IResponsePhysics*>(Layout::responsePhysics(&object)); part && s_parts.size() < kMostParts; part = part->getNextToCheck())
    {
        world::IObject* const its = part->getObject();
        const Shape* const    shape = its ? shapeOf(*its) : 0;
        if (!shape)
            continue;
        const float* const m = its->getVisualAbsoluteTransformation().m;
        MoverPart one = MoverPart();
        one.shape = shape->faces;
        for (int row = 0; row < 3; ++row)               // its axes are at right angles and one long: the way back is the way there turned over
        {
            for (int k = 0; k < 3; ++k) one.into[4 * row + k] = m[4 * row + k];
            one.into[4 * row + 3] = -(m[4 * row] * m[12] + m[4 * row + 1] * m[13] + m[4 * row + 2] * m[14]);
        }
        for (int k = 0; k < 3; ++k) one.middle[k] = shape->middle[0] * m[k] + shape->middle[1] * m[4 + k] + shape->middle[2] * m[8 + k] + m[12 + k];
        one.radius = shape->radius;
        s_parts.push_back(one);
        const float x = one.middle[0] - mover.middle[0], y = one.middle[1] - mover.middle[1], z = one.middle[2] - mover.middle[2];
        mover.radius = (std::max)(mover.radius, std::sqrt(x * x + y * y + z * z) + one.radius);
    }
    mover.parts = static_cast<int>(s_parts.size()) - mover.first;
    return mover.parts > 0;
}

} // namespace

void answer(LampMoversAsk& ask)
{
    s_movers.clear();
    s_capsules.clear();
    s_parts.clear();
    ask.count = 0;
    if (!(ask.metres > 0.0f) || !world::objectManager)
        return;
    static std::vector<world::IObject*> objects;
    objects.clear();
    world::objectManager->getObjectsFromGrid(Vec3{ ask.middle[0], ask.middle[1], ask.middle[2] }, ask.metres, objects, 0);
    for (world::IObject* const object : objects)
    {
        if (!object || !object->getTemplate() || s_movers.size() >= kMost || (object->getFlags() & world::IObject::OFIsVisible) == 0)
            continue;
        const unsigned int kind = object->getTemplate()->getClassID();
        const Vec3&        at = object->getAbsolutePosition();
        Mover mover = Mover();
        mover.whole = object;
        mover.middle[0] = at.x;
        mover.middle[1] = at.y;
        mover.middle[2] = at.z;
        if (kind == world::CID_SoldierTemplate)
        {
            if (addSoldier(*object, mover))
                s_movers.push_back(mover);
            continue;
        }
        const world::IPhysicsNode* const node = static_cast<const world::IPhysicsNode*>(Layout::physicsNode(object));
        if (!node || !node->getIsMobile() || kind == world::CID_KitTemplate || !Layout::responsePhysics(object) || object->queryInterface(world::IID_IProjectileObject))
            continue;                                   // what stands still is in the tree of the level
        if (addParts(*object, mover))
            s_movers.push_back(mover);
    }
    static_assert(sizeof(MoverCapsule) == 8 * sizeof(float), "eight numbers");
    ask.movers = s_movers.empty() ? 0 : &s_movers[0];
    ask.count = static_cast<int>(s_movers.size());
    ask.capsules = s_capsules.empty() ? 0 : reinterpret_cast<const MoverCapsule*>(&s_capsules[0]);
    ask.parts = s_parts.empty() ? 0 : &s_parts[0];
}

void answer(MoverShapeAsk& ask)
{
    ask.corners = 0;
    ask.faces = 0;
    const std::map<const void*, Shape>::const_iterator known = s_shapes.find(ask.shape);
    if (known == s_shapes.end() || !known->second.count)
        return;
    const Shape& shape = known->second;
    s_corners.clear();
    for (int i = 0; i < shape.count; ++i)
    {
        const world::CollisionFace& face = shape.faces[i];
        const unsigned int          corners[3] = { static_cast<unsigned short>(face.v0), static_cast<unsigned short>(face.v1), static_cast<unsigned short>(face.v2) };
        if (corners[0] >= shape.size || corners[1] >= shape.size || corners[2] >= shape.size)
            continue;
        const unsigned int own = face.material, number = !shape.made || !shape.made->m_materialIndex ? own : own < shape.made->m_materialCount ? shape.made->m_materialIndex[own] : 0u;
        const world::Material* const material = world::materialManager ? static_cast<world::MaterialManager*>(world::materialManager)->getMaterialPtr(number) : 0;
        if (material && material->getIsSeeThrough())    // its windows
            continue;
        for (const unsigned int corner : corners)
        {
            const Vec3& p = shape.points[corner];
            s_corners.push_back(p.x);
            s_corners.push_back(p.y);
            s_corners.push_back(p.z);
        }
    }
    ask.corners = s_corners.empty() ? 0 : &s_corners[0];
    ask.faces = static_cast<int>(s_corners.size() / 9);
}

void forget()
{
    s_shapes.clear();
    s_movers.clear();
    s_capsules.clear();
    s_parts.clear();
    s_corners.clear();
}

} // namespace movershapes
} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
