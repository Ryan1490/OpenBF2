// [CHOSEN, not recovered] docs/bot-brain.md, "What they hear".
//
// The original keeps a list of what a bot hears (BotSenses::event_heardObject: engines, steps, shots within the radius that the mod gives
// each of them) and does next to nothing with it. Here it becomes what it is for a player: something is over there, about that far.

#include "EarBrain.h"

#include <map>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "SoldierBrain.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SensedObject.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

std::map<unsigned int, std::vector<Clue>> books;                    // by bot
struct Look { Attention mind; unsigned int key = 0; };
std::map<unsigned int, Look> looks;                                 // the one he looks to now, 0: none
const std::vector<Clue> s_none;
const std::size_t kMost = 6;
const unsigned int kEcho = 0xE0000000u;                             // keys of what a radar tells

IAIGameEffector* effector() { return static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector); }

// What it can be heard by just now, and from how far on a quiet day. As BotSenses::hear: whoever goes bent or lies makes no steps.
Noise noiseOf(Information* info, double time, float& carries)
{
    const bool soldier = info->isOfType(ITSoldier);
    IPIMobile* const mobile = info->getMobile();
    carries = mobile && !(soldier && info->getSoldierPose() != SPStanding) ? mobile->getSoundSphereRadius() : 0.0f;
    IPIArmament* const arms = info->getArmament();
    WeaponInfo* const gun = arms ? arms->getLastFiredWeapon() : 0;
    if (gun && time - gun->getTimeOfFiring() < 1.5 && gun->getSoundSphereRadius() > carries)
    {
        carries = gun->getSoundSphereRadius();
        return NoiseShot;
    }
    return soldier ? NoiseSteps : NoiseEngine;
}

Clue& entryOf(std::vector<Clue>& book, unsigned int key, double time)
{
    std::size_t oldest = 0;
    for (std::size_t i = 0; i < book.size(); ++i)
    {
        if (book[i].key == key)
            return book[i];
        if (book[i].heard.last < book[oldest].heard.last)
            oldest = i;
    }
    if (book.size() >= kMost)
        book.erase(book.begin() + oldest);
    book.push_back(Clue());
    book.back().key = key;
    book.back().heard.since = time;
    return book.back();
}

struct Quiet
{
    double before;
    bool operator()(const Clue& clue) const { return clue.heard.last < before; }
};

} // namespace

float earshotOf(Bot* bot, bool shotAt)
{
    Information* const own = selfOf(bot);
    Ears ears;
    if (!own)
        return 1.0f;
    ears.cover = effector() ? effector()->noiseCover(own->getPosition()) : 0.0f;
    ears.fires = !shotAt && now() - static_cast<BotMain*>(bot)->getTimeOfLastFire() < 1.0;
    ears.aboard = !own->isOfType(ITSoldier);
    ears.rings = isBlind(bot);
    IPIMobile* const legs = own->getMobile();
    ears.pace = legs && !shotAt && !ears.aboard && legs->getMaxSpeed() > 0.0f ? legs->getSpeedMagnitude() / legs->getMaxSpeed() : 0.0f;
    ears.perception = difficultyOf(bot->getSide()).perception;
    return earshot(ears);
}

void listen(BotMain* bot, Information* own)
{
    const Tuning& t = tuning();
    const unsigned int id = bot->getBotId();
    std::vector<Clue>& book = books[id];
    if (!(t.Hear_active > 0.0f))
    {
        book.clear();
        return;
    }
    const double time = now();
    const Vec3 at = standsAt(own);
    const Quiet quiet = {time - t.Hear_keeps};
    book.erase(std::remove_if(book.begin(), book.end(), quiet), book.end());
    const float share = earshotOf(bot) * t.Hear_reach;
    const bool looksUp = own->getArmament() && own->getArmament()->isAntiAircraft() == 1;
    const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
    for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
    {
        const SensedObject* const object = it->second;
        if (!object || !(object->m_flags & SensedObject::SENSE_HEARD) || time - object->m_lastPositionTime > 0.7
            || ((object->m_flags & SensedObject::SENSE_SEEN) && time - object->m_lastSeenTime < 1.5))
            continue;
        Information* const info = informationManager->getInformation(object->m_handle);
        if (!info || info->getSide() == 0 || info->getSide() == bot->getSide() || isGone(info) || (info->isOfType(ITAir) && !looksUp)
            || (!info->isOfType(ITSoldier) && !(info->getUnit() && info->getUnit()->isOccupied())))
            continue;
        float carries = 0.0f;
        const Noise what = noiseOf(info, time, carries);
        Vec3 place = object->m_lastPosition;
        place.y -= info->isOfType(ITSoldier) ? kOrigin : 0.0f;
        const float x = place.x - at.x, y = place.y - at.y, z = place.z - at.z, away = std::sqrt(x * x + y * y + z * z);
        carries *= share;
        if (!(away < carries))
            continue;
        const std::size_t before = book.size();
        Clue& clue = entryOf(book, object->m_handle, time);
        const bool fresh = book.size() != before || clue.heard.last <= 0.0 || time - clue.heard.last > 6.0 || clue.heard.what != what;
        if (fresh)
            clue.heard.since = time;
        clue.heard.what = what;
        clue.heard.last = time;
        clue.off = offBy(away, carries);
        clue.place = believed(at, place, clue.off, id, object->m_handle, static_cast<unsigned int>(time / 2.5 + chance(id, object->m_handle, 45)));
        clue.heard.away = flat(at, clue.place);
        clue.heavy = !info->isOfType(ITSoldier) && !info->isOfType(ITAir) && info->getPhysical() && info->getPhysical()->getStrengthType() == 2;
        earStats(bot->getSide()).heard += fresh ? 1 : 0;
        if (fresh && t.Log_every > 0.0f)
            say(LogBot, "bot %u: hears %s, some %.0f m away (%.0f m, it carries %.0f m to him now), %.0f m beside where it is", id, noiseName(what),
                clue.heard.away, away, carries, flat(clue.place, place));
    }
    // What a radar shows him or his side. Those it no longer shows are gone at once.
    std::vector<IAIGameEffector::Echo> echoes;
    if (t.Hear_radar > 0.0f && effector() && bot->getPlayer())
        effector()->echoesFor(bot->getPlayer(), echoes);
    for (std::size_t i = book.size(); i-- > 0;)
    {
        bool shown = (book[i].key & kEcho) != kEcho;
        for (std::size_t k = 0; k < echoes.size() && !shown; ++k)
            shown = book[i].key == (kEcho | echoes[k].key);
        if (!shown)
            book.erase(book.begin() + i);
    }
    for (std::size_t k = 0; k < echoes.size(); ++k)
    {
        const float away = flat(at, echoes[k].place);
        if (away > t.Danger_range)
            continue;
        Clue& clue = entryOf(book, kEcho | echoes[k].key, time);
        clue.heard.what = NoiseRadar;
        clue.heard.last = time;
        clue.heard.away = away;
        clue.place = echoes[k].place;
        clue.off = 5.0f;
    }
    std::vector<Heard> noises;
    std::vector<unsigned int> keys;
    for (std::size_t i = 0; i < book.size(); ++i)
    {
        noises.push_back(book[i].heard);
        keys.push_back(book[i].key);
    }
    Look& look = looks[id];
    const int which = attends(noises, keys, time, t.Hear_near, id, look.mind);
    look.key = which < 0 ? 0 : keys[which];
}

const std::vector<Clue>& cluesOf(Bot* bot)
{
    const std::map<unsigned int, std::vector<Clue>>::const_iterator it = books.find(bot->getBotId());
    return it == books.end() ? s_none : it->second;
}

const Clue* clueFor(Bot* bot, bool steps)
{
    const std::vector<Clue>& book = cluesOf(bot);
    if (!steps)
    {
        const std::map<unsigned int, Look>::const_iterator look = looks.find(bot->getBotId());
        for (std::size_t i = 0; look != looks.end() && look->second.key && i < book.size(); ++i)
            if (book[i].key == look->second.key)
                return &book[i];
        return 0;
    }
    const double time = now();
    const Clue* best = 0;
    float worth = 0.0f;
    for (std::size_t i = 0; i < book.size(); ++i)
    {
        const Heard& heard = book[i].heard;
        if ((heard.what != NoiseSteps && heard.what != NoiseShot) || !drawsEyes(heard, time, tuning().Hear_near))
            continue;
        const float kind = heard.what == NoiseSteps ? 1.6f : heard.what == NoiseShot ? 1.2f : 0.7f, his = kind / (heard.away + 6.0f);
        if (his > worth)
        {
            worth = his;
            best = &book[i];
        }
    }
    return best;
}

void forgetClues()
{
    books.clear();
    looks.clear();
    for (int side = 0; side < 3; ++side)
        earStats(side) = EarStats();
}

EarStats& earStats(int side)
{
    static EarStats stats[3];
    return stats[side == 1 || side == 2 ? side : 0];
}

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
