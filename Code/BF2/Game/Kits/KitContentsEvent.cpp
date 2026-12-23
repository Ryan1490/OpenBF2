// [CHOSEN, not recovered] See KitContentsEvent.h.
#include "KitContentsEvent.h"

#include "KitEngine.h"
#include "WeaponVariants.h"
#include "../Objects/Game/Kit.h"
#include "../Objects/IObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../IO/BitStream.h"
#include "../../IO/Network/NetworkManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <algorithm>

namespace dice {
namespace hfe {

namespace io { extern NetworkManager* networkManager; }

KitContentsEvent::KitContentsEvent(unsigned short kit, const std::vector<kits::Thing>& things) : m_kit(kit), m_shines(kits::shines(io::networkManager->getObject(kit)))
{
    for (const kits::Thing& thing : things)
        if (thing.objectTemplate && m_things.size() < static_cast<std::size_t>(kits::kLastSlot))
        {
            const Sent one = { thing.slot, kits::baseOf(thing.objectTemplate)->getId(), kits::numbersOf(kits::accessoriesOn(thing.objectTemplate)) };
            m_things.push_back(one);
        }
}

int KitContentsEvent::getType() const { return static_cast<int>(GEKitContents); }

void KitContentsEvent::executeClient()
{
    world::IObject* const object = io::networkManager->getObject(m_kit);
    if (!object || object->getTemplate()->getClassID() != world::CID_KitTemplate)
        return;
    std::vector<kits::Thing> things;
    for (const Sent& one : m_things)
    {
        const world::IObjectTemplate* const found = world::objectTemplateManager->getTemplate(one.objectTemplate);
        if (!found || !const_cast<world::IObjectTemplate*>(found)->queryInterface(world::IID_IItemTemplate))
            continue;                           // another version of the mod: what the kit has there stays
        // One that this computer cannot make is seen without its accessories.
        const world::IObjectTemplate* const equipped = one.with.empty() || !kits::accessories() ? 0 : kits::variantOf(found->getName(), kits::namesOf(one.with));
        const kits::Thing thing = { one.slot, equipped ? equipped : found };
        things.push_back(thing);
    }
    // Only his lamp may have changed: then he keeps in his hands what he has.
    const std::vector<kits::Thing>& now = kits::contentsOf(object);
    if (now.size() != things.size() || !std::equal(now.begin(), now.end(), things.begin(), [](const kits::Thing& a, const kits::Thing& b) {
            return a.slot == b.slot && a.objectTemplate == b.objectTemplate; }))
        kits::dress(*static_cast<world::Kit*>(object), things);
    kits::setShines(object, m_shines);
}

bool KitContentsEvent::deSerialize(io::BitStream* stream)
{
    int kit = 0, count = 0, shines = 0;
    stream->readBits(&kit, 16);
    stream->readBits(&shines, 1);
    stream->readBits(&count, 4);
    m_kit = static_cast<unsigned short>(kit);
    m_shines = shines != 0;
    m_things.clear();
    bool taken[16] = {};
    for (int i = 0; i < count && i < kits::kLastSlot && !stream->hasError(); ++i)
    {
        Sent one = { 0, 0, std::vector<unsigned char>() };
        int with = 0;
        stream->readBits(&one.slot, 4);
        stream->readBits(&one.objectTemplate, 32);
        stream->readBits(&with, 4);
        for (int j = 0; j < with && !stream->hasError(); ++j)
        {
            int number = 0;
            stream->readBits(&number, 8);
            one.with.push_back(static_cast<unsigned char>(number));
        }
        if (one.slot < kits::kFirstSlot || one.slot > kits::kLastSlot || taken[one.slot])
            continue;
        taken[one.slot] = true;
        m_things.push_back(one);
    }
    if (!stream->hasError())
        return true;
    stream->clearError();
    return false;
}

bool KitContentsEvent::serialize(io::BitStream* stream)
{
    int type = getType(), kit = m_kit, shines = m_shines ? 1 : 0, count = static_cast<int>(m_things.size());
    stream->writeBits(&type, gameEventTypeIdBitCount());
    stream->writeBits(&kit, 16);
    stream->writeBits(&shines, 1);
    stream->writeBits(&count, 4);
    for (Sent& one : m_things)
    {
        int with = static_cast<int>((std::min)(one.with.size(), kits::kMostOnOne));
        stream->writeBits(&one.slot, 4);
        stream->writeBits(&one.objectTemplate, 32);
        stream->writeBits(&with, 4);
        for (int j = 0; j < with; ++j)
        {
            int number = one.with[j];
            stream->writeBits(&number, 8);
        }
    }
    if (!stream->hasError())
        return true;
    stream->clearError();
    return false;
}

} // namespace hfe
} // namespace dice
