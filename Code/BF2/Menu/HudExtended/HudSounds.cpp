// [CHOSEN, not recovered] See HudSounds.h.
#include "HudSounds.h"

#if !DEDICATED

#include "HudDesk.h"
#include "HudExtended.h"

#include "../../Game/Functions/ModLog.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Sound/BfSound.h"
#include "../../Sound/ISoundEvaluator.h"
#include "../../Sound/NullSound.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

class Level : public ISoundEvaluator
{
public:
    float getValue(float value, int) override { return value; }      // what the voice says itself
};
Level s_level;

struct Voice
{
    ISound* sound = nullptr;
    Part*   part = nullptr;
    float   loud = 1.0f, pitch = 1.0f;
    int     number = 0, rank = 0;
    bool    goesOn = false;
    double  began = 0.0;
};
std::vector<std::unique_ptr<Voice>> s_voices;
Desk                                s_desk;
int                                 s_number = 0;
std::set<std::string>               s_missed;                        // told once

double ofPlayer()                                                    // the volume that he has chosen for his HUD
{
    static const int s_setting = graphics::settingNamed("hud.volume");
    static double    s_value = 1.0, s_read = -1.0;
    if (s_read < 0.0 || clock().now - s_read > 0.5 || clock().now < s_read)
    {
        s_read = clock().now;
        const std::string value = s_setting < 0 ? std::string() : graphics::value(s_setting);
        s_value = value.empty() ? 1.0 : std::max(0.0, std::min(1.0, std::atof(value.c_str())));
    }
    return s_value;
}

double sideOf(const Part& part)
{
    const meme::Rect at = part.area();
    return std::max(-1.0, std::min(1.0, (at.x + 0.5 * at.width) / std::max(1.0f, wholeScreen().right))) * 0.85;
}

void setLevel(Voice& voice, int gravest)
{
    PartSounds* const own = voice.part ? &voice.part->sounds : nullptr;
    const double      quiet = voice.rank < gravest ? 0.3 : 1.0;
    voice.loud = static_cast<float>(ofPlayer() * quiet * (own && own->volume ? std::max(0.0, std::min(4.0, own->volume->value(clock()))) : 1.0));
    voice.pitch = static_cast<float>(own && own->pitch ? std::max(0.3, std::min(2.0, own->pitch->value(clock()))) : 1.0);
    const double side = !own ? 0.0 : own->side ? std::max(-1.0, std::min(1.0, own->side->value(clock()))) : own->sideOfPlace ? sideOf(*voice.part) : 0.0;
    voice.sound->setSide(static_cast<float>(side));
}

int speak(Part* part, const std::string& name, bool goesOn)
{
    if (!g_bfSound || name.empty())
        return 0;
    ISound* const         declared = g_bfSound->getSoundId(name) == -1 ? nullptr : g_bfSound->getSound(name);
    ISoundTemplate* const made = declared ? declared->getTemplate() : nullptr;
    if (!made)
    {
        if (s_missed.insert(name).second)
            modlog::wrong("HUD: there is no sound \"%s\"%s%s: Sound.addSound declares one", name.c_str(), part ? ", of " : "", part ? part->name.c_str() : "");
        return 0;
    }
    const int rank = part ? part->sounds.rank : 0;
    if (s_voices.size() >= 24 || !s_desk.begin(name, rank, part ? part->sounds.gap : 0.0, clock().now))
        return 0;
    ISound* const own = made->createSound();
    if (!own)
        return 0;
    std::unique_ptr<Voice> voice(new Voice);
    voice->sound = own;
    voice->part = part;
    voice->rank = rank;
    voice->goesOn = goesOn;
    voice->number = ++s_number;
    voice->began = clock().now;
    own->setSoundFlags(declared->getSoundFlags());
    own->setVolumeEvaluator(&s_level, &voice->loud);
    own->setPitchEvaluator(&s_level, &voice->pitch);
    setLevel(*voice, rank);
    own->play();
    static const bool s_tells = std::getenv("OPENBF2_MENU_TRACE") != nullptr;
    if (s_tells)
        std::fprintf(stderr, "HUD: sound %s%s, loud %.2f, pitch %.2f\n", name.c_str(), goesOn ? ", goes on" : "", voice->loud, voice->pitch), std::fflush(stderr);
    s_voices.push_back(std::move(voice));
    return s_number;
}

void ends(Voice& voice)
{
    voice.sound->stop();
    voice.sound->release();
    voice.sound = nullptr;
}

void stop(int number)
{
    for (size_t i = 0; i < s_voices.size(); ++i)
        if (s_voices[i]->number == number)
        {
            ends(*s_voices[i]);
            s_voices.erase(s_voices.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
}

} // anonymous namespace

void soundsOf(Part& part, PartSounds& sounds, bool seen)
{
    const std::string value = part.shows();
    for (PartSounds::One& one : sounds.all)
    {
        const bool changed = sounds.known && value != sounds.value;
        switch (one.when)
        {
        case PartSounds::When::Show:
            if (sounds.known && seen && !sounds.was)
                speak(&part, one.sound, false);
            break;
        case PartSounds::When::Hide:
            if (sounds.known && !seen && sounds.was)
                speak(&part, one.sound, false);
            break;
        case PartSounds::When::Change:
            if (changed && seen && sounds.was)
                speak(&part, one.sound, false);
            break;
        case PartSounds::When::On:
            if (one.event->count != one.seen && sounds.known && seen)
                speak(&part, one.sound, false);
            one.seen = one.event->count;
            break;
        case PartSounds::When::While:
        {
            const bool on = seen && one.is->isTrue(clock());
            if (on && !one.voice)
                one.voice = speak(&part, one.sound, true);
            else if (!on && one.voice)
            {
                stop(one.voice);
                one.voice = 0;
            }
            break;
        }
        }
    }
    sounds.known = true;
    sounds.was = seen;
    sounds.value = value;
}

void playFor(Part* part, const std::string& sound) { speak(part, sound, false); }

void stepVoices()
{
    int gravest = -1000;
    for (const std::unique_ptr<Voice>& voice : s_voices)
        gravest = std::max(gravest, voice->rank);
    for (size_t i = 0; i < s_voices.size();)
    {
        Voice& voice = *s_voices[i];
        if (!voice.sound->isPlaying() && clock().now - voice.began > 0.15)
        {
            if (!voice.goesOn)
            {
                ends(voice);
                s_voices.erase(s_voices.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            voice.began = clock().now;                               // again, for as long as it is true
            voice.sound->play();
        }
        setLevel(voice, gravest);
        s_desk.heard(voice.rank, clock().now + 0.1);
        ++i;
    }
}

void silence()
{
    for (const std::unique_ptr<Voice>& voice : s_voices)
        ends(*voice);
    s_voices.clear();
    s_desk.forget();
    s_missed.clear();
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
