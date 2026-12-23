// [CHOSEN, not recovered] See WeaponShow.h.
#include "WeaponShow.h"

#if !DEDICATED

#include "../Objects/GeometryPartAccess.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Core/WeakPtr.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace kits {
namespace weaponshow {

namespace {

const float kField = 0.82f;                     // how high the view is in which a soldier sees his weapon, radians

struct State
{
    const world::IObjectTemplate* thing;        // what is wanted
    const world::IObjectTemplate* made;         // what `object` was made from
    WeakPtr<world::IObject>       object;
    Region                        region;
    Turned                        turned;
    float                         aspect;
} s;

void drop()
{
    world::IObject* const object = s.object.get();
    s.object = WeakPtr<world::IObject>();
    s.made = 0;
    if (object)
        object->forceDestroy();
}

// As a soldier shows what he has in his hands (hackSetFov), with the mesh for his own eyes; and how much room all of it takes. False: a mesh is
// not there yet.
bool ready(world::IObject* object, const Mat4& place, Bounds& bounds)
{
    typedef world::object_detail::LayoutAccess L;
    bool there = true;
    if (void* const geometry = L::geometry(object))
    {
        world::geometry_part::setFov(geometry, kField);
        world::geometry_part::setFirstPerson(geometry, 1u);
        world::geometry_part::setSubgeom(geometry, 0);
        world::geometry_part::setLod(geometry, 0);
        const float* const box = world::geometry_part::getLocalBounds(geometry);
        there = box[3] > box[0];
        for (int i = 0; there && i < 3; ++i)
        {
            bounds.least[i] = (std::min)(bounds.least[i], place.m[12 + i] + box[i]);
            bounds.most[i] = (std::max)(bounds.most[i], place.m[12 + i] + box[3 + i]);
        }
    }
    for (world::IObject* child = object->getChild(); child; child = L::sibling(child))
    {
        Mat4 stands = child->getRelativeTransformation();
        for (int i = 0; i < 3; ++i)
            stands.m[12 + i] += place.m[12 + i];
        there = ready(child, stands, bounds) && there;
    }
    return there;
}

} // anonymous namespace

void show(const world::IObjectTemplate* thing, const Region& region, const Turned& turned, float aspect)
{
    s.thing = thing;
    s.region = region;
    s.turned = turned;
    s.aspect = aspect;
    if (!thing && s.made)
        drop();
}

void gone()
{
    s.thing = 0;
    drop();
}

void stand(const Mat4& camera)
{
    if (s.made != s.thing)
    {
        drop();
        s.made = s.thing;                       // tried: not again with every picture
        if (world::IObject* const object = s.thing ? s.thing->createObject() : 0)
        {
            object->setAbsoluteTransformation(camera);
            object->init();
            // It is seen and moved; it does not act, and nothing runs into it.
            const unsigned int visualUpdates = 1u << 12;
            object->updateFlags(world::IObject::OFIsVisible | world::IObject::OFHasMobilePhysics,
                                world::IObject::OFHasUpdates | visualUpdates | world::IObject::OFHasFrameUpdates | world::IObject::OFHasCollision);
            s.object = object->getWeakPtr();
            if (std::getenv("OPENBF2_MENU_TRACE"))
                std::fprintf(stderr, "WeaponShow: %s\n", s.thing->getName().c_str());
        }
    }
    world::IObject* const object = s.object.get();
    if (!object)
        return;
    Bounds bounds = { { 9.0f, 9.0f, 9.0f }, { -9.0f, -9.0f, -9.0f } };
    if (!ready(object, Mat4::getIdentity(), bounds) || bounds.most[0] < bounds.least[0])
        return;
    float rows[12];
    standing(bounds, s.region, s.turned, std::tan(0.5f * kField), s.aspect, rows);
    Mat4 place = camera;
    const float* const c = camera.m;
    for (int row = 0; row < 4; ++row)
        for (int k = 0; k < 3; ++k)
            place.m[4 * row + k] = rows[3 * row] * c[k] + rows[3 * row + 1] * c[4 + k] + rows[3 * row + 2] * c[8 + k] + (row == 3 ? c[12 + k] : 0.0f);
    object->setAbsoluteTransformation(place);
}

} // namespace weaponshow
} // namespace kits
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
