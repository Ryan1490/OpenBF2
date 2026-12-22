// [CHOSEN, not recovered] See KitContentsEvent.h.
#include "KitContentsEvent.h"

#include "KitLists.h"
#include "../Objects/Game/Kit.h"
#include "../Objects/IObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../IO/BitStream.h"
#include "../../IO/Network/NetworkManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

namespace dice {
namespace hfe {

namespace io { extern NetworkManager* networkManager; }

KitContentsEvent::KitContentsEvent(unsigned short kit, const std::vector<kits::Thing>& things) : m_kit(kit)
{
    for (const kits::Thing& thing : things)
        if (thing.objectTemplate && m_things.size() < static_cast<std::size_t>(kits::kLastSlot))
        {
            const Sent one = { thing.slot, thing.objectTemplate->getId() };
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
        const kits::Thing thing = { one.slot, found };
        things.push_back(thing);
    }
    kits::dress(*static_cast<world::Kit*>(object), things);
}

bool KitContentsEvent::deSerialize(io::BitStream* stream)
{
    int kit = 0, count = 0;
    stream->readBits(&kit, 16);
    stream->readBits(&count, 4);
    m_kit = static_cast<unsigned short>(kit);
    m_things.clear();
    bool taken[16] = {};
    for (int i = 0; i < count && i < kits::kLastSlot && !stream->hasError(); ++i)
    {
        Sent one = { 0, 0 };
        stream->readBits(&one.slot, 4);
        stream->readBits(&one.objectTemplate, 32);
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
    int type = getType(), kit = m_kit, count = static_cast<int>(m_things.size());
    stream->writeBits(&type, gameEventTypeIdBitCount());
    stream->writeBits(&kit, 16);
    stream->writeBits(&count, 4);
    for (Sent& one : m_things)
    {
        stream->writeBits(&one.slot, 4);
        stream->writeBits(&one.objectTemplate, 32);
    }
    if (!stream->hasError())
        return true;
    stream->clearError();
    return false;
}

} // namespace hfe
} // namespace dice
