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

// The loop the crew hears, next to the voice: one, for the vehicle the local player is in.
struct Loop { ISound* sound; const Alert* alert; const void* profile; IObject* root; };
Loop& cabin() { static Loop value = { 0, 0, 0, 0 }; return value; }

std::string described(const Profile& profile, const Alert& alert)
{
    const std::string source = alert.source < Count ? systemName(alert.source) : profile.parts[alert.source - Count].name;
    return source + " " + alert.event + " " + alert.file;
}

void stopCabin()
{
    Loop& l = cabin();
    if (l.sound)
    {
        l.sound->forceStop();
        l.sound->release();
    }
    l = Loop();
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
        if (alert.source == source && alert.event == event && alert.sample && !alert.outside && !sustained(alert)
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

EngineBase* firstEngine(IObject* object)
{
    for (; object; object = object->getSibling())
    {
        if (object->getTemplate() && object->getTemplate()->getClassID() == CID_EngineTemplate)
            return static_cast<EngineBase*>(object);
        if (EngineBase* const found = firstEngine(object->getChild()))
            return found;
    }
    return 0;
}

void mute(Runtime& state, std::size_t index)
{
    const Runtime::Emission gone = state.heard[index];
    state.heard.erase(state.heard.begin() + index);
    static_cast<ISound*>(gone.sound)->forceStop();
    static_cast<ISound*>(gone.sound)->release();
    delete static_cast<ObjectSoundNode*>(gone.node);
}

void muteAll(Runtime& state)
{
    while (!state.heard.empty())
        mute(state, state.heard.size() - 1);
}

// One sound of this vehicle, in 3D, for everybody around: at the engine for the engine, else at the
// vehicle's origin. The node carries the vehicle itself, never a child that could go first.
void emit(IObject* root, const Profile& profile, Runtime& state, std::size_t index)
{
#if !DEDICATED
    const Alert& alert = profile.alerts[index];
    if (!root || isDedicated() || !profile.sounds || !alert.sample || !g_bfSound)
        return;
    for (std::size_t i = 0; i < state.heard.size(); ++i)
        if (state.heard[i].alert == index)
        {
            if (static_cast<ISound*>(state.heard[i].sound)->isPlaying())
                return;
            mute(state, i);
            break;
        }
    ISoundTemplate* const clip = static_cast<ISoundTemplate*>(alert.sample);
    const EngineBase* const engine = firstEngine(root->getChild());
    const ISoundTemplate* const idle = engine ? engine->idleClip() : 0;
    Vec3 place = { 0, 0, 0 };
    if (engine && alert.source == Motor)
    {
        if (idle)
            place = idle->getPosition();
        if (engine->getParent() == root)
        {
            const Vec3& at = engine->getRelativePosition();
            place.x += at.x;
            place.y += at.y;
            place.z += at.z;
        }
    }
    clip->setPosition(place);
    if (!(alert.half > 0))
    {
        // Without an engine to copy: about what a light vehicle has.
        clip->setMinDistance(idle ? idle->getMinDistance() : 10.0f);
        clip->setHalfVolumeDistance(idle ? idle->getHalfVolumeDistance() : 25.0f);
    }
    if (idle)
    {
        clip->setReverbLevel(idle->getReverbLevel());
        clip->setVolumeGroup(idle->getVolumeGroup());
    }
    ISound* const sound = g_bfSound->createSound(clip, root);
    if (!sound)
        return;
    ObjectSoundNode* const node = new ObjectSoundNode(root);
    sound->setParent(node);
    sound->play();
    const Runtime::Emission fresh = { index, sound, node };
    state.heard.push_back(fresh);
    note(root, profile, std::string(sustained(alert) ? "loop" : "sound") + " outside: " + described(profile, alert)
        + (sound->isPlaying() ? "" : " (no voice)"));
#else
    (void)root; (void)profile; (void)state; (void)index;
#endif
}

void emitAll(IObject* root, const Profile& profile, Runtime& state, int source, const char* event)
{
    if (!event)
        return;
    for (std::size_t i = 0; i < profile.alerts.size(); ++i)
        if (profile.alerts[i].outside && !sustained(profile.alerts[i])
            && profile.alerts[i].source == source && profile.alerts[i].event == event)
            emit(root, profile, state, i);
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
            emitAll(root, profile, state, source, alertEvent(previous, next));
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
    emitAll(root, profile, state, source, "FailureAttempt");
    speak(root, profile, best);
}

// Every tick: the loops follow the state itself, so a player who joins, climbs in or changes view
// hears what is true now.
void sustain(IObject* root, const Profile& profile, Runtime& state)
{
    if (!root || isDedicated() || profile.alerts.empty())
        return;
    const bool retry = WorldPref::getTickCount() % 30 == 0;
    for (std::size_t i = state.heard.size(); i-- > 0;)
    {
        const Alert& alert = profile.alerts[state.heard[i].alert];
        ISound* const sound = static_cast<ISound*>(state.heard[i].sound);
        const bool lasting = sustained(alert);
        if (!profile.sounds || (lasting ? !state.lasts(alert) : !sound->isPlaying()))
        {
            if (lasting)
                note(root, profile, "loop outside ends: " + described(profile, alert));
            mute(state, i);
        }
        else if (lasting && retry && !sound->isPlaying())
            sound->play();                          // it had no voice, or lost it
    }
    if (profile.sounds)
        for (std::size_t i = 0; i < profile.alerts.size(); ++i)
        {
            if (!profile.alerts[i].outside || !state.lasts(profile.alerts[i]))
                continue;
            bool present = false;
            for (const Runtime::Emission& emission : state.heard)
                if (emission.alert == i)
                    present = true;
            if (!present)
                emit(root, profile, state, i);
        }

    const Alert* const wanted = state.cabinLoop(profile);
    const Alert* const best = wanted && wanted->sample && profile.sounds && localCrew(root) ? wanted : 0;
    Loop& l = cabin();
    if (l.sound && (l.root == root ? l.alert != best : best != 0))
    {
        note(root, profile, "loop in the cabin ends");
        stopCabin();
    }
    if (best && !l.sound)
    {
        l.sound = static_cast<ISoundTemplate*>(best->sample)->createSound();
        if (!l.sound)
            return;
        l.alert = best;
        l.profile = &profile;
        l.root = root;
        l.sound->play();
        note(root, profile, "loop in the cabin: " + described(profile, *best) + (l.sound->isPlaying() ? "" : " (no voice)"));
    }
    else if (best && retry && !l.sound->isPlaying())
        l.sound->play();
}

// root may be null when the vehicle is no longer valid.
void stopPresentation(IObject* root, Runtime& state)
{
    muteAll(state);
    if (cabin().root == root)
        stopCabin();
    for (int source = 0; source < static_cast<int>(state.effects.size()); ++source)
        removeEffects(root, state, source);
}

} // namespace functional
} // namespace world
} // namespace hfe
} // namespace dice
