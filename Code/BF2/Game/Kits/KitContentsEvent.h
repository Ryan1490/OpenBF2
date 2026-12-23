// [CHOSEN, not recovered] docs/kits.md. What is in a kit when it is not what the mod says. Between the event that makes the kit and
// the one that gives it to a soldier, or after the first alone for a kit that lies on the ground. No such event exists in the
// retail game, whose numbers end at 69; the type has seven bits either way. Only clients that have answered get it.
#ifndef GAME_KITS_KITCONTENTSEVENT_H
#define GAME_KITS_KITCONTENTSEVENT_H

#include "../Common/GameEvent.h"
#include "KitContents.h"

#include <vector>

namespace dice {
namespace hfe {

const unsigned int GEKitContents = 100;

class KitContentsEvent : public GameEvent
{
public:
    KitContentsEvent() : m_kit(0), m_shines(true) {}
    KitContentsEvent(unsigned short kit, const std::vector<kits::Thing>& things);
    virtual ~KitContentsEvent() {}

    virtual int  getType() const;
    virtual void executeClient();
    virtual bool deSerialize(io::BitStream* stream);
    virtual bool serialize(io::BitStream* stream);

private:
    struct Sent { int slot; unsigned int objectTemplate; std::vector<unsigned char> with; };      // of a weapon with accessories, that without

    unsigned short    m_kit;                    // its id on the network
    bool              m_shines;                 // KitContents.h
    std::vector<Sent> m_things;                 // none: as the mod has it
};

} // namespace hfe
} // namespace dice

#endif // GAME_KITS_KITCONTENTSEVENT_H
