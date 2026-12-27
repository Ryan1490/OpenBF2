// [CHOSEN, not recovered] Sound rework of the AIX build: the sound categories shared by the client
// and the audio DLL (docs/retail-fixes.md, "Sound rework"). The client works a template's category
// out from the object that owns it (Sound/SoundClassifier.cpp) and hands it over in the top byte of
// ISoundTemplate::setFlags; classify() below is the fallback for everything nobody claims.

#ifndef SOUND_SOUNDENGINE_SOUNDCATEGORY_H
#define SOUND_SOUNDENGINE_SOUNDCATEGORY_H

#include <cmath>
#include <string>

namespace dice {
namespace hfe {
namespace soundmix {

enum Category
{
    Other = 0, Explosion, Weapon, Heavy, Cannon, Launcher, Handling, Projectile, Jet, Heli,
    Tank, Apc, AntiAir, Jeep, Boat, Vehicle, Footstep, Death, Soldier, Impact, Voice, Interface, Ambience,
    CategoryCount
};

// setFlags: (category + 1) << ClassShift, then the level and the range of this one template; the
// recovered flags are the low bits.
enum
{
    ClassShift = 24, ClassMask = 0x1F << ClassShift, GainShift = 8, RangeShift = 16,
    ExtraMask = ClassMask | 0xFF << GainShift | 0xFF << RangeShift
};

// [CHOSEN, not recovered] #15. Only the optional, separately mixed explosion layer.
// Zero bits preserve the old mix. Seven explicit levels include silence and unity.
constexpr unsigned BassMask = 7u << 29;
inline unsigned packBass(float value) {
    return value < 0 ? 0u : (1u + static_cast<unsigned>(value * 6 + 0.5f)) << 29;
}
inline float unpackBass(unsigned flags) {
    const unsigned code = flags >> 29;
    return code ? (code - 1) / 6.0f : 1.0f;
}

// setSoundFlags: the sound comes from the local player's own soldier or vehicle.
enum { OwnShot = 0x400 };

// A factor on eight bits, in steps of 2.2 %: 0 = not set, 1 = silent, 128 = 1.0, up to 15.6.
inline unsigned int packFactor(float f)
{
    if (!(f > 0.0f))
        return 1u;
    const float v = 128.5f + 32.0f * std::log(f) / 0.6931472f;
    return v < 2.0f ? 2u : v > 255.0f ? 255u : (unsigned int) v;
}

inline float unpackFactor(unsigned int bits)
{
    return bits == 0 ? 1.0f : bits == 1 ? 0.0f : std::exp(((float) bits - 128.0f) / 32.0f * 0.6931472f);
}

inline const char* categoryName(int category)
{
    static const char* const kNames[CategoryCount] =
    {
        "other", "explosion", "weapon", "heavy", "cannon", "launcher", "handling", "projectile",
        "jet", "heli", "tank", "apc", "antiair", "jeep", "boat", "vehicle", "footstep", "death", "soldier", "impact", "voice", "interface", "ambience"
    };
    return kNames[category];
}

inline bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

// docs/cameras.md: how much of a sound is left for an ear that is on the camera of a mate. level is how loud that camera is, 0 to 1; below 0 the ear is his own.
// What is around the camera is as loud as that. What is played without a place is his own radio and menus, which stay as they are, what the land sounds like, or
// his own gun, steps and vehicle, which are not there.
inline float throughCamera(float level, int category, bool placed)
{
    if (level < 0.0f)
        return 1.0f;
    if (placed || category == Ambience || category == Other || category == Explosion || category == Projectile || category == Death || category == Impact)
        return level < 1.0f ? level : 1.0f;
    return category == Voice || category == Interface ? 1.0f : 0.0f;
}

// What is left at that second of the sound of a camera whose picture is torn (Game/Command/CommandLink.h, torn): it is weaker, and gone for an eighth of a second now
// and then, for a third of the time where the picture is hardly one any more.
inline float throughTorn(float torn, double seconds)
{
    if (!(torn > 0.0f))
        return 1.0f;
    unsigned int noise = static_cast<unsigned int>(std::fmod(seconds, 100000.0) * 8.0) * 2654435761u;
    noise = (noise ^ (noise >> 15)) * 2246822519u;
    noise ^= noise >> 13;
    const unsigned int gone = torn < 1.0f ? 100u : 350u;        // of a thousand
    return noise % 1000u < gone ? 0.0f : 1.0f - 0.35f * (torn < 1.0f ? torn : 1.0f);
}

// docs/weather.md, "What it silences". What a sound of the land does in bad weather. Nothing sings in rain, snow or a gale, and what is out there goes under in it.
enum InWeather { Stays, StepsBack, FallsSilent };

// name: its files, lower-cased, with forward slashes. zone: it is what a place sounds like, one recording with all that is there in it.
// The names of the game and of its mods say where that place is. Inside and by the water it goes on; a recording of a storm is one already.
inline InWeather inWeather(const std::string& name, bool zone)
{
    static const char* const kAnimals[] = { "bird", "gull", "cricket", "cicada", "insect", "mosquito", "frog", "wildlife", "fauna", "/animals/" };
    for (const char* const word : kAnimals)
        if (has(name, word))
            return FallsSilent;
    if (!zone)
        return Stays;
    static const char* const kGoesOn[] = { "_storm", "inside", "indoor", "interior", "_int", "hangar", "tunnel", "sewer", "bunker", "hall", "room", "cave", "garage",
                                           "shelter", "shack", "house", "barrack", "factory", "powerplant", "generator", "reactor", "observatory", "pipe",
                                           "sea", "river", "water", "lake", "canal", "swamp", "drops", "/thunder" };
    for (const char* const word : kGoesOn)
        if (has(name, word))
            return Stays;
    return StepsBack;
}

// What is left of it. loud: how much of the weather there is to hear, 0 to 1. strength: of the mod, 0 leaves everything as it was.
inline float underWeather(InWeather does, float loud, float strength)
{
    const float share = loud * strength;
    if (does == Stays || !(share > 0.0f))
        return 1.0f;
    return 1.0f - (share < 1.0f ? share : 1.0f) * (does == StepsBack ? 0.9f : 1.0f);
}

// The fallback: the file's path, lower-cased, with forward slashes.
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
    if (has(name, "common/effects/") || has(name, "/ambient/"))
        return Ambience;
    if (has(name, "reload") || has(name, "deploy") || has(name, "/prone/"))
        return Handling;
    if (has(name, "/hmg/") || has(name, "coax"))
        return Heavy;
    if (has(name, "missile") || has(name, "rocket") || has(name, "/launchers/"))
        return Launcher;
    if (has(name, "/cannons/"))
        return Cannon;
    if (has(name, "flyby"))
        return Projectile;
    if (has(name, "weapon") || has(name, "handheld") || has(name, "_fire") || has(name, "fire_")
        || has(name, "cannon"))
        return Weapon;
    if (has(name, "heli"))
        return Heli;
    if (has(name, "/air/") || has(name, "jet"))
        return Jet;
    if (has(name, "/sea/"))
        return Boat;
    if (has(name, "vehicle") || has(name, "/land/"))
        return Vehicle;
    if (has(name, "foot"))
        return Footstep;
    if (has(name, "soldier"))
        return has(name, "death") || has(name, "dying") ? Death : Soldier;
    if (has(name, "ambien") || has(name, "environment") || has(name, "animals"))
        return Ambience;
    return Other;
}

} // namespace soundmix
} // namespace hfe
} // namespace dice

#endif // SOUND_SOUNDENGINE_SOUNDCATEGORY_H
