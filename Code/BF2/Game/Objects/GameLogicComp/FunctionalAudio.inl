// [CHOSEN, not recovered] Ryan1490/OpenBF2#4. Client presentation for functional damage cues.

#include "FunctionalDamage.h"
#include "../Base/SimpleObjectTemplate.h"
#include "../IObjectTemplate.h"
#include "../IObject.h"
#include "../Fx/EffectBundle.h"
#include "../../../Game/Main/Game.h"
#include "../../../Core/Ids.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Sound/BfSound.h"
#include "../../../Sound/ObjectSoundNode.h"
#include "../../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace world {
namespace functional {
namespace {

// Cue.event uses OnDamaged/OnCritical/OnDisabled/OnRecovered for transitions and
// DamagedLoop/CriticalLoop for state loops. Sound names resolve to vehicle Sound children;
// effect names resolve to EffectBundle templates.

const char* transitionEvent(int previous, int next)
{
    if (next == 0 && previous > 0) return "OnRecovered";
    if (next == 1) return "OnDamaged";
    if (next == 2) return "OnCritical";
    if (next == 3) return "OnDisabled";
    return 0;
}

void releaseVoice(Runtime& state, int cueIndex)
{
    if (cueIndex < 0 || cueIndex >= static_cast<int>(state.activeSounds.size()))
        return;

    ISound* const sound = static_cast<ISound*>(state.activeSounds[cueIndex]);
    if (sound)
    {
        ObjectSoundNode* const node = static_cast<ObjectSoundNode*>(state.soundNodes[cueIndex]);
        state.soundNodes[cueIndex]=nullptr;
        sound->stop();
        sound->setParent(0);
        sound->release();
        delete node;
        state.activeSounds[cueIndex] = 0;
    }
    if (cueIndex < static_cast<int>(state.voices.size()))
        state.voices[cueIndex] = 0;
}

void releaseAllVoices(Runtime& state)
{
    for (int i = 0; i < static_cast<int>(state.activeSounds.size()); ++i)
        releaseVoice(state, i);
    state.activeSounds.clear();
    state.voices.clear();
}

void stopLoopsForSystem(const Profile& profile, Runtime& state, int system)
{
    const unsigned int count = static_cast<unsigned int>(profile.cues.size());
    for (unsigned int i = 0; i < count && i < state.activeSounds.size(); ++i)
    {
        const Cue& cue = profile.cues[i];
        if (cue.system == system &&
            (cue.event == "DamagedLoop" || cue.event == "CriticalLoop"))
            releaseVoice(state, static_cast<int>(i));
    }
}

void removeEffectsForSystem(IObject* root, Runtime& state, int system)
{
    std::vector<unsigned>& ids = state.effectsBySystem[system];
    if (root)
    {
        for (std::vector<unsigned>::const_iterator id = ids.begin(); id != ids.end(); ++id)
        {
            IObject* found = 0;
            if (*id == 0)
                continue;
            for (IObject* child = root->getChild(); child; child = child->getSibling())
            {
                if (child->getObjectId() == *id)
                {
                    found = child;
                    break;
                }
            }
            if (found)
                found->destroy(true);
        }
    }
    ids.clear();
}

void removeAllEffects(IObject* root, Runtime& state)
{
    for (int system = 0; system < Count; ++system)
        removeEffectsForSystem(root, state, system);
}

void playEffect(IObject* root, const Cue& cue, Runtime& state)
{
#if !DEDICATED
    if (!root || isDedicated() || !objectTemplateManager)
        return;

    const IObjectTemplate* const effectTemplate = objectTemplateManager->getTemplate(cue.name);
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
        state.effectsBySystem[cue.system].push_back(id);
#else
    (void)root;
    (void)cue;
    (void)state;
#endif
}

void playVoice(IObject* root, const Cue& cue, Runtime& state, int cueIndex)
{
#if !DEDICATED
    if (!root || isDedicated())
        return;

    const IObjectTemplate* const objectTemplate = root->getTemplate();
    if (!objectTemplate)
        return;

    const SimpleObjectTemplate* const simpleTemplate =
        static_cast<const SimpleObjectTemplate*>(objectTemplate);
    ISound* const sound = static_cast<ISound*>(
        simpleTemplate->createSoundFromTemplate(cue.name, root));
    if (!sound)
        return;

    if (cueIndex >= static_cast<int>(state.activeSounds.size()))
        state.activeSounds.resize(cueIndex + 1, 0);
    if (cueIndex >= static_cast<int>(state.voices.size()))
        state.voices.resize(cueIndex + 1, 0);
    releaseVoice(state, cueIndex);

    ObjectSoundNode* const node = new ObjectSoundNode(root);
    if (state.soundNodes.size()<=static_cast<unsigned>(cueIndex)) state.soundNodes.resize(cueIndex+1,nullptr);
    state.soundNodes[cueIndex]=node;
    sound->setParent(node);
    sound->play();
    state.activeSounds[cueIndex] = sound;
    state.voices[cueIndex] = static_cast<unsigned>(cueIndex + 1);
#else
    (void)root;
    (void)cue;
    (void)state;
    (void)cueIndex;
#endif
}

void playEvents(IObject* root, const Profile& profile, Runtime& state,
                int system, const char* event)
{
    if (!event)
        return;
    for (unsigned int i = 0; i < profile.cues.size(); ++i)
    {
        const Cue& cue = profile.cues[i];
        if (cue.system != system || cue.event != event || cue.name.empty())
            continue;
        if (cue.effect)
            playEffect(root, cue, state);
        else
            playVoice(root, cue, state, static_cast<int>(i));
    }
}

} // namespace

void stopPresentation(IObject* root, Runtime& state);

/// Plays configured cues once per stage transition. The first call seeds the stage baseline.
void present(IObject* root, const Profile& profile, Runtime& state)
{
    if (!root)
        return;
    if (!profile.enabled || isDedicated())
    {
        stopPresentation(root, state);
        return;
    }

    if (state.activeSounds.size() != profile.cues.size())
    {
        releaseAllVoices(state);
        state.activeSounds.resize(profile.cues.size(), 0);
        state.voices.resize(profile.cues.size(), 0);
        for (int i = 0; i < Count; ++i)
            state.presented[i] = 0;
    }
    else if (state.voices.size() != profile.cues.size())
        state.voices.resize(profile.cues.size(), 0);

    for (int system = 0; system < Count; ++system)
    {
        const int next = state.stages[system];
        if (next < 0 || next > 3)
            continue;

        const int marker = next + 1; // zero is reserved for the uninitialized baseline.
        if (state.presented[system] == 0)
        {
            state.presented[system] = marker;
            continue; // An initially healthy vehicle is not a recovery transition.
        }
        if (state.presented[system] == marker)
            continue;

        const int previous = state.presented[system] - 1;
        stopLoopsForSystem(profile, state, system);
        removeEffectsForSystem(root, state, system);
        state.presented[system] = marker;

        playEvents(root, profile, state, system, transitionEvent(previous, next));
        if (next == 1)
            playEvents(root, profile, state, system, "DamagedLoop");
        else if (next == 2)
            playEvents(root, profile, state, system, "CriticalLoop");
    }
}

/// Stops owned voices and removes tracked effects. Pass null if root is no longer valid.
void stopPresentation(IObject* root, Runtime& state)
{
    releaseAllVoices(state);
    removeAllEffects(root, state);
    for (int system = 0; system < Count; ++system)
        state.presented[system] = 0;
}

} // namespace functional
} // namespace world
} // namespace hfe
} // namespace dice
