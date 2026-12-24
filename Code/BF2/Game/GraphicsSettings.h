// [CHOSEN, not recovered] docs/graphics-settings.md. The one list of graphics settings, the presets, what a
// player chose and how that is kept. Nothing here knows the engine: Game/GraphicsSettingsEngine.cpp reads and
// writes the values, Menu/Modern shows them. Tested by Code/Tests/graphics_settings.cpp.
#ifndef GAME_GRAPHICSSETTINGS_H
#define GAME_GRAPHICSSETTINGS_H

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace graphics {

// Automatic picks one of the five for the machine. Custom is any mixture.
enum Preset { NoPreset, Automatic, Origin, Low, Medium, High, Ultra, Custom, PresetCount };
const char* presetName(Preset preset);
Preset presetNamed(const std::string& name);                // NoPreset when there is none of this name

// Where a setting is kept while the game runs.
enum Place
{
    ConsoleProperty,            // target is "object.property"; the mod can set it, the player's file overrides it
    VideoRecord,                // target is a field of the profile's Video.con, shared with the original options page
    OwnValue                    // this list alone keeps it
};

// When a new value takes effect.
enum When { AtOnce, NextLevel, AtMenu, AtStart };

struct Setting
{
    const char* name;           // in the file, in the texts of the page (Menu/Modern/pages/texts) and in the presets
    const char* group;          // the heading of the page it is under
    Place       place;
    const char* target;
    const char* values;         // what the page offers, the lightest first; empty when the renderer lists them
    const char* presets;        // for Origin, Low, Medium, High and Ultra; "-" leaves the setting alone
    When        when;
    int         cpu, gpu, memory;   // what the heaviest value costs against the lightest, 0 nothing to 3 a lot
    bool        grows;          // its cost grows with the level: Automatic and the wanted frame rate may lighten it
};

int settingCount();
const Setting& setting(int index);
int settingNamed(const std::string& name);                  // -1 when unknown

std::vector<std::string> words(const std::string& text);
bool sameValue(const std::string& a, const std::string& b); // 1 and 1.0 are the same
bool validValue(const Setting& setting, const std::string& value);
bool ofPicture(const Setting& setting);                     // not of the keys, the mouse or the pages themselves
std::string screenFormat(int width, int height);            // "4:3", "16:10", "16:9", "21:9" or "32:9", the nearest
std::string presetValue(const Setting& setting, Preset preset);     // empty when the preset leaves it alone; the mod's where it has said one
std::string startValue(int setting);                        // of an OwnValue that nobody has touched: the mod's, else the first that the page offers

// What a mod has chosen for its players, out of its openbf2.con. Empty when it can be used, else what is wrong with it.
std::string startOfMod(const std::string& name, const std::string& value);                  // openbf2.options.start
std::string presetsOfMod(const std::string& name, const std::vector<std::string>& values);  // openbf2.options.presets: Origin, Low, Medium, High and Ultra, or "-" alone
void        forgetMod();

// The renderer that is wanted, the one that was wanted when the game was started, and the one that draws. A card that cannot
// do what was wanted gets a simpler one: then the page must not promise that the next start will help. The command line may
// ask for a better one than the player has chosen; that is as wanted.
enum RendererState { RendererAsWanted, RendererAtNextStart, RendererFellBack };
RendererState rendererState(const std::string& wanted, const std::string& atStart, const std::string& inUse);

// `value`, `steps` places nearer to the light end of the setting's list. A value between two places counts as the
// lighter one. Never lighter than the first place, and never heavier than `value`.
std::string lightened(const Setting& setting, const std::string& value, int steps);
std::string lighter(const Setting& setting, const std::string& a, const std::string& b);

// What a player chose, and its file.
class Choices
{
public:
    Choices() : m_preset(NoPreset) {}

    Preset preset() const { return m_preset; }
    void   setPreset(Preset preset) { m_preset = preset; }

    std::string value(int setting) const;                   // empty when the player left it alone
    void        setValue(int setting, const std::string& value);
    void        forget(int setting) { m_values.erase(setting); }
    void        forgetPresetValues();                       // the values that a preset decides

    // Values of the video record that wait for a moment when they can be used.
    const std::map<int, std::string>& waiting() const { return m_waiting; }
    void wait(int setting, const std::string& value) { m_waiting[setting] = value; }
    void arrived(int setting) { m_waiting.erase(setting); }

    std::string write() const;

    // Takes the text of a file. What cannot be used is left out and named in `complaint`, one line. False when the
    // whole text is unusable; the choices are then empty.
    bool read(const std::string& text, std::string& complaint);

private:
    Preset                     m_preset;
    std::map<int, std::string> m_values;
    std::map<int, std::string> m_waiting;
};

// The machine, as far as it can be asked.
// The largest of `modes`, "2560x1080@165Hz", that a window has room for; one with the shape of the screen where there is one. Empty: none.
std::string sizeForWindow(const std::vector<std::string>& modes, int roomWide, int roomHigh, int screenWide, int screenHigh);

struct Machine
{
    Machine() : videoMegabytes(0), threads(0), sharedMemory(false) {}

    unsigned int videoMegabytes;            // the card's own memory, 0 unknown
    unsigned int threads;                   // of the processor
    bool         sharedMemory;              // a card without memory of its own
    std::string  card;
};
Preset machinePreset(const Machine& machine);

// What a level holds. Counted once, when it has been loaded.
struct Level
{
    Level() : objects(0), trees(0), viewDistance(0.0f) {}

    unsigned int objects, trees;
    float        viewDistance;
};
int levelSteps(const Level& level);         // how much lighter Automatic makes the settings that grow

// Everything that decides a value besides the player.
struct Conditions
{
    Conditions() : presets(false), machine(High), levelSteps(0), rateSteps(0) {}

    bool   presets;         // openbf2.image.presets: the mod wants them for a player who has chosen nothing
    Preset machine;
    int    levelSteps, rateSteps;
};

// The value in force: the player's own, else the preset's, else `base`, which is the engine's default or the mod's
// (`fromMod`). Automatic keeps a mod's value unless the preset of the machine is lighter. A player who has chosen nothing
// has Automatic where the mod wants it, and `base` everywhere else: the game as it has always been.
std::string resolved(const Setting& setting, int index, const Choices& choices, const std::string& base, bool fromMod,
                     const Conditions& conditions);

// Holds a wanted frame rate by lightening the settings that grow with the level. Slow on purpose: a step is a
// visible change.
class RateKeeper
{
public:
    RateKeeper() { reset(); }
    void reset() { m_steps = m_below = m_above = m_frames = 0; m_time = m_pause = 0.0f; }

    // One frame of `seconds`. True when steps() changed.
    bool frame(float seconds, int wantedRate);
    int  steps() const { return m_steps; }

    static const int kMostSteps = 4;

private:
    int   m_steps;
    int   m_below, m_above;                 // seconds in a row the rate was too low, or high enough for more
    int   m_frames;                         // of the second under way
    float m_time;
    float m_pause;                          // seconds to wait after a change
};

} // namespace graphics
} // namespace hfe
} // namespace dice

#endif // GAME_GRAPHICSSETTINGS_H
