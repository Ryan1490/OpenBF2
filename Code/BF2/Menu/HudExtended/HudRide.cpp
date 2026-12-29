// [CHOSEN, not recovered] See HudRide.h.
#include "../../Platform/NumericPolicyCheck.h"

#include "HudRide.h"
#if !DEDICATED
#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Game/Main/ViewNow.h"
#include "../../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "../../Game/Objects/GeometryPartAccess.h"
#include "../../Game/Objects/Game/EntryPoint.h"
#include "../../Game/Objects/IEntryPointObject.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"
#include "../../Game/Objects/VehicleHudCompTemplate.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

const float  kFar = 40.0f;                      // metres from which one is told of a vehicle
const double kEach = 0.2;                       // seconds from one look around to the next

using Access = world::object_detail::LayoutAccess;

struct State
{
    WeakPtr<world::IObject> of;
    double                  looked = -1.0;
    bool                    ready = false;
    Ride                    told;
} s;

Vec3 at(const Mat4& place, float x, float y, float z)
{
    const float* const m = place.m;
    return Vec3{ x * m[0] + y * m[4] + z * m[8] + m[12], x * m[1] + y * m[5] + z * m[9] + m[13], x * m[2] + y * m[6] + z * m[10] + m[14] };
}

const float* boxOf(world::IObject& root)        // the least and the greatest of its three measures, or null
{
    void* const        geometry = Access::geometry(&root);
    const float* const box = geometry ? world::geometry_part::getLocalBounds(geometry) : nullptr;
    return box && box[3] > box[0] && box[4] > box[1] && box[5] > box[2] ? box : nullptr;
}

world::IPlayerControlObject* wheelOf(world::IObject& root)
{
    return static_cast<world::IPlayerControlObject*>(root.queryInterface(world::IID_IPlayerControlObject));
}

int freeSeats(world::IPlayerControlObject& wheel)
{
    int out = 0;
    if (const auto* const seats = wheel.getPcos())
        for (const auto& one : *seats)
            out += one.second && !one.second->isOccupied() ? 1 : 0;
    return out;
}

// His own side has it or nobody, it is whole, and somebody can still get in.
bool open(world::IObject& root, int team)
{
    world::IPlayerControlObject* const wheel = wheelOf(root);
    if (!wheel || (wheel->getTeam() != 0 && wheel->getTeam() != team) || !freeSeats(*wheel))
        return false;
    world::IArmorGLComp* const armour = static_cast<world::IArmorGLComp*>(Access::armorComponent(&root));
    return !armour || !armour->isDestroyed();
}

// The nearest one through which he looks, with nothing before it.
world::IObject* before(world::IObject& man, int team)
{
    const viewnow::Sight& sight = viewnow::sight();
    if (!sight.known || !world::objectManager)
        return nullptr;
    const float* const m = sight.camera.m;
    const Vec3         eye = { m[12], m[13], m[14] };
    std::vector<world::IObject*>& scratch = world::objectManager->getObjectTempVector();
    world::ObjectFlagPredicator   wants(0x200);     // as BFfindEntryPoint asks
    std::vector<world::IObject*>  roots;
    const auto                    add = [&] {
        for (world::IObject* const one : scratch)
        {
            world::IEntryPointObject* const entry = one ? static_cast<world::IEntryPointObject*>(one->queryInterface(world::IID_IEntryPointObject)) : nullptr;
            world::IObject* const           root = entry && one->getTemplate() && one->getTemplate()->getClassID() == world::CID_EntryPointTemplate ? world::getRootParent(one) : nullptr;
            if (root && root != &man && std::find(roots.begin(), roots.end(), root) == roots.end())
                roots.push_back(root);
        }
        scratch.clear();
    };
    scratch.clear();
    world::objectManager->getObjectsFromGrid(man.getAbsolutePosition(), kFar, scratch, &wants);
    add();
    world::objectManager->getNoCollisionObjectsFromGrid(man.getAbsolutePosition(), kFar, scratch, &wants);
    add();
    world::IObject* out = nullptr;
    float           least = kFar;
    for (world::IObject* const root : roots)
    {
        const float* const box = boxOf(*root);
        if (!box || !open(*root, team))
            continue;
        const Vec3  middle = at(root->getAbsoluteTransformation(), 0.5f * (box[0] + box[3]), 0.5f * (box[1] + box[4]), 0.5f * (box[2] + box[5]));
        const Vec3  way = { middle.x - eye.x, middle.y - eye.y, middle.z - eye.z };
        const float along = way.x * m[8] + way.y * m[9] + way.z * m[10], far = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
        const float beside = std::sqrt((std::max)(0.0f, far * far - along * along));
        const float round = 0.5f * std::sqrt((box[3] - box[0]) * (box[3] - box[0]) + (box[4] - box[1]) * (box[4] - box[1]) + (box[5] - box[2]) * (box[5] - box[2]));
        if (along <= 0.0f || far >= least || beside > 0.8f * round || world::checkIfRayHitAnyObject(eye, middle, root, true))
            continue;
        least = far;
        out = root;
    }
    return out;
}

std::string nameOf(const world::IObject& root)
{
    world::IObjectTemplate* const made = const_cast<world::IObjectTemplate*>(root.getTemplate());
    auto* const                   hud = made ? static_cast<world::VehicleHudCompTemplate*>(made->queryComponent(world::IID_IVehicleHudCompTemplate)) : nullptr;
    return hud ? hud->getHudName() : std::string();
}

} // anonymous namespace

const Ride& rideOf(world::IPlayer* onFoot, double now)
{
    world::IObject* const man = onFoot ? onFoot->getVehicle() : nullptr;
    if (!man)
    {
        forgetRide();
        return s.told;
    }
    if (s.looked < 0.0 || now < s.looked || now - s.looked >= kEach)
    {
        s.looked = now;
        // What the key would take him into, else what he looks at. His own voice for this asks with the same numbers (PlayerVOHelp.cpp, 67).
        world::IPlayerControlObject* const seat = world::BFfindEntryPoint(man->getAbsolutePosition(), 3.0f, onFoot->getTeam(), onFoot, true, true, true);
        world::IObject* const              near = seat ? world::getRootParent(static_cast<world::IObject*>(seat->queryInterface(world::IID_IObject))) : nullptr;
        world::IObject* const              root = near && near != man && open(*near, onFoot->getTeam()) ? near : before(*man, onFoot->getTeam());
        s.ready = root && root == near;
        if (root != s.of.get())
        {
            s.of = root ? root->getWeakPtr() : WeakPtr<world::IObject>();
            s.told.name = root ? nameOf(*root) : std::string();
        }
    }
    world::IObject* const              root = s.of.get();
    world::IPlayerControlObject* const wheel = root ? wheelOf(*root) : nullptr;
    s.told.there = wheel != nullptr;
    s.told.ready = wheel && s.ready;
    s.told.free = wheel ? freeSeats(*wheel) : 0;
    s.told.distance = 0.0f;
    if (wheel)
    {
        const Vec3 &a = root->getAbsolutePosition(), &b = man->getAbsolutePosition();
        s.told.distance = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
    }
    return s.told;
}

bool rideCorners(Vec3 (&out)[8])
{
    world::IObject* const root = s.told.there ? s.of.get() : nullptr;
    const float* const    box = root ? boxOf(*root) : nullptr;
    for (int i = 0; box && i < 8; ++i)
        out[i] = at(root->getAbsoluteTransformation(), box[i & 1 ? 3 : 0], box[i & 2 ? 4 : 1], box[i & 4 ? 5 : 2]);
    return box != nullptr;
}

void forgetRide() { s = State(); }

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
