// [CHOSEN, not recovered] See KitOnBody.h.
#include "KitOnBody.h"

#if !DEDICATED

#include "Kit.h"
#include "Soldier.h"
#include "../Base/SimpleObject.h"
#include "../GameLogicComp/IArmorGLComp.h"
#include "../GeometryPartAccess.h"
#include "../IObjectTemplate.h"
#include "../ObjectLayoutAccess.h"
#include "../../Functions/FunctionEngine.h"
#include "../../../Animation/BoneAnimation/Skeleton.h"
#include "../../../Core/Ids.h"
#include "../../../Core/WeakPtr.h"
#include "../../../Geom/GeometryInstanceData.h"
#include "../../../Math/Mat4.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace world {
namespace onbody {

namespace {

typedef object_detail::LayoutAccess L;

const char* const kName = "openbf2_worn_kit";

struct Worn
{
    IObject*         body;
    Kit*             kit;                   // 0: its time is over
    WeakPtr<IObject> shown;                 // of this computer alone: nothing runs into it, and it does nothing
    int              pictures;              // that it has gone with him for
};
std::vector<Worn> s_worn;                   // as many as there are bodies about

void tell(const char* what, const IObject* body)
{
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != 0;
    if (s_tells)
        std::fprintf(stderr, "Kits: the kit of a fallen %s %s\n", const_cast<IObject*>(body)->getTemplate()->getName().c_str(), what);
}

// The same picture that he carries: Kit::handlePickup has it from the name of the soldier.
IObject* pictureOf(Kit* kit, Soldier* body)
{
    void* const worn = L::geometry(kit);
    anim::Skeleton* const bones = body->skeletonOfBody();
    if (!worn || !bones || !objectTemplateManager)
        return 0;
    const IObjectTemplate* thing = objectTemplateManager->getTemplate(std::string(kName));
    if (!thing)
    {
        const ObjectTemplateManager::OfItsOwn numbers;
        IObjectTemplate* const fresh = objectTemplateManager->createTemplate("SimpleObject", kName);
        if (!fresh)
            return 0;
        fresh->setCullRadiusScale(4.0f);    // it goes with the body, not before it
        thing = fresh;
    }
    IObject* const one = thing->createObject();
    if (!one)
        return 0;
    const std::string& soldier = static_cast<IObject*>(body)->getTemplate()->getName();
    if (!setGeometry(one, soldier.substr(0, soldier.find('_') + 1) + "Kits"))
    {
        one->forceDestroy();
        return 0;
    }
    one->setAbsoluteTransformation(body->getAbsoluteTransformation());
    one->init();
    const unsigned int visualUpdates = 1u << 12;
    one->updateFlags(IObject::OFIsVisible | IObject::OFHasMobilePhysics, IObject::OFHasUpdates | visualUpdates | IObject::OFHasFrameUpdates | IObject::OFHasCollision);
    geometry_part::setSubgeom(L::geometry(one), geometry_part::getSubgeom(worn));
    geometry_part::setBoneTransforms(L::geometry(one), bones->m_transforms, static_cast<int>(bones->m_boneCount));
    return one;
}

void drop(Worn& one)
{
    if (IObject* const shown = one.shown.get())
    {
        if (L::geometry(shown))
            geometry_part::setBoneTransforms(L::geometry(shown), 0, 0);         // those of a body that may be gone in a moment
        shown->forceDestroy();
    }
    one.shown = WeakPtr<IObject>();
}

// The bag. It lies there and is picked up as ever, for whoever looks for one asks for another flag (findKitObject).
void draw(Kit* kit, bool drawn)
{
    static_cast<IObject*>(kit)->updateFlags(drawn ? IObject::OFIsVisible : 0u, drawn ? 0u : static_cast<unsigned int>(IObject::OFIsVisible));
}

// A body goes pale before it is away (ArmorGLComp), and so does what it wears.
void pale(IObject* shown, IObject* body)
{
    geom::GeometryInstanceData* const his = static_cast<geom::GeometryInstanceData*>(L::geometry(body));
    geom::GeometryInstanceData* const its = static_cast<geom::GeometryInstanceData*>(L::geometry(shown));
    if (!his || !its || its->m_float28 == his->m_float28)
        return;
    its->m_float28 = his->m_float28;
    its->setOpacity(its->m_float28 * its->m_float2C);
}

} // anonymous namespace

bool stays(Kit* kit, IObject* from)
{
    if (!functions::on(functions::KitsStaysOn) || !from || !L::geometry(kit) || from->getTemplate()->getClassID() != CID_SoldierTemplate)
        return false;
    Soldier* const body = static_cast<Soldier*>(from);
    IArmorGLComp* const armor = static_cast<IArmorGLComp*>(from->getArmorComponent());
    if (!body->hasFallen() && !(armor && armor->getHitPoints() <= 0.0f))         // he has only put it down for another one
        return false;
    gone(from);
    taken(kit);
    Worn one;
    one.body = from;
    one.kit = kit;
    IObject* const shown = pictureOf(kit, body);
    if (!shown)
        return false;
    one.shown = shown->getWeakPtr();
    one.pictures = 0;
    s_worn.push_back(one);
    draw(kit, false);
    tell("stays on him", from);
    return true;
}

void taken(Kit* kit)
{
    for (std::size_t i = s_worn.size(); i-- > 0;)
        if (s_worn[i].kit == kit)
        {
            tell("is taken off him", s_worn[i].body);
            drop(s_worn[i]);
            draw(kit, true);
            s_worn.erase(s_worn.begin() + i);
        }
}

void expired(Kit* kit)
{
    for (std::size_t i = 0; i < s_worn.size(); ++i)
        if (s_worn[i].kit == kit)
        {
            s_worn[i].kit = 0;
            draw(kit, true);
        }
}

void gone(IObject* body)
{
    for (std::size_t i = s_worn.size(); i-- > 0;)
        if (s_worn[i].body == body)
        {
            tell(((s_worn[i].kit ? "lies there: the body is away, after " : "goes with the body, after ") + std::to_string(s_worn[i].pictures) + " pictures").c_str(), body);
            drop(s_worn[i]);
            if (s_worn[i].kit)
            {
                draw(s_worn[i].kit, true);
                s_worn[i].kit->showOnGround();
            }
            s_worn.erase(s_worn.begin() + i);
        }
}

void follow(Soldier* body)
{
    for (std::size_t i = 0; i < s_worn.size(); ++i)
        if (s_worn[i].body == static_cast<IObject*>(body))
        {
            ++s_worn[i].pictures;
            if (IObject* const shown = s_worn[i].shown.get())
            {
                const unsigned int seen = static_cast<IObject*>(body)->getFlags() & static_cast<unsigned int>(IObject::OFIsVisible);
                shown->updateFlags(seen, seen ^ static_cast<unsigned int>(IObject::OFIsVisible));       // not of one who sits dead in a wreck
                shown->setAbsoluteTransformation(body->getAbsoluteTransformation());
                pale(shown, body);
            }
        }
}

} // namespace onbody
} // namespace world
} // namespace hfe
} // namespace dice

#endif
