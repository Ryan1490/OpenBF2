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

struct Picture
{
    std::string file;
    float metres;                       // on the ground that it covers; 0: as many as the engine's own
    float strength;                     // of its spots and its shapes

    Picture() : metres(0.0f), strength(1.0f) {}
};

struct Around                           // an effect of the mod's own that stays with the camera
{
    std::string effect;                 // the name of its EffectBundle
    float height;                       // metres over the camera
};

// What a kind of weather brings besides its Levels.
struct Look
{
    std::vector<Recording> loops;       // heard while it lasts
    std::vector<Around> effects;
    std::string strike;                 // the EffectBundle where its lightning hits the ground
};

// What a weather has, by the names that files, commands and the editor have for it: `rain` 0.5, `hazeColor` 0.6/0.55/0.5. A colour is
// of 0 to 1, or of 0 to 255 when one of its numbers is over 1, or "none".
extern const char* const kParts[];      // the last one is null
bool        setPart(Levels& levels, const std::string& part, const std::string& value, std::string& trouble);
std::string partOf(const Levels& levels, const std::string& part);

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
    void setClimate(const Climate& climate);            // in the place of the one that has its name
    size_t climates() const { return m_climates.size(); }

    // 0: this file has nothing to say about it.
    const Look*                     lookOf(const Kinds& kinds, Kind kind) const;
    const Recording*                sound(const std::string& role) const;
    const Picture*                  texture(const std::string& role) const;
    const std::vector<std::string>* material(const std::string& role) const;

private:
    size_t begin(const std::string& climate);           // empty; its place in m_climates

    struct Place { std::string map, climate; };
    std::vector<Climate> m_climates;
    std::vector<Place>   m_places;
    std::map<std::string, Look>                      m_looks;       // by the name of the kind, in lower case
    std::map<std::string, Recording>                 m_sounds;
    std::map<std::string, Picture>                   m_textures;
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
