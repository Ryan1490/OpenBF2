// [CHOSEN, not recovered] See HitSound.h.
#include "../../Core/BuildConfig.h"
#if !DEDICATED

#include "HitSound.h"

#include "../../Core/ClassManager.h"
#include "../../IO/File/FileManager.h"
#include "../../Sound/BfSound.h"
#include "../../Sound/ISoundEvaluator.h"
#include "../../Sound/NullSound.h"
#include "../../Sound/SoundEngine/SoundCategory.h"
#include "../../Sound/SoundObjectTemplate.h"
#include "../../Menu/HealthLoss.h"
#include "../GraphicsSettingsEngine.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>
#include <string>

namespace dice {
namespace hfe {
namespace combat {
namespace hitsound {

namespace {

const char kRules[] = "Menu/Combat.con";                        // of the mod
const char* const kNames[KindCount] = { "body", "head", "kill" };
const char* const kOwn[KindCount] = { "shaders/openbf2_hit_body.wav", "shaders/openbf2_hit_head.wav", "shaders/openbf2_hit_kill.wav" };
const int kVoices = 4;

FixedVolumeEvaluator s_asGiven;

struct Voice { ISound* sound = 0; float volume = 0.0f, pitch = 1.0f; };
struct Sound
{
    ISoundTemplate* made = 0;
    bool   tried = false;
    std::string files;                      // of the mod; "none": nothing is heard
    float  volume = 1.0f;
    Voice  voices[kVoices];
    int    next = 0;
} s_sounds[KindCount];

bool s_ruled = false;
int  s_last = -1;                           // one sound for each picture, the one that says most

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Combat.sound <body|head|kill> <file, or several with commas | none> [<volume>]
// Combat.loss <red> <green> <blue>: 0 to 1, what he has just lost, on the bar of his life
void rule()
{
    s_ruled = true;
    io::IStream* const file = io::fileManager && io::fileManager->fileExists(kRules) ? io::fileManager->open(kRules, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
    if (!file)
        return;
    std::string text(static_cast<std::size_t>((std::min)(65536, (std::max)(0, static_cast<int>(file->getAvailableBytes())))), '\0');
    if (!text.empty())
        text.resize(file->read(&text[0], static_cast<unsigned int>(text.size())));
    file->release();
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream words(line);
        std::string what, which, files;
        float volume = 1.0f;
        if (!(words >> what))
            continue;
        if (lower(what) == "combat.loss")
        {
            float colour[3];
            if (words >> colour[0] >> colour[1] >> colour[2])
                for (int i = 0; i < 3; ++i)
                    hud::healthLoss().colour[i] = (std::max)(0.0f, (std::min)(1.0f, colour[i]));
            continue;
        }
        if (lower(what) != "combat.sound" || !(words >> which >> files))
            continue;
        words >> volume;
        files.erase(std::remove(files.begin(), files.end(), '"'), files.end());
        bool known = false;
        for (int kind = 0; kind < KindCount; ++kind)
            if (lower(which) == kNames[kind])
            {
                known = true;
                s_sounds[kind].files = files;
                s_sounds[kind].volume = (std::max)(0.0f, (std::min)(1.0f, volume));
            }
        if (!known)
            std::fprintf(stderr, "Combat: %s, there is no sound \"%s\"\n", kRules, which.c_str()), std::fflush(stderr);
    }
}

bool prepare(Sound& sound, int kind)
{
    if (sound.tried)
        return sound.made != 0;
    sound.tried = true;
    const std::string files = sound.files.empty() ? kOwn[kind] : sound.files;
    const std::string first = files.substr(0, files.find(','));
    if (lower(files) == "none" || !g_bfSound || !g_bfSound->engine() || !io::fileManager || !io::fileManager->fileExists(first))
        return false;
    ISoundTemplate* const made = g_bfSound->engine()->createTemplate();
    if (!made)
        return false;
    setTemplateFilenames(made, files);
    made->setVolume(1.0f);
    made->setIs3dSound(false);
    made->setLoopCount(1u);
    made->setStopType(0);
    made->setFlags((made->getFlags() & ~static_cast<unsigned int>(soundmix::ClassMask)) | 1u | static_cast<unsigned int>(soundmix::Interface + 1) << soundmix::ClassShift);
    made->setIsUsed();
    int count = 0;
    made->getFilenames(&count);
    for (int i = 0; i < count; ++i)
        made->checkSampleAvailable(i);
    sound.made = made;
    return true;
}

void sounds(int kind)
{
    Sound& sound = s_sounds[kind];
    if (!prepare(sound, kind))
        return;
    Voice& voice = sound.voices[sound.next];
    sound.next = (sound.next + 1) % kVoices;
    if (!voice.sound)
    {
        voice.sound = sound.made->createSound();
        if (!voice.sound)
            return;
        voice.sound->setVolumeEvaluator(&s_asGiven, &voice.volume);
        voice.sound->setPitchEvaluator(&s_asGiven, &voice.pitch);
    }
    const std::string loud = graphics::value(graphics::settingNamed("hit.volume"));
    voice.volume = sound.volume * (loud == "low" ? 0.28f : loud == "high" ? 1.0f : 0.55f);
    voice.sound->play(0);
}

} // anonymous namespace

void play(int kind) { s_last = (std::max)(s_last, (std::max)(0, (std::min)(KindCount - 1, kind))); }

void step()
{
    if (!s_ruled)
        rule();                             // the colour as well, which is seen before anybody is hit
    if (s_last < 0)
        return;
    const int kind = s_last;
    s_last = -1;
    const std::string wanted = graphics::value(graphics::settingNamed("hit.sound"));
    if (wanted == "never" || (wanted == "head" && kind == Body))
        return;
    sounds(kind);
}

void forget()
{
    for (Sound& sound : s_sounds)
    {
        for (Voice& voice : sound.voices)
            if (voice.sound)
            {
                voice.sound->forceStop();
                voice.sound->release();
            }
        if (sound.made)
            sound.made->release();
        sound = Sound();
    }
    s_ruled = false;
    s_last = -1;
}

} // namespace hitsound
} // namespace combat
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
