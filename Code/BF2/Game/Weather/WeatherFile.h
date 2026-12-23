// [CHOSEN, not recovered] docs/weather.md. What openbf2_climates.txt says, and the scripts of a mod and of a level: the climates of
// maps, kinds of weather of one's own, and which sounds, textures, materials and effects belong to them.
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
    std::string files;                  // with commas between them: one of them is drawn each time it is played. "": the engine's own
    float volume, pitch;

    Recording() : volume(1.0f), pitch(1.0f) {}
};

struct Picture
{
    std::string file;                   // "": the engine's own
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

// The lines of a script (.con) that say something: none that are empty, begin with rem, or stand between beginrem and endrem.
struct Line { int number; std::string text; };
std::vector<Line> linesOf(const std::string& text);

enum Sound { ThunderNear, ThunderMiddle, ThunderFar, LightRainLoop, HeavyRainLoop, RoofRainLoop, MetalRainLoop, LightWindLoop, StrongWindLoop,
             SandLoop, StepInSnow, ProneInSnow, SoundCount };
extern const char* const kSounds[];     // the names of these among the sounds of the game; the last one is null
enum Texture { SnowTexture, FlakeTexture, DropTexture, GrainTexture, DropsTexture, TextureCount };

// The commands openbf2.weather.<name> that say what a weather is made of; the others are in WeatherConsole.cpp.
struct Word { const char* name; const char* takes; };
extern const Word kWords[];             // the last name is null

class File
{
public:
    // openbf2_climates.txt. Lines that say nothing useful are told in `complaints` and left out.
    void read(const std::string& text, const Kinds& kinds, std::vector<std::string>* complaints = nullptr);
    // The sounds of the weather among those of a game or a mod, Common/Sound/GameSounds.con: Sound.addSound S_Weather_<...>, then its
    // ObjectTemplate.soundFilename, volume and pitch. Those that kSounds knows are the engine's to play, others are for the kinds of a mod.
    void readSounds(const std::string& text);
    // One of kWords. What it says takes the place of what has been said before. False: `trouble` says why not, and nothing has changed.
    bool say(const std::string& what, const std::vector<std::string>& words, Kinds& kinds, std::string& trouble);
    std::string said(const std::string& what, const Kinds& kinds) const;        // what that is now; "" for what has no single answer

    // `map` is the name of the level's directory, without regard to upper and lower case.
    bool climateOf(const std::string& map, Climate& climate) const;
    bool climateNamed(const std::string& name, Climate& climate) const;
    void setClimate(const Climate& climate);            // in the place of the one that has its name
    size_t climates() const { return m_climates.size(); }
    const std::string& active() const { return m_active; }      // the one of the last addClimate

    // 0: nobody has said anything about it.
    const Look*                     lookOf(const Kinds& kinds, Kind kind) const;
    const Recording*                sound(Sound which) const { return sound(std::string(kSounds[which])); }
    const Recording*                sound(const std::string& name) const;
    const std::vector<std::string>* material(const std::string& role) const;    // snow, mud, puddle, soft, hard, never
    const Picture&                  texture(Texture which) const { return m_textures[which]; }

private:
    size_t begin(const std::string& climate);           // empty; its place in m_climates

    struct Place { std::string map, climate; };
    std::vector<Climate> m_climates;
    std::vector<Place>   m_places;
    std::string          m_active;
    Picture              m_textures[TextureCount];
    std::map<std::string, Look>                      m_looks;       // by the name of the kind, in lower case
    std::map<std::string, Recording>                 m_sounds;      // by its name, in lower case
    std::map<std::string, std::vector<std::string> > m_materials;
};

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // GAME_WEATHER_WEATHERFILE_H
