// [CHOSEN, not recovered] Sound rework of the AIX build: automatic sound categories, the dynamic
// mix, the low-frequency explosion layer and the per-shot variation helpers
// (docs/retail-fixes.md, "Sound rework"). Nothing here exists in BF2Audio.dll.
// Every value is a named sound property, so Sound.con tunes it with sound.setProperty; setting
// "sound-rework" to 0 restores the recovered behaviour.

#ifndef SOUND_SOUNDENGINE_SOUNDMIX_H
#define SOUND_SOUNDENGINE_SOUNDMIX_H

#include "BfSoundEngine.h"
#include "SoundCategory.h"

#include <cmath>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace soundmix {

// What a category does to its sounds. One knob, "sound-impact", scales gain, range, bass and duck.
enum CategoryProperty
{
    Priority = 0,       // multiplies the voice priority of a 3D sound
    MaxInstances,       // finite plays of one file sounding together, 0 = unlimited
    Width,              // source radius as a fraction of the distance, 0 = a point
    Gain,               // level
    Range,              // scales the distances of the templates
    Bass,               // low end added: a generated layer for explosions, a shelf for the others
    Duck,               // dB the others step back while it sounds
    Yield,              // share of the others' ducking it takes itself
    PropertiesPerCategory
};

inline const char* categoryPropertyName(int p)
{
    static const char* const kNames[PropertiesPerCategory] =
    { "priority", "max-instances", "width", "gain", "range", "bass", "duck", "yield" };
    return kNames[p];
}

inline float categoryDefault(int category, int p)
{
    static const float kDefaults[CategoryCount][PropertiesPerCategory] =
    {   //                prio  max   width  gain   range bass  duck  yield
        /* other      */ { 1.0f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
        /* explosion  */ { 2.0f, 8.0f, 1.15f, 1.25f, 1.6f, 1.0f, 9.0f, 0.0f  },
        /* weapon     */ { 1.5f, 6.0f, 1.0f,  1.6f,  1.25f, 0.0f, 0.0f, 0.5f },
        /* heavy      */ { 1.9f, 6.0f, 1.0f,  1.3f,  1.5f, 0.6f, 2.5f, 0.35f },
        /* cannon     */ { 2.0f, 6.0f, 1.1f,  1.3f,  1.5f, 0.8f, 6.0f, 0.2f  },
        /* launcher   */ { 1.8f, 4.0f, 1.0f,  1.15f, 1.3f, 0.3f, 3.0f, 0.4f  },
        /* handling   */ { 0.6f, 3.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
        /* projectile */ { 1.2f, 4.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
        /* jet        */ { 1.5f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 0.8f  },
        /* heli       */ { 1.5f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 0.8f  },
        /* tank       */ { 1.2f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 0.9f  },
        /* apc        */ { 1.1f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 0.9f  },
        /* antiair    */ { 1.1f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 0.9f  },
        /* jeep       */ { 1.0f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
        /* boat       */ { 1.0f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
        /* vehicle    */ { 1.0f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
        /* footstep   */ { 0.9f, 4.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
        /* death      */ { 1.3f, 4.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 0.7f  },
        /* soldier    */ { 0.7f, 4.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
        /* impact     */ { 0.6f, 4.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
        /* voice      */ { 2.0f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 0.4f  },
        /* interface  */ { 2.0f, 0.0f, 0.0f,  1.0f,  1.0f, 0.0f, 0.0f, 0.0f  },
        /* ambience   */ { 0.5f, 0.0f, 1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 1.0f  },
    };
    return kDefaults[category][p];
}

// The global properties, stored behind the thirty-three recovered ones.
enum Property
{
    Rework = SoundProperties::RetailCount,
    Strength,                   // one knob for the whole dynamic side
    ShotVariationExact,         // a new pitch and volume exactly at the start of every loop pass
    ResumeCutSounds,            // a sound that lost its voice goes on where it would be by now
    LateSoundLimit,             // seconds a finite 3D sound may wait for a voice before it is dropped
    ListenerSmooth,             // placement refreshed for every rendered frame
    SpreadLoad,                 // the 30 Hz update runs in the frame after the simulation step
    SourceWidth,                // scales every category width
    MinVoices,                  // floor under the profile's voice count
    MixDynamic,                 // headroom and ducking
    MixHeadroom,                // dB every sound but explosions gives up
    MixRelease,                 // seconds the others need to come back
    ExplosionMuffle,            // dB of high frequencies lost per doubling of the distance
    ExplosionShock,             // close explosions dull everything for a moment
    ExplosionDelayThreshold,    // metres before the speed of sound delays an explosion
    DistanceLayers,             // one recording of a shot at a time, by distance (SoundTemplate::layerGain)
    DistanceLayersLevel,        // 1 = that one is as loud as all of them were, 0 = its own level
    SharedStreams,              // an .ogg is decoded once for all the voices that play it
    StatStolen, StatCut, StatResumed, StatLate, StatLimited, StatPeakVoices, StatDuck, StatShock, StatLayered,
    AcousticCover, RoomResponse, StableZones, FacadeReturn, StatCover, StatRays, StatReuse,
    StatShockDistance, StatShockPeak,
    EdgeResponse, FacadeDirection, FacadeAxis, FacadeDiagonal,
    WeatherHush, WeatherLoud,   // how much bad weather silences the land, and how loud it is now (SoundCategory.h, underWeather)
    CameraLevel,                // set while the ear is on the camera of a mate, or -1 (SoundCategory.h, throughCamera)
    HearingDull, HearingSpeed, HearingGone,         // docs/stun.md: what a bomb leaves of all sounds but those of the menus; also without the rework
    LocalAmbience, ListenerAir,
    HearingShut, HearingFar,    // docs/stun.md: of all of that, how much of the highs is gone and how weak it is, for who lies there
    CategoryBase
};

struct PropertyDefault { const char* name; float value; };
inline const PropertyDefault* propertyDefaults()
{
    static const PropertyDefault kDefaults[CategoryBase - SoundProperties::RetailCount] =
    {
        { "sound-rework",              0.0f  }, // a mod turns it on in its Settings/Sound.con; the ones below count with it
        { "sound-impact",              1.0f  },
        { "shot-variation-exact",      1.0f  },
        { "resume-cut-sounds",         1.0f  },
        { "late-sound-limit",          0.3f  },
        { "listener-smooth",           1.0f  },
        { "spread-load",               1.0f  },
        { "source-width",              1.0f  },
        { "min-voices",                192.0f },
        { "mix-dynamic",               1.0f  },
        { "mix-headroom",              6.0f  },
        { "mix-release",               0.5f  },
        { "explosion-muffle",          4.0f  },
        { "explosion-shock",           1.0f  },
        { "explosion-delay-threshold", 40.0f },
        { "distance-layers",           1.0f  },
        { "distance-layers-level",     1.0f  },
        { "shared-streams",            1.0f  },
        { "stat-stolen",               0.0f  },
        { "stat-cut",                  0.0f  },
        { "stat-resumed",              0.0f  },
        { "stat-late",                 0.0f  },
        { "stat-limited",              0.0f  },
        { "stat-peak-voices",          0.0f  },
        { "stat-duck",                 0.0f  },
        { "stat-shock",                0.0f  },
        { "stat-layered",              0.0f  },
        { "acoustic-cover",            1.0f  }, // [CHOSEN, not recovered] #16
        { "room-response",             1.0f  },
        { "stable-zones",              1.0f  },
        { "facade-return",             0.0f  },
        { "stat-cover",                0.0f  },
        { "stat-rays",                 0.0f  },
        { "stat-reuse",                0.0f  },
        { "stat-shock-distance",       0.0f  },
        { "stat-shock-peak",           0.0f  },
        { "edge-response",             0.0f  }, // [CHOSEN, not recovered] #16, opt in
        { "facade-direction",          0.0f  },
        { "facade-axis",               0.0f  },
        { "facade-diagonal",           0.0f  },
        { "weather-hush",              1.0f  }, // [CHOSEN, not recovered] docs/weather.md
        { "weather-loud",              0.0f  },
        { "camera-level",              -1.0f }, // [CHOSEN, not recovered] docs/cameras.md
        { "hearing-dull",              0.0f  }, // [CHOSEN, not recovered] docs/stun.md
        { "hearing-speed",             1.0f  },
        { "hearing-gone",              0.0f  },
        { "local-ambience",           1.0f  }, // [CHOSEN, not recovered] #21
        { "listener-air",             1.0f  }, // #21, internal listener state
        { "hearing-shut",             0.0f  }, // [CHOSEN, not recovered] docs/stun.md
        { "hearing-far",              0.0f  },
    };
    return kDefaults;
}
static_assert(CategoryBase + CategoryCount * PropertiesPerCategory == SoundProperties::Count,
              "SoundProperties::Count must cover the rework's properties");

inline float value(int property)        { return g_soundProperties->get(property); }
inline bool  enabled()                  { return value(Rework) >= 0.5f; }
inline bool  enabled(int property)      { return enabled() && value(property) > 0.0f; }
inline float of(int category, int p)    { return value(CategoryBase + category * PropertiesPerCategory + p); }
inline float priority(int category)     { return of(category, Priority); }
inline int   maxInstances(int category) { return (int) of(category, MaxInstances); }
inline float width(int category)        { return of(category, Width) * value(SourceWidth); }
// Neutral while the rework is off.
inline float strength()                 { return enabled() ? value(Strength) : 0.0f; }
inline float gain(int category)         { return 1.0f + (of(category, Gain) - 1.0f) * strength(); }
inline float range(int category)        { return 1.0f + (of(category, Range) - 1.0f) * strength(); }
inline float bass(int category)         { return of(category, Bass) * strength(); }
inline float duck(int category)         { return of(category, Duck) * strength(); }
inline float yield(int category)        { return of(category, Yield); }
inline void  count(int property)        { g_soundProperties->set(property, value(property) + 1.0f); }

inline float decibels(float db)         { return std::pow(10.0f, db / 20.0f); }

// The strength of an explosion, read from the range its author gave it: 0.5 for a small charge
// (10 m to half volume), 1 around 40 m, 1.5 for the largest bombs.
inline float power(float halfVolumeDistance)
{
    const float d = halfVolumeDistance < 1.0f ? 1.0f : halfVolumeDistance;
    const float p = 0.5f + 0.25f * std::log(d / 10.0f) / 0.6931472f;
    return p < 0.5f ? 0.5f : p > 1.5f ? 1.5f : p;
}

// The low end of a firearm: a shelf of up to 8 dB under about 110 Hz, cut into the samples when they
// are loaded, with the peaks rounded off. A loop is run in first so that its end meets its start.
inline void addBass(short* pcm, int frames, int channels, int rate, float amount, bool loops)
{
    const float db = 8.0f * (amount < 1.5f ? amount : 1.5f);
    if (db <= 0.1f || frames <= 0 || rate <= 0)
        return;
    const float A = std::pow(10.0f, db / 40.0f), w = 2.0f * 3.14159265f * 110.0f / (float) rate;
    const float c = std::cos(w), s = std::sin(w) / 2.0f * std::sqrt(2.0f), q = 2.0f * std::sqrt(A) * s;
    const float a0 = (A + 1.0f) + (A - 1.0f) * c + q;
    const float b0 = A * ((A + 1.0f) - (A - 1.0f) * c + q) / a0, b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * c) / a0;
    const float b2 = A * ((A + 1.0f) - (A - 1.0f) * c - q) / a0;
    const float a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * c) / a0, a2 = ((A + 1.0f) + (A - 1.0f) * c - q) / a0;
    for (int ch = 0; ch < channels; ++ch)
    {
        float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;
        int lead = loops ? rate / 5 : 0;
        if (lead > frames)
            lead = frames;
        for (int i = -lead; i < frames; ++i)
        {
            short& at = pcm[(i < 0 ? frames + i : i) * channels + ch];
            const float x = (float) at / 32768.0f;
            const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            if (i < 0)
                continue;
            const float size = std::fabs(y);
            const float out = size <= 0.7f ? size : 0.7f + 0.3f * std::tanh((size - 0.7f) / 0.3f);
            at = (short) ((y < 0.0f ? -out : out) * 32767.0f);
        }
    }
}

// The generated low layer: the file's own content under about 90 Hz, thickened by a short falling
// tone that starts with the blast, then saturated. Mono, at about 5.5 kHz.
inline void buildSub(const short* pcm, int frames, int channels, int rate,
                     std::vector<short>& out, int& outRate)
{
    out.clear();
    const int factor = rate >= 11025 ? rate / 5512 : 1;
    outRate = rate / factor;
    const int wanted = (int) (rate * 1.1f);
    if (frames > wanted)
        frames = wanted;
    const int n = frames / factor;
    if (n < outRate / 5)
        return;
    const float w = 2.0f * 3.14159265f * 90.0f / (float) rate;
    const float alpha = std::sin(w) / (2.0f * 0.7071f), c = std::cos(w), a0 = 1.0f + alpha;
    const float b0 = (1.0f - c) * 0.5f / a0, b1 = (1.0f - c) / a0, a1 = -2.0f * c / a0, a2 = (1.0f - alpha) / a0;
    float x1[2] = {0}, x2[2] = {0}, y1[2] = {0}, y2[2] = {0};
    std::vector<float> low((size_t) n, 0.0f);
    float lowPeak = 0.0f, peak = 0.0f;
    for (int i = 0; i < n * factor; ++i)
    {
        float v = channels == 2 ? (pcm[2 * i] + pcm[2 * i + 1]) * 0.5f : (float) pcm[i];
        v /= 32768.0f;
        if (std::fabs(v) > peak) peak = std::fabs(v);
        for (int k = 0; k < 2; ++k)
        {
            const float y = b0 * v + b1 * x1[k] + b0 * x2[k] - a1 * y1[k] - a2 * y2[k];
            x2[k] = x1[k]; x1[k] = v; y2[k] = y1[k]; y1[k] = y; v = y;
        }
        if (i % factor == 0)
        {
            low[(size_t) (i / factor)] = v;
            if (std::fabs(v) > lowPeak) lowPeak = std::fabs(v);
        }
    }
    if (peak <= 0.0f)
        return;
    // The blast starts where the file first reaches a third of its peak.
    int onset = 0;
    while (onset < n * factor
           && std::fabs(channels == 2 ? (float) pcm[2 * onset] : (float) pcm[onset]) < peak * 32768.0f * 0.33f)
        ++onset;
    onset /= factor;
    const float lowScale = lowPeak > 0.02f ? 1.0f / lowPeak : 0.0f;
    float phase = 0.0f;
    out.resize((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float tone = 0.0f;
        if (i >= onset)
        {
            const float t = (float) (i - onset) / (float) outRate;
            phase += 2.0f * 3.14159265f * (34.0f + 36.0f * std::exp(-t / 0.09f)) / (float) outRate;
            tone = std::sin(phase) * std::exp(-t / 0.28f);
        }
        const float tail = (float) (n - i) / (0.4f * (float) n);
        const float mixed = low[(size_t) i] * lowScale * 0.7f + tone * 0.7f;
        out[(size_t) i] = (short) (std::tanh(mixed * 1.5f) * (tail < 1.0f ? tail : 1.0f) * 30000.0f);
    }
}

} // namespace soundmix
} // namespace hfe
} // namespace dice

#endif // SOUND_SOUNDENGINE_SOUNDMIX_H
