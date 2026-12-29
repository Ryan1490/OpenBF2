
// Ambience zones ordered so the listener selects the smallest enclosing sphere.
// An explicitly selected trigger overrides the spatial search.


#ifndef SOUND_SOUNDENGINE_SOUNDTRIGGER_H
#define SOUND_SOUNDENGINE_SOUNDTRIGGER_H

#include "../../Math/Vec3.h"
#include "ZoneIndex.h"

#include <vector>

namespace dice {
namespace hfe {

class Sound;
class ISoundTemplate;

class SoundTriggerManager
{
public:
    SoundTriggerManager();
    ~SoundTriggerManager();

    void   addTrigger(ISoundTemplate* t);           // a 2D, dry Sound of the template
    void   setTrigger(Sound* s);                    // the client's explicit choice
    // BF2Audio.dll 0x1001B070.
    Sound* getTrigger() const { return m_current; }
    int    numTriggers() const { return (int) m_triggers.size(); }
    void   removeTrigger(ISoundTemplate* t);
    void   removeAll();
    void   sort();                                  // by min distance, largest first
    void   update(const Vec3* listenerPosition);    // drive the ambient player

    /* +0x00 */ // the vector's allocator word
    /* +0x04 */ std::vector<Sound*> m_triggers;
    /* +0x10 */ Sound* m_current;
    /* +0x14 */ bool   m_changed;                   // an explicit trigger was cleared: next fade is forced

    // [CHOSEN, not recovered] #16. Only this DLL owns the manager. An edit
    // invalidates the static tree until sort(), never rebuild it inside update().
    void invalidateZones() { m_sorted = false; m_zones.invalidate(); m_selected = -2; }
    void prepareZones();
private:
    acoustics::Zone zone(int rank) const;
    Sound* selectZone(const Vec3& p);
    acoustics::ZoneIndex m_zones;
    bool m_sorted = false;
    int m_selected = -2;
    Vec3 m_lastPosition = {};
};

} // namespace hfe
} // namespace dice

#endif // SOUND_SOUNDENGINE_SOUNDTRIGGER_H
