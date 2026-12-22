// [CHOSEN, not recovered] docs/weather.md
#if !DEDICATED

#include "WeatherSound.h"

#include "Weather.h"

#include "../../Core/ClassManager.h"
#include "../../IO/File/FileManager.h"
#include "../../Math/Vec3.h"
#include "../../Physics/Heightmap.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Sound/BfSound.h"
#include "../../Sound/NullSound.h"
#include "../../Sound/SoundObjectTemplate.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace weather {

namespace {

const double kSpeed = 340.0;            // of sound, metres per second
const float  kAside = 100.0f;           // metres from the ear at which it is played, for its direction alone

struct Voice
{
    const char* file;
    float upTo;                         // metres
    float volume;
    ISoundTemplate* sound;
    ISound* playing[2];                 // two may overlap
    int next;
};
Voice s_voices[3] = {
    { "shaders/openbf2_thunder_near.wav", 700.0f, 1.0f, 0, { 0, 0 }, 0 },
    { "shaders/openbf2_thunder_middle.wav", 2200.0f, 0.8f, 0, { 0, 0 }, 0 },
    { "shaders/openbf2_thunder_far.wav", 9000.0f, 0.55f, 0, { 0, 0 }, 0 },
};

struct Coming
{
    double time;                        // of the weather's clock, when it is heard
    float  x, z, distance, strength;
    unsigned number;
};
std::vector<Coming> s_coming;
double s_until = -1.0;                  // the lightning up to then has been looked at

} // namespace

float areaOfLevel()
{
    IBase* const found = classManager ? classManager->getSingleton(std::string("HeightmapCluster")) : 0;
    world::IHeightmapCluster* const cluster = static_cast<world::IHeightmapCluster*>(static_cast<void*>(found));
    world::IHeightmap* const tile = cluster ? cluster->getHeightmapInSector(0, 0) : 0;
    if (!tile)
        return 0.0f;
    const float half = 0.5f * static_cast<float>(tile->getHighBoundaryX() - tile->getLowBoundaryX());
    return half > 0.0f ? (std::min)(5000.0f, (std::max)(900.0f, 1.25f * half)) : 0.0f;
}

namespace thunder {

void levelBegins()
{
    s_coming.clear();
    s_until = -1.0;
    if (!g_bfSound || !g_bfSound->engine() || !g_bfSound->engine()->isInitialized())
        return;
    for (Voice& voice : s_voices)
    {
        // Without the engine's archive (+engineShaders 0) there is neither lightning nor thunder.
        if (voice.sound || !io::fileManager || !io::fileManager->fileExists(std::string(voice.file)))
            continue;
        ISoundTemplate* const sound = g_bfSound->engine()->createTemplate();
        if (!sound)
            return;
        setTemplateFilenames(sound, voice.file);
        sound->setVolume(voice.volume);
        sound->setIs3dSound(true);
        sound->setMinDistance(2.0f * kAside);
        sound->setHalfVolumeDistance(8.0f * kAside);
        sound->setLoopCount(1);
        sound->setStopType(0);
        sound->setFlags(sound->getFlags() | 1u);    // stays when the level goes, like the sounds of the menu
        sound->setIsUsed();
        voice.sound = sound;
        voice.playing[0] = sound->createSound();
        voice.playing[1] = sound->createSound();
    }
}

void step(const Weather& weather, float area)
{
    const double now = weather.now();
    if (!weather.active() || area <= 0.0f || !g_bfSound || !s_voices[0].sound)
    {
        s_coming.clear();
        s_until = -1.0;
        return;
    }
    const Vec3* const ear = g_bfSound->engine()->getListenerPosition();
    if (!ear)
        return;
    if (s_until < 0.0 || now < s_until || now - s_until > 5.0)
        s_until = now;                  // the clock has been set
    std::vector<Strike> strikes;
    weather.strikes(s_until, now, strikes);
    s_until = now;
    for (const Strike& strike : strikes)
    {
        Coming one;
        one.x = strike.x * area;
        one.z = strike.z * area;
        const float x = one.x - ear->x, z = one.z - ear->z;
        one.distance = std::sqrt(x * x + z * z + 300.0f * 300.0f * (strike.inside ? 4.0f : 0.02f));
        one.strength = strike.strength;
        one.number = strike.number;
        one.time = strike.time + one.distance / kSpeed;
        if (one.distance < s_voices[2].upTo && s_coming.size() < 32u)
            s_coming.push_back(one);
    }
    for (size_t i = 0; i < s_coming.size();)
    {
        if (s_coming[i].time > now)
        {
            ++i;
            continue;
        }
        const Coming one = s_coming[i];
        s_coming.erase(s_coming.begin() + i);
        Voice& voice = one.distance < s_voices[0].upTo ? s_voices[0] : one.distance < s_voices[1].upTo ? s_voices[1] : s_voices[2];
        ISound* const sound = voice.playing[voice.next];
        voice.next ^= 1;
        if (!sound)
            continue;
        const float x = one.x - ear->x, z = one.z - ear->z;
        const float away = (std::max)(1.0f, std::sqrt(x * x + z * z));
        const Vec3 place = { ear->x + kAside * x / away, ear->y + 0.4f * kAside, ear->z + kAside * z / away };
        voice.sound->setPitch(0.86f + 0.24f * static_cast<float>((one.number >> 5) & 255) / 255.0f);
        voice.sound->setVolume(voice.volume * (0.6f + 0.4f * one.strength));
        sound->stop();
        sound->playAt(place);
    }
}

} // namespace thunder

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
