// [CHOSEN, not recovered] docs/stun.md. The contract is in the header.
#include "FeelSound.h"

#include "../../Core/BuildConfig.h"
#if !DEDICATED

#include "../Functions/ModLog.h"
#include "../Objects/IObjectTemplate.h"
#include "../../IO/File/FileManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Sound/BfSound.h"
#include "../../Sound/NullSound.h"
#include "../../Sound/SoundEngine/SoundCategory.h"
#include "../../Sound/SoundObjectTemplate.h"

#include <cmath>
#include <set>

namespace dice {
namespace hfe {
namespace feel {

namespace {

const unsigned int kSoundTemplate = 9986001u;       // as BfSound::windSetup asks for one

void once(const std::string& about)                 // a mod that names what is not there is told so once
{
    static std::set<std::string> s_said;
    if (s_said.insert(about).second)
        modlog::wrong("Feel: %s", about.c_str());
}

// The engine's own, a file of openbf2_shaders.zip, or one that the mod names. None: silence.
ISoundTemplate* ownSound(const std::string& file)
{
    if (!io::fileManager || !io::fileManager->fileExists(file))
        return 0;
    ISoundTemplate* const sound = g_bfSound->engine()->createTemplate();
    if (!sound)
        return 0;
    setTemplateFilenames(sound, file);
    sound->setIs3dSound(false);
    sound->setLoopCount(0);
    sound->setVolume(0.7f);
    sound->setReverbLevel(0.0f);
    sound->setStopType(0);
    // It stays when the sounds of the level go, and nothing muffles it.
    sound->setFlags((sound->getFlags() & ~static_cast<unsigned int>(soundmix::ClassMask)) | 1u | static_cast<unsigned int>(soundmix::Interface + 1) << soundmix::ClassShift);
    sound->setIsUsed();
    sound->checkSampleAvailable(0);
    return sound;
}

} // anonymous namespace

void Ring::make(const Layers& layers)
{
    stop();
    const char* const instead = m_own ? "; the sound of the engine is played" : "; nothing is played for it";
    std::vector<ISoundTemplate*> made;
    std::vector<ISoundTemplate*> owned;
    for (const std::string& name : layers.names)
    {
        if (isFile(name))
        {
            if (ISoundTemplate* const own = ownSound(name))
            {
                made.push_back(own);
                owned.push_back(own);
            }
            else
                once("there is no sound file " + name + instead);
            continue;
        }
        world::IObjectTemplate* const found = world::objectTemplateManager ? world::objectTemplateManager->getTemplate(name, kSoundTemplate) : 0;
        if (!found)
        {
            once("there is no Sound template " + name + instead);
            continue;
        }
        ISoundObjectTemplate* const sound = static_cast<SoundObjectTemplate*>(found);
        sound->setIsUsed();
        if (sound->impl())
            made.push_back(sound->impl());
    }
    if (made.empty() && m_own && !layers.silent)
        if (ISoundTemplate* const own = ownSound(m_own))
        {
            made.push_back(own);
            owned.push_back(own);
        }
    for (ISoundTemplate* const one : made)
    {
        one->setGlobalEffectLevel(0.0f);            // what muffles the others leaves it alone
        std::unique_ptr<One> layer(new One);
        layer->sound = one->createSound();
        if (!layer->sound)
            continue;
        layer->loops = one->getLoopCount() == 0;
        layer->shaped = one->getVolumeEvaluator() != 0;
        layer->scale.m_sound = layer->sound;
        layer->scale.m_scale = 0.0f;
        layer->sound->setVolumeEvaluator(&layer->scale, &layer->level);
        m_all.push_back(std::move(layer));
    }
    for (ISoundTemplate* const one : owned)
        one->release();
}

void Ring::play(const Layers& layers, float strength, float share)
{
    if (!g_bfSound || !g_bfSound->engine())
        return;
    if (!(strength > 0.0f))
        return stop();
    std::string key = layers.silent ? "none" : "";
    for (const std::string& name : layers.names)
        key += name + ",";
    if (m_all.empty() || key != m_key)
    {
        make(layers);
        m_key = key;
        if (m_all.empty())
        {
            m_all.push_back(std::unique_ptr<One>(new One));             // silence: not looked for again until this state is over
            return;
        }
    }
    for (std::unique_ptr<One>& one : m_all)
    {
        if (!one->sound)
            continue;
        one->level = strength;
        one->scale.m_scale = share * (one->shaped || !one->loops ? 1.0f : strength);
        if (!one->begun || (one->loops && !one->sound->isPlaying()))    // it lost its voice to something louder
        {
            one->begun = true;
            one->sound->play(0);
        }
    }
}

void Ring::stop()
{
    for (std::unique_ptr<One>& one : m_all)
        if (one->sound)
        {
            one->sound->forceStop();
            one->sound->setVolumeEvaluator(0, 0);
            one->sound->release();
        }
    m_all.clear();
    m_key.clear();
}

void hears(float dull, float speed, float gone, float shut, float away)
{
    static float s_now[5] = { 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
    static const char* const kNames[5] = { "hearing-dull", "hearing-speed", "hearing-gone", "hearing-shut", "hearing-far" };
    static const float kRest[5] = { 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
    const float wanted[5] = { dull, speed, gone, shut, away };
    if (!g_bfSound || !g_bfSound->engine())
        return;
    for (int i = 0; i < 5; ++i)
        if (wanted[i] != s_now[i] && (std::fabs(wanted[i] - s_now[i]) > 0.004f || wanted[i] == kRest[i]))
            g_bfSound->engine()->setProperty(kNames[i], s_now[i] = wanted[i]);
}

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
