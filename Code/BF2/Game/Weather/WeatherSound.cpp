// [CHOSEN, not recovered] docs/weather.md
#if !DEDICATED

#include "WeatherSound.h"

#include "WeatherEngine.h"
#include "../Functions/ModLog.h"
#include "WeatherGround.h"

#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IPlayerControlObjectTemplate.h"
#include "../../Core/ClassManager.h"
#include "../../Core/Ids.h"
#include "../../IO/File/FileManager.h"
#include "../../Math/Vec3.h"
#include "../../Physics/Heightmap.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Sound/BfSound.h"
#include "../../Sound/ISoundEvaluator.h"
#include "../../Sound/NullSound.h"
#include "../../Sound/SoundEngine/SoundCategory.h"
#include "../../Sound/SoundObjectTemplate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace weather {

namespace {

const double kSpeed = 340.0;            // of sound, metres per second
const float  kAside = 100.0f;           // metres from the ear at which thunder is played, for its direction alone
const float  kLong = 0.6f;              // seconds in which a loop comes near to where it should be

float bounded(float value, float low, float high) { return value < low ? low : value > high ? high : value; }
float within(float value, float low, float high) { return bounded((value - low) / (high - low), 0.0f, 1.0f); }

// Each play has a volume and a pitch of its own: those of a template are shared by everything that plays it.
FixedVolumeEvaluator s_asGiven;

// --- the recordings ---

const char* const kOwnFiles[SoundCount] = {
    "shaders/openbf2_thunder_near1.wav,shaders/openbf2_thunder_near2.wav,shaders/openbf2_thunder_near3.wav",
    "shaders/openbf2_thunder_middle1.wav,shaders/openbf2_thunder_middle2.wav,shaders/openbf2_thunder_middle3.wav",
    "shaders/openbf2_thunder_far1.wav,shaders/openbf2_thunder_far2.wav,shaders/openbf2_thunder_far3.wav",
    "shaders/openbf2_rain_light.ogg", "shaders/openbf2_rain_heavy.ogg", "shaders/openbf2_rain_roof.ogg", "shaders/openbf2_rain_metal.ogg",
    "shaders/openbf2_wind_light.ogg", "shaders/openbf2_wind_strong.ogg", "shaders/openbf2_sand.ogg",
    "shaders/openbf2_step_snow1.wav,shaders/openbf2_step_snow2.wav,shaders/openbf2_step_snow3.wav,shaders/openbf2_step_snow4.wav",
    "shaders/openbf2_prone_snow1.wav,shaders/openbf2_prone_snow2.wav"
};

// Made when it is wanted, its files read one per step: a level without weather loads nothing.
struct Recorded
{
    std::string files;                  // as they were asked for; "": not looked for yet
    ISoundTemplate* sound;
    float volume, pitch;                // of the mod
    int   read, count;                  // of the files

    Recorded() : sound(0), volume(1.0f), pitch(1.0f), read(0), count(0) {}
    bool ready() const { return sound && read >= count; }
    bool settled() const { return sound ? read >= count : !files.empty(); }     // or there is nothing to be had
};

// Those of the files that there are. The engine's own are missing where its shaders are switched off, which is no news.
std::string present(const std::string& files)
{
    std::string found;
    for (size_t at = 0; at < files.size();)
    {
        const size_t end = (std::min)(files.find(',', at), files.size());
        const std::string name = files.substr(at, end - at);
        at = end + 1;
        if (io::fileManager && io::fileManager->fileExists(name))
            found += (found.empty() ? "" : ",") + name;
        else if (name.compare(0, 16, "shaders/openbf2_") != 0)
        {
            modlog::wrong("Weather: there is no %s", name.c_str());
            std::fflush(stderr);
        }
    }
    return found;
}

soundmix::Category categoryOf(int role) { return role >= StepInSnow && role < SoundCount ? soundmix::Footstep : soundmix::Ambience; }

void forget(Recorded& recorded)
{
    if (recorded.sound)
        recorded.sound->release();
    recorded = Recorded();
}

// False: this step has read a file, the next one goes on.
bool prepare(Recorded& recorded, const Recording& recording, int role, const char* instead = 0)
{
    if (recorded.settled())
        return true;
    if (!recorded.sound)
    {
        const bool none = recording.volume <= 0.0f;
        recorded.files = none ? "none" : recording.files;
        recorded.volume = recording.volume;
        recorded.pitch = recording.pitch;
        std::string there = none ? std::string() : present(recording.files);
        if (there.empty() && instead && !none)
        {
            there = present(instead);
            recorded.volume = recorded.pitch = 1.0f;
        }
        const bool mono = role <= ThunderFar || role >= StepInSnow;
        ISoundTemplate* const sound = there.empty() ? 0 : g_bfSound->engine()->createTemplate();
        if (!sound)
            return true;
        setTemplateFilenames(sound, there);
        sound->getFilenames(&recorded.count);
        // (That of a loop and of thunder goes with the weather and is set for each: `volume` and `pitch` are in it.)
        sound->setVolume(role >= StepInSnow ? recorded.volume : 1.0f);
        sound->setPitch(role >= StepInSnow ? recorded.pitch : 1.0f);
        sound->setIs3dSound(mono);
        sound->setMinDistance(role <= ThunderFar ? 2.0f * kAside : 2.0f);
        sound->setHalfVolumeDistance(role <= ThunderFar ? 8.0f * kAside : 9.0f);
        sound->setLoopCount(mono ? 1u : 0u);
        sound->setStopType(0);
        // It stays when the sounds of the level go, like those of the menu; the rest is its place in the mix.
        sound->setFlags((sound->getFlags() & ~static_cast<unsigned int>(soundmix::ClassMask)) | 1u |
                        static_cast<unsigned int>(categoryOf(role) + 1) << soundmix::ClassShift);
        sound->setIsUsed();
        recorded.sound = sound;
        return recorded.count <= 0;
    }
    int count = 0;
    const char** const names = recorded.sound->getFilenames(&count);
    if (names && names[recorded.read] && *names[recorded.read])
        recorded.sound->checkSampleAvailable(recorded.read);
    ++recorded.read;
    return false;
}

Recorded s_recorded[SoundCount];

// What the mod or the map has for it; without files: the engine's own, as loud as they want it.
Recording ownOr(int role)
{
    const Recording* const given = file().sound(static_cast<Sound>(role));
    Recording one = given ? *given : Recording();
    if (one.files.empty())
        one.files = kOwnFiles[role];
    return one;
}

// --- the loops ---

struct Loop
{
    ISound* sound;
    float volume, wanted, pitch, wantedPitch;
    bool  playing;

    Loop() : sound(0), volume(0.0f), wanted(0.0f), pitch(1.0f), wantedPitch(1.0f), playing(false) {}
};

void stop(Loop& loop)
{
    if (loop.sound)
    {
        loop.sound->forceStop();
        loop.sound->release();
    }
    loop = Loop();
}

void run(Loop& loop, const Recorded& recorded, float seconds)
{
    if (loop.wanted < 0.003f && !loop.playing)
        return;
    if (!loop.sound)
    {
        if (!recorded.ready())
            return;
        loop.sound = recorded.sound->createSound();
        if (!loop.sound)
            return;
        loop.sound->setVolumeEvaluator(&s_asGiven, &loop.volume);
        loop.sound->setPitchEvaluator(&s_asGiven, &loop.pitch);
        loop.pitch = loop.wantedPitch * recorded.pitch;
    }
    const float share = 1.0f - std::exp(-seconds / (0.4f * kLong));
    loop.volume += (loop.wanted * recorded.volume - loop.volume) * share;
    loop.pitch += (loop.wantedPitch * recorded.pitch - loop.pitch) * share;
    if (!loop.playing)
    {
        loop.playing = true;
        loop.sound->play(0);
    }
    else if (loop.wanted < 0.003f && loop.volume < 0.003f)
    {
        loop.sound->stop();
        loop.playing = false;
        loop.volume = 0.0f;
    }
    else if (!loop.sound->isPlaying())
        loop.sound->play(0);            // it lost its voice to something louder
}

Loop s_loops[SoundCount];               // LightRainLoop to SandLoop of them

struct Added                            // by a mod, to a kind of weather of its own
{
    std::string files;
    Recorded recorded;
    Loop loop;
};
std::vector<Added*> s_added;

// --- where the ear is ---

const int kLines = 8;                   // one of them per step: all in a quarter of a second
struct
{
    Vec3  at;
    bool  known = false;
    int   next = 0;
    bool  open[kLines];
    float height = 0.0f;                // of what is straight above
    bool  metal = false;
    float sky = 1.0f, roof = 0.0f, sheet = 0.0f, cabin = 0.0f;      // 0 to 1, in no hurry
} s_ear;

void look(int line)
{
    // Straight up, and seven that lean by fifty degrees: rain is heard through a window and beside an eave.
    const float turn = 6.2831853f * static_cast<float>(line) / static_cast<float>(kLines - 1);
    const Vec3 way = line == 0 ? Vec3{ 0.0f, 40.0f, 0.0f } : Vec3{ 30.0f * std::cos(turn), 25.0f, 30.0f * std::sin(turn) };
    float at = 0.0f;
    bool metal = false;
    s_ear.open[line] = lineIsOpen(s_ear.at, way, at, metal);
    if (line == 0)
    {
        s_ear.height = at;
        s_ear.metal = metal;
    }
}

// The player sits inside of a vehicle that is closed: what its template says to the sounds of outside.
bool inCabin()
{
    world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!player || !player->hasFirstPersonView() || !player->getVehicle())
        return false;
    const world::IObjectTemplate* const seat = player->getVehicle()->getTemplate();
    const world::IPlayerControlObjectTemplate* const control = seat ? static_cast<const world::IPlayerControlObjectTemplate*>(
        const_cast<world::IObjectTemplate*>(seat)->queryInterface(world::IID_IPlayerControlObjectTemplate)) : 0;
    return control && control->getListenerObstruction() > 0.01f;
}

void listen(const Vec3& ear, float seconds)
{
    const float x = ear.x - s_ear.at.x, y = ear.y - s_ear.at.y, z = ear.z - s_ear.at.z;
    const bool jumped = !s_ear.known || x * x + y * y + z * z > 25.0f;
    s_ear.at = ear;
    if (jumped)
        for (int i = 0; i < kLines; ++i)
            look(i);
    else
    {
        look(s_ear.next);
        s_ear.next = (s_ear.next + 1) % kLines;
    }
    float open = s_ear.open[0] ? 0.4f : 0.0f;
    for (int i = 1; i < kLines; ++i)
        open += s_ear.open[i] ? 0.6f / (kLines - 1) : 0.0f;
    const float roof = s_ear.open[0] ? 0.0f : 1.0f / (1.0f + s_ear.height / 8.0f);
    const float share = jumped ? 1.0f : 1.0f - std::exp(-seconds / 0.35f);
    s_ear.known = true;
    s_ear.sky += (open - s_ear.sky) * share;
    s_ear.roof += ((s_ear.metal ? 0.0f : roof) - s_ear.roof) * share;
    s_ear.sheet += ((s_ear.metal ? roof : 0.0f) - s_ear.sheet) * share;
    s_ear.cabin += ((inCabin() ? 1.0f : 0.0f) - s_ear.cabin) * share;
}

// --- the thunder ---

const int kVoices = 3;                  // of each distance, for thunder that overlaps
const float kUpTo[3] = { 700.0f, 2200.0f, 9000.0f };        // metres

struct Voice
{
    ISound* sound;
    float volume, pitch;
};
Voice s_voices[3][kVoices];

struct Coming
{
    double time;                        // of the weather's clock, when it is heard
    float  x, z, distance, strength;
    unsigned number;
};
std::vector<Coming> s_coming;
double s_until = -1.0;                  // the lightning up to then has been looked at
float  s_swallowed = 0.0f;              // of a sound, by each metre between it and the ear
float  s_loud = 0.0f;                   // what the engine was told of it

// Birds and insects are quiet while it rains, snows or blows hard, and what a place sounds like goes under (SoundCategory.h, underWeather).
float loudOf(const Levels& here, float wind)
{
    return (std::max)((std::max)(0.95f * within(here.rain, 0.05f, 0.5f), 0.75f * within(here.snow, 0.05f, 0.5f)),
                      (std::max)(within(here.sand, 0.05f, 0.4f), within(wind, 7.0f, 14.0f)));
}

// Told again now and then: the engine may have been started anew.
void tell(float loud)
{
    static int s_steps = 0;
    if (++s_steps < 30 && (loud == s_loud || (std::fabs(loud - s_loud) < 0.01f && loud > 0.0f && loud < 1.0f)))
        return;
    s_steps = 0;
    s_loud = loud;
    g_bfSound->engine()->setProperty("weather-loud", loud);
}

void clap(const Coming& one, const Vec3& ear)
{
    const int range = one.distance < kUpTo[0] ? 0 : one.distance < kUpTo[1] ? 1 : 2;
    const Recorded& recorded = s_recorded[ThunderNear + range];
    if (!recorded.ready())
        return;
    // One that is rolling is never cut short nor touched: with none free, this one goes unheard.
    Voice* voice = 0;
    for (Voice& each : s_voices[range])
        if (!each.sound || !each.sound->isPlaying())
            voice = &each;
    if (!voice)
        return;
    if (!voice->sound)
    {
        voice->sound = recorded.sound->createSound();
        if (!voice->sound)
            return;
        voice->sound->setVolumeEvaluator(&s_asGiven, &voice->volume);
        voice->sound->setPitchEvaluator(&s_asGiven, &voice->pitch);
    }
    const float quieter = 1.0f / (1.0f + std::pow(one.distance / 1800.0f, 1.2f));
    const float inside = (0.45f + 0.55f * s_ear.sky) * (1.0f - 0.5f * s_ear.cabin);
    voice->volume = bounded(recorded.volume * quieter * (0.65f + 0.35f * one.strength) * inside, 0.0f, 1.0f);
    voice->pitch = recorded.pitch * (0.88f + 0.22f * static_cast<float>((one.number >> 5) & 255u) / 255.0f);
    const float x = one.x - ear.x, z = one.z - ear.z;
    const float away = (std::max)(1.0f, std::sqrt(x * x + z * z));
    const Vec3 place = { ear.x + kAside * x / away, ear.y + 0.4f * kAside, ear.z + kAside * z / away };
    voice->sound->playAt(place);
}

void thunder(const Weather& weather, const Vec3& ear, float area)
{
    const double now = weather.now();
    if (area <= 0.0f)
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
        const float x = one.x - ear.x, z = one.z - ear.z;
        one.distance = std::sqrt(x * x + z * z + 300.0f * 300.0f * (strike.inside ? 4.0f : 0.02f));
        one.strength = strike.strength;
        one.number = strike.number;
        one.time = strike.time + one.distance / kSpeed;
        if (one.distance < kUpTo[2] && s_coming.size() < 32u)
            s_coming.push_back(one);
    }
    for (size_t i = 0; i < s_coming.size();)
        if (s_coming[i].time > now)
            ++i;
        else
        {
            const Coming one = s_coming[i];
            s_coming.erase(s_coming.begin() + i);
            clap(one, ear);
        }
}

world::IHeightmapCluster* cluster()
{
    IBase* const found = classManager ? classManager->getSingleton(std::string("HeightmapCluster")) : 0;
    return static_cast<world::IHeightmapCluster*>(static_cast<void*>(found));
}

// Those that the mod gives the weather that goes and the one that comes.
void added(const Weather& weather, float share, float outside)
{
    for (Added* one : s_added)
        one->loop.wanted = 0.0f;
    const Kind of[2] = { weather.state().last, weather.state().kind };
    for (int i = 0; i < 2; ++i)
    {
        const Look* const look = weather.active() ? file().lookOf(kinds(), of[i]) : 0;
        for (size_t j = 0; look && j < look->loops.size(); ++j)
        {
            Added* there = 0;
            for (Added* one : s_added)
                if (one->files == look->loops[j].files)
                    there = one;
            if (!there)
            {
                s_added.push_back(new Added);
                there = s_added.back();
                there->files = look->loops[j].files;
            }
            if (!prepare(there->recorded, look->loops[j], LightRainLoop))
                continue;
            there->loop.wanted = (std::min)(1.0f, there->loop.wanted + (i ? share : 1.0f - share) * outside);
        }
    }
}

bool playable() { return g_bfSound && g_bfSound->engine() && g_bfSound->engine()->isInitialized(); }

} // namespace

namespace sounds {

void silence()
{
    for (Loop& loop : s_loops)
        stop(loop);
    for (auto& range : s_voices)
        for (Voice& voice : range)
        {
            if (voice.sound)
            {
                voice.sound->forceStop();
                voice.sound->release();
            }
            voice = Voice();
        }
    for (Added* one : s_added)
    {
        stop(one->loop);
        forget(one->recorded);
        delete one;
    }
    s_added.clear();
    s_coming.clear();
    s_until = -1.0;
    s_ear.known = false;
    s_swallowed = 0.0f;
}

void levelBegins()
{
    silence();
    for (int role = 0; role < SoundCount; ++role)
    {
        const Recording now = ownOr(role);
        Recorded& before = s_recorded[role];
        if (before.files.empty())
            continue;
        if (before.files != now.files || now.volume <= 0.0f)
            forget(before);
        else
        {
            before.volume = now.volume;
            before.pitch = now.pitch;
            if (before.sound && role >= StepInSnow)
            {
                before.sound->setVolume(now.volume);
                before.sound->setPitch(now.pitch);
            }
        }
    }
}

void step(const Weather& weather, float half, float area, float seconds)
{
    if (!playable())
        return;
    if (!weather.active())
    {
        s_coming.clear();
        s_until = -1.0;
        for (Loop& loop : s_loops)
            loop.wanted = 0.0f;
        added(weather, 1.0f, 0.0f);
        s_swallowed = 0.0f;
        tell(0.0f);
    }
    const Vec3* const ear = g_bfSound->engine()->getListenerPosition();
    if (!ear)
        return;
    if (weather.active())
    {
        bool reads = false;
        for (int role = 0; role < SoundCount && !reads; ++role)
            reads = !s_recorded[role].settled() && !prepare(s_recorded[role], ownOr(role), role, kOwnFiles[role]);
        listen(*ear, seconds);

        const float x = half > 0.0f ? ear->x / half : 0.0f, z = half > 0.0f ? ear->z / half : 0.0f;
        const Levels here = weather.levelsAt(placeOf(*ear));
        float wind = 0.0f, from = 0.0f;
        weather.windAt(weather.now(), wind, from);
        const float gust = weather.gustAt(weather.now());
        world::IHeightmapCluster* const ground = cluster();
        const float water = ground && ground->getWaterLevelInWorldCoords(ear->x, ear->z) > ear->y ? 0.12f : 1.0f;

        // What gets in: rain is loud, wind and sand find every gap.
        const float rain = water * (0.16f + 0.84f * s_ear.sky) * (1.0f - 0.85f * s_ear.cabin);
        const float air = water * (0.35f + 0.65f * s_ear.sky) * (1.0f - 0.7f * s_ear.cabin);
        const float falls = std::sqrt(bounded(here.rain, 0.0f, 1.0f));
        s_loops[LightRainLoop].wanted = rain * (0.75f * within(here.rain, 0.0f, 0.4f) * (1.0f - 0.5f * within(here.rain, 0.5f, 1.0f)));
        s_loops[HeavyRainLoop].wanted = rain * (0.95f * within(here.rain, 0.3f, 1.0f));
        s_loops[RoofRainLoop].wanted = 0.8f * water * falls * s_ear.roof * (1.0f - s_ear.cabin);
        s_loops[MetalRainLoop].wanted = 0.8f * water * falls * (std::max)(s_ear.sheet * (1.0f - s_ear.cabin), s_ear.cabin);
        s_loops[LightWindLoop].wanted = air * 0.55f * within(wind, 1.0f, 7.0f) * (1.0f - 0.7f * within(wind, 9.0f, 18.0f));
        s_loops[StrongWindLoop].wanted = air * 0.85f * within(wind, 7.0f, 19.0f);
        s_loops[SandLoop].wanted = air * 0.8f * here.sand;
        s_loops[LightWindLoop].wantedPitch = s_loops[StrongWindLoop].wantedPitch = 0.92f + 0.16f * gust;
        const State& state = weather.state();
        const float cover = state.coverBefore + (state.cover - state.coverBefore) * weather.fallenAt(x, z);
        tell(loudOf(here, wind));
        s_swallowed = 0.0022f * cover + 0.0012f * here.snow + 0.0015f * here.fog + 0.002f * here.sand;
        thunder(weather, *ear, area);
        added(weather, weather.changeAt(x, z), air);
    }
    for (int role = LightRainLoop; role <= SandLoop; ++role)
        run(s_loops[role], s_recorded[role], seconds);
    for (Added* one : s_added)
        run(one->loop, one->recorded, seconds);
}

float muffled(float distance) { return (std::min)(0.6f, s_swallowed * distance); }

bool hasStepInSnow(int pose)
{
    return pose >= 0 && pose <= 3 && s_recorded[pose == 2 ? ProneInSnow : StepInSnow].ready();
}

ISound* stepInSnow(int pose, world::IObject* soldier)
{
    static const float kVolume[4] = { 0.5f, 0.28f, 0.4f, 0.75f };
    if (!playable() || !hasStepInSnow(pose))
        return 0;
    const Recorded& recorded = s_recorded[pose == 2 ? ProneInSnow : StepInSnow];
    ISound* const sound = g_bfSound->createSound(recorded.sound, soldier);
    if (sound)
        sound->setVolumeEvaluator(&s_asGiven, &kVolume[pose]);
    return sound;
}

} // namespace sounds
} // namespace weather
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
