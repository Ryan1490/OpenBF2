// [CHOSEN, not recovered] docs/stun.md, docs/suppression.md. The player of this computer; the contract is in the header. The server's side is FeelServer.cpp.
#include "FeelEngine.h"

#include "FeelShared.h"

#include "../IGameLogic.h"
#include "../Objects/IPlayer.h"

#if !DEDICATED

#include "FeelSound.h"
#include "DeathEngine.h"
#include "ShakeComponents.h"
#include "ShakeEngine.h"

#include "../Common/OpenBF2Channel.h"
#include "../Functions/FunctionEngine.h"
#include "../IEventListener.h"
#include "../Main/ViewNow.h"
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Core/EventManager.h"
#include "../../Core/LastingListeners.h"
#include "../../Core/System.h"
#include "../../RendMisc/FeelLook.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace feel {

namespace {

const float kFresh = 0.35f;                 // seconds between a loss of life and the word of where it came from
const float kRises = 4.0f;                  // a second: what presses him shows in a quarter of one at the fastest, as BF2CE has it
const float kPi = 3.14159265f;

struct
{
    double clock = 0.0;                     // of the pictures
    double seen = -1000.0;                  // wall clock of the last one
    const world::IObject* body = 0;         // to know a new one: nothing is asked of it
    Stunned  stunned;
    Flinches flinches;
    float    life = -1.0f, lost = 0.0f;     // per cent; what he has lost and nobody has said from where
    double   lostAt = -1000.0, hitAt = -1000.0;
    float    hitAngle = 0.0f;
    Level    level;
    bool     isPressed = false;
    float    shown = 0.0f;
    int      ringing = 100, blur = 100;
    Faint    faint;                         // how far off he hears the others while he lies there
    float    time = 0.0f;                   // ticks that he had when he fell
    FeelLook look;
} s;

Ring s_stun("shaders/openbf2_ringing.wav"), s_down("shaders/openbf2_heartbeat.wav"), s_fear(0);      // under fire: the sound of the mod or none

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }

bool counts(functions::Id function, unsigned int bit)
{
    return functions::on(function) && ((gameLogic && gameLogic->isServer()) || (openbf2_channel::clientServerCapabilities() & bit) != 0);
}
bool stunCounts() { return counts(functions::FeelStun, openbf2_channel::CAP_STUN); }

bool friendsHurt() { return gameLogic && gameLogic->isServer() ? friendlyBlasts() : (openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_FRIENDLY_BLASTS) != 0; }

float blurShare()
{
    const bool whole = gameLogic && gameLogic->isServer() ? wholeBlur() : (openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_WHOLE_BLUR) != 0;
    return whole ? 1.0f : 0.01f * static_cast<float>(s.blur);
}

float lifeOf(world::IObject* body)          // per cent
{
    world::IArmorGLComp* const armor = body ? static_cast<world::IArmorGLComp*>(static_cast<void*>(world::object_detail::LayoutAccess::armorComponent(body))) : 0;
    const float whole = armor ? armor->getMaxHitPoints() : 0.0f;
    return whole > 0.0f ? 100.0f * armor->getHitPoints() / whole : -1.0f;
}

void hits(world::IPlayer& player, float seconds)
{
    world::IObject* const body = player.getDefaultVehicle();
    const Flinch* const   flinch = counts(functions::FeelHits, openbf2_channel::CAP_HITS) ? flinchOf(body) : 0;
    const float           life = lifeOf(body);
    if (life >= 0.0f && s.life >= 0.0f && s.life - life > 0.05f && exposed(player))
    {
        s.lost = (s.clock - s.lostAt < kFresh ? s.lost : 0.0f) + s.life - life;
        s.lostAt = s.clock;
    }
    s.life = life;
    // Fire, a fall and water take life as well, and nobody says from where: only a hit throws him.
    if (flinch && s.lost > 0.0f && std::fabs(s.lostAt - s.hitAt) < kFresh)
    {
        const float* const m = viewnow::sight().camera.m;
        const float        from = s.hitAngle + kPi - std::atan2(m[8], m[10]);
        const float        side[2] = { std::sin(from), std::cos(from) };
        s.flinches.add(*flinch, s.lost, side);
        note("hit", body, 0.0f, s.lost, side[0]);
        remember(body, Hits);
        s.lost = 0.0f;
    }
    s.flinches.step(seconds);
}

float presses(world::IPlayer& player, float seconds)
{
    float wanted = 0.0f;
    if (s.isPressed)
    {
        const double level = s.level.at(s.clock);
        s.isPressed = level > 0.0;
        // Nothing gets into a closed vehicle, though he is as frightened as before once he is out of it.
        wanted = s.isPressed && exposed(player) ? (std::min)(1.0f, static_cast<float>(level) / s.level.size) : 0.0f;
    }
    s.shown = (std::min)(wanted, s.shown + kRises * seconds);
    return s.shown;
}

void forget()
{
    s.stunned.clear();
    s.flinches.clear();
    s.life = -1.0f;
    s.lost = s.shown = 0.0f;
    s.isPressed = false;
    s.look = FeelLook();
    s_stun.stop();
    s_down.stop();
    s_fear.stop();
    hears(0.0f, 1.0f, 0.0f, s.faint.shut(), s.faint.away());
}

class Answers final : public IEventListener
{
public:
    void handleEvent(EventCategory, unsigned int id, EventNode*, void* data) override
    {
        if (id != kFeelEvent || !data)
            return;
        // Asked for without a picture of him: a menu, the map, the end of a round.
        if (g_system && g_system->getWallClockTime() - s.seen > 0.3)
        {
            silence();
            if (s.faint.is())
            {
                s.faint.clear();
                hears(0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
            }
        }
        FeelLook& look = *static_cast<FeelLook*>(data);
        look = s.look;
        look.awaited = functions::on(functions::FeelStun) || functions::on(functions::FeelSuppression);
        deathVeil(look);
    }
} s_answers;
bool s_started = false;

void started()                              // it answers the renderer from now on
{
    lasting::listen(11, s_answers, s_started);
}

} // anonymous namespace

void silence()
{
    if (s.stunned.is() || !s.flinches.still() || s.isPressed || s.shown > 0.0f || s.look.covers() || s.look.moves() || s.life >= 0.0f)
        forget();
}

bool clientRuns(world::IPlayer& player) { return &player != self() || !stunCounts() || s.stunned.runs(); }

bool stuns(const Vec3& at, world::IObject* source, world::IPlayer* shooter)
{
    const Stun* const     stun = stunCounts() ? stunOf(source) : 0;
    world::IPlayer* const player = self();
    if (!stun || !player)
        return false;
    if (burstsAsWreck(source))              // it has stunned him when the vehicle burst; the ringing of the original stays out all the same
    {
        note("no stun of a wreck", source, 0.0f, 0.0f, 0.0f);
        return true;
    }
    const float share = stunned(*stun, at, *player, source, shooter, friendsHurt());
    const bool  is = share > 0.0f && s.stunned.add(*stun, share);
    if (share > 0.0f)
    {
        note("stun", source, 0.0f, share, is ? s.stunned.left() : 0.0f);
        remember(source, Stuns);
    }
    return true;
}

void hitFrom(world::IPlayer& player, float angle)
{
    if (&player != self())
        return;
    deathStruck(player, angle);
    s.hitAngle = angle;
    s.hitAt = s.clock;
}

bool ownDown(world::IPlayer& player) { return stunCounts() && downOf(player.getDefaultVehicle()) != 0; }

void pressed(const openbf2_channel::SuppressionMessage& message)
{
    if (message.version != openbf2_channel::kSuppressionVersion || !(message.size >= 1.0f) || !(message.level >= 0.0f) || !(message.lockSeconds >= 0.0f) || !(message.reductionPerSecond >= 0.0f)
        || !counts(functions::FeelSuppression, openbf2_channel::CAP_SUPPRESSION))
        return;
    s.level.value = message.level;
    s.level.size = message.size;
    s.level.held = s.clock + message.lockSeconds;
    s.level.reductionPerSecond = message.reductionPerSecond;
    s.isPressed = message.level > 0.0f;
    note("pressed", 0, 0.0f, message.level, message.level / message.size);
}

Moves frame(world::IPlayer& player, bool looksOut, float seconds)
{
    Moves moves;
    started();
    s.clock += seconds;
    s.seen = g_system ? g_system->getWallClockTime() : 0.0;
    world::IObject* const body = player.getDefaultVehicle();
    if (!body || !player.getIsAlive() || !looksOut)
    {
        silence();
        s.body = body;
        if (s.faint.is())                       // his view leaves his body, and the noise of the fight stays off
        {
            s.faint.step(0, 1.0f, false, seconds);
            hears(0.0f, 1.0f, 0.0f, s.faint.shut(), s.faint.away());
        }
        return moves;
    }
    if (body != s.body)
    {
        silence();
        s.faint.clear();
    }
    s.body = body;

    s.stunned.step(seconds);
    hits(player, seconds);
    const float  fear = presses(player, seconds), share = blurShare(), rings = 0.01f * static_cast<float>(s.ringing);
    const Senses now = s.stunned.senses();
    const Stun&  by = s.stunned.by();
    const Down*  down = player.getIsManDown() && stunCounts() ? downOf(body) : 0;

    const unsigned int until = player.getSpawnAtTick(), tick = static_cast<unsigned int>(WorldPref::getTickCount());
    const float        left = until > tick ? static_cast<float>(until - tick) : 0.0f;
    s.time = !down ? 0.0f : (std::max)(s.time, left);

    static const Layers kNone;
    const Meter* const  meter = meterOf(body);
    s_stun.play(by.sounds, now.rings, rings);
    s_down.play(down ? down->sounds : kNone, !down ? 0.0f : s.time > 0.0f ? 1.0f - 0.3f * left / s.time : 0.7f, rings);     // it takes the place of the rest
    s_fear.play(meter ? meter->sounds : kNone, fear, rings);
    // The one that takes most of his hearing counts, they do not add up.
    s.faint.step(down, s.time > 0.0f ? 1.0f - left / s.time : 0.0f, true, seconds);
    hears((std::max)(0.01f * by.muffle * now.dull, 0.35f * fear), 1.0f - (1.0f - 0.01f * by.soundSpeed) * now.dull, now.deaf,
          s.faint.shut(), s.faint.away());

    const Jolt& jolt = s.flinches.now();
    FeelLook&   look = s.look;
    look.seconds = seconds;
    look.trail = by.trail * now.dazed * share;
    look.blur = 0.01f * by.blur * now.dazed * share;
    look.twice = 0.012f * now.dazed * share;
    look.grey = 0.35f * now.dazed * share;
    look.flash = now.flash * share;
    look.tunnel = fear * share;
    // On foot: in a seat all of the vehicle around him is drawn as his weapon is.
    const float hands = player.getVehicle() == body ? 0.01f * static_cast<float>(amount()) : 0.0f;
    look.across = 0.01f * jolt.across * hands;
    look.up = 0.01f * jolt.up * hands;
    look.roll = jolt.roll * hands;

    // Over to the side and back, and hardly off what he aims at: his shots go where they always go.
    const float t = static_cast<float>(std::fmod(s.clock, 1000.0)), sway = by.sway * now.dazed;
    moves.roll = jolt.view.roll + sway * (0.7f * std::sin(1.9f * t) + 0.3f * std::sin(3.1f * t + 1.0f));
    moves.side = jolt.view.side + 0.2f * sway * std::sin(1.3f * t + 0.5f);
    moves.rise = jolt.view.rise + 0.2f * sway * std::sin(1.7f * t + 2.0f);
    return moves;
}

int  ringing() { return s.ringing; }
void setRinging(int percent) { s.ringing = (std::min)(100, (std::max)(0, percent)); }
int  blur() { return s.blur; }
void setBlur(int percent) { s.blur = (std::min)(100, (std::max)(0, percent)); }

void attemptStun(const char* source, float distance)
{
    const Stun* const named = source ? stunNamed(source) : 0;
    const Stun        usual;
    const Stun&       stun = named ? *named : usual;
    if (self() && stun.active && functions::on(functions::FeelStun))
    {
        s.stunned.clear();
        s.stunned.add(stun, stunShare(distance, stun, false));
    }
}

void attemptHit(const char* source, float lost, float side)
{
    // Without a name what his own soldier says, for whoever writes the lines of one.
    world::IPlayer* const player = self();
    const Flinch* const   named = source ? flinchNamed(source) : player ? flinchOf(player->getDefaultVehicle()) : 0;
    const Flinch          usual;
    const float           from[2] = { side, std::sqrt((std::max)(0.0f, 1.0f - side * side)) };
    if (player && (!named || named->active) && functions::on(functions::FeelHits))
        s.flinches.add(named ? *named : usual, lost, from);
}

void attemptPressed(const char* source, float level)
{
    const Presses* const named = source ? pressesNamed(source) : 0;
    if (!self() || (named && !named->active) || !functions::on(functions::FeelSuppression))
        return;
    s.level = Level();
    s.level.add(level, named ? named->maxLevel : 100.0f, 1.0, s.clock);
    s.isPressed = level > 0.0f;
}

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // !DEDICATED

namespace dice {
namespace hfe {
namespace feel {

bool mayRun(world::IPlayer& player)
{
    if (gameLogic && gameLogic->isServer())
        return serverRuns(player.getId());
#if DEDICATED
    return true;
#else
    return clientRuns(player);
#endif
}

} // namespace feel
} // namespace hfe
} // namespace dice
