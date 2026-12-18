// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. What the local player sees and hears of a failure.

#include "FunctionalLog.h"
#include "../IObjectTemplate.h"
#include "../IObject.h"
#include "../IPlayer.h"
#include "../Fx/EffectBundle.h"
#include "../../../Core/Ids.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Sound/BfSound.h"
#include "../../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace world {
namespace functional {
namespace {

// The effects of the stage just entered, also when a repair leads there. DamagedLoop/CriticalLoop
// keep an effect as long as the stage lasts.
const char* stageEvent(int previous, int next)
{
    if (next == 0 && previous > 0) return "OnRecovered";
    if (next == 1) return "OnDamaged";
    if (next == 2) return "OnCritical";
    if (next == 3) return "OnDisabled";
    return 0;
}

// The single alert voice. 2D, so it needs no place in the world.
struct Voice { ISound* sound; int rank; const void* profile; };
Voice& voice() { static Voice value = { 0, -1, 0 }; return value; }

bool speaking() { return voice().sound && voice().sound->isPlaying(); }

void silence()
{
    Voice& v = voice();
    if (v.sound)
    {
        v.sound->stop();
        v.sound->release();
    }
    v.sound = 0;
    v.rank = -1;
    v.profile = 0;
}

// Same condition as the retail interior ambience (PlayerControlObject::setListenerEnvironment):
// the local player, aboard, in interior view.
bool localCrew(IObject* root)
{
#if !DEDICATED
    if (!root || isDedicated() || !playerManager)
        return false;
    IPlayer* const local = playerManager->getLocalHumanPlayer();
    IObject* const seat = local ? local->getVehicle() : 0;
    return seat && getRootParent(seat) == root && local->hasFirstPersonView();
#else
    (void)root;
    return false;
#endif
}

void consider(const Profile& profile, int source, const char* event, const Alert*& best)
{
    if (!event)
        return;
    for (const Alert& alert : profile.alerts)
        if (alert.source == source && alert.event == event && alert.sample
            && (!best || alertRank(alert.event) > alertRank(best->event)))
            best = &alert;
}

// A running alert is only replaced by a more serious one.
void speak(IObject* root, const Profile& profile, const Alert* alert)
{
    if (!alert || !profile.sounds || !localCrew(root))
        return;
    const int rank = alertRank(alert->event);
    if (speaking() && rank <= voice().rank)
        return;
    silence();
    ISound* const sound = static_cast<ISoundTemplate*>(alert->sample)->createSound();
    if (!sound)
        return;
    voice().sound = sound;
    voice().rank = rank;
    voice().profile = &profile;
    sound->play();
    note(root, profile, "alert " + alert->event + " " + alert->file + (sound->isPlaying() ? "" : " (no voice)"));
}

void removeEffects(IObject* root, Runtime& state, int source)
{
    if (source >= static_cast<int>(state.effects.size()))
        return;
    std::vector<unsigned>& ids = state.effects[source];
    for (std::size_t i = 0; root && i < ids.size(); ++i)
        for (IObject* child = root->getChild(); child; child = child->getSibling())
            if (child->getObjectId() == ids[i])
            {
                child->destroy(true);
                break;
            }
    ids.clear();
}

void playEffect(IObject* root, const Effect& wanted, Runtime& state)
{
#if !DEDICATED
    if (!root || isDedicated() || !objectTemplateManager)
        return;

    const IObjectTemplate* const effectTemplate = objectTemplateManager->getTemplate(wanted.name);
    if (!effectTemplate || effectTemplate->getClassID() != CID_EffectBundleTemplate)
        return;

    IObject* const effect = effectTemplate->createObject();
    if (!effect)
        return;

    static_cast<EffectBundle*>(effect)->overRideTimeToLive(true);
    effect->init();
    root->addChild(effect);
    const Mat4 identity = Mat4::getIdentity();
    effect->setRelativeTransformation(identity);
    effect->handleMessage(static_cast<TemplateMessage>(0), 0, false);
    const unsigned int id = effect->getObjectId();
    if (id != 0)
    {
        if (static_cast<int>(state.effects.size()) <= wanted.source)
            state.effects.resize(wanted.source + 1);
        state.effects[wanted.source].push_back(id);
    }
#else
    (void)root;
    (void)wanted;
    (void)state;
#endif
}

void playEffects(IObject* root, const Profile& profile, Runtime& state, int source, const char* event)
{
    if (!event || !profile.visuals)
        return;
    for (const Effect& effect : profile.effects)
        if (effect.source == source && effect.event == event)
            playEffect(root, effect, state);
}

int partStage(unsigned broken, int part) { return ((broken >> part) & 1) ? 3 : 0; }

} // namespace

// Shows every system or part whose stage changed. A baseline (a vehicle found already damaged)
// starts its lasting effects without announcing anything.
void announce(IObject* root, const Profile& profile, Runtime& state, const int* before,
              unsigned brokenBefore, bool baseline)
{
    if (!root || isDedicated() || (profile.effects.empty() && profile.alerts.empty()))
        return;
    const Alert* best = 0;
    const unsigned broken = state.broken();
    const int count = Count + static_cast<int>(profile.parts.size());
    for (int source = 0; source < count; ++source)
    {
        const bool system = source < Count;
        const int previous = system ? before[source] : partStage(brokenBefore, source - Count);
        const int next = system ? state.stages[source] : partStage(broken, source - Count);
        if (previous == next)
            continue;
        removeEffects(root, state, source);
        if (!baseline)
        {
            playEffects(root, profile, state, source, stageEvent(previous, next));
            consider(profile, source, alertEvent(previous, next), best);
        }
        if (next == 1)
            playEffects(root, profile, state, source, "DamagedLoop");
        else if (next == 2)
            playEffects(root, profile, state, source, "CriticalLoop");
    }
    speak(root, profile, best);
}

// The player asked for something that is out of order: at most once a second.
void denied(IObject* root, Runtime& state, int source)
{
    const Profile& profile = *state.profile;
    if (isDedicated() || (profile.effects.empty() && profile.alerts.empty()))
        return;
    const unsigned tick = static_cast<unsigned>(WorldPref::getTickCount());
    if (state.nextAttempt && static_cast<int>(tick - state.nextAttempt) < 0)
        return;
    state.nextAttempt = tick + 30;
    playEffects(root, profile, state, source, "FailureAttempt");
    const Alert* best = 0;
    consider(profile, source, "FailureAttempt", best);
    speak(root, profile, best);
}

// root may be null when the vehicle is no longer valid.
void stopPresentation(IObject* root, Runtime& state)
{
    for (int source = 0; source < static_cast<int>(state.effects.size()); ++source)
        removeEffects(root, state, source);
}

} // namespace functional
} // namespace world
} // namespace hfe
} // namespace dice
