// [CHOSEN, not recovered] Sound rework of the AIX build: automatic sound categories, the dynamic
// mix, the low-frequency explosion layer and the per-shot variation helpers
// (docs/retail-fixes.md, "Sound rework"). Nothing here exists in BF2Audio.dll.
// Every value is a named sound property, so Sound.con tunes it with sound.setProperty; setting
// "sound-rework" to 0 restores the recovered behaviour.

#ifndef SOUND_SOUNDENGINE_SOUNDMIX_H
#define SOUND_SOUNDENGINE_SOUNDMIX_H

#include "BfSoundEngine.h"

#include <cmath>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace soundmix {

enum Category
{
    Other = 0, Explosion, Weapon, Aircraft, Vehicle, Soldier, Impact, Voice, Interface, Ambience,
    CategoryCount
};

struct CategoryDefaults
{
    const char* name;
    float       priority;       // multiplies the voice priority of a 3D sound
    float       maxInstances;   // finite plays of one file sounding together, 0 = unlimited
    float       width;          // source radius as a fraction of the distance, 0 = a point
};

inline const CategoryDefaults& defaultsFor(int category)
{
    static const CategoryDefaults kDefaults[CategoryCount] =
    {
        { "other",     1.0f, 0.0f, 1.0f },
        { "explosion", 2.0f, 8.0f, 1.15f },
        { "weapon",    1.5f, 6.0f, 1.0f },
        { "aircraft",  1.5f, 0.0f, 1.0f },
        { "vehicle",   1.0f, 0.0f, 1.0f  },
        { "soldier",   0.7f, 4.0f, 1.0f  },
        { "impact",    0.6f, 4.0f, 1.0f  },
        { "voice",     2.0f, 0.0f, 1.0f  },
        { "interface", 2.0f, 0.0f, 0.0f  },
        { "ambience",  0.5f, 0.0f, 1.0f  },
    };
    return kDefaults[category];
}

// The global properties, stored behind the thirty-three recovered ones.
enum Property
{
    Rework = SoundProperties::RetailCount,
    ShotVariationExact,         // a new pitch and volume exactly at the start of every loop pass
    ResumeCutSounds,            // a sound that lost its voice goes on where it would be by now
    LateSoundLimit,             // seconds a finite 3D sound may wait for a voice before it is dropped
    ListenerSmooth,             // placement refreshed for every rendered frame
    SpreadLoad,                 // the 30 Hz update runs in the frame after the simulation step
    SourceWidth,                // scales every category width
    MinVoices,                  // floor under the profile's voice count
    MixDynamic,                 // headroom and ducking
    MixHeadroom,                // dB every sound but explosions gives up
    MixDuck,                    // dB the strongest explosion takes from the others
    MixRelease,                 // seconds the others need to come back
    ExplosionGain,
    ExplosionRange,             // scales the distances of explosions
    ExplosionSub,               // level of the generated low layer
    ExplosionMuffle,            // dB of high frequencies lost per doubling of the distance
    ExplosionShock,             // close explosions dull everything for a moment
    ExplosionDelayThreshold,    // metres before the speed of sound delays an explosion
    StatStolen, StatResumed, StatLate, StatLimited, StatPeakVoices, StatDuck, StatShock,
    CategoryBase
};
enum { PropertiesPerCategory = 3 };

struct PropertyDefault { const char* name; float value; };
inline const PropertyDefault* propertyDefaults()
{
    static const PropertyDefault kDefaults[CategoryBase - SoundProperties::RetailCount] =
    {
        { "sound-rework",              1.0f  },
        { "shot-variation-exact",      1.0f  },
        { "resume-cut-sounds",         1.0f  },
        { "late-sound-limit",          0.3f  },
        { "listener-smooth",           1.0f  },
        { "spread-load",               1.0f  },
        { "source-width",              1.0f  },
        { "min-voices",                128.0f },
        { "mix-dynamic",               1.0f  },
        { "mix-headroom",              6.0f  },
        { "mix-duck",                  9.0f  },
        { "mix-release",               0.5f  },
        { "explosion-gain",            1.25f },
        { "explosion-range",           1.6f  },
        { "explosion-sub",             1.0f  },
        { "explosion-muffle",          4.0f  },
        { "explosion-shock",           1.0f  },
        { "explosion-delay-threshold", 40.0f },
        { "stat-stolen",               0.0f  },
        { "stat-resumed",              0.0f  },
        { "stat-late",                 0.0f  },
        { "stat-limited",              0.0f  },
        { "stat-peak-voices",          0.0f  },
        { "stat-duck",                 0.0f  },
        { "stat-shock",                0.0f  },
    };
    return kDefaults;
}
static_assert(CategoryBase + CategoryCount * PropertiesPerCategory == SoundProperties::Count,
              "SoundProperties::Count must cover the rework's properties");

inline float value(int property)        { return g_soundProperties->get(property); }
inline bool  enabled()                  { return value(Rework) >= 0.5f; }
inline bool  enabled(int property)      { return enabled() && value(property) > 0.0f; }
inline float priority(int category)     { return value(CategoryBase + category * PropertiesPerCategory); }
inline int   maxInstances(int category) { return (int) value(CategoryBase + category * PropertiesPerCategory + 1); }
inline float width(int category)        { return value(CategoryBase + category * PropertiesPerCategory + 2) * value(SourceWidth); }
inline void  count(int property)        { g_soundProperties->set(property, value(property) + 1.0f); }

inline float decibels(float db)         { return std::pow(10.0f, db / 20.0f); }

inline bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

// The category comes from the file's path alone, so no template needs a new line. `name` is
// already lower-cased (BfSoundEngine::getOrCreateSoundFile).
inline Category classify(const std::string& name)
{
    if (has(name, "/ui/") || has(name, "menu") || has(name, "hud"))
        return Interface;
    if (has(name, "voice") || has(name, "speech") || has(name, "radio") || has(name, "language"))
        return Voice;
    if (has(name, "debris") || has(name, "glass"))
        return Impact;
    const std::string::size_type e = name.find("expl");
    const bool explosion = e != std::string::npos
        && !(name.compare(e, 9, "explosive") == 0 && name.find("expl", e + 4) == std::string::npos);
    if (explosion || has(name, "detonat") || has(name, "air_impact/") || has(name, "/vexp/")
        || has(name, "shell_impact"))
        return Explosion;
    if (has(name, "impact") || has(name, "collision") || has(name, "ricoch") || has(name, "shellcasing"))
        return Impact;
    if (has(name, "weapon") || has(name, "handheld") || has(name, "_fire") || has(name, "fire_")
        || has(name, "missile") || has(name, "rocket") || has(name, "cannon") || has(name, "flyby"))
        return Weapon;
    if (has(name, "/air/") || has(name, "heli") || has(name, "jet"))
        return Aircraft;
    if (has(name, "vehicle") || has(name, "/land/") || has(name, "/sea/"))
        return Vehicle;
    if (has(name, "soldier") || has(name, "foot"))
        return Soldier;
    if (has(name, "ambien") || has(name, "environment") || has(name, "animals"))
        return Ambience;
    return Other;
}

// The strength of an explosion, read from the range its author gave it: 0.5 for a small charge
// (10 m to half volume), 1 around 40 m, 1.5 for the largest bombs.
inline float power(float halfVolumeDistance)
{
    const float d = halfVolumeDistance < 1.0f ? 1.0f : halfVolumeDistance;
    const float p = 0.5f + 0.25f * std::log(d / 10.0f) / 0.6931472f;
    return p < 0.5f ? 0.5f : p > 1.5f ? 1.5f : p;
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
