// BF2Audio sound triggers; excluded from host images.
#if defined(BF2_IMAGE_BF2AUDIO)
#include "SoundTrigger.h"
#include "Sound.h"
#include "BfSoundEngine.h"
#include "SoundMix.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {

namespace {
// Orders sounds by decreasing minimum distance.
struct GreaterMinDistance
{
    // BF2Audio.dll 0x1001AFE0; retail evaluates a's distance before b's.
    bool operator()(Sound* a, Sound* b) const
    {
        return b->getTemplateImpl()->getMinDistance() < a->getTemplateImpl()->getMinDistance();
    }
};
}

// BF2Audio.dll 0x1001B2B0.
SoundTriggerManager::SoundTriggerManager()
    : m_current(0), m_changed(false)
{
}

// BF2Audio.dll 0x1001B380.
SoundTriggerManager::~SoundTriggerManager()
{
    removeAll();
}

// The template is made 2D and dry before its Sound is created.
// BF2Audio.dll 0x1001B3B0.
void SoundTriggerManager::addTrigger(ISoundTemplate* t)
{
    if (t)
    {
        t->setIs3dSound(false);
        t->setReverbLevel(0.0f);
        Sound* s = static_cast<Sound*>(t->createSound());
        if (!s) return;
        m_triggers.push_back(s);
        ++s->getTemplateImpl()->m_zoneReferences;
        invalidateZones();
    }
}

// BF2Audio.dll 0x1001B030.
void SoundTriggerManager::setTrigger(Sound* s)
{
    if (s != m_current)
    {
        m_selected = -2;
        if (s)
            s->addRef();
        if (m_current)
        {
            m_current->release();
            m_current = 0;
            m_changed = true;
        }
        if (s)
            m_current = s;
    }
}

// the first trigger made from `t`.
// BF2Audio.dll 0x1001B2D0.
void SoundTriggerManager::removeTrigger(ISoundTemplate* t)
{
    for (std::vector<Sound*>::iterator it = m_triggers.begin(); it != m_triggers.end(); ++it)
    {
        if ((*it)->getTemplate() == t)
        {
            invalidateZones();
            --(*it)->getTemplateImpl()->m_zoneReferences;
            (*it)->release();
            m_triggers.erase(it);
            return;
        }
    }
}

// BF2Audio.dll 0x1001B330.
void SoundTriggerManager::removeAll()
{
    invalidateZones();
    m_changed = false;
    for (unsigned int i = 0; i < m_triggers.size(); ++i)
    {
        --m_triggers[i]->getTemplateImpl()->m_zoneReferences;
        m_triggers[i]->release();
    }
    std::vector<Sound*>().swap(m_triggers);
    if (m_current)
    {
        m_current->release();
        m_current = 0;
    }
}

// BF2Audio.dll 0x1001B3F0.
void SoundTriggerManager::sort()
{
    invalidateZones();
    std::sort(m_triggers.begin(), m_triggers.end(), GreaterMinDistance());
    if (soundmix::enabled(soundmix::StableZones) && !g_soundEngineInstance->getInteractiveMode())
        m_zones.build(numTriggers(), [this](int i) { return zone(i); });
}

// [CHOSEN, not recovered] #16. The index stores ranks, never sound pointers.
acoustics::Zone SoundTriggerManager::zone(int rank) const
{
    SoundTemplate* t = m_triggers[rank]->getTemplateImpl();
    const Vec3& p = t->getPosition();
    return acoustics::Zone{{p.x,p.y,p.z}, t->getMinDistance(), t->getRadius(), rank};
}

Sound* SoundTriggerManager::selectZone(const Vec3& p)
{
    int rank = -1;
    if (m_zones.ready())
        rank = m_zones.find(p.x,p.y,p.z);
    else
    {
        for (int i = numTriggers()-1; i >= 0; --i)
            if (zone(i).contains(p.x,p.y,p.z)) { rank=i; break; }
    }
    const float x=p.x-m_lastPosition.x, y=p.y-m_lastPosition.y, z=p.z-m_lastPosition.z;
    if (rank != m_selected && rank >= 0 && x*x+y*y+z*z <= 36.0f)
    {
        const bool valid = m_selected >= 0 && zone(m_selected).contains(p.x,p.y,p.z);
        if (acoustics::keepPrevious(m_selected, rank, valid, zone(rank).insideMargin(p.x,p.y,p.z)))
            rank = m_selected;
    }
    m_lastPosition = p;
    m_selected = rank;
    return rank >= 0 ? m_triggers[rank] : nullptr;
}

// With no explicit trigger, scan from the smallest zone up: the listener is
// inside a zone when it is within the template's min distance of its position and, if the
// template has a radius, within that radius vertically. While the engine is interactive the scan
// also bubbles a zone up past a smaller neighbour so the order survives template edits. The
// result - the explicit trigger, the zone, or null - goes to the ambient player with the normal
// fade, or the forced fade right after an explicit trigger was cleared.
// BF2Audio.dll 0x1001B0A0; this body caches template getters that retail repeats.
void SoundTriggerManager::update(const Vec3* listenerPosition)
{
    Sound* found = m_current;
    const bool interactive = g_soundEngineInstance->getInteractiveMode();
    if (interactive && m_zones.ready()) invalidateZones();
    const bool stable = !interactive && soundmix::enabled(soundmix::StableZones);
    if (!stable || !listenerPosition || m_current) m_selected = -2;
    if (listenerPosition && !m_current && stable)
        found = selectZone(*listenerPosition);
    else if (listenerPosition && !m_current)
    {
        int i = (int) m_triggers.size() - 1;
        while (i >= 0)
        {
            Sound* s = m_triggers[i];
            SoundTemplate* t = s->getTemplateImpl();
            const Vec3& p = t->getPosition();
            const float dx = listenerPosition->x - p.x;
            const float dy = listenerPosition->y - p.y;
            const float dz = listenerPosition->z - p.z;
            const float r  = t->getMinDistance();
            if (r * r > dz * dz + dy * dy + dx * dx)
            {
                if (0.0f == t->getRadius())
                {
                    found = s;
                    break;
                }
                const float vertical = std::fabs(t->getPosition().y - listenerPosition->y);
                if (t->getRadius() >= vertical)
                {
                    found = s;
                    break;
                }
            }
            if (g_soundEngineInstance->getInteractiveMode() && i > 0)
            {
                const float below = m_triggers[i - 1]->getTemplateImpl()->getMinDistance();
                if (m_triggers[i]->getTemplateImpl()->getMinDistance() > below)
                {
                    Sound* tmp = m_triggers[i];
                    m_triggers[i] = m_triggers[i - 1];
                    m_triggers[i - 1] = tmp;
                }
            }
            --i;
        }
    }
    float fade;
    if (found == m_current || m_changed)
    {
        fade = g_soundProperties->get(SoundProperties::AmbientForcedFadeTime);
        m_changed = false;
    }
    else
    {
        fade = g_soundProperties->get(SoundProperties::AmbientFadeTime);
    }
    // [CHOSEN, not recovered] #16. The normal selection is authoritative.
    // Only the broadest unbounded-height zone can provide the background.
    AmbientPlayer& player=g_soundEngineInstance->m_ambient;
    if (stable && m_selected>=0 && listenerPosition && soundmix::enabled(soundmix::ZoneBlend) &&
        (numTriggers()<32 || m_zones.ready()) && g_soundEngineInstance->zoneHeadroom())
    {
        const Vec3& p=*listenerPosition;
        const auto primary=zone(m_selected), broad=zone(0);
        const bool bed=m_selected>0 && broad.height==0 && broad.radius>=256 &&
                       broad.radius>=2*primary.radius && broad.contains(p.x,p.y,p.z);
        const int lower=bed ? 1 : 0;
        int other=-1;
        if (m_zones.ready())
            other=m_zones.below(p.x,p.y,p.z,m_selected,lower);
        else
            for (int i=m_selected-1;i>=lower;--i)
                if (zone(i).contains(p.x,p.y,p.z)) { other=i; break; }
        player.blend(found,other>=0 ? m_triggers[other] : nullptr,bed ? m_triggers[0] : nullptr,
                     primary.weight(p.x,p.y,p.z),other>=0 ? zone(other).weight(p.x,p.y,p.z) : 0.0f,
                     bed ? broad.weight(p.x,p.y,p.z) : 0.0f,fade);
    }
    else if (player.layered()) player.dropLayers();
    g_soundEngineInstance->playAmbient(found, fade);
}

} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_BF2AUDIO
