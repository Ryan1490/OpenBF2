// [CHOSEN, not recovered] docs/bot-brain.md, "At arm's length".

#include "CloseBrain.h"

#include <map>

#include "BrainLog.h"
#include "BrainSettings.h"
#include "BrainWorld.h"
#include "CloseRules.h"
#include "GearRules.h"
#include "SniperBrain.h"
#include "SniperRules.h"
#include "ToolUse.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IWeapon.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

namespace {

struct Mind
{
    unsigned int soldier = kNobody, foe = kNobody;
    double since = 0.0, asked = -100.0, turnedAt = -1.0, strayAt = -100.0;
    Vec3 at = {0.0f, 0.0f, 0.0f}, speed = {0.0f, 0.0f, 0.0f}, looks = {0.0f, 0.0f, 1.0f};
    float away = 100.0f, wrongX = 0.0f, wrongY = 0.0f, off = 3.0f;
    int weapon = -1, rounds = -1, fired = 0;
    unsigned int draws = 0;
    CloseTurn yaw, pitch;
    KeyPress fire;
};
std::map<unsigned int, Mind> minds;         // by bot

Mind* mindOf(Bot* bot)
{
    const std::map<unsigned int, Mind>::iterator it = minds.find(bot->getBotId());
    return it == minds.end() || it->second.soldier != bot->getCurrentEquipment() ? 0 : &it->second;
}

// A gun for one man: straight, no blast, a round in it.
bool shoots(WeaponInfo* one)
{
    if (!one || one->getWeaponType() != 0 || one->getIsThrown() || one->getIndirect() || one->getExplosionRadius() > 0.0f || !(one->getMaxRange() > 5.0f))
        return false;
    const WeaponRole role = one->getUse().role;
    return (role == WRUndeclared || role == WRDefault || role == WRSupport || role == WRSniper) && isKey(one->getWeaponFire()) && loadedOf(one) > 0
           && static_cast<float>(one->getStrength(0)) > 0.0f;
}

// What he has in his hands when it will do; a sniper his pistol, and so whoever has shot his gun empty.
int gunFor(Bot* bot, Information* own)
{
    IPIArmament* const arms = own ? own->getArmament() : 0;
    if (!arms)
        return -1;
    const int active = arms->getActiveWeapon(), scoped = snipersRifle(bot);
    if (active >= 0 && active != scoped && shoots(weaponOf(own, active)))
        return active;
    int best = -1;
    float most = 0.0f;
    for (int i = 0; i < static_cast<int>(arms->getWeapons().size()); ++i)
    {
        WeaponInfo* const one = weaponOf(own, i);
        if (!shoots(one) || !isKey(one->getWeaponActivate()))
            continue;
        const float worth = static_cast<float>(one->getStrength(0)) * (i == scoped ? 0.05f : 1.0f);
        if (worth > most)
        {
            most = worth;
            best = i;
        }
    }
    return best >= 0 ? best : active >= 0 && shoots(weaponOf(own, active)) ? active : -1;
}

Vec3 chestOf(Information* him)
{
    Vec3 at = above(standsAt(him), 1.15f);
    static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->bodyPoint(him->getAIObject(), false, at);
    return at;
}

float flatYaw(const float* m) { return std::atan2(m[10], m[8]); }
float upPitch(const float* m) { return std::asin(std::max(-1.0f, std::min(1.0f, m[9]))); }

} // namespace

namespace {

// The one he fought a moment ago is behind a post, or behind him: he goes on round to where he must be.
bool holdsOn(Bot* bot, Information* own, bool blind, double time)
{
    Mind* const mind = mindOf(bot);
    if (!mind || blind || mind->foe == kNobody || time - mind->asked > 1.2)
        return false;
    Information* const him = informationManager->getInformation(mind->foe);
    const int gun = gunFor(bot, own);
    if (!him || isGone(him) || gun < 0)
        return false;
    mind->weapon = gun;
    return true;
}

} // namespace

bool fightsClose(BotMain* bot, Information* own, bool blind, double time)
{
    const float within = tuning().Close_within;
    if (!(within > 0.0f) || !own || !bot->getPlayer())
        return false;
    unsigned int handle = kNobody;
    CloseFacts facts;
    facts.blind = blind;
    facts.away = nearestSeen(bot, standsAt(own), handle);
    if (facts.away < 0.0f || facts.away >= within)
        return holdsOn(bot, own, blind, time);
    Information* const him = informationManager->getInformation(handle);
    if (!him || isGone(him) || !him->getAIObject() || !seesNow(bot, handle, 0.8))
        return holdsOn(bot, own, blind, time);
    const int gun = gunFor(bot, own);
    facts.armed = gun >= 0;
    if (!shootsItOut(facts, within))
        return false;
    const float* const m = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m;
    const Vec3 eyes = {m[12], m[13], m[14]}, chest = chestOf(him);
    if (!clearLine(eyes, chest, own->getAIObject(), him->getAIObject()))
        return holdsOn(bot, own, blind, time);
    Mind& mind = minds[bot->getBotId()];
    if (mind.soldier != bot->getCurrentEquipment())
    {
        mind = Mind();
        mind.soldier = bot->getCurrentEquipment();
    }
    if (mind.foe != handle || time - mind.asked > 1.5)
    {
        mind.foe = handle;
        mind.since = time;
        mind.fired = 0;
        mind.rounds = -1;
        say(LogBot, "bot %u: close: a man %.0f m away, shoots it out", bot->getBotId(), facts.away);
    }
    mind.asked = time;
    mind.weapon = gun;
    return true;
}

int closeWeapon(Bot* bot)
{
    const Mind* const mind = mindOf(bot);
    Information* const own = selfOf(bot);
    return mind && own && own->getArmament() && mind->weapon >= 0 && own->getArmament()->getActiveWeapon() != mind->weapon ? mind->weapon : -1;
}

bool closeLook(Bot* bot, Vec3& direction)
{
    Mind* const mind = mindOf(bot);
    if (!mind || mind->foe == kNobody || !bot->getPlayer())
        return false;
    const double time = now();
    if (time == mind->turnedAt)
    {
        direction = mind->looks;            // asked twice a frame
        return true;
    }
    const float* const m = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation())->m;
    const Vec3 eyes = {m[12], m[13], m[14]};
    const CloseHand hand = closeHandAt(difficultyOf(bot->getSide()).accuracy);
    const float step = mind->turnedAt < 0.0 || time - mind->turnedAt > 0.3 ? 0.0f : static_cast<float>(time - mind->turnedAt);
    mind->turnedAt = time;
    Information* const him = informationManager->getInformation(mind->foe);
    if (him && !isGone(him) && seesNow(bot, mind->foe, 0.8))
    {
        mind->at = chestOf(him);
        const Vec3 still = {0.0f, 0.0f, 0.0f};
        mind->speed = him->getMobile() ? him->getMobile()->getSpeed() : still;
    }
    else                                    // on to where he must be by now
    {
        mind->at.x += mind->speed.x * step;
        mind->at.z += mind->speed.z * step;
    }
    if (time - mind->strayAt > 0.35)
    {
        mind->strayAt = time;
        const unsigned int id = bot->getBotId(), draw = ++mind->draws;
        mind->wrongX = strays(chance(id, draw, 211), chance(id, draw, 223));
        mind->wrongY = strays(chance(id, draw, 227), chance(id, draw, 229));
    }
    const float x = mind->at.x - eyes.x, y = mind->at.y - eyes.y, z = mind->at.z - eyes.z, level = std::max(std::sqrt(x * x + z * z), 0.2f);
    mind->away = level;
    const float yaw = flatYaw(m), pitch = upPitch(m);
    const float offYaw = std::remainder(std::atan2(z, x) + mind->wrongX * hand.strays - yaw, 2.0f * kPi);
    const float offPitch = std::atan2(y, level) + 0.6f * mind->wrongY * hand.strays - pitch;
    // How far he goes round him by the next frame: a third of a second to get used to it.
    const float across = (x * mind->speed.z - z * mind->speed.x) / (level * level) * step;
    if (step == 0.0f)
    {
        mind->yaw.begin(0.2f);              // measured from the hip
        mind->pitch.begin(0.15f);
    }
    const float most = hand.turns * (step > 0.0f ? step : 0.033f);
    mind->off = std::sqrt(offYaw * offYaw + offPitch * offPitch);
    const float toYaw = yaw + mind->yaw.asks(offYaw, across, most), toPitch = std::max(-1.3f, std::min(pitch + mind->pitch.asks(offPitch, 0.0f, most), 1.3f));
    direction.x = std::cos(toYaw) * std::cos(toPitch);
    direction.y = std::sin(toPitch);
    direction.z = std::sin(toYaw) * std::cos(toPitch);
    mind->looks = direction;
    return true;
}

void worksClose(Bot* bot, bool fights)
{
    Mind* const mind = mindOf(bot);
    Information* const own = selfOf(bot);
    io::PlayerInput* const input = bot->getInput();
    if (!mind || !own || !input || (!fights && !mind->fire.down))
        return;
    IPIArmament* const arms = own->getArmament();
    WeaponInfo* const gun = arms && arms->getActiveWeapon() >= 0 ? weaponOf(own, arms->getActiveWeapon()) : 0;
    if (!gun || !gun->getWeapon() || !isKey(gun->getWeaponFire()))
        return;
    const io::PlayerInputMap key = static_cast<io::PlayerInputMap>(gun->getWeaponFire());
    const double time = now();
    const int loaded = loadedOf(gun);
    if (fights && mind->rounds > loaded && mind->fired++ == 0)
        say(LogBot, "bot %u: close: first round at him after %.1f s, %.0f m away, %.0f degrees off, with %s", bot->getBotId(), time - mind->since, mind->away,
            mind->off * 57.3f, gun->getName().c_str());
    mind->rounds = loaded;
    // Held down it goes on with what fires by itself, and once with what does not: let go now and then for that.
    const bool on = fights && arms->getActiveWeapon() == mind->weapon && loaded > 0 && gun->isReadyToFire() && mind->off < closeWithin(mind->away);
    gun->getWeapon()->setBotSkill(1.0f, time - 100.0, 0.0f);        // it shoots as it does for a player; his hand is what strays
    input->setInput(key, mind->fire.at(time, fights && (on || (mind->fire.down && loaded > 0 && mind->off < 2.0f * closeWithin(mind->away))), 0.3, 0.07) ? 1.0f : 0.0f);
}

void forgetClose() { minds.clear(); }

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
