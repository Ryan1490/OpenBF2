// [CHOSEN, not recovered] See ModernMenuPlayer.h. The access to the profile's settings, the list of the actions and the use
// of the edited copies of the control maps ("_" + name) follow BF2CE's menu (github.com/BF2CE, branch
// ce/feature/menu-rmlgui-rewrite, ModernMenuData.cpp and ModernMenuExtras.cpp, GPL-3.0). The capture is OpenBF2's own:
// the original one stops the game until a key is pressed.

#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(_WIN32) && !(defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR)

#include "ModernMenuPlayer.h"

#include "../../Core/ClassManager.h"
#include "../../Game/AudioSettings.h"
#include "../../Game/ControlSettings.h"
#include "../../Game/GeneralSettings.h"
#include "../../Game/IGame.h"
#include "../../Game/LocalProfileManager.h"
#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Main/Game.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../Game/Pages/PageContents.h"
#include "../../IO/Input/ControlMapManager.h"
#include "../../IO/Input/Input.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>

#include <windows.h>

namespace dice {
namespace hfe {
extern ClassManager* classManager;
extern bool audioKeepsDevice;               // Game/AudioSettings.cpp
namespace io {
extern IBase* controlMapManager;            // Core/Globals.cpp
extern IBase* inputDeviceManager;
}

namespace modern {

std::string keyLabel(WPARAM key);           // ModernMenuBridge.cpp

namespace player {
namespace {

using modernmenu::Kind;
using modernmenu::SettingRow;
using pages::contents;

IAudioSettings*         audio()    { return static_cast<IAudioSettings*>(g_audioSettings); }
GeneralSettings*        general()  { return static_cast<GeneralSettings*>(static_cast<IGeneralSettings*>(g_generalSettings)); }
IControlSettings*       settings() { return static_cast<IControlSettings*>(g_controlSettings); }
io::ControlMapManager*  managed()
{
    return static_cast<io::ControlMapManager*>(static_cast<io::IControlMapManager*>(io::controlMapManager));
}

struct State
{
    std::string map = "InfantryPlayerInputControlMap";
    bool        changed = false;            // the profile is to be written
    int         waits = -1;                 // the action whose key is waited for
    bool        second = false;
    bool        released = false;           // nothing was held since: the click that asked is over
    ULONGLONG   until = 0, quiet = 0;
    std::string notice, about;
    ULONGLONG   noticeUntil = 0;
    // The action that lost its key to another one, and the key which that one had: they can be exchanged.
    int                     robbed = -1;
    bool                    robbedSecond = false;
    io::InputDeviceFlags    device = io::IDFKeyboard;
    io::InputDeviceButtons  button = static_cast<io::InputDeviceButtons>(0);
    io::InputDeviceKeys     key = static_cast<io::InputDeviceKeys>(0);
};

State& state()
{
    static State one;
    return one;
}

void tell(const std::string& what, const std::string& about = std::string())
{
    state().notice = what;
    state().about = about;
    state().noticeUntil = GetTickCount64() + 6000;
}

// ---- the values ----

const char kSound[] = "sound.", kControls[] = "controls.", kGame[] = "game.";

struct Amount
{
    const char* name;
    const char* group;
    float (*get)();
    void  (*set)(float);
};

struct Choice
{
    const char* name;
    const char* group;
    bool (*get)();
    void (*set)(bool);
};

#define BF2_OF(Type, object, Name) [] { return static_cast<Type>(object()->get##Name()); }, [](Type v) { object()->set##Name(v); }
#define BF2_OF_255(Name) [] { return general()->get##Name() / 255.0f; }, [](float v) { general()->set##Name(v * 255.0f); }
// How far each goes is in contents.con, "option.<name>.most", and 1 without it.
const Amount kAmounts[] = {
    { "sound.effects",       "volume",  BF2_OF(float, audio, EffectsVolume) },
    { "sound.music",         "volume",  BF2_OF(float, audio, MusicVolume) },
    { "sound.voices",        "volume",  BF2_OF(float, audio, HelpVoiceVolume) },
    { "sound.voipReceive",   "voip",    BF2_OF(float, audio, VoipPlaybackVolume) },
    { "sound.voipSend",      "voip",    BF2_OF(float, audio, VoipCaptureVolume) },
    { "sound.voipThreshold", "voip",    BF2_OF(float, audio, VoipCaptureThreshold) },
    { "controls.mouse",      "mouse",   BF2_OF(float, settings, MouseSensitivity) },
    { "controls.yaw",        "mouse",   BF2_OF(float, settings, YawFactor) },
    { "controls.pitch",      "mouse",   BF2_OF(float, settings, PitchFactor) },
    { "game.crosshairAlpha", "sight",   [] { return general()->getCrosshairColor().alpha / 255.0f; },
      [](float v) { const GeneralSettingsRgba now = general()->getCrosshairColor();
                    general()->setCrosshairColor(now.red, now.green, now.blue, static_cast<int>(v * 255.0f + 0.5f)); } },
    { "game.minimapAlpha",   "map",     BF2_OF_255(MinimapTransparency) },
    { "game.iconAlpha",      "map",     BF2_OF_255(MapIconAlphaTransparency) },
    { "game.hudAlpha",       "map",     BF2_OF_255(HUDTransparency) },
};
const Choice kChoices[] = {
    { "sound.englishVoices", "volume",  BF2_OF(bool, audio, EnglishOnlyVoices) },
    { "sound.eax",           "device",  BF2_OF(bool, audio, EnableEAX) },
    { "sound.voip",          "voip",    BF2_OF(bool, audio, VoipEnabled) },
    { "sound.voipPush",      "voip",    BF2_OF(bool, audio, VoipUsePushToTalk) },
    { "sound.voipBoost",     "voip",    BF2_OF(bool, audio, VoipBoostEnabled) },
    { "controls.invert",     "mouse",   BF2_OF(bool, settings, InvertMouse) },
    { "game.autoReload",     "play",    BF2_OF(bool, general, AutoReload) },
    { "game.reverseWheel",   "play",    BF2_OF(bool, general, ItemSelectionReverseItems) },
    { "game.tutorial",       "play",    BF2_OF(bool, general, ShowTutorialMessages) },
    { "game.outOfVoting",    "play",    BF2_OF(bool, general, OutOfVoting) },
    { "game.intro",          "play",    BF2_OF(bool, general, ViewIntroMovie) },
    { "game.mapRotates",     "map",     BF2_OF(bool, general, MinimapRotate) },
};
#undef BF2_OF_255
#undef BF2_OF

float highest(const Amount& one)
{
    const std::string name = one.name;
    return contents().has("option." + name + ".most") ? static_cast<float>(contents().number("option." + name + ".most")) : 1.0f;
}
float oneStep() { return (std::max)(0.01f, static_cast<float>(contents().number("option.step"))); }

const Amount* amountNamed(const std::string& name)
{
    for (const Amount& one : kAmounts)
        if (name == one.name)
            return &one;
    return 0;
}

const Choice* choiceNamed(const std::string& name)
{
    for (const Choice& one : kChoices)
        if (name == one.name)
            return &one;
    return 0;
}

bool begins(const std::string& name, const char* with) { return name.compare(0, std::string(with).size(), with) == 0; }

// Makes the edited copy of a control map the one that ControlSettings works on.
class Edited
{
public:
    // `toRead`: the keys of the game itself will do. In a match there is no copy of them, until the options make one.
    explicit Edited(const std::string& map, bool toRead = false) : m_valid(false)
    {
        if (!settings() || !io::controlMapManager)
            return;
        const std::string name = managed()->getControlMap("_" + map) || !toRead ? "_" + map : map;
        if (!managed()->getControlMap(name))
            return;                         // setInvertMouse has no null test of its own
        m_before = settings()->getActiveControlMapName();
        m_valid = settings()->selectControlMap(name);
    }
    ~Edited()
    {
        if (m_valid && !m_before.empty())
            settings()->selectControlMap(m_before);
    }
    bool valid() const { return m_valid; }

private:
    Edited(const Edited&);
    Edited& operator=(const Edited&);
    std::string m_before;
    bool        m_valid;
};

void useSound()
{
    audioKeepsDevice = true;                // a volume alone does not start the sound device again
    const bool taken = audio()->apply(true);
    audioKeepsDevice = false;
    if (!taken)
    {
        audio()->revertChanges();
        tell("notice.sound");
    }
    state().changed = true;
}

void useControls()
{
    settings()->restoreControlMaps();       // the edited copies become the maps in use
    state().changed = true;
}

std::string written(float value)
{
    char text[24];
    std::snprintf(text, sizeof(text), "%.2f", value);
    return text;
}

SettingRow rowOf(const Amount& one)
{
    SettingRow row;
    row.name = one.name;
    row.group = one.group;
    row.kind = Kind::Slider;
    const float value = one.get();
    row.value = written(value);
    row.fraction = (std::min)(1.0f, (std::max)(0.0f, value / highest(one)));
    return row;
}

SettingRow rowOf(const Choice& one)
{
    SettingRow row;
    row.name = one.name;
    row.group = one.group;
    row.kind = Kind::Switch;
    row.value = one.get() ? "1" : "0";
    return row;
}

SettingRow rowOf(const std::string& name, const std::vector<std::string>& names, int count, const std::string& value,
                 const char* group = "device")
{
    SettingRow row;
    row.name = name;
    row.group = group;
    row.value = value;
    row.places = (std::min)(count, static_cast<int>(names.size()));
    for (int i = 0; i < row.places; ++i)
        if (names[i] == value)
            row.place = i;
    return row;
}

void setAmount(const Amount& one, float value)
{
    value = std::floor(value / oneStep() + 0.5f) * oneStep();
    value = (std::min)(highest(one), (std::max)(0.0f, value));
    if (std::fabs(value - one.get()) > 0.001f)
        one.set(value);
}

// ---- the game: General.con ----

const char kCrosshair[] = "game.crosshairColour";
// "sight.white.colour ffffff" of contents.con.
struct Sight { std::string name; int red, green, blue; };
std::vector<Sight> sights()
{
    std::vector<Sight> all;
    for (const std::string& name : contents().list("options.sights"))
    {
        const unsigned long colour = std::strtoul(contents().word("sight." + name + ".colour").c_str(), 0, 16);
        all.push_back(Sight{ name, static_cast<int>(colour >> 16 & 255), static_cast<int>(colour >> 8 & 255), static_cast<int>(colour & 255) });
    }
    return all;
}

std::vector<std::string> sightColours() { return contents().list("options.sights"); }

// The nearest of the offered ones: the original menu has three free amounts.
std::string sightColour()
{
    const GeneralSettingsRgba now = general()->getCrosshairColor();
    std::string best;
    int least = 1 << 30;
    for (const Sight& one : sights())
    {
        const int away = std::abs(now.red - one.red) + std::abs(now.green - one.green) + std::abs(now.blue - one.blue);
        if (away < least)
        {
            least = away;
            best = one.name;
        }
    }
    return best;
}

void useGame()
{
    general()->apply();                     // the HUD takes its colours and transparencies from it
    state().changed = true;
}

void stepGame(const std::string& name, int direction)
{
    if (!general())
        return;
    if (const Amount* const amount = amountNamed(name))
        setAmount(*amount, amount->get() + oneStep() * (direction ? direction : 1));
    else if (const Choice* const choice = choiceNamed(name))
    {
        const bool now = choice->get();
        if (direction && now == (direction > 0))
            return;
        choice->set(!now);
    }
    else if (name == kCrosshair)
    {
        const std::vector<std::string> names = sightColours();
        const int count = static_cast<int>(names.size());
        int place = static_cast<int>(std::find(names.begin(), names.end(), sightColour()) - names.begin()) + (direction ? direction : 1);
        if (direction == 0 && place >= count)
            place = 0;
        if (place < 0 || place >= count)
            return;
        const Sight chosen = sights()[place];
        general()->setCrosshairColor(chosen.red, chosen.green, chosen.blue, general()->getCrosshairColor().alpha);
    }
    useGame();
}

// Only what this page shows, with the values of GeneralSettings::setDefaults: that one empties the list of servers too.
void resetGame(bool hud)
{
    if (hud)
    {
        general()->setMinimapRotate(false);
        general()->setCrosshairColor(255, 255, 0, 204);
        general()->setMinimapTransparency(204.0f);
        general()->setMapIconAlphaTransparency(255.0f);
        general()->setHUDTransparency(204.0f);
    }
    else
    {
        general()->setAutoReload(true);
        general()->setItemSelectionReverseItems(true);
        general()->setShowTutorialMessages(true);
        general()->setOutOfVoting(false);
        general()->setViewIntroMovie(true);
    }
    useGame();
}

// ---- the keys ----

struct Action
{
    const char* map;
    int         input;
    bool        negative;                   // the other half of an axis: backward, left
    const char* text;                       // "action." + text
    const char* group;
};

#define INF "InfantryPlayerInputControlMap"
#define SHR "defaultPlayerInputControlMap"
#define GAM "defaultGameControlMap"
#define LND "LandPlayerInputControlMap"
#define AIR "AirPlayerInputControlMap"
#define HEL "HelicopterPlayerInputControlMap"
#define SEA "SeaPlayerInputControlMap"

#define BF2_WEAPONS(M)                                                                                                  \
    { M, io::PIWeaponSelect1, false, "weapon1", "weapon" }, { M, io::PIWeaponSelect2, false, "weapon2", "weapon" },     \
    { M, io::PIWeaponSelect3, false, "weapon3", "weapon" }, { M, io::PIWeaponSelect4, false, "weapon4", "weapon" },     \
    { M, io::PIWeaponSelect5, false, "weapon5", "weapon" }, { M, io::PIWeaponSelect6, false, "weapon6", "weapon" },     \
    { M, io::PIWeaponSelect7, false, "weapon7", "weapon" }, { M, io::PIWeaponSelect8, false, "weapon8", "weapon" }
#define BF2_SEATS(M)                                                                                                    \
    { M, io::PIPositionSelect1, false, "seat1", "seats" }, { M, io::PIPositionSelect2, false, "seat2", "seats" },       \
    { M, io::PIPositionSelect3, false, "seat3", "seats" }, { M, io::PIPositionSelect4, false, "seat4", "seats" },       \
    { M, io::PIPositionSelect5, false, "seat5", "seats" }, { M, io::PIPositionSelect6, false, "seat6", "seats" },       \
    { M, io::PIPositionSelect7, false, "seat7", "seats" }, { M, io::PIPositionSelect8, false, "seat8", "seats" }
#define BF2_GUNS(M)                                                                                                     \
    { M, io::PIFire, false, "fire", "weapon" }, { M, io::PIAltFire, false, "altFire", "weapon" },                       \
    { M, io::PIToggleWeapon, false, "nextWeapon", "weapon" }, BF2_WEAPONS(M),                                           \
    { M, io::PIWeaponSelect9, false, "weapon9", "weapon" }
#define BF2_DRIVE(M)                                                                                                    \
    { M, io::PIThrottle, false, "faster", "movement" }, { M, io::PIThrottle, true, "slower", "movement" },              \
    { M, io::PIYaw, true, "left", "movement" }, { M, io::PIYaw, false, "right", "movement" }
#define BF2_FLY(M)                                                                                                      \
    { M, io::PIPitch, false, "pitchDown", "movement" }, { M, io::PIPitch, true, "pitchUp", "movement" },                \
    { M, io::PIRoll, true, "rollLeft", "movement" }, { M, io::PIRoll, false, "rollRight", "movement" }
#define BF2_CAMERAS(M)                                                                                                  \
    { M, io::PICameraMode1, false, "camera1", "camera" }, { M, io::PICameraMode2, false, "camera2", "camera" },         \
    { M, io::PICameraMode3, false, "camera3", "camera" }, { M, io::PICameraMode4, false, "camera4", "camera" }

const Action kActions[] = {
    { INF, io::PIThrottle, false, "forward", "movement" }, { INF, io::PIThrottle, true, "backward", "movement" },
    { INF, io::PIYaw, true, "strafeLeft", "movement" }, { INF, io::PIYaw, false, "strafeRight", "movement" },
    { INF, io::PIAction, false, "jump", "movement" }, { SHR, io::PICrouch, false, "crouch", "movement" },
    { INF, io::PILie, false, "prone", "movement" }, { INF, io::PISprint, false, "sprint", "movement" },
    { SHR, io::PIUse, false, "use", "movement" }, { INF, io::PIWeaponSelect9, false, "parachute", "movement" },
    { INF, io::PIFire, false, "fire", "weapon" }, { INF, io::PIAltFire, false, "altFire", "weapon" },
    { SHR, io::PIReload, false, "reload", "weapon" }, { INF, io::PIToggleWeapon, false, "nextWeapon", "weapon" },
    { INF, io::PIDrop, false, "pickKit", "weapon" }, { INF, io::PIFlareFire, false, "light", "weapon" }, BF2_WEAPONS(INF),
    { GAM, io::GISayAll, false, "sayAll", "talk" }, { GAM, io::GISayTeam, false, "sayTeam", "talk" },
    { GAM, io::GISaySquad, false, "saySquad", "talk" }, { GAM, io::GITacticalComm, false, "radio", "talk" },
    { GAM, io::GIRadioComm, false, "radio2", "talk" }, { GAM, io::GIVoipPushToTalk, false, "pushToTalk", "talk" },
    { GAM, io::GIVoipUseLeaderChannel, false, "leaderChannel", "talk" },
    { GAM, io::GILeader, false, "squadScreen", "game" }, { GAM, io::GICreateSquad, false, "createSquad", "game" },
    { GAM, io::GIMapZoom, false, "map", "game" }, { GAM, io::GIMapSize, false, "mapSize", "game" },
    { GAM, io::GI3dMap, false, "map3d", "game" }, { GAM, io::GIShowScoreboard, false, "scores", "game" },
    { GAM, io::GIYes, false, "yes", "game" }, { GAM, io::GINo, false, "no", "game" },
    { SHR, io::PIToggleCameraMode, false, "nextCamera", "game" }, { GAM, io::GIScreenShot, false, "screenshot", "game" },
    { GAM, io::GITogglePause, false, "pause", "game" }, BF2_SEATS(INF),

    BF2_DRIVE(LND), { LND, io::PISprint, false, "boost", "movement" }, { LND, io::PIFlareFire, false, "smoke", "movement" },
    BF2_GUNS(LND), BF2_CAMERAS(LND), BF2_SEATS(LND),

    BF2_DRIVE(AIR), BF2_FLY(AIR), { AIR, io::PISprint, false, "afterburner", "movement" },
    { AIR, io::PIFlareFire, false, "flares", "movement" }, BF2_GUNS(AIR), BF2_CAMERAS(AIR),
    { AIR, io::PIMouseLook, false, "mouseLook", "camera" }, BF2_SEATS(AIR),

    BF2_DRIVE(HEL), BF2_FLY(HEL), { HEL, io::PIFlareFire, false, "flares", "movement" }, BF2_GUNS(HEL), BF2_CAMERAS(HEL),
    { HEL, io::PIMouseLook, false, "mouseLook", "camera" }, BF2_SEATS(HEL),

    BF2_DRIVE(SEA), { SEA, io::PIPitch, false, "openRamp", "movement" }, { SEA, io::PIPitch, true, "closeRamp", "movement" },
    BF2_GUNS(SEA), BF2_CAMERAS(SEA), BF2_SEATS(SEA),
};
const int kActionCount = static_cast<int>(sizeof(kActions) / sizeof(kActions[0]));
const char* const kMaps[] = { INF, LND, AIR, HEL, SEA };

#undef BF2_WEAPONS
#undef BF2_SEATS
#undef BF2_GUNS
#undef BF2_DRIVE
#undef BF2_FLY
#undef BF2_CAMERAS

// The page a row belongs to: those of the two maps that hold for the soldier and the vehicles alike are with the soldier.
bool onPage(const Action& action, const std::string& map)
{
    if (map == kCommander)                      // what opens his page, and how he talks
        return std::string(action.map) == GAM && (std::string(action.text) == "squadScreen" || std::string(action.text) == "leaderChannel" || std::string(action.text) == "pushToTalk");
    return map == action.map || (map == INF && (std::string(action.map) == SHR || std::string(action.map) == GAM));
}
bool ofGame(const Action& action) { return std::string(action.map) == GAM; }

// The list of contents.con with the headings of that way to move.
const std::vector<std::string>& headingsOf(const std::string& map)
{
    return contents().list(map == LND ? "keys.land" : map == AIR ? "keys.plane" : map == HEL ? "keys.helicopter" : map == SEA ? "keys.boat" : map == kCommander ? "keys.commander" : "keys.soldier");
}
bool isAxis(const Action& action) { return !ofGame(action) && action.input >= 0 && action.input < 8; }   // axisPlayerInputs

const Action* actionNamed(const std::string& name)
{
    const int place = begins(name, "bind:") ? std::atoi(name.c_str() + 5) : -1;
    return place >= 0 && place < kActionCount ? &kActions[place] : 0;
}

std::string utf8(const wchar_t* wide, int length)
{
    char text[96];
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide, length, text, sizeof(text), 0, 0);
    return std::string(text, size > 0 ? size : 0);
}

// "IDKey_W" and the like, as the console writes the values.
template <class T> std::string spelled(T value)
{
    std::ostringstream stream;
    stream << value;
    return stream.str();
}

// As this keyboard calls it: the codes are places on the keyboard, W is Z in France.
std::string keyText(const std::string& name)
{
    static std::map<std::string, int> codes;
    if (codes.empty())
        for (int code = 1; code < 255; ++code)
            codes.insert(std::make_pair(spelled(static_cast<io::InputDeviceKeys>(code)), code));
    const std::map<std::string, int>::const_iterator found = codes.find(name);
    if (found == codes.end())
        return name;
    if (found->second >= 2 && found->second <= 11)      // the row of digits: both signs stand on the key, and what it chooses has the number
        return std::to_string((found->second - 1) % 10);
    wchar_t wide[64];
    const LONG scan = ((found->second & 0x7F) << 16) | (found->second & 0x80 ? 1 << 24 : 0);
    const int length = GetKeyNameTextW(scan, wide, 64);
    return length > 0 ? utf8(wide, length) : name.substr(name.find('_') + 1);
}

// What the page shows for a binding: the name of a text after "@", else the text itself. Empty: nothing.
std::string bound(const Action& action, bool second)
{
    std::string name;
    std::wstring unused;
    if (!settings()->getBindingDescription(0, action.input, second, action.negative, ofGame(action), name, unused)
        || name.find("_None") != std::string::npos)
        return std::string();
    const std::size_t key = name.find("IDKey_"), button = name.find("IDButton_"), axis = name.find("IDAxis_");
    if (key != std::string::npos)
        return keyText(name.substr(key));
    const bool mouse = name.find("IDFMouse") != std::string::npos;
    if (button != std::string::npos)
        return (mouse ? "@mouse.button." : "@stick.button.") + name.substr(button + 9);
    if (axis != std::string::npos)
        return (mouse ? "@mouse.axis." : "@stick.axis.") + name.substr(axis + 7);
    return std::string();
}

// The key or button of a binding, to give it to another action. False for an axis and for none.
bool heldBy(const Action& action, bool second, io::InputDeviceFlags& device, io::InputDeviceButtons& button,
            io::InputDeviceKeys& key)
{
    std::string name;
    std::wstring unused;
    button = static_cast<io::InputDeviceButtons>(0);
    key = static_cast<io::InputDeviceKeys>(0);
    if (!settings()->getBindingDescription(0, action.input, second, action.negative, ofGame(action), name, unused)
        || name.find("_None") != std::string::npos)
        return false;
    const std::size_t ofKey = name.find("IDKey_"), ofButton = name.find("IDButton_");
    for (int code = 1; ofKey != std::string::npos && code < 255; ++code)
        if (spelled(static_cast<io::InputDeviceKeys>(code)) == name.substr(ofKey))
        {
            device = io::IDFKeyboard;
            key = static_cast<io::InputDeviceKeys>(code);
            return true;
        }
    if (name.find("IDFMouse") == std::string::npos)
        return false;
    for (unsigned int bit = 0; ofButton != std::string::npos && bit < 8; ++bit)
        if (spelled(static_cast<io::InputDeviceButtons>(1u << bit)) == name.substr(ofButton))
        {
            device = io::IDFMouse;
            button = static_cast<io::InputDeviceButtons>(1u << bit);
            return true;
        }
    return false;
}

// Takes one input away from every action that must not share it. The name of the text of the first of them.
std::string freed(io::IControlMap* map, const Action& wanted, bool second, io::InputDeviceFlags device,
                  io::InputDeviceAxes axis, io::InputDeviceButtons button, io::InputDeviceKeys key)
{
    std::string first;
    io::IControlMap* const player = managed()->getControlMap(std::string("_" SHR));
    io::IControlMap* const game = managed()->getControlMap(std::string("_" GAM));
    const char* const all[] = { SHR, GAM, INF, LND, AIR, HEL, SEA };
    for (const char* name : all)
    {
        io::IControlMap* const other = managed()->getControlMap(std::string("_") + name);
        // As mapNextInput: a map for all is compared with every map, another one with itself and those two.
        if (!other || !(other == map || other == player || other == game || map == player || map == game))
            continue;
        io::DuplicateKeyVector same;
        if (!other->findDuplicate(device, axis, button, key, same))
            continue;
        for (std::size_t i = 0; i < same.ids.size(); ++i)
        {
            const bool negative = same.negative[i], alternate = same.alternate[i];
            if (other == map && same.ids[i] == wanted.input && negative == wanted.negative && alternate == second)
                continue;                   // the one that is replaced
            if (managed()->allowDuplicate(same.ids[i], other != game))
                continue;
            other->reset(same.ids[i], !negative, negative, alternate);
            for (int k = 0; first.empty() && k < kActionCount; ++k)
                if (kActions[k].input == same.ids[i] && kActions[k].negative == negative && std::string(kActions[k].map) == name)
                {
                    first = std::string("action.") + kActions[k].text;
                    state().robbed = k;
                    state().robbedSecond = alternate;
                }
        }
    }
    return first;
}

void assign(const Action& action, bool second, io::InputDeviceFlags device, io::InputDeviceAxes axis,
            io::InputDeviceButtons button, io::InputDeviceKeys key, bool inverted)
{
    io::IControlMap* const map = managed()->getControlMap(std::string("_") + action.map);
    if (!map)
        return;
    State& s = state();
    s.robbed = -1;
    const bool had = heldBy(action, second, s.device, s.button, s.key);
    const std::string taken = freed(map, action, second, device, axis, button, key);
    if (!had || s.robbed < 0 || isAxis(kActions[s.robbed]) != isAxis(action))
        s.robbed = -1;
    const float rate = managed()->getRepeatRate(action.input, !ofGame(action));
    const bool negative = action.negative;
    if (isAxis(action))                     // the calls of ControlMapManager::mapNextInput
    {
        if (key != 0)
            map->addAxisMapping(action.input, device, negative ? static_cast<io::InputDeviceKeys>(0) : key,
                                negative ? key : static_cast<io::InputDeviceKeys>(0), second);
        else if (button != 0)
            map->addAxisMapping(action.input, device, negative ? static_cast<io::InputDeviceButtons>(0) : button,
                                negative ? button : static_cast<io::InputDeviceButtons>(0), second);
        else
            map->addAxisMapping(action.input, device, axis, inverted != negative, second);
    }
    else if (key != 0)
        map->addTriggerMapping(action.input, device, key, rate, second);
    else
        map->addTriggerMapping(action.input, device, button, rate, second);
    // Forward twice is a sprint of its own.
    if (!ofGame(action) && action.input == io::PIThrottle && !negative && !second && key != 0)
        map->addTriggerMapping(io::PIAltSprint, device, key, 1000.0f, false);
    useControls();
    if (taken.empty())
        state().noticeUntil = 0;
    else
        tell("notice.taken", taken);
}

void empty(const Action& action, bool second)
{
    io::IControlMap* const map = io::controlMapManager ? managed()->getControlMap(std::string("_") + action.map) : 0;
    if (!map)
        return;
    map->reset(action.input, !action.negative, action.negative, second);
    if (!ofGame(action) && action.input == io::PIThrottle && !action.negative && !second)
        map->reset(io::PIAltSprint, true, true, false);
    useControls();
}

void endCapture()
{
    State& s = state();
    if (s.waits < 0)
        return;
    s.waits = -1;
    s.quiet = GetTickCount64() + 250;       // the message of the same click or key is still to come
    settings()->deactivateMouse();
    settings()->setMappingInput(false);
}

// Takes the first input that the devices report. `any`: one is held, perhaps still the click that asked.
bool answered(bool& any)
{
    State& s = state();
    const Action& action = kActions[s.waits];
    std::map<io::InputDeviceFlags, io::IInputDevice*>& all = *static_cast<std::map<io::InputDeviceFlags, io::IInputDevice*>*>(
        static_cast<io::IInputDeviceManager*>(io::inputDeviceManager)->getAllDevices());
    for (std::map<io::InputDeviceFlags, io::IInputDevice*>::iterator it = all.begin(); it != all.end(); ++it)
    {
        io::InputDeviceAxes axis = io::IDAxis_None;
        io::InputDeviceButtons button = static_cast<io::InputDeviceButtons>(0);
        io::InputDeviceKeys key = static_cast<io::InputDeviceKeys>(0);
        bool inverted = false;
        if (!it->second->getNextInput(axis, button, key, inverted))
            continue;
        const bool moves = key == 0 && button == 0;
        // A mouse that is nudged is not an answer, but an aircraft can be flown with it.
        if (moves && (!isAxis(action)
                      || (it->first == io::IDFMouse && action.input != io::PIPitch && action.input != io::PIRoll)))
            continue;
        any = true;
        if (!s.released)
            continue;
        const bool second = s.second;
        endCapture();
        if (key == io::IDKey_Escape)        // nothing changes
            return true;
        if (key == io::IDKey_Delete)
            empty(action, second);
        else
            assign(action, second, it->first, axis, button, key, inverted);
        return true;
    }
    return false;
}

} // anonymous namespace

void begin()
{
    if (settings() && io::controlMapManager)
        settings()->backupControlMapsByName();
    state().noticeUntil = 0;
}

void end()
{
    endCapture();
    if (!state().changed)
        return;
    state().changed = false;
    ILocalProfileManager* const profiles = static_cast<ILocalProfileManager*>(
        classManager->getSingleton(std::string("LocalProfileManager")));
    if (!profiles || !profiles->getCurrentProfile())
        return;
    profiles->saveCurrentProfile();
    profiles->saveVoiceSettings();
}

// Retail has them on Page Up and Page Down alone, far from the hand that is asked. What he has himself stays, and so does a key that anything else has.
void offerKeys()
{
    static const struct { int input; io::InputDeviceKeys key; } kNear[] = { { io::GIYes, io::IDKey_Y }, { io::GINo, io::IDKey_U } };
    if (!settings() || !io::controlMapManager)
        return;
    begin();
    bool offered = false;
    for (const auto& wanted : kNear)
        for (const Action& action : kActions)
        {
            if (!ofGame(action) || action.input != wanted.input || !bound(action, true).empty())
                continue;
            bool taken = false;
            for (const char* const name : { SHR, GAM, INF, LND, AIR, HEL, SEA })
            {
                io::IControlMap* const map = managed()->getControlMap(std::string("_") + name);
                io::InputDeviceFlags device = io::IDFKeyboard;
                io::InputDeviceAxes axis = io::IDAxis_None;
                io::InputDeviceButtons button = static_cast<io::InputDeviceButtons>(0);
                io::InputDeviceKeys key = wanted.key;
                io::DuplicateKeyVector same;
                taken = taken || (map && map->findDuplicate(device, axis, button, key, same));
            }
            io::IControlMap* const own = taken ? 0 : managed()->getControlMap(std::string("_" GAM));
            if (!own)
                continue;
            own->addTriggerMapping(action.input, io::IDFKeyboard, wanted.key, managed()->getRepeatRate(action.input, false), true);
            offered = true;
        }
    if (!offered)
        return;
    useControls();
    end();                                  // into his Controls.con
}

std::vector<SettingRow> sound()
{
    std::vector<SettingRow> rows;
    if (!audio())
        return rows;
    for (const Amount& one : kAmounts)
        if (std::string(one.group) == "volume")
            rows.push_back(rowOf(one));
    rows.push_back(rowOf(*choiceNamed("sound.englishVoices")));
    int count = 0;
    std::vector<std::string> names = audio()->getProviderNames(&count);
    rows.push_back(rowOf("sound.provider", names, count, audio()->getProvider()));
    count = 0;
    names = audio()->getSoundQualityNames(&count);
    rows.push_back(rowOf("sound.quality", names, count, audio()->getSoundQuality()));
    rows.push_back(rowOf(*choiceNamed("sound.eax")));
    if (game)
        for (std::size_t i = rows.size() - 3; i < rows.size(); ++i)
            rows[i].when = modernmenu::NextStart;
    for (const Choice& one : kChoices)
        if (std::string(one.group) == "voip")
            rows.push_back(rowOf(one));
    if (audio()->getVoipEnabled())
        for (const Amount& one : kAmounts)
            if (std::string(one.group) == "voip")
                rows.push_back(rowOf(one));
    return rows;
}

std::vector<SettingRow> controls()
{
    std::vector<SettingRow> rows;
    const Edited edited(state().map);
    if (!edited.valid())
        return rows;
    for (const Amount& one : kAmounts)
        if (begins(one.name, kControls))
            rows.push_back(rowOf(one));
    rows.push_back(rowOf(*choiceNamed("controls.invert")));
    return rows;
}

std::vector<SettingRow> play(bool hud)
{
    std::vector<SettingRow> rows;
    if (!general())
        return rows;
    for (const char* group : { "play", "sight", "map" })
    {
        if (hud != (std::string(group) != "play"))
            continue;
        for (const Choice& one : kChoices)
            if (std::string(one.group) == group)
                rows.push_back(rowOf(one));
        if (std::string(group) == "sight")
            rows.push_back(rowOf(kCrosshair, sightColours(), static_cast<int>(sightColours().size()), sightColour(), group));
        for (const Amount& one : kAmounts)
            if (std::string(one.group) == group)
                rows.push_back(rowOf(one));
    }
    return rows;
}

void step(const std::string& name, int direction)
{
    if (begins(name, kGame))
        return stepGame(name, direction);
    const bool ofSound = begins(name, kSound);
    if (ofSound ? !audio() : !begins(name, kControls))
        return;
    {
        const Edited edited(state().map);
        if (!ofSound && !edited.valid())
            return;
        if (const Amount* const amount = amountNamed(name))
            setAmount(*amount, amount->get() + oneStep() * (direction ? direction : 1));
        else if (const Choice* const choice = choiceNamed(name))
        {
            const bool now = choice->get();
            if (direction && now == (direction > 0))
                return;
            choice->set(!now);
        }
        else
        {
            int count = 0;
            const bool provider = name == "sound.provider";
            const std::vector<std::string> names = provider ? audio()->getProviderNames(&count)
                                                            : audio()->getSoundQualityNames(&count);
            count = (std::min)(count, static_cast<int>(names.size()));
            const std::string now = provider ? audio()->getProvider() : audio()->getSoundQuality();
            int place = static_cast<int>(std::find(names.begin(), names.end(), now) - names.begin())
                      + (direction ? direction : 1);
            if (direction == 0 && place >= count)
                place = 0;
            if (place < 0 || place >= count)
                return;
            provider ? audio()->setProvider(names[place]) : audio()->setSoundQuality(names[place]);
        }
    }
    ofSound ? useSound() : useControls();
}

void slide(const std::string& name, float fraction, bool done)
{
    const Amount* const amount = amountNamed(name);
    const bool ofSound = begins(name, kSound);
    if (!amount || (ofSound && !audio()))
        return;
    if (begins(name, kGame))
    {
        if (!general())
            return;
        setAmount(*amount, highest(*amount) * fraction);
        return useGame();
    }
    {
        const Edited edited(state().map);
        if (!ofSound && !edited.valid())
            return;
        setAmount(*amount, highest(*amount) * fraction);
    }
    if (ofSound)
        useSound();                         // a volume is heard while it moves
    else if (done)
        useControls();
}

void reset(const std::string& tab)
{
    if (tab == "sound" && audio())
    {
        audio()->setDefaults();
        useSound();
    }
    else if ((tab == "game" || tab == "hud") && general())
        resetGame(tab == "hud");
    else if (tab == "controls" && settings() && io::controlMapManager)
    {
        endCapture();
        settings()->setDefaults();          // Settings/Controls.con of the mod, and the edited copies from it
        state().changed = true;
    }
}

std::vector<std::string> maps()
{
    std::vector<std::string> names;
    for (const char* name : kMaps)
        if (io::controlMapManager && managed()->getControlMap(std::string("_") + name))
            names.push_back(name);
    if (!names.empty() && functions::on(functions::PagesCommand))
        names.push_back(kCommander);
    return names;
}

std::string map() { return state().map; }

bool offers(const std::string& group)
{
    if (group == "feet" && map() != INF)
        return false;
    return (group == "command") == (map() == kCommander) || (group != "command" && group != "mouse" && group != "keyboard");       // his keys alone, and those of nobody else
}

void chooseMap(const std::string& name)
{
    endCapture();
    state().map = name;
}

std::vector<modernmenu::BindingRow> bindings()
{
    std::vector<modernmenu::BindingRow> rows;
    const State& s = state();
    const std::vector<std::string>& headings = headingsOf(s.map);
    for (int i = 0; i < kActionCount; ++i)
    {
        if (!onPage(kActions[i], s.map) || std::find(headings.begin(), headings.end(), kActions[i].group) == headings.end() || contents().lists("keys.hidden", kActions[i].text))
            continue;
        const Edited edited(kActions[i].map);
        if (!edited.valid())
            continue;
        modernmenu::BindingRow row;
        row.name = "bind:" + std::to_string(i);
        row.group = kActions[i].group;
        row.action = std::string("action.") + kActions[i].text;
        row.first = bound(kActions[i], false);
        row.second = bound(kActions[i], true);
        row.waits = s.waits == i ? (s.second ? 2 : 1) : 0;
        rows.push_back(row);
    }
    const auto place = [&headings](const modernmenu::BindingRow& one) { return std::find(headings.begin(), headings.end(), one.group) - headings.begin(); };
    std::stable_sort(rows.begin(), rows.end(), [&place](const modernmenu::BindingRow& a, const modernmenu::BindingRow& b) { return place(a) < place(b); });
    return rows;
}

void bind(const std::string& name, bool second)
{
    const Action* const action = actionNamed(name);
    if (!action || !settings() || !io::controlMapManager)
        return;
    endCapture();
    State& s = state();
    s.waits = static_cast<int>(action - kActions);
    s.second = second;
    s.released = false;
    s.until = GetTickCount64() + 10000;
    s.noticeUntil = 0;
    settings()->setMappingInput(true);      // Escape does not close the menu meanwhile
    settings()->activateMouse();
}

void clear(const std::string& name, bool second)
{
    if (const Action* const action = actionNamed(name))
        empty(*action, second);
}

std::string keyOf(const std::string& action)
{
    for (int i = 0; settings() && io::controlMapManager && i < kActionCount; ++i)
        if (action == kActions[i].text && onPage(kActions[i], INF))
        {
            const Edited edited(kActions[i].map, true);
            const std::string first = edited.valid() ? bound(kActions[i], false) : std::string();
            return first.empty() && edited.valid() ? bound(kActions[i], true) : first;
        }
    return std::string();
}

static double s_walk[2] = { 0.0, 0.0 };

// left, right, up, down
static int wayOf(unsigned int key)
{
    static const unsigned int kArrows[4] = { VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN };
    static const char* const  kSteps[4] = { "strafeLeft", "strafeRight", "forward", "backward" };
    static std::string s_labels[4];
    static ULONGLONG   s_read = 0;
    if (!s_read || GetTickCount64() - s_read > 2000)
    {
        s_read = GetTickCount64();
        for (int i = 0; i < 4; ++i)
            s_labels[i] = keyOf(kSteps[i]);
    }
    for (int i = 0; i < 4; ++i)
        if (key == kArrows[i] || (!s_labels[i].empty() && modern::keyLabel(key) == s_labels[i]))
            return i;
    return -1;
}

void walks(bool on)
{
    s_walk[0] = s_walk[1] = 0.0;
    if (!on || (GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_MENU) & 0x8000))
        return;
    static unsigned int s_keys[256];
    static int          s_count = 0;
    static ULONGLONG    s_read = 0;
    if (!s_read || GetTickCount64() - s_read > 2000)        // the names of all keys are not asked for with every picture
    {
        s_read = GetTickCount64();
        s_count = 0;
        for (unsigned int key = VK_PRIOR; key < 0xE0; ++key)
            if (wayOf(key) >= 0)
                s_keys[s_count++] = key;
    }
    for (int i = 0; i < s_count; ++i)
        if (GetKeyState(static_cast<int>(s_keys[i])) & 0x8000)
        {
            const int way = wayOf(s_keys[i]);
            s_walk[way / 2] = way % 2 ? 1.0 : -1.0;
        }
}

bool walksWith(unsigned int key) { return wayOf(key) >= 0; }

void walk(double& across, double& down)
{
    across = s_walk[0];
    down = s_walk[1];
}

bool canExchange() { return state().robbed >= 0 && GetTickCount64() <= state().noticeUntil; }

void exchange()
{
    if (!canExchange())
        return;
    const State s = state();                // assign() writes a new one
    assign(kActions[s.robbed], s.robbedSecond, s.device, io::IDAxis_None, s.button, s.key, false);
    state().robbed = -1;
}

bool capturing() { return state().waits >= 0 || GetTickCount64() < state().quiet; }

void frame()
{
    State& s = state();
    if (s.waits < 0)
        return;
    if (GetTickCount64() > s.until)
        return endCapture();
    // A mouse button counts as pressed until the next update only, and the game's own loop may have made that one.
    bool any = false;
    if (answered(any))
        return;
    io::IInputDeviceManager* const devices = static_cast<io::IInputDeviceManager*>(io::inputDeviceManager);
    devices->update(0.1f);                  // as mapNextInput, once per frame of the game
    devices->update(-1.0f);
    if (!answered(any))
        s.released = s.released || !any;
}

std::string notice(std::string& about)
{
    State& s = state();
    if (GetTickCount64() > s.noticeUntil)
        return std::string();
    about = s.about;
    return s.notice;
}

} // namespace player
} // namespace modern
} // namespace hfe
} // namespace dice

#endif
