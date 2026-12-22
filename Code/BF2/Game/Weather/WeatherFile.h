// [CHOSEN, not recovered] docs/weather.md. What openbf2_climates.txt, weather/weather.txt of a mod and that of a level say: the
// climates of maps, kinds of weather of one's own, and which sounds, textures, materials and effects belong to them.
//
// Plain values, without the engine: Code/Tests/weather_file.cpp. WeatherEngine.cpp reads the files.

#ifndef GAME_WEATHER_WEATHERFILE_H
#define GAME_WEATHER_WEATHERFILE_H

#include "Weather.h"

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace weather {

struct Recording
{
    std::string files;                  // with commas between them: one of them is drawn each time it is played
    float volume;

    Recording() : volume(1.0f) {}
};

struct Around                           // an effect of the mod's own that stays with the camera
{
    std::string effect;                 // the name of its EffectBundle
    float height;                       // metres over the camera
};

// What a kind of weather brings besides its Levels.
struct Look
{
    bool  tinted;
    float tint[3];                      // of its haze and its clouds, 0 to 1
    std::vector<Recording> loops;       // heard while it lasts
    std::vector<Around> effects;
    std::string strike;                 // the EffectBundle where its lightning hits the ground

    Look() : tinted(false) { tint[0] = tint[1] = tint[2] = 1.0f; }
};

class File
{
public:
    // `kinds` gets those of this file. Names of files that have no folder are of `folder`. Lines that say nothing useful are told in
    // `complaints` and left out. What this file says replaces what the ones before it said. `climate`: of the first lines, before
    // any is begun; a level needs no more than them.
    void read(const std::string& text, Kinds& kinds, const std::string& folder = std::string(),
              std::vector<std::string>* complaints = nullptr, const std::string& climate = std::string());

    // `map` is the name of the level's directory, without regard to upper and lower case.
    bool climateOf(const std::string& map, Climate& climate) const;
    bool climateNamed(const std::string& name, Climate& climate) const;
    size_t climates() const { return m_climates.size(); }

    // 0: this file has nothing to say about it.
    const Look*                     lookOf(const Kinds& kinds, Kind kind) const;
    const Recording*                sound(const std::string& role) const;
    const std::string*              texture(const std::string& role) const;
    const std::vector<std::string>* material(const std::string& role) const;

private:
    size_t begin(const std::string& climate);           // empty; its place in m_climates

    struct Place { std::string map, climate; };
    std::vector<Climate> m_climates;
    std::vector<Place>   m_places;
    std::map<std::string, Look>                      m_looks;       // by the name of the kind, in lower case
    std::map<std::string, Recording>                 m_sounds;
    std::map<std::string, std::string>               m_textures;
    std::map<std::string, std::vector<std::string> > m_materials;
};

// The roles that the engine knows. Anything else in a file is a mistake that is told.
extern const char* const kSounds[];     // the last one is null, as in the two others
extern const char* const kTextures[];
extern const char* const kMaterials[];
enum Sound { ThunderNear, ThunderMiddle, ThunderFar, LightRainLoop, HeavyRainLoop, RoofRainLoop, MetalRainLoop, LightWindLoop, StrongWindLoop,
             SandLoop, StepInSnow, ProneInSnow, SoundCount };       // of kSounds
enum Texture { SnowTexture, FlakeTexture, DropTexture, GrainTexture, DropsTexture, TextureCount };    // of kTextures

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERFILE_H
