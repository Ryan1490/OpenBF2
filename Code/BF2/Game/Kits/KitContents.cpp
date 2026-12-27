// [CHOSEN, not recovered] See KitContents.h.
#include "KitContents.h"

#include "../Objects/Game/Kit.h"
#include "../Objects/IItemObject.h"
#include "../Objects/IKitPart.h"
#include "../Objects/IObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../Math/Mat4.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectUtil.h"

#include <unordered_map>
#include <unordered_set>

namespace dice {
namespace hfe {
namespace kits {

namespace {

struct Contents
{
    std::vector<Thing>           things;
    std::vector<world::IObject*> parts;         // one for each; null: not made yet, or it could not be
};

// Beside the kits, which are as large as they were in retail. Few of them are dressed at a time.
std::unordered_map<const world::IObject*, Contents> s_dressed;
std::unordered_map<const world::IObject*, int>      s_moved;
std::unordered_set<const world::IObject*>           s_dark;

world::IItemObject* itemOf(world::IObject* object)
{
    return object ? static_cast<world::IItemObject*>(object->queryInterface(world::IID_IItemObject)) : 0;
}

// Whatever the game makes along with a kit has the kit's number in the cache of objects (ObjectCache::markObjectAsCreatedInCache). An effect without one is thrown away
// once it has lasted as long as it lasts when it plays (EffectBundle::handleUpdate): two seconds after the spawn a weapon had no fire at its muzzle, was not heard from
// far away, and its owner lay down without a sound.
void setNumber(world::IObject* object, unsigned int from, unsigned int to)
{
    if (object->getObjectCacheID() != from)
        return;
    object->setObjectCacheID(to);
    for (world::IObject* child = object->getChild(); child; child = child->getSibling())
        setNumber(child, from, to);
}

// Like the children that Bundle::init and Kit::init make.
world::IObject* make(world::Kit& kit, const Thing& thing)
{
    world::IObject* const part = thing.objectTemplate ? thing.objectTemplate->createObject() : 0;
    if (!part)
        return 0;
    part->setChildId(0);
    kit.addChild(part);
    part->setRelativeTransformation(Mat4::getIdentity());
    part->init();
    world::IItemObject* const item = itemOf(part);
    if (!item || !part->queryInterface(world::IID_IKitPart))
    {
        kit.removeChild(part);
        world::objectManager->destroyObject(part);
        return 0;
    }
    part->updateFlags(1, 256);
    world::updateFlagsRecursive(part, 0, 0x100u);
    if (item->getItemIndex() != thing.slot)
        s_moved[part] = thing.slot;
    setNumber(part, 0, kit.getObjectCacheID());
    return part;
}

void drop(Contents& contents)
{
    for (world::IObject* const part : contents.parts)
    {
        if (!part)
            continue;
        s_moved.erase(part);
        if (world::IObject* const parent = part->getParent())
            parent->removeChild(part);
        setNumber(part, part->getObjectCacheID(), 0);   // it goes for good, and not into the cache
        world::objectManager->destroyObject(part);
    }
    contents.parts.clear();
}

} // anonymous namespace

void dress(world::Kit& kit, const std::vector<Thing>& things)
{
    // While somebody carries it, its things hang on him: Kit::updateUnlockStatus finds them there and ends the process, as shipped. The kit stays
    // as it is then. A client gets here when what it knew of a kit is not what the server says of it now, as after another set of rules.
    if (kit.getParent())
        return;
    undress(kit);
    if (!things.empty())
    {
        Contents& contents = s_dressed[&kit];
        contents.things = things;
        contents.parts.assign(things.size(), static_cast<world::IObject*>(0));
    }
    kit.updateUnlockStatus();
}

const std::vector<Thing>& contentsOf(const world::IObject* kit)
{
    static const std::vector<Thing> none;
    const auto found = s_dressed.find(kit);
    return found == s_dressed.end() ? none : found->second.things;
}

bool shines(const world::IObject* kit) { return s_dark.count(kit) == 0; }

void setShines(const world::IObject* kit, bool on)
{
    if (on)
        s_dark.erase(kit);
    else if (kit)
        s_dark.insert(kit);
}

void placed(world::Kit& kit, world::IObject* recycleBin)
{
    const auto found = s_dressed.find(&kit);
    if (found == s_dressed.end() || !recycleBin)
        return;
    Contents& contents = found->second;
    for (std::size_t i = 0; i < contents.things.size(); ++i)
    {
        world::IObject*& part = contents.parts[i];
        if (part && part->getParent() != &kit)
        {
            if (part->getParent())
                part->getParent()->removeChild(part);
            kit.addChild(part);
        }
        else if (!part)
            part = make(kit, contents.things[i]);
        if (!part)
            continue;                           // what the mod has there stays
        for (world::IObject* child = kit.getChild(); child;)
        {
            world::IObject* const next = child->getSibling();
            world::IItemObject* const item = child == part || !child->queryInterface(world::IID_IKitPart) ? 0 : itemOf(child);
            if (item && item->getItemIndex() == contents.things[i].slot)
            {
                kit.removeChild(child);
                recycleBin->addChild(child);
            }
            child = next;
        }
    }
}

void undress(world::Kit& kit)
{
    s_dark.erase(&kit);
    const auto found = s_dressed.find(&kit);
    if (found == s_dressed.end())
        return;
    Contents contents;
    contents.parts.swap(found->second.parts);
    s_dressed.erase(found);
    drop(contents);
}

void forget(const world::Kit& kit)
{
    s_dark.erase(&kit);
    const auto found = s_dressed.find(&kit);
    if (found == s_dressed.end())
        return;
    for (const world::IObject* const part : found->second.parts)
        s_moved.erase(part);
    s_dressed.erase(found);
}

int slotOf(const world::IObject* thing, int own)
{
    if (s_moved.empty())
        return own;
    const auto found = s_moved.find(thing);
    return found == s_moved.end() ? own : found->second;
}

} // namespace kits
} // namespace hfe
} // namespace dice
