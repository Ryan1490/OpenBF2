// [CHOSEN, not recovered] [TEMP] Test tool, not part of the game. Draws a page of Code/BF2/Menu/Modern with the real list
// of settings and an invented game behind it, writes a picture and says what the page costs. Actions, separated by
// commas: "corner", "confirm", "preset=High", "click=x:y", "hold=x:y" (a click of a quarter of a second, begun
// as soon as the mouse is there), "move=x:y", "wheel=-3", "down", "right", "waits", "twenty". "film=12" writes the next twelve
// frames, one every 25 ms, beside the picture: how one page gives way to the next. "film=16:500": sixteen, half a second between two. "words" says which words of the page
// cannot be read whole, then puts the mouse on everything that answers to it, one after the other, and says it again;
// "press=Bots" is a click on the thing that says so. "crowd=64": with "alive", so many of his side on the map, and as many vehicles.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>

#include "../../BF2/Menu/Modern/ModernMenuWords.h"
#include "../../BF2/RendDX9/PageFade.h"
#include "../../BF2/RendDX9/SoftBackground.h"
#include "../../BF2/Game/Career/Awards.h"
#include "../../BF2/Game/Career/Career.h"
#include "../../BF2/Game/GraphicsSettings.h"
#include "../../BF2/Game/MapPlan.h"
#include "../../BF2/Game/Pages/PageContents.h"
#include "../../BF2/Menu/Modern/ModernMenuGame.h"
#include "../../BF2/Menu/Modern/ModernMenuUi.h"
#include "page_texts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>

namespace graphics = dice::hfe::graphics;

static std::string s_pages;                     // the folder of the pages

// PAGE_MOD_LINES: a file as a mod has it in Menu/Pages, about the page that it names, with "pageBuilder.page" in it.
static const dice::hfe::pages::Book& bookOfMod()
{
    static dice::hfe::pages::Book s_book;
    static bool s_read = false;
    const char* const path = std::getenv("PAGE_MOD_LINES");
    if (path && !s_read)
    {
        std::ifstream file(path, std::ios::binary);
        std::ostringstream text;
        text << file.rdbuf();
        std::vector<std::string> complaints;
        s_book.read(text.str(), complaints);
        for (const std::string& complaint : complaints)
            std::printf("page: %s\n", complaint.c_str());
    }
    s_read = true;
    return s_book;
}

namespace dice { namespace hfe { namespace pages {
const Contents& contents()
{
    static Contents s_contents;
    static bool s_read = false;
    if (s_read)
        return s_contents;
    s_read = true;
    std::ifstream file(s_pages + "/contents.con", std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    std::vector<std::string> complaints;
    s_contents.take(text.str(), bookOfMod().lines(), complaints);
    mapinfo::callThem(s_contents.list("vehicles.named"));
    for (const std::string& complaint : complaints)
        std::printf("page: %s\n", complaint.c_str());
    return s_contents;
}
} } }

namespace {

class Invented : public modernmenu::Backend
{
public:
    explicit Invented(const std::string& language) : m_language(language) {}

    graphics::Choices choices;
    bool  asking = false, opened = false, closed = false, everythingWaits = false;
    int   complaints = 0;

    void log(const std::string& line) override { std::printf("page: %s\n", line.c_str()); ++complaints; }
    std::string language() override { return m_language; }

    const dice::hfe::pages::Book* book(unsigned& said, bool& outlined) override
    {
        said = bookOfMod().version();
        outlined = std::getenv("PAGE_OUTLINE") != nullptr;
        return &bookOfMod();
    }
    // PAGE_LAYOUT: the file of the player.
    dice::hfe::pages::Layout own;
    bool ownRead = false;
    const dice::hfe::pages::Layout* layout() override
    {
        const char* const path = std::getenv("PAGE_LAYOUT");
        if (path && !ownRead)
        {
            std::ifstream file(path);
            own.read(std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()));
        }
        ownRead = true;
        return &own;
    }
    void keep(const dice::hfe::pages::Layout& layout) override { own = layout; std::printf("kept:\n%s", own.text().c_str()); }
    std::string exported(const std::string& page, const std::string& lines) override { std::printf("exported %s:\n%s", page.c_str(), lines.c_str()); return "OpenBF2Pages_" + page + ".con"; }
    std::vector<modernmenu::SettingRow> settings(const std::string& tab) override
    {
        std::vector<modernmenu::SettingRow> rows;
        const auto add = [&](const char* name, const char* group, modernmenu::Kind kind, const char* value, float fraction) {
            modernmenu::SettingRow row;
            row.name = name;
            row.group = group;
            row.kind = kind;
            row.value = value;
            row.fraction = fraction;
            row.places = 3;
            rows.push_back(row);
        };
        using modernmenu::Kind;
        if (tab == "sound")
        {
            add("sound.effects", "volume", Kind::Slider, "0.85", 0.85f);
            add("sound.music", "volume", Kind::Slider, "0.30", 0.30f);
            add("sound.voices", "volume", Kind::Slider, "1.00", 1.0f);
            add("sound.englishVoices", "volume", Kind::Switch, "0", 0.0f);
            add("sound.provider", "device", Kind::Choice, "hardware", 0.0f);
            add("sound.quality", "device", Kind::Choice, "High", 0.0f);
            add("sound.eax", "device", Kind::Switch, "1", 0.0f);
            add("sound.voip", "voip", Kind::Switch, "1", 0.0f);
            add("sound.voipPush", "voip", Kind::Switch, "1", 0.0f);
            add("sound.voipBoost", "voip", Kind::Switch, "0", 0.0f);
            add("sound.voipReceive", "voip", Kind::Slider, "1.00", 1.0f);
            add("sound.voipSend", "voip", Kind::Slider, "0.50", 0.5f);
            add("sound.voipThreshold", "voip", Kind::Slider, "0.10", 0.1f);
            return rows;
        }
        if (tab == "game")
        {
            add("game.autoReload", "play", Kind::Switch, "1", 0.0f);
            add("game.reverseWheel", "play", Kind::Switch, "1", 0.0f);
            add("game.tutorial", "play", Kind::Switch, "0", 0.0f);
            add("game.outOfVoting", "play", Kind::Switch, "1", 0.0f);
            add("game.intro", "play", Kind::Switch, "1", 0.0f);
            return rows;
        }
        if (tab == "hud")
        {
            add("game.crosshairColour", "sight", Kind::Choice, "green", 0.0f);
            add("game.crosshairAlpha", "sight", Kind::Slider, "0.80", 0.8f);
            add("game.mapRotates", "map", Kind::Switch, "1", 0.0f);
            add("game.minimapAlpha", "map", Kind::Slider, "0.80", 0.8f);
            add("game.iconAlpha", "map", Kind::Slider, "0.85", 0.85f);
            add("game.hudAlpha", "map", Kind::Slider, "0.60", 0.6f);
        }
        if (tab == "controls")
        {
            add("controls.mouse", "mouse", Kind::Slider, "1.25", 0.25f);
            add("controls.yaw", "mouse", Kind::Slider, "1.00", 0.33f);
            add("controls.pitch", "mouse", Kind::Slider, "0.80", 0.27f);
            add("controls.invert", "mouse", Kind::Switch, "0", 0.0f);
        }
        for (int i = 0; i < graphics::settingCount(); ++i)
        {
            const graphics::Setting& one = graphics::setting(i);
            const std::string group = one.group;
            static const std::map<std::string, std::string> tabs = {        // as ModernMenuBridge.cpp has them
                { "screen", "display" }, { "rate", "display" }, { "renderer", "display" }, { "edges", "graphics" }, { "distance", "graphics" }, { "shadows", "graphics" },
                { "light", "graphics" }, { "weather", "graphics" }, { "pictures", "maps" }, { "entering", "maps" }, { "card", "maps" }, { "chief", "maps" }, { "bots", "maps" },
                { "hud", "hud" }, { "pointer", "hud" }, { "mouse", "controls" }, { "keyboard", "controls" }, { "feet", "controls" },
                { "style", "menu" }, { "colours", "menu" }, { "page", "menu" }, { "spawn", "menu" }, { "places", "menu" }, { "view", "hud" }, { "free", "hud" }, { "field", "hud" } };
            if (!tabs.count(group) || tabs.at(group) != tab)
                continue;
            modernmenu::SettingRow row;
            row.name = one.name;
            row.group = one.group;
            row.value = value(i);
            const std::vector<std::string> places = offered(i);
            row.places = static_cast<int>(places.size());
            for (int k = 0; k < row.places; ++k)
                if (graphics::sameValue(places[k], row.value))
                    row.place = k;
            const std::string name = one.name;
            row.fraction = row.places > 1 ? static_cast<float>(row.place) / (row.places - 1) : 0.0f;
            if (group == "colours" && places.empty())
                row.value = choices.value(i);
            row.kind = group == "colours" && places.empty() ? Kind::Colour : places.empty() ? Kind::Button : places.size() == 2 && places[1] == "1" && name != "shadows.level"
                          && name != "feet.holdToAim" && name != "feet.crouchToggle" && name != "feet.sprintToggle" ? Kind::Switch
                     : name.find("Range") != std::string::npos || name.find("istance") != std::string::npos || name == "pointer.speed" || name == "feet.aimSpeed" || group == "view" || group == "free"
                     ? Kind::Slider : Kind::Choice;
            if (row.kind == Kind::Choice && places.size() <= 3)
                row.all = places;
            row.when = static_cast<modernmenu::When>(one.when);
            row.cpu = one.cpu;
            row.gpu = one.gpu;
            row.memory = one.memory;
            row.waits = everythingWaits && one.when != graphics::AtOnce;
            row.lightened = everythingWaits && one.grows;
            if (name == "screen.renderer" && inUse == "dx11")
            {
                row.why = "screen.renderer.fellBack";
                row.whyAbout = "screen.renderer=dx11";
            }
            if ((name == "shadows.contact" || name == "light.sunRays") && inUse == "d3d9")
            {
                row.off = true;
                row.value = "0";
                row.why = "screen.renderer.needed";
            }
            rows.push_back(row);
        }
        if (tab == "display")
        {
            add("shaders.rebuild", "renderer", Kind::Button, shaderRow, 0.0f);
            rows.back().when = modernmenu::Unsaid;
            rows.back().off = inMatch;
            rows.back().why = inMatch ? "shaders.atMenu" : "";
        }
        return rows;
    }
    std::string inUse = "d3d9";                 // the renderer that draws
    const char* shaderRow = "make";
    bool        inMatch = false;
    void set(const std::string& name, const std::string& value) override
    {
        const int index = graphics::settingNamed(name);
        value.empty() ? choices.forget(index) : choices.setValue(index, value);
    }
    void step(const std::string& name, int direction) override
    {
        const int index = graphics::settingNamed(name);
        const std::vector<std::string> places = offered(index);
        for (size_t k = 0; k < places.size(); ++k)
            if (graphics::sameValue(places[k], value(index)))
            {
                const int next = static_cast<int>(k) + (direction ? direction : 1);
                if (next >= 0 && next < static_cast<int>(places.size()))
                    choices.setValue(index, places[next]);
                choices.setPreset(graphics::Custom);
                return;
            }
    }
    std::vector<std::string> presets() override { return { "Automatic", "Origin", "Low", "Medium", "High", "Ultra" }; }
    std::string preset() override { return choices.preset() == graphics::NoPreset ? "Automatic" : graphics::presetName(choices.preset()); }
    std::string automaticPreset() override { return "High"; }
    void choosePreset(const std::string& name) override
    {
        choices.forgetPresetValues();
        choices.setPreset(graphics::presetNamed(name));
    }
    void forgetAll(const std::string&) override { choices = graphics::Choices(); }
    void slide(const std::string& name, float fraction, bool) override
    {
        const int index = graphics::settingNamed(name);
        const std::vector<std::string> places = index < 0 ? std::vector<std::string>() : offered(index);
        if (places.size() > 1)
            choices.setValue(index, places[static_cast<size_t>(fraction * (places.size() - 1) + 0.5f)]);
        slid = fraction;
    }
    std::vector<std::string> maps() override
    {
        return { "InfantryPlayerInputControlMap", "LandPlayerInputControlMap", "AirPlayerInputControlMap",
                 "HelicopterPlayerInputControlMap", "SeaPlayerInputControlMap" };
    }
    std::string map() override { return chosenMap; }
    void chooseMap(const std::string& name) override { chosenMap = name; }
    std::vector<modernmenu::BindingRow> bindings() override
    {
        static const char* const lines[][4] = {
            { "movement", "forward", "Z", "HAUT" }, { "movement", "backward", "S", "BAS" }, { "movement", "strafeLeft", "Q", "" },
            { "movement", "strafeRight", "D", "" }, { "movement", "jump", "ESPACE", "" }, { "movement", "crouch", "CTRL", "" },
            { "movement", "prone", "W", "" }, { "movement", "sprint", "MAJ", "" }, { "movement", "use", "E", "@mouse.button.3" },
            { "weapon", "fire", "@mouse.button.0", "" }, { "weapon", "altFire", "@mouse.button.1", "" }, { "weapon", "reload", "R", "" },
            { "weapon", "nextWeapon", "@mouse.axis.2", "" }, { "weapon", "pickKit", "G", "" }, { "talk", "sayAll", "J", "" },
            { "talk", "sayTeam", "K", "" }, { "talk", "saySquad", "L", "" }, { "game", "map", "M", "" }, { "game", "scores", "TAB", "" } };
        std::vector<modernmenu::BindingRow> rows;
        for (const auto& line : lines)
        {
            modernmenu::BindingRow row;
            row.name = "bind:" + std::to_string(rows.size());
            row.group = line[0];
            row.action = std::string("action.") + line[1];
            row.first = line[2];
            row.second = line[3];
            row.waits = row.name == asked ? 2 : 0;
            rows.push_back(row);
        }
        return rows;
    }
    void bind(const std::string& name, bool) override { asked = name; }
    void clear(const std::string&, bool) override {}
    bool canExchange() override { return !asked.empty(); }
    void exchange() override { asked.clear(); }
    modernmenu::Look look() override
    {
        modernmenu::Look look;
        look.style = choices.value(graphics::settingNamed("style.name"));
        look.palette = choices.value(graphics::settingNamed("colour.palette"));
        for (const char* role : { "panel", "text", "accent", "side1", "side2", "warn" })
        {
            const std::string own = choices.value(graphics::settingNamed(std::string("colour.") + role));
            if (!own.empty())
                look.colours.emplace_back(role, own);
        }
        look.change = choices.value(graphics::settingNamed("style.change"));
        look.wide = choices.value(graphics::settingNamed("style.width")) != "narrow";
        const std::string panel = value(graphics::settingNamed("style.panel")), text = value(graphics::settingNamed("style.text"));
        look.panel = panel == "clear" ? 0.62f : panel == "solid" ? 1.0f : 0.87f;
        look.text = text == "small" ? 0.88f : text == "large" ? 1.12f : text == "larger" ? 1.25f : 1.0f;
        look.still = value(graphics::settingNamed("style.still")) == "1";
        return look;
    }
    std::string notice(std::string& about) override
    {
        about = "action.jump";
        return asked.empty() ? std::string() : "notice.taken";
    }
    std::string chosenMap = "InfantryPlayerInputControlMap", asked;
    float slid = -1.0f;
    modernmenu::Status status() override
    {
        modernmenu::Status status;
        status.framesPerSecond = 143.7f;
        status.videoMegabytesUsed = 2310;
        status.videoMegabytes = 12281;
        status.processor = "AMD Ryzen 7 5800X 8-Core Processor";
        status.card = "NVIDIA GeForce RTX 4070";
        status.processorUse = 38;
        status.cardUse = 94;
        status.memory = 32693;
        status.memoryUsed = 14210;
        status.memoryOfGame = 3180;
        return status;
    }
    bool confirming(float& left) override { left = 11.4f; return asking; }
    void confirm(bool) override { asking = false; }
    std::string keyLabel(const std::string& setting) override { return setting == "page.key" ? "PAUSE" : ""; }
    bool waitsForKey(const std::string&) override { return false; }
    void changeKey(const std::string&) override {}
    void open() override { opened = true; }
    void close() override { closed = true; }

private:
    std::vector<std::string> offered(int index)
    {
        const graphics::Setting& one = graphics::setting(index);
        if (std::string(one.values) == "1 0")       // as ModernMenuBridge::placesOf
            return { "0", "1" };
        if (*one.values)
            return graphics::words(one.values);
        if (std::string(one.name) == "video.antialiasing")
            return graphics::words("Off 2Samples 4Samples 8Samples");
        if (std::string(one.name) == "video.resolution")
            return graphics::words("1920x1080@165Hz 2560x1080@165Hz 3440x1440@165Hz");
        return std::vector<std::string>();
    }
    std::string value(int index)
    {
        graphics::Conditions conditions;
        conditions.presets = true;              // as in a mod with openbf2.image.presets
        const std::vector<std::string> places = offered(index);
        const std::string group = graphics::setting(index).group, name = graphics::setting(index).name;
        if (name == "style.name")
            return choices.value(index);
        if (std::string(graphics::setting(index).values) == "1 0" && choices.value(index).empty())
            return "1";
        const bool style = group == "style" || group == "colours" || group == "card" || group == "chief";       // the first value is the usual one
        const std::string value = graphics::resolved(graphics::setting(index), index, choices,
                                                     places.empty() ? "" : style ? places.front() : places.back(), false, conditions);
        return value.empty() ? "Pause" : value;
    }
    std::string m_language;
};

// A game with a few profiles, maps and servers. `files` is the folder of a mod, for the pictures of its maps.
class InventedGame : public modernmenu::Game
{
public:
    double matchLeft = 0.0;                                 // seconds until the match is over; 0: it has no limit
    bool battle = false;                                    // the flags and the tickets as they are in the middle of a match
    std::shared_ptr<const modernmenu::MapCard> fought, foughtOf;
    std::shared_ptr<const modernmenu::MapCard> inBattle(const std::shared_ptr<const modernmenu::MapCard>& card)
    {
        if (!battle || !card || foughtOf == card)
            return battle && card ? fought : card;
        const std::shared_ptr<modernmenu::MapCard> now(new modernmenu::MapCard(*card));
        for (std::size_t i = 0; i < now->flags.size(); ++i)
        {
            modernmenu::CardFlag& flag = now->flags[i];
            flag.team = flag.base ? flag.team : i % 4 == 3 ? 0 : i % 2 ? 1 : 2;
            flag.state = flag.base ? modernmenu::CardFlag::Quiet : i % 5 == 1 ? modernmenu::CardFlag::Lost : i % 5 == 3 ? modernmenu::CardFlag::Won : modernmenu::CardFlag::Quiet;
        }
        now->tickets[0] = 360;
        now->tickets[1] = 74;
        for (int t = 0; t < 2; ++t)
            if (now->team[t].empty())
                now->team[t] = t ? "US" : "CH";
        foughtOf = card;
        return fought = now;
    }
    double timeLeft() override { return matchLeft; }
    bool commandCut = false, commandDead = false;           // his installations stand at a flag that is not his; he waits to come in
    bool commandBack = false;                               // and the flag is his again
    std::string commandKey(const std::string& deed) override
    {
        static const std::map<std::string, std::string> meant = { { "attack", "A" }, { "defend", "D" }, { "go", "G" }, { "destroy", "X" }, { "regroup", "R" }, { "hold", "H" }, { "all", "S" }, { "eyes", "E" },
            { "live", "L" }, { "plan", "P" }, { "artillery", "F" }, { "drone", "U" }, { "scan", "N" }, { "crate", "C" }, { "vehicle", "J" }, { "jam", "B" } };
        const auto one = meant.find(deed);
        return one == meant.end() ? std::string() : one->second;
    }
    std::string who = "Player", files, last;
    bool        runs = false;
    float       progress = 0.62f;
    int         picture = 0, working = 0, sky = 0;

    std::string player() override { return who; }
    std::vector<modernmenu::ProfileRow> profiles() override
    {
        std::vector<modernmenu::ProfileRow> rows(3);
        rows[0].name = "Player";
        rows[1].index = 1; rows[1].name = "Soldat en ligne"; rows[1].online = rows[1].remembered = true;
        rows[2].index = 2; rows[2].name = "Essai";
        return rows;
    }
    std::string login(int index, const std::string&, bool) override { who = profiles()[index].name; return ""; }
    std::string createProfile(const std::string& name) override { last = "create " + name; return name.empty() ? "menu.badName" : ""; }
    std::string deleteProfile(int index) override { last = "delete " + std::to_string(index); return ""; }
    void logOut() override { who.clear(); }
    bool running() override { return runs; }
    void resume() override { last = "resume"; }
    modernmenu::ShaderWork made;
    modernmenu::ShaderWork shaderWork() override { return made; }
    std::string weather() override { return sky ? "rule.weather" + std::to_string(sky + 1) : "menu.weatherOwn"; }
    void nextWeather() override { sky = (sky + 1) % 10; }
    void leave() override { last = "leave"; }
    void quit() override { last = "quit"; }
    void originalMenu() override { last = "original"; }
    void startMod(const std::string& path) override { last = "mod " + path; }
    std::vector<modernmenu::ModChoice> mods() override
    {
        const auto one = [](const char* folder, const char* name, const char* about, const char* version, bool now) {
            modernmenu::ModChoice mod;
            mod.path = std::string("mods/") + folder;
            mod.folder = folder;
            mod.name = name;
            mod.about = about;
            mod.version = version;
            mod.now = now;
            return mod;
        };
        return { one("Aix_Extended", "Allied Intent Extended", "Designed from the ground up to be 100% single player and coop compatible. With a huge amount of original content, maps, vehicles and weapons, it is "
                     "the premiere single player mod for this game. Enjoy its intensity with your friends or by yourself! And one more line, for there are mods that tell a long story of themselves.", "3.0", true),
                 one("bf2", "Battlefield 2", "The game as it came.", "BF2 1.5", false), one("fh2", "Forgotten Hope 2", "", "4.6.320", false), one("MVMOD", "MV MOD", "", "1.0", false) };
    }
    std::vector<modernmenu::MapChoice> maps() override
    {
        std::vector<modernmenu::MapChoice> rows;
        for (const char* path : { "Dalian_plant", "Daqing_oilfields", "Dragon_valley", "FuShe_Pass", "Gulf_of_Oman", "Kubra_dam",
                                  "Mashtuur_City", "Operation_Clean_Sweep", "Sharqi_peninsula", "Songhua_Stalemate",
                                  "Strike_at_Karkand", "Wake_Island_2007", "Zatar_Wetlands" })
            for (const char* mode : { "gpm_coop", "gpm_cq" })
            {
                if (std::string(mode) == "gpm_coop" && std::string(path) == "Kubra_dam")
                    continue;                   // one that the bots do not know
                modernmenu::MapChoice row;
                row.path = row.name = path;
                std::replace(row.name.begin(), row.name.end(), '_', ' ');
                row.mode = mode;
                row.description = "Les forces de l'USMC tentent de prendre la centrale nucl\xC3\xA9" "aire, dont les tours dominent toute la "
                                  "c\xC3\xB4te. L'arm\xC3\xA9" "e chinoise tient le port, l'a\xC3\xA9rodrome et les acc\xC3\xA8s de la presqu'\xC3\xAEle.";
                row.picture = "game:Levels/" + row.path + "/Info/loadmap.png";
                row.sizes = { 16, 32, 64 };
                if (std::string(mode) == "gpm_coop" && row.path[0] == 'S')
                    row.sizes = { 16 };
                rows.push_back(row);
                if (std::string(mode) == "gpm_cq")
                    continue;
                row.solo = true;                // a level with a layout for each size, one with all of them for each, and those without
                if (row.path[1] != 'a')
                    rows.push_back(row);
                else
                    for (int i = 1; i <= 3; ++i)
                    {
                        row.mode = "sp" + std::to_string(i);
                        row.sizes = row.path == "Dalian_plant" ? std::vector<int>{ 8 << i } : std::vector<int>{ 16, 32, 64 };
                        rows.push_back(row);
                    }
            }
        return rows;
    }
    modernmenu::Matches kept;
    bool read = false;
    modernmenu::Matches matches() override
    {
        const std::vector<modernmenu::MapChoice> all = maps();
        if (read || all.empty())
            return kept;
        read = true;
        kept.last.map = all[0].path;
        kept.last.mode = all[0].mode;
        kept.last.size = all[0].sizes.back();
        for (const modernmenu::MapChoice& map : all)
            if (!modernmenu::tallyOf(kept, map.path))
                kept.tallies.push_back({ map.path, 12, 7, 64 });
        modernmenu::GameSetup one = kept.last;
        one.botCount = 48;
        one.rules.choose(dice::hfe::matchrules::LevelOne, 3);
        one.rules.choose(dice::hfe::matchrules::LevelTwo, 3);
        one.rules.choose(dice::hfe::matchrules::Vehicles, dice::hfe::matchrules::OnFoot);
        modernmenu::keepMatch(kept, one, "Infanterie 64 \xC3\x89lite");
        one.rules = dice::hfe::matchrules::Rules();
        one.botCount = 63;
        modernmenu::keepMatch(kept, one, "Grande bataille");
        return kept;
    }
    void keep(const modernmenu::Matches& matches) override
    {
        kept = matches;
        std::printf("kept: %d maps, %d saved\n", static_cast<int>(kept.maps.size()), static_cast<int>(kept.saved.size()));
    }
    std::string create(const std::vector<modernmenu::GameSetup>& matches) override
    {
        const modernmenu::GameSetup& setup = matches[0];
        last = std::to_string(matches.size()) + " map(s), start " + setup.map + " " + setup.mode + " " + std::to_string(setup.size) + " bots " + std::to_string(setup.bots ? setup.botCount : 0);
        return "";
    }
    void browse(const std::string& source) override { last = "browse " + source; }
    bool browsing() override { return false; }
    bool servers(std::vector<modernmenu::ServerRow>& rows, long long& revision) override
    {
        if (revision == 1)
            return false;
        revision = 1;
        static const char* const names[] = { "=PG= 64 Karkand 24/7 | 300 % tickets", "Hackerspace AIX 2 coop", "Alpha Project - Air Maps",
                                             "TBF serveur fran\xC3\xA7" "ais", "NAW Infantry Only", "Escadron du dimanche" };
        for (int i = 0; i < 24; ++i)
        {
            modernmenu::ServerRow row;
            row.name = names[i % 6];
            row.map = i % 2 ? "Strike at Karkand 64" : "Dalian Plant 32";
            row.mode = i % 3 ? "mode.gpm_cq" : "mode.gpm_coop";
            row.address = "10.0.0." + std::to_string(i + 1);
            row.players = i > 20 ? 0 : 64 - i * 3;
            row.places = 64;
            row.ping = 18 + i * 7;
            row.queryPort = 29900;
            row.hostPort = 16567;
            row.locked = i % 5 == 3;
            row.favourite = i == 1;
            row.playable = i % 4 != 2;
            rows.push_back(row);
        }
        return true;
    }
    std::string join(const std::string& address, int port, int, const std::string&) override
    {
        last = "join " + address + ":" + std::to_string(port);
        return "";
    }
    void setFavourite(const modernmenu::ServerRow&, bool) override {}
    // Out of the level's own scripts, in @server/<level> of PAGE_GAME_FILES: tweak/<vehicle>.tweak beside them.
    std::string leaving(std::string& level, int& percent) override { level = "Dalian Plant"; percent = 15; return "leave.menu"; }
    int standard(const std::string& rule) override { return rule == "downTime" ? 12 : 1; }
    std::vector<modernmenu::CardRide> everything;
    const std::vector<modernmenu::CardRide>& ridesOfMod(bool& done) override
    {
        static const char* const all[][3] = { { "rutnk_t90", "T-90", "tank" }, { "gbtnk_challenger", "Challenger 2", "tank" }, { "apc_btr90", "BTR-90", "apc" }, { "gbapc_warrior", "Warrior", "apc" },
            { "jep_mec_paratrooper", "GAZ-3937 Vodnik", "jeep" }, { "gbjep_landrover", "Land Rover", "jeep" }, { "ahe_havoc", "Mi-28 Havoc", "attackHelicopter" }, { "chhe_z8", "Z-8", "helicopter" } };
        done = everything.size() >= 8;
        if (!done && shown)
        {
            modernmenu::CardRide one;
            one.vehicle = all[everything.size()][0];
            one.name = all[everything.size()][1];
            one.kind = all[everything.size()][2];
            for (const modernmenu::CardRide& ride : shown->rides)
                one.icon = ride.kind == one.kind ? ride.icon : one.icon;
            everything.push_back(one);
        }
        return everything;
    }
    std::vector<modernmenu::AssetOffer> assetsOfMod() override
    {
        return { { "artillery", "order.artillery", "" }, { "drone", "order.drone", "" }, { "scan", "order.scan", "" }, { "vehicle", "order.vehicle", "" }, { "crate", "order.crate", "" },
                 { "jammercontrolobject", "command.asset.jammer", "" }, { "paradropcontrolobject", "command.asset.paradrop", "" } };
    }
    std::shared_ptr<const modernmenu::MapCard> card(const modernmenu::GameSetup& chosen) override
    {
        modernmenu::GameSetup setup = chosen;
        if (modernmenu::ofSolo(setup.mode))         // the files that this program is given have none
            setup.mode = modernmenu::kCoop;
        const std::string key = setup.map + "/" + setup.mode + "/" + std::to_string(setup.size) + (setup.open ? "" : "/solo");
        if (shown && key == shownKey)
            return shown;
        const auto whole = [this](const std::string& path) { std::string data; return readFile(path, data) ? data : std::string(); };
        modernmenu::CardFiles from;
        from.level = [&](const std::string& path) {
            std::string text = whole("@server/" + setup.map + "/" + path);
            if (const char* const lines = path == "Init.con" ? std::getenv("PAGE_DROP_LINES") : 0)          // "gameLogic.addTeamDropVehicle 2 ustnk_m1a2;..."
                for (const std::string& one : modernmenu::cut(lines, ';'))
                    text += "\n" + one;
            return text;
        };
        from.game = whole;
        from.tweak = [&](const std::string& vehicle) { return whole("tweak/" + vehicle + ".tweak"); };
        from.picture = [&](std::string path) {
            std::replace(path.begin(), path.end(), '\\', '/');
            if (path.size() > 4 && path[path.size() - 4] == '.')
                path.resize(path.size() - 4);
            for (const char* ending : { ".dds", ".tga" })
                if (!whole("Menu/HUD/Texture/" + path + ending).empty() && !modernmenu::allBlack(whole("Menu/HUD/Texture/" + path + ending)))
                    return "game:Menu/HUD/Texture/" + path + ending;
            return std::string();
        };
        if (texts.empty())                          // of the game: "key<tab>text", one a line, in @texts.txt
        {
            const std::string all = whole("@texts.txt");
            for (size_t begin = 0, end; begin < all.size(); begin = end + 1)
            {
                end = std::min(all.find('\n', begin), all.size());
                const size_t tab = all.find('\t', begin);
                if (tab < end)
                    texts[all.substr(begin, tab - begin)] = all.substr(tab + 1, end - tab - 1);
            }
            texts[""] = "";
        }
        from.text = [this](const std::string& key, const std::string& otherwise) {
            const std::map<std::string, std::string>::const_iterator found = key.empty() ? texts.end() : texts.find(key);
            return found == texts.end() ? otherwise : found->second;
        };
        dice::hfe::mapinfo::Description own;
        std::vector<std::string> complaints;
        dice::hfe::mapinfo::read(whole("@server/" + setup.map + "/map.con"), own, complaints);
        const std::shared_ptr<modernmenu::MapCard> made(new modernmenu::MapCard(modernmenu::cardOf(setup.mode, setup.size, from, own, plan, legs)));
        made->title = dice::hfe::mapinfo::titleOf(setup.map);
        made->mode = setup.open ? "mode." + setup.mode : "mode.solo";
        made->ground = "game:@client/" + setup.map + "/Hud/Minimap/ingameMap.dds";
        made->hatching = plan.area.size() > 2 || !legs.empty() ? "game:@hatching/" + key + ".tga" : "";
        for (int i = 1; i <= 4; ++i)
        {
            const std::string photo = "Levels/" + setup.map + "/Info/loadbackground" + std::to_string(i);
            for (const std::string& ending : { "_" + setup.mode + "_" + std::to_string(setup.size) + ".png", std::string(".jpg"), std::string(".png") })
                if (static_cast<int>(made->photos.size()) < i && !whole(photo + ending).empty())
                    made->photos.push_back("game:" + photo + ending);
        }
        shownKey = key;
        return shown = made;
    }
    // Where and with what he comes into the game: a side, its classes and a kit that has something to choose from in three places.
    bool squadLeads = true, squadIdle = false, squadCommands = false;
    int  squadUntil = 0;
    bool squadPage() override { return true; }
    bool arsenalPage() override { return true; }
    bool commandPage() override { return true; }
    bool commandLeads = true, commandLost = false;
    bool commandPlain = false;                          // a mod that has no cameras
    int  commandFar = -1;                   // the level of CommandScreen::Near, -1: he may go where he likes
    bool commandOwn = false;                // the mod has written assets of its own
    bool commandLands = false;                          // men out of the sky: one is open, and he can have another
    bool commandShips = false;                          // something flies for him and shoots
    bool commandRanges = false;                         // the dials of the engine, that go by the wheel
    std::string commandLooks;                           // how his drone does so: "cone", "pulse", "steady"
    std::string commandRoute;                           // how the dial of its way stands: "once", "back", "loop"
    std::string commandScan;                            // his satellite goes over the map, and how: "pass", "back", "strip", or one of them with "+south"
    bool scanLine(modernmenu::ScanShow& now) override
    {
        if (commandScan.empty())
            return false;
        now.south = commandScan.find("+south") != std::string::npos;
        now.strip = commandScan.compare(0, 5, "strip") == 0;
        now.returns = commandScan.compare(0, 4, "back") == 0;
        now.at = -40.0;
        now.low = now.strip ? -130.0 : -1.0e9;
        now.high = now.strip ? 170.0 : 1.0e9;
        return true;
    }
    bool commandFlies = false;                          // it flies along one
    bool lives = false;                                 // a full match, in which everybody goes somewhere: what the pages cost while it does
    static double seconds()
    {
        LARGE_INTEGER now, second;
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&second);
        return static_cast<double>(now.QuadPart) / second.QuadPart;
    }
    static void walk(int who, double& x, double& z, double& turn)
    {
        const double at = seconds() * (0.05 + 0.004 * (who % 11)) + 0.7 * who, wide = 60.0 + 13.0 * (who % 17);
        x = -180.0 + 41.0 * (who % 13) + wide * std::sin(at);
        z = -160.0 + 37.0 * (who % 9) + wide * std::cos(at);
        turn = 57.29578 * std::atan2(std::cos(at), -std::sin(at));
    }
    void whereNow(std::vector<modernmenu::CardStand>& all) override
    {
        for (modernmenu::CardStand& one : all)
            if ((one.there = lives && one.player != modernmenu::CardStand::kSelf))
                walk(one.thing ? static_cast<int>(one.thing) - 1000 : one.player >= 1000 ? one.player - 1000 : one.player / 10 - 1, one.x, one.z, one.turn);
    }
    int crowded = 0;
    static std::vector<modernmenu::CardPerson> crowd(int friends, int rides, int foes, const std::string& icon)
    {
        std::vector<modernmenu::CardPerson> all;
        for (int i = 0; i < friends + rides + foes; ++i)
        {
            double turn = 0.0;
            const bool foe = i >= friends + rides, ride = i >= friends && !foe;
            if (std::sin(seconds() * 0.9 + 1.7 * i) > 0.75)         // he is dead for a while: those behind him move up in the list
                continue;
            modernmenu::CardPerson one(0.0, 0.0, "", foe ? modernmenu::CardPerson::Enemy : ride ? modernmenu::CardPerson::Ride : i % 6 ? modernmenu::CardPerson::Ally : modernmenu::CardPerson::Own);
            walk(i, one.x, one.z, turn);
            one.id = (ride ? "v" : foe ? "e" : "p") + std::to_string(i);
            if (ride || foe)
                one.thing = 1000 + i;
            else
                one.player = 1000 + i;
            one.turns = !foe;
            one.turn = turn;
            one.name = "Somebody " + std::to_string(i);
            one.state = "Medic";
            one.squad = i % 9 + 1;
            one.health = 0.5 + 0.5 * std::sin(seconds() * 0.3 + i);
            one.icon = ride ? icon : std::string();
            all.push_back(one);
        }
        return all;
    }
    std::vector<modernmenu::FeedLine> feed() override
    {
        const auto line = [this](const char* who, int one, const char* whom, int other, const char* icon, const char* word, bool radio) {
            modernmenu::FeedLine now;
            const std::string file = std::string("Menu/HUD/Texture/Ingame/Weapons/Icons/Hud/Selection/") + icon + ".tga";
            std::string data;
            now.who = who, now.whom = whom, now.icon = *icon && readFile(file, data) ? "game:" + file : "", now.word = word;
            now.whoTone = one, now.whomTone = other, now.radio = radio;
            return now;
        };
        return { line("R. Edgren", 2, "M. Le", 1, "USRIF_M4", "", false), line("J. Persson", 4, "C. Tou", 2, "USLMG_M249SAW", "", false),
                 line("", 1, "", 0, "", "J. Hartling: Enemy armour spotted", true), line("Player 1", 3, "M. Fritze", 2, "", "Knife", false) };
    }
    int mixed = -1;                         // everybody stands still, and with every step others are there in their place, on foot or in something
    std::vector<modernmenu::CardPerson> mixture(const modernmenu::MapCard* card) const
    {
        std::vector<modernmenu::CardPerson> all;
        std::vector<std::string> icons;
        for (std::size_t i = 0; card && i < card->vehicles.size(); ++i)
            if (std::find(icons.begin(), icons.end(), card->vehicles[i].icon) == icons.end())
                icons.push_back(card->vehicles[i].icon);
        for (int i = 0; i < 60; ++i)
        {
            const int part = (i * 7 + mixed * (3 + i % 4)) % 9;
            if (part == 8)
                continue;                       // nobody
            const bool ride = part >= 3 && part < 6 && !icons.empty(), foe = part >= 6;
            modernmenu::CardPerson one(-420.0 + 95.0 * (i % 10), -330.0 + 130.0 * (i / 10), "", part == 7 && !icons.empty() ? modernmenu::CardPerson::EnemyRide
                                       : foe ? modernmenu::CardPerson::Enemy : ride ? modernmenu::CardPerson::Ride : part == 0 ? modernmenu::CardPerson::Own : modernmenu::CardPerson::Ally);
            one.key = std::to_string(i) + (ride ? "v" : foe ? "m" : "p") + std::to_string(part) + "/" + std::to_string(mixed / 3);
            one.id = part == 6 ? std::string() : one.key;
            one.turns = part != 6;
            one.turn = 30.0 * i;
            one.name = "Somebody " + std::to_string(i);
            one.squad = i % 9 + 1;
            one.leader = part == 1 && i % 3 == 0;
            one.icon = ride || part == 7 ? icons[(i + mixed) % icons.size()] : std::string();
            all.push_back(one);
        }
        return all;
    }
    bool commandShip(bool on) override { return on && commandShips; }
    bool squadMany = false;                             // his side has what a mod can add for its commander
    bool squadLonely = false;                           // he leads a squad in which there is nobody else
    bool commandJams = false, commandDark = false;      // there is a drone that jams, and one is up; the enemy jams his map
    std::vector<modernmenu::CommandAsset> assetsExplained() override { return commandScreen().assets; }
    modernmenu::CommandScreen commandScreen() override
    {
        modernmenu::CommandScreen now;
        now.commands = commandLeads;
        now.alive = now.there = now.speaks = true;
        now.side = 1;
        now.assist = 2;
        now.loose = 3;
        now.sky = commandLeads && !commandLost ? 240.0 : 0.0;
        now.skyLost = commandLeads && commandLost ? "dish" : "";
        now.eyes = now.sky > 0.0 && (commandFar < 0 || commandFar == 2);
        now.plans = commandLeads && !commandPlain;
        now.looks = commandLeads && !commandPlain;
        now.eyes = now.eyes && now.looks;
        now.x = -380.0;
        now.z = 120.0;
        now.lived = true;
        if (commandDead)
            now.alive = now.there = now.eyes = false, now.sky = 0.0, now.skyLost = "dead";
        if (commandCut)
            now.eyes = false, now.sky = 0.0, now.skyLost = "flag";
        if (!commandLeads)
            now.commander = "R. Kessler", now.mayVote = true;
        const auto squad = [&now](int number, const char* name, std::vector<double> health, double x, double z, const char* job, const char* place, int progress, int seconds) {
            modernmenu::CommandSquad one;
            one.number = number;
            one.name = name;
            one.health = std::move(health);
            for (const double each : one.health)
                one.standing += each > 0.0;
            static const char* const kMen[] = { "R. Lopez", "J. Persson", "J. Hartling", "S. Lindgren", "K. Kim", "D. Mod" };
            for (std::size_t i = 0; i < one.health.size(); ++i)
            {
                one.men.push_back(std::make_pair(number * 10 + static_cast<int>(i), std::string(kMen[i % 6])));
                modernmenu::SquadMan man;
                man.player = one.men.back().first;
                man.name = one.men.back().second;
                man.icon = i % 3 == 0 ? "images/order_attack.png" : i % 3 == 1 ? "images/order_repair.png" : "images/order_crate.png";
                man.health = std::max(0.0, one.health[i]);
                man.state = one.health[i] < 0.0 ? 4 : one.health[i] <= 0.0 ? 0 : one.health[i] < 0.5 ? 1 : 3;
                man.leader = !i;
                man.vehicle = number == 4 ? "M1A2 ABRAMS" : "";
                man.x = x + 14.0 * i;
                man.z = z - 9.0 * i;
                one.soldiers.push_back(man);
            }
            one.x = x;
            one.z = z;
            one.there = true;
            one.job = job;
            one.place = place;
            one.progress = progress;
            one.seconds = seconds;
            now.squads.push_back(one);
        };
        squad(1, "Alpha", { 1.0, 0.8, 0.3, 1.0, 0.9, 1.0 }, 20.0, -60.0, "take", "Power Plant", 1, 0);
        squad(2, "Bravo", { 1.0, 1.0, 0.0, 0.6, -1.0 }, -120.0, 160.0, "hold", "Construction Site", 0, 34);
        squad(3, "Charlie", { 0.45, 1.0, 1.0 }, -260.0, 30.0, "move", "Main Entrance", 3, 0);
        squad(4, "Delta", { 1.0, 1.0, 1.0, 1.0, 1.0 }, -90.0, -210.0, "", "", -1, 0);
        if (now.squads[2].progress == 3)        // led by a player: what he has told his bots
            now.squads[2].place = "@told.near|Main Entrance";
        now.squads[3].vehicle = "M1A2 ABRAMS";
        now.squads[1].own = !commandLeads;
        now.squads[0].duty.kind = 5;
        now.squads[0].duty.x = 160.0;
        now.squads[0].duty.z = -140.0;
        now.squads[0].duty.place = "Power Plant";
        now.squads[2].duty.kind = 4;
        now.squads[2].duty.x = -330.0;
        now.squads[2].duty.z = -150.0;
        const auto asset = [&now](int number, const char* name, int left, int whole, int running, bool lost) {
            modernmenu::CommandAsset one;
            one.number = number;
            one.name = name;
            one.left = left;
            one.whole = whole;
            one.running = running;
            one.lost = lost;
            now.assets.push_back(one);
        };
        asset(0, "artillery", 0, 60, 0, false);
        asset(1, "drone", 22, 35, 22, false);
        asset(4, "scan", commandLost ? 0 : 9, 16, 0, commandLost);
        asset(3, "crate", 0, 60, 0, false);
        asset(2, "vehicle", 72, 90, 0, false);
        now.assets[2].damage = commandLost ? 0 : 4;
        if (commandOwn)                         // docs/command-assets.md: a mod that has written dials, and two of its own
        {
            const auto dial = [](const char* name, std::vector<std::string> notches, std::vector<double> times, int start) {
                modernmenu::CommandDial one;
                one.name = name;
                one.notches = notches;
                one.times = times;
                one.start = start;
                return one;
            };
            now.assets[0].dials = { dial("shells", { "4", "8", "16" }, { 0.6, 1.0, 1.8 }, 1), dial("radius", { "25", "50", "90" }, { 1.3, 1.0, 1.1 }, 1) };
            now.assets[0].wait = 60.0;
            asset(5, "crate", 0, 90, 0, false);
            now.assets.back().title = "Truck and gun";
            now.assets.back().charges = 2;
            asset(6, "artillery", 0, 0, 0, false);
            now.assets.back().title = "Paratroopers";
            now.assets.back().why = "few";
        }
        if (commandRanges)
        {
            const auto range = [](const char* name, double least, double most, double step, double low, double high, double own) {
                modernmenu::CommandDial one;
                one.name = name;
                one.start = -1;
                one.least = least, one.most = most, one.step = step, one.low = low, one.high = high, one.own = own;
                return one;
            };
            const auto words = [](const char* name, std::vector<std::string> notches, std::vector<double> times) {
                modernmenu::CommandDial one;
                one.name = name;
                one.notches = notches;
                one.times = times;
                return one;
            };
            now.assets[0].dials = { range("shells", 1, 60, 1, 0.4, 2.7, 21), range("radius", 15, 150, 5, 1.4, 1, 50), range("rhythm", 0.5, 6, 0.5, 1.2, 0.9, 1.5) };
            now.assets[0].wait = 30.0;
            now.assets[0].radius = 50.0;
            now.assets[1].dials = { words("mode", { "sweep", "cone", "pulse", "steady" }, { 1, 1, 0.8, 2 }), words("path", { "still", "once", "back", "loop" }, { 1, 1.3, 1.3, 1.3 }), range("radius", 40, 300, 10, 0.5, 2.6, 100), range("duration", 10, 90, 5, 0.5, 2.4, 35),
                                    words("targets", { "all", "foot", "ground", "air" }, { 1, 0.8, 0.8, 0.8 }) };
            now.assets[1].left = now.assets[1].running = 0;
            now.assets[1].wait = 25.0;
            now.assets[1].runsFirst = true;
            now.assets[1].radius = 100.0;
            now.assets[1].follow = 1.5;
            now.assets[1].speed = 22.0;
            now.assets[1].dials[1].start = commandRoute == "once" ? 1 : commandRoute == "back" ? 2 : commandRoute == "loop" ? 3 : 0;
            now.assets[1].dials[3].own = 30.0;
            now.assets[2].left = 0;
            now.assets[2].dials = { words("mode", { "pass", "back", "strip" }, { 1, 1.5, 0.6 }), range("radius", 50, 500, 25, 0.7, 1.6, 150), words("pace", { "50", "100", "200" }, { 1.3, 1, 0.8 }),
                                    words("direction", { "east", "south" }, { 1, 1 }), words("share", { "commander", "squad", "team" }, { 1, 1.3, 2 }) };
            now.assets[2].dials[0].start = commandScan.compare(0, 4, "back") == 0 ? 1 : commandScan.compare(0, 5, "strip") == 0 ? 2 : 0;
            now.assets[2].dials[2].start = 1;
            now.assets[2].dials[3].start = commandScan.find("+south") != std::string::npos ? 1 : 0;
            now.assets[2].wait = 20.0;
            now.assets[2].runsFirst = true;
        }
        if (commandRides)                       // the vehicles that a map lets fall, one of each state
        {
            static const struct { const char* vehicle; const char* name; const char* icon; const char* why; int left, remain, there; } all[] = {
                { "usjep_hmmwv", "HMMWV", "jeep", "", 0, -1, 1 }, { "usapc_lav25", "LAV-25", "APC", "", 0, 3, 0 }, { "ustnk_m1a2", "M1A2 Abrams", "Tank", "cooldown", 134, 1, 0 },
                { "usaav_m6", "M6 Linebacker", "AAVehicle", "there", 0, 1, 1 }, { "ustnk_m1a1", "M1A1", "Tank", "empty", 0, 0, 0 } };
            for (const auto& one : all)
            {
                modernmenu::CommandRide ride;
                ride.vehicle = one.vehicle;
                ride.name = one.name;
                ride.icon = std::string("game:Menu/HUD/Texture/Ingame/Vehicles/Icons/Minimap/mini_") + one.icon + ".dds";
                ride.why = one.why;
                ride.left = one.left;
                ride.remain = one.remain;
                ride.there = one.there;
                for (modernmenu::CommandAsset& asset : now.assets)
                    if (asset.number == modernmenu::CommandAsset::Vehicle)
                    {
                        asset.left = asset.running = 0;
                        asset.damage = 0;
                        asset.dials.clear();
                        asset.rides.push_back(ride);
                    }
            }
        }
        now.jammed = commandDark;
        if (lives)
        {
            static const char* const kNames[] = { "Alpha", "Bravo", "Charlie", "Delta", "Echo", "Foxtrot", "Golf", "Hotel", "India" };
            now.squads.clear();
            for (int i = 0; i < 9; ++i)
            {
                double x, z, turn;
                walk(i, x, z, turn);
                std::vector<double> health;
                for (int k = 0; k < 6; ++k)
                    health.push_back(std::max(0.0, 0.6 + 0.5 * std::sin(seconds() * (0.4 + 0.07 * k) + i)));
                squad(i + 1, kNames[i], health, x, z, i % 2 ? "take" : "move", "Power Plant", 1, 0);
                now.squads.back().duty.metres = static_cast<int>(std::fabs(x) + std::fabs(z));
                now.squads.back().duty.kind = 4 + i % 2;
                now.squads.back().duty.x = 160.0 - 40.0 * i;
                now.squads.back().duty.z = -140.0 + 30.0 * i;
                now.squads.back().duty.place = "Power Plant";
            }
            now.people = crowd(31, 8, 14, "images/order_ship.png");
        }
        if (commandShips)
        {
            asset(9, "ship", 392, 420, 48, false);
            now.assets.back().title = "AC-130";
            now.assets.back().aims = true;
            now.assets.back().lasts = 60.0;
            now.assets.back().wait = 420.0;
        }
        if (commandLands)
        {
            asset(8, "land", 0, 0, 0, false);
            now.assets.back().title = "command.asset.paradrop";
            now.assets.back().hint = "command.paradrop.hint";
            now.assets.back().men = true;
            now.assets.back().lasts = 45.0;
            now.assets.back().wait = 180.0;
            now.assets.back().radius = 25.0;
        }
        if (commandJams)                        // docs/command-assets.md, The jammer
        {
            const auto dial = [](const char* name, std::vector<std::string> notches, std::vector<double> times, int start) {
                modernmenu::CommandDial one;
                one.name = name;
                one.notches = notches;
                one.times = times;
                one.start = start;
                return one;
            };
            asset(7, "jam", 0, 0, 0, false);
            modernmenu::CommandAsset& jammer = now.assets.back();
            jammer.title = "command.asset.jammer";
            jammer.hint = "command.jammer.hint";
            jammer.follow = 1.5;
            jammer.lasts = 30.0;
            jammer.wait = 60.0;
            jammer.dials = { dial("effect", { "blind", "shield", "decoys" }, { 1.0, 1.2, 0.8 }, 0), dial("radius", {}, {}, 0), dial("duration", {}, {}, 0),
                             dial("path", { "still", "once", "back" }, { 1.0, 1.3, 1.3 }, 0), dial("targets", { "all", "foot", "ground", "air" }, { 1.0, 0.8, 0.8, 0.8 }, 0) };
            const auto reaches = [&jammer](int at, double least, double most, double step, double own) {
                modernmenu::CommandDial& one = jammer.dials[at];
                one.least = least, one.most = most, one.step = step, one.own = own;
                one.start = one.placeOf(own);
            };
            reaches(1, 40.0, 250.0, 10.0, 100.0);
            reaches(2, 10.0, 60.0, 5.0, 30.0);
            now.assets[1].left = 24;
            now.assets[1].running = 0;
            now.assets[1].why = "busy";
        }
        if (commandDead || commandCut)
            for (modernmenu::CommandAsset& one : now.assets)
            {
                one.away = one.number == 0 || one.number == 1 || one.number == 4 || commandCut;
                one.lost = one.cut = commandCut && one.number != 3 && one.number != 2;
                one.back = one.cut && commandBack ? 12 : 0;
                one.left = one.running = 0;
            }
        const auto post = [&now](int number, const char* name, int health, int standing, int total, const char* who) {
            modernmenu::CommandPost one;
            one.number = number;
            one.name = name;
            one.health = health;
            one.standing = standing;
            one.total = total;
            one.who = who;
            now.posts.push_back(one);
        };
        post(1, "satellite", commandLost ? 0 : 78, commandLost ? 0 : 1, 1, "");
        post(2, "uav", 100, 1, 1, "");
        post(0, "guns", 55, 1, 2, "J. Hartling");
        for (modernmenu::CommandPost& one : now.posts)
            if (commandCut)
            {
                one.standing = 0;
                one.cut = one.total;
                one.back = commandBack ? 12 : 0;
                one.who.clear();
                one.flag = shown && !shown->flags.empty() ? shown->flags[1 % shown->flags.size()].told.id : 1;
            }
        if (commandCut || commandDead)
        {
            now.reach.post = 120;
            now.reach.link = 300;
            now.reach.level = commandCut ? 0 : 1;
            now.reach.stands = !commandCut;
        }
        if (commandFar >= 0)
        {
            now.reach.level = commandFar;
            now.reach.post = 120;
            now.reach.link = 300;
            now.reach.stands = true;
            now.reach.x = commandFar == 2 ? -310.0 : commandFar == 1 ? -200.0 : 200.0;
            now.reach.z = 90.0;
            now.reach.metres = commandFar == 2 ? 76 : commandFar == 1 ? 182 : 581;
            now.reach.seconds = commandFar == 1 ? 6 : 0;
            for (modernmenu::CommandAsset& one : now.assets)
                one.away = commandFar < 2 && (commandFar < 1 || one.number == 0 || one.number == 1 || one.number == 4);
            if (commandFar < 2)
                now.sky = 0.0, now.skyLost = "far";
        }
        modernmenu::CommandAsk ask;
        ask.key = "2 0";
        ask.name = "artillery";
        ask.who = "2 Bravo, 3 Charlie";
        ask.place = "Reactors";
        ask.seconds = 8;
        ask.x = 210.0;
        ask.z = 130.0;
        modernmenu::CommandAdvice advice;
        advice.squad = 4;
        advice.left = 31;
        advice.name = "4 Delta";
        advice.job = "hold";
        advice.place = "Main Entrance";
        advice.why = "threatened";
        if (commandLeads)
        {
            now.asks.push_back(ask);
        if (commandJams)                        // what the game itself has no request for
        {
            modernmenu::CommandAsk jam = ask, scan = ask;
            jam.key = "3 jammercontrolobject";
            jam.what = "jammercontrolobject";
            jam.type = 7;
            jam.name = "jam";
            jam.title = "command.asset.jammer";
            jam.who = "3 Charlie";
            jam.place = "Main Entrance";
            jam.x = -120.0;
            scan.key = "4 scan";
            scan.what = scan.name = "scan";
            scan.type = 4;
            scan.who = "4 Delta";
            scan.place.clear();
            scan.placed = false;
            now.asks.push_back(jam);
            now.asks.push_back(scan);
        }
            now.advice.push_back(advice);
        }
        for (int i = 0; i < 14; ++i)
        {
            now.people.push_back({ -260.0 + 37.0 * i, 30.0 + 60.0 * ((i * 7) % 5 - 2), "", modernmenu::CardPerson::Ally });
            now.people.back().id = "p" + std::to_string(i);
            now.people.back().squad = i % 5;
            now.people.back().turns = true;
            now.people.back().turn = 40.0 * i;
            std::string data;                   // of the classes that the spawn has, below
            static const char* const kClasses[] = { "Specops", "Sniper", "Heavy_Assault", "Light_Assault", "Engineer", "Medic", "ATAA" };
            const std::string icon = std::string("Menu/HUD/Texture/Ingame/Kits/Icons/kit_") + kClasses[i % 7] + ".tga";
            now.people.back().role = readFile(icon, data) ? "game:" + icon : icon;
        }
        for (int i = 0; i < 5; ++i)
        {
            modernmenu::CardPerson ride(-420.0 + 120.0 * i, 210.0 - 40.0 * (i % 3), std::string(), i < 4 ? modernmenu::CardPerson::Ride : modernmenu::CardPerson::Empty);
            ride.id = "v" + std::to_string(i);
            ride.icon = i % 2 ? "images/order_vehicle.png" : "images/order_ship.png";
            ride.role = i % 2 ? "ride0" : "ride4";
            ride.squad = i % 3;
            ride.turns = true;
            ride.turn = 60.0 * i;
            now.people.push_back(ride);
        }
        for (int i = 0; i < 5; ++i)
        {
            modernmenu::CardPerson foe(150.0 + 23.0 * i, -100.0 + 31.0 * ((i * 3) % 4), "", modernmenu::CardPerson::Enemy);
            foe.turns = i > 0;                  // a radar has found the first one only once
            foe.turn = 70.0 * i;
            now.people.push_back(foe);
        }
        modernmenu::CardRing ring;
        for (const char* const seen : { "spot", "impact", "radar" })        // marks of the match, and no assets of the side
        {
            ring.x = ring.x - 60.0;
            ring.z = -160.0;
            ring.metres = 25.0;
            ring.tone = seen;
            ring.key = seen;
            now.rings.push_back(ring);
        }
        ring = modernmenu::CardRing();
        ring.x = 40.0;
        ring.z = -70.0;
        ring.metres = 100.0;
        ring.tone = "drone";
        ring.seconds = 22;
        if (commandJams)
        {
            ring.x = 170.0;
            ring.z = -90.0;
            ring.tone = "jam";
            ring.what = "blind";
            ring.squad = 1;
            now.rings.push_back(ring);
            ring.x = -10.0;                     // a colour for each thing that they do
            ring.z = 60.0;
            ring.metres = 70.0;
            ring.what = "shield";
            ring.squad = 0;
            now.rings.push_back(ring);
            ring.x = 60.0;
            ring.z = -260.0;
            ring.what = "decoys";
            now.rings.push_back(ring);
            ring.x = -150.0;
            ring.z = 190.0;
            ring.metres = 160.0;
            ring.tone = "foe";
            ring.what = "blind";
            ring.seconds = 24;
            ring.squad = 0;
        }
        if (commandFlies && ring.tone == "drone")
        {
            ring.way = { { -160.0, 60.0 }, { 40.0, -70.0 }, { 190.0, -60.0 }, { 260.0, 160.0 } };
            ring.end = commandRoute.empty() ? "once" : commandRoute;
        }
        if (!commandLooks.empty() && ring.tone == "drone")
        {
            ring.what = commandLooks;
            ring.turn = 60.0;
            ring.metres = commandLooks == "cone" ? 220.0 : 110.0;
        }
        now.rings.push_back(ring);
        if (commandShips)
        {
            ring = modernmenu::CardRing();
            ring.x = 60.0;
            ring.z = 20.0;
            ring.metres = 420.0;
            ring.tone = "ship";
            ring.seconds = 48;
            now.rings.push_back(ring);
            ring.x = 120.0;
            ring.z = -40.0;
            ring.metres = 12.0;
            ring.tone = "fire";
            now.rings.push_back(ring);
            modernmenu::CardPerson one(60.0 - 520.0, 20.0 + 300.0, std::string(), modernmenu::CardPerson::Ride);
            one.icon = "images/order_ship.png";
            one.key = "ship1";
            now.people.push_back(one);
        }
        if (commandLands)
        {
            ring = modernmenu::CardRing();
            ring.x = 260.0;
            ring.z = 120.0;
            ring.metres = 25.0;
            ring.tone = "land";
            ring.squad = 3;
            ring.room = 4;
            ring.seconds = 32;
            now.rings.push_back(ring);
        }
        modernmenu::FieldMessage told;
        told.tone = "good";
        told.who = "2 Bravo";
        told.says = "\x1fradio.told.done\x1f" "Construction Site";
        told.seconds = 74;
        now.log.push_back(told);
        told.tone = "danger";
        told.who = "\x1fradio.refused";
        told.says = "\x1fradio.why.cooldown";
        told.seconds = 12;
        now.log.push_back(told);
        return now;
    }
    bool spawnViews() override { return armViews; }
    bool armViews = false;                      // the thing in three dimensions: only where its labels are to be seen, for nothing draws it here
    modernmenu::ArsenalThing arsenalHas(int slot) override
    {
        modernmenu::ArsenalThing thing;
        thing.slot = slot;
        thing.item = slot == 3 ? "scar" : "thing" + std::to_string(slot);
        for (const modernmenu::SpawnSlot& one : spawnScreen().slots)
            for (const modernmenu::SpawnItem& item : one.items)
                if (one.slot == slot && item.chosen)
                    thing.item = item.id;
        thing.with = armWith;
        return thing;
    }
    modernmenu::ArsenalThing arsenalPressed(const modernmenu::ArsenalThing& thing, const std::string& fit) override
    {
        modernmenu::ArsenalThing next = thing;
        const auto at = std::find(next.with.begin(), next.with.end(), fit);
        if (at != next.with.end())
            next.with.erase(at);
        else
            next.with.push_back(fit);
        return next;
    }
    void arsenalTakes(const modernmenu::ArsenalThing& thing) override { armWith = thing.with; }
    modernmenu::ArsenalSheet arsenalSheet(const modernmenu::ArsenalThing& thing) override
    {
        modernmenu::ArsenalSheet sheet;
        for (const modernmenu::SpawnSlot& one : spawnScreen().slots)
            for (const modernmenu::SpawnItem& item : one.items)
                if (item.id == thing.item)
                    sheet.name = item.name, sheet.icon = item.icon;
        if (thing.slot != 3)
            return sheet;
        static const char* const kFits[][3] = { { "optic", "reflex", "Reflex" }, { "optic", "eotech", "EOTech" }, { "optic", "acog", "ACOG" }, { "optic", "m145", "M145" },
                                                { "barrel", "silencer", "Silencer" }, { "side", "laser", "Laser" }, { "camo", "camo_desert", "Desert" }, { "camo", "camo_forest", "Forest" },
                                                { "camo", "camo_snow", "Snow" }, { "camo", "camo_night", "Night" } };
        for (const auto& one : kFits)
        {
            modernmenu::SpawnFit fit;
            fit.type = one[0];
            fit.id = one[1];
            fit.name = one[2];
            fit.chosen = std::find(thing.with.begin(), thing.with.end(), fit.id) != thing.with.end();
            fit.why = fit.id == "m145" ? "spawn.locked" : "";
            sheet.fits.push_back(fit);
        }
        namespace arsenal = dice::hfe::arsenal;
        const bool quiet = std::find(thing.with.begin(), thing.with.end(), "silencer") != thing.with.end(), first = thing.item == arsenalHas(3).item;
        arsenal::Facts& facts = sheet.facts;
        facts.value[arsenal::Damage] = quiet ? 31.0 : first ? 34.0 : 29.0;
        facts.from = quiet ? 80.0 : 100.0;
        facts.to = quiet ? 170.0 : 200.0;
        facts.least = quiet ? 11.0 : 14.0;
        facts.value[arsenal::Shots] = arsenal::shotsAt(facts, 0.0);
        facts.value[arsenal::Rate] = first ? 600.0 : 800.0;
        facts.value[arsenal::Standing] = quiet ? 40.0 : 45.0;
        facts.value[arsenal::Aimed] = quiet ? 32.0 : 36.0;
        facts.value[arsenal::Recoil] = quiet ? 0.37 : 0.40;
        facts.value[arsenal::Speed] = quiet ? 860.0 : 980.0;
        facts.value[arsenal::AimTime] = quiet ? 0.1 : 0.08;
        facts.value[arsenal::Magazine] = first ? 20.0 : 30.0;
        facts.value[arsenal::Reload] = 4.4;
        facts.value[arsenal::Noise] = quiet ? 15.0 : 50.0;
        return sheet;
    }
    dice::hfe::arsenal::Scale arsenalScale() override
    {
        dice::hfe::arsenal::Scale scale;
        for (const double part : { 0.35, 1.0, 1.9 })
        {
            modernmenu::ArsenalThing thing = arsenalHas(3);
            dice::hfe::arsenal::Facts facts = arsenalSheet(thing).facts;
            for (double& one : facts.value)
                one *= part;
            scale.add(facts);
        }
        return scale;
    }
    modernmenu::ArsenalSpot arsenalSpot(const std::string& type) override
    {
        modernmenu::ArsenalSpot spot;
        spot.there = true;
        spot.x = type == "barrel" ? 0.34 : type == "optic" ? 0.5 : type == "side" ? 0.41 : 0.6;
        spot.y = type == "barrel" ? 0.35 : type == "optic" ? 0.3 : type == "side" ? 0.42 : 0.42;
        return spot;
    }
    std::string arsenalBack(const std::string& chosen) override { return armBack = chosen.empty() ? armBack : chosen; }
    std::vector<std::string> armWith = { "acog", "camo_desert" };
    std::string armBack = "soft";
    void pageTab(int page) override { std::printf("tab %d\n", page); }
    void squadLead(int player) override { std::printf("lead %d\n", player); }
    void squadTake() override { std::printf("take\n"); }
    void squadRemove(int player) override { std::printf("remove %d\n", player); }
    void squadInvite(int player) override { std::printf("invite %d\n", player); }
    void squadMute(int player, bool on) override { std::printf("mute %d %d\n", player, on ? 1 : 0); }
    void squadAnswer(bool yes) override { std::printf("answer %d\n", yes ? 1 : 0); }
    bool squadOrder(int deed, int means, double x, double z, const std::vector<int>& bots) override
    {
        std::printf("page: the leader wants %d/%d at %.0f/%.0f of %d bots\n", deed, means, x, z, static_cast<int>(bots.size()));
        return true;
    }
    modernmenu::SquadScreen squadScreen() override
    {
        modernmenu::SquadScreen now;
        const auto pictureOf = [&](const std::string& kind) {
            const std::string file = "Menu/HUD/Texture/Ingame/Kits/Icons/kit_" + (kind == "Anti-Tank" ? "ATAA" : kind) + ".tga";
            std::string data;
            return readFile(file, data) ? "game:" + file : std::string();
        };
        const auto man = [&](int player, const char* name, const char* kind, const char* weapon, int state, double health, int metres, double x, double z) {
            modernmenu::SquadMan one;
            one.player = player;
            one.name = name;
            one.kind = kind;
            one.icon = pictureOf(kind);
            one.weapon = squadLeads ? weapon : "";
            one.state = state;
            one.health = health;
            one.metres = spawnAlive ? metres : -1;
            one.x = x;
            one.z = z;
            return one;
        };
        now.alive = spawnAlive;
        now.x = 60.0;
        now.z = -20.0;
        now.squadless = !spawnInSquad;
        now.views = now.speaks = now.voices = true;
        for (int id = 1; id < 6; ++id)
        {
            if (spawnInSquad && id == 1)
                continue;
            if (id == 5)                        // whoever has none
            {
                modernmenu::SquadOther none;
                none.men.push_back(man(30, "A. Nowak", "Sniper", "", 3, 1.0, -1, 0, 0));
                none.men.push_back(man(31, "T. Kowalski", "Assault", "", 3, 1.0, -1, 0, 0));
                none.men[0].calls = none.men[1].calls = spawnInSquad && squadLeads;
                now.others.push_back(none);
                continue;
            }
            modernmenu::SquadOther other;
            other.id = id;
            other.name = id == 1 ? "Alpha" : id == 2 ? "Bravo" : id == 3 ? "Charlie" : "Delta";
            other.asks = id == 2;
            for (int i = 0; i < (id == 3 ? 6 : id + 1); ++i)
                other.men.push_back(man(50 + 10 * id + i, i == 0 ? "J. Persson" : i == 1 ? "M. Evans" : i == 2 ? "K. Olsen" : i == 3 ? "P. Hayes" : i == 4 ? "R. Berg" : "L. Mori", i == 0 ? "Medic" : "Support", "", 3, 1.0, -1, 0, 0));
            other.men[0].leader = true;
            other.men.back().bot = true;
            other.open = other.men.size() < 6;
            for (modernmenu::SquadMan& one : other.men)
                one.calls = spawnInSquad && squadLeads, one.bot = id == 4 || one.bot;
            now.others.push_back(other);
        }
        now.self = man(1, "R. Lopez", "Medic", "M16A2", 3, 0.72, -1, now.x, now.z);
        now.self.state = spawnAlive ? 3 : 4;
        now.self.health = spawnAlive ? 0.72 : 0.0;
        now.self.leader = spawnInSquad && squadLeads;
        if (squadCommands)
        {
            now.commands = true;
            now.squadless = false;
        }
        if (!spawnInSquad || squadCommands)
            return now;
        now.botsLead = true;
        now.number = 1;
        now.name = "Alpha";
        now.leads = squadLeads;
        now.leader = squadLeads ? "" : "T. Brandt";
        now.locked = spawnLocked;
        now.idle = squadIdle;
        now.untilNamed = now.untilSpawn = squadUntil;
        now.men.push_back(man(2, "J. Hartling", "Engineer", "", 0, 0.0, 71, 20, -90));
        now.men.push_back(man(3, "T. Brandt", "Anti-Tank", "P90", 1, 0.34, 62, 110, -30));
        now.men.push_back(man(4, "J. Persson", "Medic", "M4", 3, 0.8, 58, 40, -60));
        now.men.push_back(man(5, "S. Lindgren", "Support", "", 3, 0.95, 1240, 240, 40));
        if (squadLeads)                         // the longest of what he can have been told alone
        {
            now.men[2].job = "cover";
            now.men[2].place = "@told.near|Maintenance Buildings";
            now.men[2].progress = 0;
            now.men[2].away = 62;
            now.men[2].told = true;
        }
        now.men.push_back(man(6, "D. Mod", "Engineer", "", 4, 0.0, -1, 0, 0));
        now.men[0].left = 12;
        now.men[1].leader = !squadLeads;
        now.men[2].talks = true;
        now.men[3].vehicle = "M1A2 ABRAMS";
        now.men[4].bot = true;
        if (squadLonely)
            now.men.clear();
        now.fromCommander.kind = 5;
        now.fromCommander.place = "Reactors";
        now.fromCommander.x = 230.0;
        now.fromCommander.z = 60.0;
        now.fromCommander.metres = spawnAlive ? 190 : -1;
        now.fromCommander.asks = squadLeads;
        now.ordered = 12;
        const auto means = [&now](const char* id, const char* name, const char* kind, int seconds, int whole) -> modernmenu::SquadMeans& {
            modernmenu::SquadMeans one;
            one.id = id;
            one.name = name;
            one.kind = kind;
            one.seconds = seconds;
            one.whole = whole;
            one.asset.number = static_cast<int>(now.means.size());
            one.asset.name = kind;
            one.asset.wait = whole;
            const auto goes = [&one](const char* what, double least, double most, double step, double own) {
                modernmenu::CommandDial dial;
                dial.name = what;
                dial.least = least;
                dial.most = most;
                dial.step = step;
                dial.own = own;
                dial.start = -1;
                one.asset.dials.push_back(dial);
            };
            const auto count = [&one](int most) {
                modernmenu::CommandDial dial;
                dial.name = "count";
                for (int i = 1; i <= most; ++i)
                {
                    dial.notches.push_back(std::to_string(i));
                    dial.times.push_back(i);
                }
                one.asset.dials.push_back(dial);
            };
            const std::string is = kind;
            if (is == "artillery")
            {
                goes("shells", 2.0, 24.0, 1.0, 8.0);
                goes("radius", 20.0, 200.0, 5.0, 60.0);
                goes("rhythm", 1.0, 12.0, 1.0, 5.0);
                one.asset.radius = 60.0;
            }
            if (is == "drone")
            {
                goes("radius", 50.0, 300.0, 10.0, 100.0);
                goes("duration", 10.0, 90.0, 5.0, 30.0);
                one.asset.radius = 100.0;
            }
            if (is == "crate" || is == "vehicle")
                count(is == "crate" ? 3 : 2);
            now.means.push_back(one);
            return now.means.back();
        };
        const auto said = [&now](int seconds, const char* tone, const char* who, const char* says) {
            modernmenu::FieldMessage one;
            one.seconds = seconds;
            one.tone = tone;
            one.who = who;
            one.says = says;
            now.log.push_back(one);
        };
        if (squadLeads)
        {
            modernmenu::SquadMeans& guns = means("", "order.artillery", "artillery", 41, 90);
            guns.answer = 4;
            guns.since = 4;
            guns.reason = "ask.why.cooldown.artillery";
            modernmenu::SquadMeans& drone = means("", "order.drone", "drone", 0, 60);
            drone.answer = 3;
            drone.since = 5;
            drone.running = 24;
            drone.place = "Reactor Towers";
            modernmenu::SquadMeans& ride = means("", "order.vehicle", "vehicle", 0, 120);
            ride.rides = { "M1A2", "HMMWV", "RIB" };
            modernmenu::SquadMeans& crate = means("", "order.crate", "crate", 0, 60);
            crate.answer = 1;
            crate.since = 6;
            modernmenu::SquadMeans& scan = means("", "order.scan", "scan", 0, 45);
            scan.gone = true;
            scan.placed = false;
            scan.why = "destroyed";
            means("jammercontrolobject", "command.asset.jammer", "jam", 0, 60);
            if (squadMany)                      // what a mod may have beside those
            {
                means("paradrop", "command.asset.paradrop", "land", 125, 240);
                means("gunship", "order.ship", "ship", 0, 240).charges = 2;
            }
            said(58, "", "J. Hartling", "Enemy armour spotted");
            said(31, "", "S. Lindgren", "Enemy tank spotted, over");
            said(24, "good", "\x1fradio.chief\x1fPlayer 12", "\x1fradio.go.drone\x1fReactor Towers");
            said(19, "danger", "\x1fradio.chief\x1fPlayer 12", "\x1fradio.because\x1f@radio.no.artillery\x1f@ask.why.cooldown.artillery");
            said(6, "", "\x1fradio.you", "\x1fradio.askedFor\x1f@radio.asks.crate\x1fPower Plant");
            now.asks.resize(1);
            now.asks[0].name = "crate";
            now.asks[0].x = -60.0;
            now.asks[0].z = 150.0;
            now.asks[0].seconds = 6;
        }
        now.fromLeader.kind = 6;
        now.fromLeader.place = "Main Entrance";
        now.fromLeader.x = -150.0;
        now.fromLeader.z = 40.0;
        return now;
    }
    int fieldLevel = 1, fieldList = 0, fieldSays = 0;
    int fieldKiller = 0;                        // 1: he is told who it was, 2: and looks at him
    bool fieldHits = false;
    modernmenu::FieldScreen fieldScreen() override
    {
        modernmenu::FieldScreen now;
        const bool alive = spawnAlive;
        spawnAlive = true;
        now.men = squadScreen().men;
        spawnAlive = alive;
        now.shown = true;
        now.says = fieldSays;
        now.jamMap = now.jamLock = commandDark;
        now.mapX = 0.745;
        now.mapY = 0.133;
        if (spawnDown)
        {
            now.down = true;
            now.left = 12;
            now.part = 0.8;
            now.medic = "J. Persson";
            now.metres = 38;
            now.key = "ESPACE";
            now.gives = 0.45;
        }
        now.level = fieldLevel;
        now.list = fieldList;
        if (fieldKiller)
        {
            now.shown = false;
            modernmenu::FieldKiller& one = now.killer;
            one.shown = one.may = true;
            one.watches = fieldKiller > 1;
            one.left = 4;
            one.name = "R. Lopez";
            one.kit = "Anti-Tank";
            one.squad = "Bravo";
            one.life = 72;
            one.key = "X";
            one.got.damage = 102;
            one.got.hits = 3;
            one.got.heads = 1;
            one.got.metres = 84;
            one.got.shots = { 34, 34, 34 };
            one.got.seconds = 0.4;
            one.got.weapon = "SCAR-H, ACOG";
            std::string data;
            const std::string icon = "Menu/HUD/Texture/Ingame/Weapons/Icons/Hud/Selection/usrif_m4_select.tga";
            one.got.picture = readFile(icon, data) ? "game:" + icon : std::string();
            one.gave.damage = 28;
            one.gave.hits = 1;
            one.gave.metres = 84;
            one.gave.shots = { 28 };
            one.gave.weapon = "M16A2";
        }
        return now;
    }
    int fieldTalks = 0;                         // 1: one message of the radio, 2: the list, 3: and he writes an order
    modernmenu::FieldRadio fieldRadio() override
    {
        modernmenu::FieldRadio now;
        now.shown = fieldTalks > 0;
        now.all = fieldTalks > 1;
        now.yes = "Y";
        now.no = "U";
        now.next = "I";
        now.commander = true;
        if (!fieldTalks)
            return now;
        const auto message = [&now](const char* icon, const char* tone, const std::string& who, const std::string& says, const std::string& asks, int seconds, double part) {
            modernmenu::FieldMessage one;
            one.icon = icon;
            one.tone = tone;
            one.who = who;
            one.says = says;
            one.asks = asks;
            one.seconds = seconds;
            one.part = part;
            now.messages.push_back(one);
        };
        if (now.all)
        {
            message("hold", "good", "1 Alpha", "\x1fradio.told.done\x1fReactors", "", 7, -1.0);
        }
        message("artillery", "ask", "\x1fradio.and\x1f" "2 Bravo\x1f" "3 Charlie", "", "\x1fradio.wants.artillery\x1fPower Plant", 6, 0.6);
        now.messages.back().chosen = true;
        now.messages.back().yes = "\x1fradio.fire";
        now.more = now.all ? 0 : 2;
        if (now.all)
        {
            message("cover", "advice", "\x1fradio.advice", "\x1fradio.because.threatened\x1fMain Entrance", "\x1fradio.advice.hold\x1f" "3 Charlie\x1fMain Entrance", 3, 0.85);
            message("go", "ask", "\x1fradio.commanderOf\x1fKessler", "", "\x1fradio.order\x1f@squad.order.5\x1f" "330 m", 1, 0.97);
            message("destroy", "danger", "\x1fradio.refused", "\x1fradio.why.nobodyKnows", "", 0, -1.0);
        }
        now.line = fieldTalks > 2;
        now.typed = "b pow";
        for (int i = 0; now.line && i < 4; ++i)
        {
            modernmenu::FieldGuess one;
            one.squad = i == 3 ? "" : "Bravo";
            one.place = "Power Plant";
            one.deed = i < 2 ? i : -1;
            one.means = i == 2 ? 0 : i == 3 ? 2 : -1;
            one.left = i == 2 ? 72 : -1;
            now.guesses.push_back(one);
        }
        return now;
    }
    bool commandRides = false;
    int fieldTurns = 0;                         // 1: a leader has opened the wheel of the orders, 2: a commander
    modernmenu::FieldWheel fieldWheel() override
    {
        modernmenu::FieldWheel now;
        if (!fieldTurns)
            return now;
        now.open = true;
        now.commander = fieldTurns > 1;
        now.deed = now.commander ? -1 : 0;
        now.means = now.commander ? 2 : -1;
        now.x = now.commander ? 1.0 : 0.05;
        now.y = now.commander ? 0.35 : -0.75;
        for (const char* const name : { "attack", "cover", "go", "mount", "hold", "regroup", "follow", "destroy" })
        {
            modernmenu::FieldSlice one;
            one.name = name;
            one.off = now.commander && (one.name == "mount" || one.name == "hold" || one.name == "regroup" || one.name == "follow");
            now.deeds.push_back(one);
        }
        const int left[] = { 130, 0, 0, 45 };
        int i = 0;
        for (const char* const name : { "artillery", "drone", "crate", "vehicle" })
        {
            modernmenu::FieldSlice one;
            one.name = name;
            one.left = left[i++];
            now.meansOf.push_back(one);
        }
        if (commandRides)                       // the mouse is on the vehicles
        {
            now.deed = -1;
            now.means = 3;
            now.x = 0.94;
            now.y = 0.68;
            int k = 0;
            for (const modernmenu::CommandAsset& asset : commandScreen().assets)
                for (const modernmenu::CommandRide& ride : asset.rides)
                {
                    modernmenu::FieldRide one;
                    one.name = ride.name;
                    one.icon = ride.icon;
                    one.why = ride.why;
                    one.left = ride.left;
                    one.remain = ride.remain;
                    one.on = k++ == 1;
                    now.rides.push_back(one);
                }
        }
        now.kind = "flag2";
        now.target = "Reactors";
        now.metres = 330;
        now.title = "1 Alpha";
        static const char* const kMen[][2] = { { "R. Lopez", "Anti-Tank" }, { "J. Persson", "Medic" }, { "J. Hartling", "Engineer" }, { "S. Lindgren", "Support" }, { "D. Mod", "Engineer" } };
        static const char* const kSquads[] = { "Alpha", "Bravo", "Charlie", "Delta" };
        for (int k = 0; k < (now.commander ? 4 : 5); ++k)
        {
            modernmenu::FieldSeat one;
            one.number = now.commander ? k + 1 : k + 2;
            one.name = now.commander ? kSquads[k] : kMen[k][0];
            one.about = now.commander ? kMen[k][0] : kMen[k][1];
            one.men = now.commander ? 6 - k : 0;
            one.health = 1.0 - 0.2 * k;
            one.metres = now.commander ? -1 : 58 + 9 * k;
            one.picked = now.commander ? k == 1 : k == 0 || k == 3;
            one.away = k == 4;
            one.deaf = !now.commander && k == 2;
            now.seats.push_back(one);
        }
        return now;
    }
    modernmenu::FieldMoves fieldMoves() override
    {
        modernmenu::FieldMoves now;
        if (fieldKiller > 1)
        {
            now.framed = true;
            now.left = 0.44;
            now.top = 0.17;
            now.width = 0.12;
            now.height = 0.5;
        }
        if (!fieldHits)
            return now;
        // One number for each of three men, as it is by default: hit twice, hit into the head this moment, and falling.
        const int amounts[] = { 48, 102, 120 };
        const double across[] = { 0.42, 0.5, 0.57 };
        for (int i = 0; i < 3; ++i)
        {
            modernmenu::FieldNumber one;
            one.x = across[i];
            one.y = 0.44;
            one.amount = amounts[i];
            one.age = 0.5;
            one.seen = 1.0;
            one.head = i == 1;
            one.grows = i == 1;
            one.kill = i == 2;
            now.numbers.push_back(one);
        }
        now.lost = 20;
        now.lostSeen = 1.0;
        now.barKnown = true;
        now.barLeft = 0.01;
        now.barRight = 0.12;
        now.barTop = 0.96;
        now.barBottom = 0.966;
        return now;
    }
    modernmenu::SpawnScreen spawnScreen() override
    {
        modernmenu::SpawnScreen now;
        modernmenu::GameSetup setup;
        setup.map = levelShown;
        setup.mode = layoutMode;
        setup.size = layoutSize;
        now.card = inBattle(card(setup));
        now.team[0] = now.card->team[0].empty() ? "China" : now.card->team[0];
        now.team[1] = now.card->team[1].empty() ? "United States" : now.card->team[1];
        now.side = spawnSideNow;
        static const char* const kClasses[][2] = { { "Special Forces", "Specops" }, { "Sniper", "Sniper" }, { "Assault", "Heavy_Assault" }, { "Support", "Light_Assault" },
                                                   { "Engineer", "Engineer" }, { "Medic", "Medic" }, { "Anti-Tank", "ATAA" } };
        for (const auto& one : kClasses)
        {
            const std::string icon = std::string("Menu/HUD/Texture/Ingame/Kits/Icons/kit_") + one[1] + ".tga";
            std::string data;
            now.classes.push_back({ one[0], readFile(icon, data) ? "game:" + icon : std::string() });
        }
        now.men[0] = 32;
        now.men[1] = 31;
        now.down = spawnDown;
        now.mayEnd = spawnAlive || spawnDown;
        now.stands = spawnAlive;
        now.x = 60.0;
        now.z = -20.0;
        now.mayRoam = !now.mayEnd;
        now.jammed = commandDark && spawnAlive;
        if (commandJams)                        // one of the enemy that blinds, one that only shields, and one of his own side
            for (int i = 0; i < 4; ++i)
            {
                modernmenu::CardRing ring;
                ring.x = i == 0 ? -40.0 : i == 1 ? 190.0 : i == 2 ? 60.0 : -190.0;
                ring.z = i == 0 ? 20.0 : i == 1 ? 60.0 : i == 2 ? -210.0 : -150.0;
                ring.metres = i == 0 ? 120.0 : 60.0;
                ring.tone = i >= 2 ? "jam" : "foe";
                ring.what = i % 2 == 1 ? "shield" : "blind";
                ring.seconds = 24 + 7 * i;
                ring.key = std::to_string(i);
                now.air.push_back(ring);
            }
        if (commandFlies)
        {
            modernmenu::CardRing ring;
            ring.x = 60.0;
            ring.z = -72.0;
            ring.metres = 100.0;
            ring.tone = "drone";
            ring.seconds = 22;
            ring.way = { { -160.0, 60.0 }, { 40.0, -70.0 }, { 190.0, -60.0 }, { 260.0, 160.0 } };
            ring.end = commandRoute.empty() ? "once" : commandRoute;
            now.air.push_back(ring);
        }
        now.mayClose = true;
        now.alone = spawnByItself;
        for (int i = 0; i < 9; ++i)
        {
            static const char* const kNames[] = { "J. Persson", "M. Evans", "K. Olsen", "P. Hayes", "R. Berg", "L. Mori", "A. Nowak", "T. Kowalski", "M1A2 ABRAMS" };
            modernmenu::CardPerson one(40.0 + 45.0 * (i % 4) - 60.0 * (i / 4), -70.0 + 38.0 * (i % 5) + 15.0 * (i / 4), "", i == 8 ? modernmenu::CardPerson::Ride : i < 3 ? modernmenu::CardPerson::Own : modernmenu::CardPerson::Ally);
            one.id = "p" + std::to_string(i);
            one.name = kNames[i];
            one.state = i == 8 ? "" : "Medic";
            one.health = i == 8 ? 0.6 : 0.82;
            if (i == 8)
                one.facts.push_back({ "who.aboard", "S. Lindgren, D. Mod" });
            else
                one.facts.push_back({ "who.squad", i < 3 ? "1  Alpha" : "-" });
            if (i == 8)
                one.icon = now.card->vehicles.empty() ? std::string() : now.card->vehicles[0].icon;
            if (i == 7)                         // the commander, who looks to the north-east
            {
                one.chief = one.turns = true;
                one.turn = 40.0;
                one.colour = dice::hfe::pages::contents().word("map.commander");
            }
            now.people.push_back(one);
        }
        if (lives)
            now.people = crowd(crowded ? crowded : 31, crowded ? crowded : 8, 0, now.card->vehicles.empty() ? std::string() : now.card->vehicles[0].icon);
        if (mixed >= 0)
            now.people = mixture(now.card.get());
        now.chosen = spawnClassNow;
        struct Thing { int slot; const char* id; const char* name; const char* icon; double weight; const char* why; };
        static const Thing kThings[] = {
            { 1, "knife", "Knife", "KNI_KNIFE", 0.3, "" }, { 2, "m9", "M9", "USPIS_92FS", 1.0, "" }, { 2, "m9sd", "M9 SD", "USPIS_92FS_Silenser", 1.3, "" },
            { 3, "m16", "M16A2", "USRIF_M16a2", 3.9, "" }, { 3, "m4", "M4", "USRIF_M4", 3.1, "" }, { 3, "g36", "G36E", "sasrif_g36e", 3.6, "" },
            { 3, "jackhammer", "Jackhammer", "USSHT_Jackhammer", 4.6, "" }, { 3, "saw", "M249 SAW", "USLMG_M249SAW", 7.5, "spawn.heavy" },
            { 3, "mp7", "MP7", "sasrif_mp7", 1.9, "spawn.locked" }, { 4, "m67", "M67", "USHG_M67", 1.6, "" }, { 4, "smoke", "Smoke", "HGR_Smoke", 1.2, "" },
            { 5, "medkit", "Medic bag", "Medkit", 2.5, "" }, { 6, "defib", "Defibrillator", "Defibrillator", 1.4, "" },
            { 7, "hook", "Grapplinghook", "Grapplinghook", 1.0, "" }, { 7, "zip", "Zipline", "Zipline", 1.0, "" }, { 8, "eyes", "Simrad", "Binoculars", 0.8, "" },
            { 9, "chute", "Parachute Launcher", "", 0.0, "" } };
        now.maxWeight = 14.0;
        for (const Thing& thing : kThings)
        {
            if (thing.slot > 6 && !spawnFull)
                continue;
            if (now.slots.empty() || now.slots.back().slot != thing.slot)
            {
                now.slots.push_back(modernmenu::SpawnSlot());
                now.slots.back().slot = thing.slot;
                now.slots.back().kind = "slot." + std::to_string(thing.slot);
            }
            modernmenu::SpawnItem item;
            item.id = thing.id;
            item.name = thing.name;
            item.why = thing.why;
            item.weight = thing.weight;
            const std::string icon = std::string("Menu/HUD/Texture/Ingame/Weapons/Icons/Hud/Selection/") + thing.icon + ".tga";
            std::string data;
            item.icon = readFile(icon, data) ? "game:" + icon : "";
            item.chosen = spawnItems[thing.slot].empty() ? now.slots.back().items.empty() : spawnItems[thing.slot] == item.id;
            now.weight += item.chosen ? item.weight : 0.0;
            now.slots.back().items.push_back(item);
        }
        for (modernmenu::SpawnSlot& slot : now.slots)
            if ((slot.slot == 3 || slot.slot == 8) && spawnFull)       // one among several, and one that is alone at its place
                for (const char* const one : { "ACOG", "EOTech", "M145", "Reflex", "Kobra", "PSO-1", "silencer", "Muzzle brake", "foregrip", "bipod" })
                {
                    const std::string name = one;
                    slot.fits.push_back({ name, name, "", name == "silencer" || name == "Muzzle brake" ? "barrel" : name == "foregrip" || name == "bipod" ? "under" : "optic",
                                          name == "PSO-1" ? "spawn.locked" : "", spawnFits.count(name) != 0 });
                }
        if (commandLands)
        {
            modernmenu::SpawnPlace place;
            place.group = 200;
            place.room = 4;
            place.left = 32;
            place.x = 260.0;
            place.z = 120.0;
            place.icon = "images/order_land.png";
            now.places.push_back(place);
        }
        int group = 1;
        for (const modernmenu::CardFlag& flag : now.card->flags)
            if (flag.team == now.side)
            {
                modernmenu::SpawnPlace place;
                place.group = group++;
                place.name = place.what = flag.name;
                place.flag = static_cast<int>(&flag - now.card->flags.data());
                place.x = (flag.x - now.card->left - now.card->zoom / 2.0) * now.card->metres;
                place.z = (now.card->top + now.card->zoom / 2.0 - flag.y) * now.card->metres;
                place.open = group != 4;
                place.wide = group % 2 ? 22.0 : 64.0;               // and not on the flag itself, as in most levels
                place.x += group % 2 ? 58.0 : -84.0;
                place.z -= group % 2 ? 46.0 : 70.0;
                now.places.push_back(place);
                for (int i = 0; i < group % 4; ++i)                 // several around one flag are one entry of the list
                {
                    place.group = 40 + 4 * group + i;
                    place.x += 25.0;
                    place.open = true;
                    now.places.push_back(place);
                }
            }
        for (const modernmenu::CardFlag& flag : now.card->flags)          // some of it, as a server of this computer would tell
            for (const modernmenu::CardVehicle& vehicle : now.card->vehicles)
                if (vehicle.team == now.side && flag.name == "Airfield")
                {
                    modernmenu::CardReady one;
                    one.flag = flag.told.id;
                    one.name = vehicle.name;
                    one.icon = vehicle.icon;
                    one.ready = vehicle.kind == "tank" || vehicle.kind == "jet" ? 2 : vehicle.kind == "apc" ? 1 : 0;
                    one.next = vehicle.kind == "attackHelicopter" ? 12.0 : -1.0;
                    now.ready.push_back(one);
                }
        for (const auto& spot : { std::make_pair(-330.0, 330.0), std::make_pair(420.0, -60.0) })         // a helicopter on its way, and the leader
        {
            modernmenu::SpawnPlace place;
            place.group = 100 + (spot.first > 0.0);
            place.leader = spot.first > 0.0;
            place.vehicle = !place.leader;
            place.name = place.leader ? "Player 2" : "Z-8 (North Docks, 350 m)";
            place.what = place.leader ? "" : "Z-8";
            place.at = place.leader ? "" : "North Docks";
            place.x = spot.first;
            place.z = spot.second;
            for (const modernmenu::CardVehicle& vehicle : now.card->vehicles)
                if (!place.leader && vehicle.kind == "helicopter")
                    place.icon = vehicle.icon;
            now.places.push_back(place);
            for (int i = 0; i < 3 && place.vehicle; ++i)            // and others of the same kind elsewhere
            {
                place.group = 110 + i;
                place.at = i ? "South Docks" : "Airfield";
                place.x += 40.0;
                now.places.push_back(place);
            }
        }
        for (const modernmenu::CardFlag& flag : now.card->flags)            // one beside a flag, of which a client is not told what it is
            if (flag.name.find("South") != std::string::npos)
            {
                modernmenu::SpawnPlace place;
                place.group = 103;
                place.name = flag.name;
                place.x = flag.told.x + 6.0;
                place.z = flag.told.z;
                place.vehicle = true;
                now.places.push_back(place);
            }
        now.place = spawnPlace;
        now.lost = spawnLost && !spawnPlace;
        now.lostName = "South Docks";
        now.commands = spawnCommands;
        now.mayJoin = !spawnDied;
        now.squadless = !spawnInSquad && !spawnCommands;
        for (int id = 1; now.squadless && id < 5; ++id)
        {
            modernmenu::SpawnSquad one;
            one.id = id;
            one.name = std::to_string(id) + (id == 1 ? "  Alpha" : id == 2 ? "  Bravo" : id == 3 ? "  Charlie" : "  Delta");
            one.members = id == 3 ? 6 : id + 1;
            one.open = id != 3;
            one.asks = id == 2;
            now.squads.push_back(one);
        }
        now.squad = spawnInSquad ? "Squad 1  Alpha" : "";
        now.canCommand = !spawnInSquad && !spawnCommands;
        now.commander = spawnInSquad ? "Player 12" : "";
        now.leads = spawnInSquad;
        now.locked = spawnLocked;
        for (const char* mate : { "Player 2", "Player 3", "Player 4" })
        {
            if (!spawnInSquad)
                break;
            now.mates.push_back(modernmenu::SpawnMate());
            now.mates.back().name = mate;
            now.mates.back().alive = std::string(mate) != "Player 3";
            now.mates.back().leader = std::string(mate) == "Player 2";
        }
        for (int i = 0; i < 26; ++i)
            now.roles[i] = now.classes[static_cast<std::size_t>(i * i) % now.classes.size()].icon;
        now.lines = said;
        for (const modernmenu::SpawnLine& line : said)
            if (line.from != modernmenu::SpawnLine::Match)
                now.written.push_back(line);
        now.question = question;
        now.wait = spawnWait;
        now.asked = spawnAsked;
        now.alive = spawnAlive;
        return now;
    }
    void spawnSide(int side) override { spawnSideNow = side; spawnPlace = 0; }
    void spawnClass(int place) override { spawnClassNow = place; }
    void spawnItem(int slot, const std::string& id) override { spawnItems[slot] = id; }
    void spawnAt(int group) override { spawnPlace = group; }
    void spawnNow(bool wants) override { spawnAsked = wants; }
    void spawnClose() override { last = "spawn: closed"; }
    void spawnEnd() override { last = "spawn: gives up"; }
    void spawnRoam() override { last = "spawn: looks around"; }
    void spawnAlone(bool on) override { spawnByItself = on; }
    modernmenu::CareerScreen career() override
    {
        modernmenu::CareerScreen now;
        now.there = true;
        now.rank = 5;
        namespace hfe = dice::hfe;
        const hfe::career::Rules rules;
        const std::string images = "game:Menu/External/FlashMenu/images/";
        static const char* const kRankNames[] = { "Private", "Private First Class", "Lance Corporal", "Corporal", "Sergeant", "Staff Sergeant", "Gunnery Sergeant", "Master Sergeant",
                                                  "First Sergeant", "Master Gunnery Sergeant", "Sergeant Major", "Sergeant Major of the Corps", "2nd Lieutenant" };
        for (int rank = 0; rank < hfe::career::kRanks; ++rank)
        {
            modernmenu::CareerRank one;
            one.name = rank < 13 ? kRankNames[rank] : "Rank " + std::to_string(rank);
            one.picture = images + "ranks/front/rank_" + std::to_string(rank) + ".png";
            one.points = hfe::career::pointsOf(rules, rank);
            one.opens = rules.unlocks[rank];
            now.ranks.push_back(one);
        }
        now.points = 5120;
        now.roundsLeft = 34;
        now.lastPlace = "Dalian Plant";
        now.lastDay = 20261223;
        now.lastSeconds = 1080;
        now.lastPoints = 84;
        now.last = { { "kills", 21 }, { "deaths", 9 }, { "teamwork", 34 }, { "flags", 4 }, { "firstAid", 9 }, { "resupplies", 8 } };
        hfe::career::Service service;
        const long kills[] = { 6, 3, 8, 1, 5, 12, 2 };
        for (int place = 0; place < 7; ++place)
            service.counted.add(static_cast<hfe::career::Count>(hfe::career::KillsAs0 + place), kills[place]);
        service.counted.add(hfe::career::Kills, 37);
        service.counted.add(hfe::career::FirstAid, 3);
        service.counted.add(hfe::career::KillsPistol, 4);
        service.counted.add(hfe::career::KillsArmour, 24);
        service.counted.add(hfe::career::TimeLeads, 1300);
        service.counted.add(hfe::career::Teamwork, 34);
        service.counted.add(hfe::career::Third, 1);
        service.counted.add(hfe::career::Jumps, 4);
        hfe::career::When when;
        when.day = 20261223;
        const hfe::career::Book book = hfe::career::standardBook();
        hfe::career::got(book, service, when);
        for (const hfe::career::Award& award : book.awards)
        {
            modernmenu::CareerAward one;
            one.id = award.id;
            one.kind = award.kind;
            const auto has = service.has.find(award.id);
            one.has = has == service.has.end() ? 0 : static_cast<int>(has->second.size());
            one.about = award.kind ? "Is awarded to personnel for outstanding service during an active tour of duty." : "";
            for (std::size_t i = 0; i < award.levels.size(); ++i)
            {
                modernmenu::CareerLevel level;
                const std::string id = std::to_string(award.id), number = std::to_string(i + 1);
                level.name = award.kind ? "Combat Infantry Medal" : std::string(i == 0 ? "Basic" : i == 1 ? "Veteran" : "Expert") + " Assault Combat";
                level.has = one.has > static_cast<int>(i);
                level.day = level.has ? 20261223 : 0;
                level.place = level.has ? "Dalian Plant" : "";
                level.picture = images + "awards/front/" + (award.kind == 2 ? "Ribbons/" : "") + "AWARD_NAME_" + id + (award.kind ? "" : "_" + number) + ".png";
                for (const hfe::career::Need& need : award.levels[i])
                {
                    modernmenu::CareerNeed told;
                    told.badges = need.badges;
                    told.count = hfe::career::countName(need.count);
                    told.time = !need.badges && hfe::career::isTime(need.count);
                    told.round = need.round;
                    told.part = hfe::career::part(std::vector<hfe::career::Need>(1, need), service, told.now, told.least);
                    level.needs.push_back(told);
                }
                one.levels.push_back(level);
            }
            now.awards.push_back(one);
        }
        for (const hfe::career::Fresh& fresh : hfe::career::soon(book, service, 3))
            for (std::size_t i = 0; i < book.awards.size(); ++i)
                if (book.awards[i].id == fresh.id)
                    now.soon.push_back(std::make_pair(static_cast<int>(i), fresh.level));
        now.counted = { { "killsAs0", 210 }, { "killsAs2", 640 }, { "killsAs5", 260 }, { "killsKnife", 12 }, { "killsPistol", 44 }, { "killsArmour", 180 }, { "flags", 121 }, { "firstAid", 230 },
                        { "resupplies", 96 }, { "timeLeads", 21000 } };
        static const char* const kClassNames[] = { "Special Forces", "Sniper", "Assault", "Support", "Engineer", "Medic", "Anti-Tank" };
        for (int place = 0; place < 7 && !careerEmpty; ++place)
        {
            modernmenu::CareerClass one;
            one.name = kClassNames[place];
            one.opened = place == 2 ? 1 : place == 5 ? 2 : 0;
            for (int level = 0; level < 3; ++level)
            {
                modernmenu::CareerGun gun;
                gun.name = level == 0 ? "SCAR-H" : level == 1 ? "QBZ-03" : "M4";
                gun.icon = "game:Menu/HUD/Texture/Ingame/Weapons/Icons/Hud/";
                gun.icon += level == 0 ? "usrif_m16a2.tga" : level == 1 ? "rurif_ak101.tga" : "usrif_m4.tga";
                gun.level = level;
                gun.kills = level == 0 ? 17 : 0;
                gun.facts.value[hfe::arsenal::Damage] = 34.0 - 2 * level;
                gun.facts.value[hfe::arsenal::Rate] = 600.0 + 100 * level;
                gun.facts.value[hfe::arsenal::Moving] = 210.0 - 30 * level;
                gun.facts.value[hfe::arsenal::Recoil] = 1.0 - 0.1 * level;
                gun.facts.value[hfe::arsenal::AimTime] = 0.22;
                gun.facts.value[hfe::arsenal::Magazine] = 30.0;
                gun.fits = { { "Reflex", "", 10 }, { "ACOG", "", 25 }, { "EOTech", "", 40 }, { "M145", "", 60 }, { "Suppressor", "", 80 } };
                one.guns.push_back(gun);
            }
            now.classes.push_back(one);
        }
        now.weapons = { { "SCAR-H", "", 412 }, { "M4", "", 230 }, { "M95", "", 96 }, { "AK-101", "", 44 }, { "MP5", "", 21 } };
        now.toOpen = 1;
        now.opened = 3;
        now.teamwork = 1840;
        now.kills = 1310;
        now.deaths = 720;
        now.rounds = 41;
        now.won = 22;
        now.best = 264;
        now.hours = 23.4;
        return now;
    }
    unsigned careerVersion() override { return 1; }
    int recordOf = -1;
    bool recordServed() override { return true; }
    unsigned int recordLook(int player) override { recordOf = player; return player < 0 ? 0 : 1; }
    modernmenu::RecordScreen record() override
    {
        modernmenu::RecordScreen now;
        now.there = true;
        now.player = recordOf;
        now.lives = 130;
        now.health = 64;
        now.breath = 40;
        now.underFire = -1;
        now.deeds = { { "points", 34, 21.0 }, { "killed", 11, 7.0 }, { "fell", 4, 6.3 }, { "helped", 6, 3.4 }, { "destroyed", 3, 0.7 }, { "took", 2, 1.2 }, { "revived", 0, 0.6 }, { "supplied", 4, 1.0 },
                      { "ownSide", 1, 0.2 } };
        now.weapons = { { "P90, laser", 212, 51, 7, 38.0 }, { "SMAW", 6, 3, 3, 110.0 }, { "M9A1", 14, 3, 1, 12.0 }, { "Mines", 3, 0, 0, 0.0 } };
        now.loads = { { "P90, laser", 32, 3, 5 }, { "SMAW", 1, 0, 5 }, { "Mines", 1, 1, 5 } };
        now.moments = { { 6, "wound", "", "", 36 }, { 22, "wreck", "Type 98", "SMAW", 96 }, { 48, "kill", "M. Kim", "P90, laser", 38 }, { 95, "supply", "S. Lindgren", "", 1 },
                        { 130, "spawn", "Construction Site", "", 0 } };
        return now;
    }
    bool careerEmpty = false;
    bool spawnDown = false, spawnByItself = false;
    void spawnSquad(int id) override { spawnInSquad = id >= 0; }
    void spawnLock(bool locks) override { spawnLocked = locks; }
    void spawnFit(int, const std::string& name) override { if (!spawnFits.erase(name)) spawnFits.insert(name); }
    std::set<std::string> spawnFits;
    void spawnCommand(bool takes) override { spawnCommands = takes; }
    bool spawnCommands = false, spawnDied = false, spawnFull = false, spawnLocked = false;
    void spawnSay(int to, const std::string& text) override
    {
        modernmenu::SpawnLine line;
        line.text = "Player 1: " + text;
        line.from = to == modernmenu::SpawnLine::All ? static_cast<int>(modernmenu::SpawnLine::Side) : to;
        said.push_back(line);
    }
    int talkKey(int key) override { return key == 'J' ? modernmenu::SpawnLine::All : key == 'K' ? modernmenu::SpawnLine::Side : key == 'L' ? modernmenu::SpawnLine::Squad : -1; }
    void spawnAnswer(bool) override { question.clear(); }
    std::vector<modernmenu::SpawnLine> said;
    std::string question;
    bool   spawnInSquad = true;
    int    spawnSideNow = 1, spawnClassNow = 5, spawnPlace = 1;
    bool   spawnLost = false;
    double spawnWait = 7.0;
    bool   spawnAsked = false, spawnAlive = false;
    std::map<int, std::string> spawnItems;

    bool sheet(modernmenu::GameSetup& setup) override
    {
        setup.map = levelShown;
        setup.mode = layoutMode;
        setup.size = layoutSize;
        return true;
    }
    void commandUse(int asset, double x, double z, const std::vector<int>& notches, int squad, int heading, const std::vector<std::pair<double, double>>& way) override
    {
        std::printf("uses %d at %.0f/%.0f, squad %d, heading %d, notches", asset, x, z, squad, heading);
        for (const int one : notches)
            std::printf(" %d", one);
        std::printf(", way of %d:", static_cast<int>(way.size()));
        for (const std::pair<double, double>& one : way)
            std::printf(" %.0f/%.0f", one.first, one.second);
        std::printf("\n");
    }
    int cameraVolume(int percent) override { return cameraLoud = percent < 0 ? cameraLoud : percent; }
    int cameraLoud = 70;
    void showOnCard(const std::string& setting, const std::string& how) override { shownAs[setting] = how; }
    std::string cardShows(const std::string& setting) override
    {
        const auto chosen = shownAs.find(setting);
        const int index = graphics::settingNamed(setting);
        return chosen != shownAs.end() ? chosen->second : index < 0 ? std::string("0") : graphics::words(graphics::setting(index).values).front();
    }
    std::map<std::string, std::string> shownAs;
    std::shared_ptr<const modernmenu::MapCard> shown;
    std::map<std::string, std::string> texts;
    std::string shownKey, layoutMode = "gpm_coop", levelShown;
    int layoutSize = 64;
    dice::hfe::mapinfo::Plan plan;
    std::vector<dice::hfe::mapinfo::Leg> legs;

    modernmenu::Loading loading() override
    {
        modernmenu::Loading now;
        modernmenu::MapChoice map = maps()[1];
        if (!levelShown.empty())
            map.path = levelShown, map.name = dice::hfe::mapinfo::titleOf(levelShown);
        now.map = map.name;
        now.level = map.path;
        now.mode = "mode.gpm_coop";
        now.description = map.description;
        const std::string info = "game:Levels/" + map.path + "/Info/";
        for (int i = 1; i <= 4; ++i)
            now.pictures.push_back(info + "loadbackground" + std::to_string(i) + ".png");
        modernmenu::GameSetup setup;
        setup.map = map.path;
        setup.mode = layoutMode;
        setup.size = layoutSize;
        now.card = card(setup);
        now.goal = "Conquête, face à face : prenez et gardez les drapeaux pour faire fondre les tickets adverses.";
        now.team[0] = "CH";
        now.team[1] = "US";
        now.size = 32;
        now.own = true;
        now.setup.botCount = 48;
        now.setup.rules.choose(dice::hfe::matchrules::LevelOne, 2);
        now.setup.rules.choose(dice::hfe::matchrules::LevelTwo, 3);
        now.setup.tickets = 300;
        now.phase = "Geometries";
        now.item = "ustnk_m1a2";
        now.count = 312;
        now.usual = 929;
        now.firstTime = progress < 0.3f;
        now.secondsLeft = 6.4 * (1.0 - progress);
        now.progress = progress;
        now.ready = progress >= 1.0f;
        now.picture = picture;
        now.pictureOf = picture ? 4 : 0;
        now.work = working ? "Navmesh" : "";
        now.workPart = working / 100.0;
        return now;
    }
    bool entersAlone() override { return false; }
    void loaded() override {}
    void countDown() override {}
    void enter() override { last = "enter"; }
    std::string keyOf(const std::string& action) override
    {
        return action == "sayAll" ? "J" : action == "sayTeam" ? "K" : action == "saySquad" ? "L" : action == "jump" ? "ESPACE" : action == "altFire" ? "@mouse.button.1" : action == "map" ? "M" : action == "prone" ? "W" : action.compare(0, 6, "weapon") == 0 ? action.substr(6) : "E";
    }
    modernmenu::Round round() override
    {
        modernmenu::Round round;
        round.map = "Dalian Plant";
        round.level = "Dalian_plant";
        round.team[0] = "USMC";
        round.team[1] = "PLA";
        round.winner = 1;
        round.over = !roundRuns;
        round.seconds = 12;
        for (int t = 0; t < 2; ++t)
            for (int i = 0; i < 16; ++i)
            {
                modernmenu::RoundPlayer one;
                one.name = i == 2 && t == 0 ? "Player" : "Bot " + std::to_string(t * 16 + i);
                one.score = 90 - i * 5;
                one.teamScore = 30 - i;
                one.kills = 28 - i;
                one.deaths = 4 + i;
                one.local = i == 2 && t == 0;
                round.players[t].push_back(one);
            }
        return round;
    }
    bool roundRuns = false, byItself = false;                   // "runs": the next round has begun
    void roundReady() override { std::printf("round: ready\n"); }
    bool roundAuto() override { return byItself; }
    void setRoundAuto(bool on) override { byItself = on; }
    bool message(std::string&) override { return false; }
    std::string gameText(const std::string&, const std::string& otherwise) override { return otherwise; }
    std::string title() override { return "AIX EXTENDED"; }
    std::string version() override { return "1.5.3153-802.0"; }
    void sound(const std::string&) override {}
    bool readFile(const std::string& path, std::string& data) override
    {
        for (const std::string& kind : { std::string("@hatching/"), std::string("@outside/") })
            if (path.compare(0, kind.size(), kind) == 0)
            {
                dice::hfe::mapinfo::Plan moved = plan;
                const int pixels = dice::hfe::mapinfo::squareOf(path, kind + shownKey, moved);
                data = dice::hfe::mapinfo::hatchingOf(moved, legs, pixels, kind == "@hatching/");
                return !data.empty();
            }
        FILE* file = std::fopen((files + "/" + path).c_str(), "rb");
        if (!file)
            return false;
        char piece[65536];
        for (size_t got; (got = std::fread(piece, 1, sizeof(piece), file)) != 0;)
            data.append(piece, got);
        std::fclose(file);
        return true;
    }
};

bool writeBitmap(IDirect3DDevice9* device, const char* path, int width, int height)
{
    IDirect3DSurface9* back = nullptr;
    IDirect3DSurface9* copy = nullptr;
    D3DLOCKED_RECT bits;
    if (FAILED(device->GetRenderTarget(0, &back))
        || FAILED(device->CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr))
        || FAILED(device->GetRenderTargetData(back, copy)) || FAILED(copy->LockRect(&bits, nullptr, D3DLOCK_READONLY)))
        return false;
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + width * height * 4;
    info.biSize = sizeof(info);
    info.biWidth = width;
    info.biHeight = -height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    FILE* out = std::fopen(path, "wb");
    if (!out)
        return false;
    std::fwrite(&file, sizeof(file), 1, out);
    std::fwrite(&info, sizeof(info), 1, out);
    for (int y = 0; y < height; ++y)
        std::fwrite(static_cast<char*>(bits.pBits) + y * bits.Pitch, 4, width, out);
    std::fclose(out);
    copy->UnlockRect();
    copy->Release();
    back->Release();
    return true;
}

// While a game has the screen for itself only the extended Direct3D 9 gives a device. It knows no managed textures: they become
// dynamic ones, which the pages fill just the same.
typedef HRESULT (STDMETHODCALLTYPE *CreateTexture)(IDirect3DDevice9*, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9**, HANDLE*);
CreateTexture s_createTexture = nullptr;

HRESULT STDMETHODCALLTYPE createDynamic(IDirect3DDevice9* device, UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                        IDirect3DTexture9** texture, HANDLE* shared)
{
    const bool managed = pool == D3DPOOL_MANAGED;
    return s_createTexture(device, width, height, levels, managed ? usage | D3DUSAGE_DYNAMIC : usage, format, managed ? D3DPOOL_DEFAULT : pool, texture, shared);
}

// D3DX makes no texture for a device that says that it is an extended one.
typedef HRESULT (STDMETHODCALLTYPE *QueryInterface)(IDirect3DDevice9*, REFIID, void**);
QueryInterface s_queryInterface = nullptr;

HRESULT STDMETHODCALLTYPE queryPlain(IDirect3DDevice9* device, REFIID wanted, void** object)
{
    if (wanted != __uuidof(IDirect3DDevice9Ex))
        return s_queryInterface(device, wanted, object);
    *object = nullptr;
    return E_NOINTERFACE;
}

IDirect3DDevice9* beside(HWND window, D3DPRESENT_PARAMETERS& present, HRESULT& refused)
{
    IDirect3D9Ex* extended = nullptr;
    IDirect3DDevice9Ex* device = nullptr;
    if (FAILED(refused = Direct3DCreate9Ex(D3D_SDK_VERSION, &extended))
        || FAILED(refused = extended->CreateDeviceEx(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &present, nullptr, &device)))
        return nullptr;
    void** const functions = *reinterpret_cast<void***>(device);
    DWORD before = 0;
    VirtualProtect(functions + 23, sizeof(void*), PAGE_READWRITE, &before);
    s_createTexture = reinterpret_cast<CreateTexture>(functions[23]);
    functions[23] = reinterpret_cast<void*>(createDynamic);
    VirtualProtect(functions + 23, sizeof(void*), before, &before);
    VirtualProtect(functions, sizeof(void*), PAGE_READWRITE, &before);
    s_queryInterface = reinterpret_cast<QueryInterface>(functions[0]);
    functions[0] = reinterpret_cast<void*>(queryPlain);
    VirtualProtect(functions, sizeof(void*), before, &before);
    return device;
}

} // anonymous namespace

int main(int argc, char** argv)
{
    if (argc < 5)
        return std::printf("page_picture <pages> <picture.bmp> <width> <height> [language] [background] [actions]\n"), 2;
    s_pages = argv[1];
    const int width = std::atoi(argv[3]), height = std::atoi(argv[4]);
    Invented game(argc > 5 ? argv[5] : "english");

    WNDCLASSA kind = {};
    kind.lpfnWndProc = DefWindowProcA;
    kind.lpszClassName = "page_picture";
    RegisterClassA(&kind);
    const HWND window = CreateWindowA("page_picture", "", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS present = {};
    present.BackBufferWidth = width;
    present.BackBufferHeight = height;
    present.BackBufferFormat = D3DFMT_X8R8G8B8;
    present.BackBufferCount = 1;
    present.SwapEffect = D3DSWAPEFFECT_DISCARD;
    present.hDeviceWindow = window;
    present.Windowed = TRUE;
    present.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    present.EnableAutoDepthStencil = TRUE;          // the stencil, as the game has one
    present.AutoDepthStencilFormat = D3DFMT_D24S8;
    IDirect3DDevice9* device = nullptr;             // of the first screen that no game has for itself
    HRESULT refused = E_FAIL;
    for (UINT screen = 0; d3d && !device && screen < d3d->GetAdapterCount(); ++screen)
        refused = d3d->CreateDevice(screen, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &present, &device);
    if (!device)
        device = beside(window, present, refused);
    if (!device)
        return std::printf("no Direct3D 9 device, 0x%08lX\n", static_cast<unsigned long>(refused)), 1;

    typedef HRESULT (WINAPI *Load)(IDirect3DSurface9*, const PALETTEENTRY*, const RECT*, LPCSTR, const RECT*, DWORD, D3DCOLOR, void*);
    const HMODULE d3dx = LoadLibraryA("d3dx9_43.dll");
    const Load load = d3dx ? reinterpret_cast<Load>(GetProcAddress(d3dx, "D3DXLoadSurfaceFromFileA")) : nullptr;
    IDirect3DSurface9* background = nullptr;
    device->CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &background, nullptr);
    bool pictured = argc > 6 && argv[6][0] && load && SUCCEEDED(load(background, nullptr, nullptr, argv[6], nullptr, 5, 0, nullptr));

    modernmenu::Page page = modernmenu::Page::Settings;
    InventedGame around;
    if (const char* const files = std::getenv("PAGE_GAME_FILES"))
        around.files = files;
    LARGE_INTEGER before, after, second;
    QueryPerformanceFrequency(&second);
    QueryPerformanceCounter(&before);
    modernmenu::Ui* ui = modernmenu::createUi(game, around, device, { argv[1] });
    QueryPerformanceCounter(&after);
    if (!ui)
        return 1;
    std::printf("started in %.1f ms\n", 1000.0 * (after.QuadPart - before.QuadPart) / second.QuadPart);

    bool field = false;                             // what lies over the match, in place of a page
    bool checks = false;
    float step = 1.0f;                              // of what fades, in seconds between two frames
    double spent = 0.0, longest = 0.0;
    int frames = 0;
    bool drawn = true;
    float soft = 1.0f;                              // the game behind the page, out of focus
    // As Menu/Modern/ModernMenuBridge.cpp has it: the picture before, and how much of it is left.
    int drawnPage = -1;
    float remains = 0.0f, lasts = 0.2f;
    std::string way;
    const auto keep = [&](IDirect3DSurface9* back, float seconds, bool whole) {
        const modernmenu::Change change = ui->change();
        way = whole ? change.way : "fade";
        remains = change.way != "none" && dice::hfe::dx9rend::fade::keep(device, back) ? 1.0f : 0.0f;
        lasts = seconds * change.time;
    };
    const auto draw = [&](int times) {
        for (int i = 0; i < times; ++i)
        {
            device->BeginScene();
            IDirect3DSurface9* back = nullptr;
            device->GetRenderTarget(0, &back);
            if (pictured)
                device->StretchRect(background, nullptr, back, nullptr, D3DTEXF_NONE);
            else
                device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF5A6A58, 1.0f, 0);
            QueryPerformanceCounter(&before);
            float sheet[4];
            const bool there = !field && page == modernmenu::Page::Settings && ui->sheet(sheet);
            if (there || (!field && page == modernmenu::Page::Pause))
                drawn = dice::hfe::dx9rend::soft::draw(device, back, soft, there ? sheet : nullptr) && drawn;
            const bool leaves = drawnPage >= 0 && drawnPage != static_cast<int>(page) && ui->drawAgain(device, width, height);
            if (!leaves)
                drawn = (field ? ui->field(device, width, height) : ui->draw(page, device, width, height)) && drawn;
            const float left = remains * remains * remains;
            if (remains > 0.0f && way == "slide")
                dice::hfe::dx9rend::fade::draw(device, back, 1.0f, left - 1.0f);
            else if (remains > 0.0f)
                dice::hfe::dx9rend::fade::draw(device, back, left, 0.0f, way == "zoom" ? 0.14f * (1.0f - left) : 0.0f);
            remains -= step / lasts;
            if (leaves || ui->turned())
                keep(back, leaves ? 0.34f : 0.24f, leaves);
            else if (remains <= 0.0f)
                dice::hfe::dx9rend::fade::release();
            drawnPage = static_cast<int>(page);
            back->Release();
            QueryPerformanceCounter(&after);
            const double ms = 1000.0 * (after.QuadPart - before.QuadPart) / second.QuadPart;
            spent += ms;
            longest = frames && ms > longest ? ms : longest;
            ++frames;
            device->EndScene();
        }
    };
    draw(2);
    const std::string actions = argc > 7 ? argv[7] : "";
    for (size_t at = 0; at < actions.size();)
    {
        size_t end = actions.find(',', at);
        end = end == std::string::npos ? actions.size() : end;
        const std::string action = actions.substr(at, end - at), with = action.substr(action.find('=') + 1);
        at = end + 1;
        int x = 0, y = 0;
        std::sscanf(with.c_str(), "%d:%d", &x, &y);
        if (action == "home") page = modernmenu::Page::Home;
        else if (action == "pause") page = modernmenu::Page::Pause;
        else if (action == "loading") page = modernmenu::Page::Loading;
        else if (action == "round") page = modernmenu::Page::Round;
        else if (action == "sheet") page = modernmenu::Page::Sheet;
        else if (action == "leaving") page = modernmenu::Page::Leaving;
        else if (action == "spawn") page = modernmenu::Page::Spawn;
        else if (action == "squad") page = modernmenu::Page::Squad;
        else if (action == "arsenal") page = modernmenu::Page::Arsenal, around.armViews = true;
        else if (action == "commander") page = modernmenu::Page::Command;
        else if (action == "commanded") page = modernmenu::Page::Command, around.commandLeads = false;
        else if (action == "lost") around.commandLost = true;
        else if (action == "own") around.commandOwn = true;
        else if (action == "jams") around.commandJams = true;
        else if (action == "many") around.squadMany = true;
        else if (action == "lonely") around.squadLonely = true;
        else if (action == "lands") around.commandLands = true;
        else if (action == "ships") around.commandShips = true;
        else if (action == "dark") around.commandDark = true;
        else if (action == "cut") around.commandCut = true;
        else if (action == "returned") around.commandCut = around.commandBack = true;
        else if (action == "dead") around.commandDead = true;
        else if (action.compare(0, 4, "far=") == 0) around.commandFar = std::atoi(with.c_str());
        else if (action == "newcareer") around.careerEmpty = true;
        else if (action == "field") field = true;
        else if (action == "cost")                      // for the processor alone
        {
            const double already = spent;
            draw(600);
            std::printf("cost: %.3f ms per frame\n", (spent - already) / 600.0);
        }
        else if (action == "discreet") around.fieldLevel = 0;
        else if (action == "says") around.fieldSays = 2;
        else if (action == "hits") around.fieldHits = true;
        else if (action == "wheel") around.fieldTurns = 1;
        else if (action == "rides") around.commandRides = true;
        else if (action == "message") around.fieldTalks = 1;
        else if (action == "radio") around.fieldTalks = 2;
        else if (action == "line") around.fieldTalks = 3;
        else if (action == "command") around.fieldTurns = 2;
        else if (action == "killer") around.fieldKiller = 1;
        else if (action == "watches") around.fieldKiller = 2;
        else if (action == "full") around.fieldLevel = 2;
        else if (action == "nosquad") around.spawnInSquad = false;
        else if (action == "placeless") around.spawnLost = true, around.spawnPlace = 0;    // the place that he had is lost
        else if (action == "plaincommand") around.commandPlain = true;
        else if (action == "squadcommands") around.squadCommands = true;
        else if (action == "member") around.squadLeads = false;
        else if (action == "idle") around.squadIdle = true;
        else if (action.compare(0, 5, "until") == 0) around.squadUntil = std::atoi(action.c_str() + 5);
        else if (action == "alive") around.spawnAlive = true;
        else if (action == "died") around.spawnDied = true;
        else if (action == "lies") around.spawnDown = true;
        else if (action == "alone") around.spawnByItself = true;
        else if (action == "fullkit") around.spawnFull = true;          // a thing in each of the nine places
        else if (action == "loaded") around.progress = 1.0f;
        else if (action.compare(0, 8, "picture=") == 0) around.picture = x ? x : std::atoi(with.c_str());
        else if (action.compare(0, 8, "working=") == 0) around.working = std::atoi(with.c_str());
        else if (action.compare(0, 6, "crowd=") == 0) around.crowded = std::atoi(with.c_str());
        else if (action.compare(0, 6, "mixed=") == 0) around.mixed = std::atoi(with.c_str());
        else if (action.compare(0, 6, "mixes=") == 0)     // so many steps of it, one after the other: "mixed" is to look the same afterwards
            for (int step_ = 0; step_ <= std::atoi(with.c_str()); ++step_)
            {
                around.mixed = step_;
                for (int i = 0; i < 4; ++i)
                {
                    draw(1);
                    Sleep(16);
                }
            }
        else if (action.compare(0, 7, "layout=") == 0)     // layout=GreatWall:gpm_coop:16
        {
            const size_t first = with.find(':'), second = with.find(':', first + 1);
            around.levelShown = with.substr(0, first);
            around.layoutMode = with.substr(first + 1, second - first - 1);
            around.layoutSize = std::atoi(with.c_str() + second + 1);
        }
        else if (action.compare(0, 5, "hide=") == 0)      // of the card: these, and nothing else
            for (const char* part : { "hatching", "grid", "names", "inset", "vehicles", "light", "later", "assets", "guns", "delays", "poles", "reach", "people" })
                around.shownAs[std::string("card.") + part] = with.find(part) == std::string::npos ? "1" : "0";
        else if (action == "out") around.who.clear();
        else if (action == "back") std::printf("back: %d\n", ui->back() ? 1 : 0);
        else if (action == "enter") ui->keyDown(VK_RETURN, false, false);
        else if (action == "runs") around.roundRuns = true;
        else if (action == "arrange") { std::printf("arrange: %d\n", ui->arrange() ? 1 : 0); draw(2); }
        else if (action.compare(0, 5, "code=") == 0) ui->keyDown(std::atoi(with.c_str()), GetKeyState(VK_SHIFT) < 0, false);       // a key by its number
        else if (action.compare(0, 4, "find") == 0)      // "find=cardWiden": a click on the middle of the first thing of that class or id
        {
            int at[2];
            if (ui->find(with.c_str(), at)) { ui->mouseMove(at[0], at[1]); draw(1); ui->mouseButton(true); ui->mouseButton(false); }
            else std::printf("nothing called %s\n", with.c_str());
        }
        else if (action.compare(0, 6, "press=") == 0)
        {
            int at[2];
            if (pagetexts::placeOf(with, at)) { ui->mouseMove(at[0], at[1]); draw(1); ui->mouseButton(true); ui->mouseButton(false); }
            else std::printf("nothing says %s\n", with.c_str());
        }
        else if (action == "words")
        {
            std::set<std::string> told;
            const auto tell = [&](const std::string& under) {
                for (const std::string& one : pagetexts::lost())
                    if (told.insert(one).second)
                        std::printf("WORDS %s%s\n", one.c_str(), under.empty() ? "" : ("  [mouse on " + under + "]").c_str());
            };
            tell("");
            for (const std::string& one : pagetexts::covered())
                if (told.insert(one).second)
                    std::printf("WORDS %s\n", one.c_str());
            const std::vector<pagetexts::Place> places = pagetexts::toPoint();
            for (const pagetexts::Place& place : places)
            {
                ui->mouseMove(place.x, place.y);
                for (int i = 0; i < 6; ++i) { draw(1); Sleep(12); }
                tell(place.name);
            }
            std::printf("words: %d thing(s) under the mouse, %d not whole\n", static_cast<int>(places.size()), static_cast<int>(told.size()));
        }
        else if (action == "nextkey") ui->keyDown(VK_DOWN, false, false);
        else if (action.compare(0, 4, "key=") == 0) ui->keyDown(static_cast<unsigned char>(with[0]), false, false);
        else if (action.compare(0, 4, "ask=") == 0) around.question = with;
        else if (action.compare(0, 4, "say=") == 0)       // "say=2:Behind you": 0 the game, 1 his side, 2 the other, 3 his squad
        {
            modernmenu::SpawnLine line;
            line.from = std::atoi(with.c_str());
            line.text = with.substr(with.find(':') + 1);
            std::replace(line.text.begin(), line.text.end(), '+', ' ');
            around.said.push_back(line);
        }
        else if (action.compare(0, 5, "type=") == 0) for (const char c : with) ui->character(static_cast<unsigned char>(c));
        else if (action == "corner") page = modernmenu::Page::Corner;
        else if (action == "shaders") { around.made.stage = modernmenu::ShaderWork::Running; around.made.done = 1240; around.made.total = 5300; }
        else if (action == "listing") around.made.stage = modernmenu::ShaderWork::Listing;
        else if (action == "sure") game.shaderRow = "sure";
        else if (action == "inmatch") game.inMatch = true;
        else if (action == "dx11" || action == "dx12") { game.inUse = action; game.set("screen.renderer", "dx12"); }
        else if (action == "confirm") game.asking = true;
        else if (action == "waits") game.everythingWaits = true;
        else if (action == "sharp") soft = 0.0f;
        else if (action == "half") soft = 0.5f;
        else if (action == "reset")                 // as the game does it: the copies are gone before
        {
            dice::hfe::dx9rend::soft::release();
            dice::hfe::dx9rend::fade::release();
            background ? background->Release() : 0;
            background = nullptr;
            const HRESULT reset = device->Reset(&present);
            std::printf("reset 0x%08lX\n", static_cast<unsigned long>(reset));
            drawn = drawn && SUCCEEDED(reset);
            device->CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &background, nullptr);
            pictured = pictured && SUCCEEDED(load(background, nullptr, nullptr, argv[6], nullptr, 5, 0, nullptr));
        }
        else if (action.compare(0, 7, "preset=") == 0) game.choosePreset(with);
        else if (action.compare(0, 5, "move=") == 0) ui->mouseMove(x, y);
        else if (action.compare(0, 6, "click=") == 0) { ui->mouseMove(x, y); draw(1); ui->mouseButton(true); ui->mouseButton(false); }
        else if (action.compare(0, 7, "rclick=") == 0) { ui->mouseMove(x, y); draw(1); ui->mouseButton(true, 1); ui->mouseButton(false, 1); }
        else if (action.compare(0, 5, "hold=") == 0)
        {
            ui->mouseMove(x, y);
            draw(1);
            ui->mouseButton(true);
            for (int i = 0; i < 25; ++i) { draw(1); Sleep(10); }
            ui->mouseButton(false);
        }
        else if (action.compare(0, 6, "wheel=") == 0) { ui->mouseWheel(static_cast<float>(std::atof(with.c_str()))); for (int i = 0; i < 60; ++i) { draw(1); Sleep(10); } }
        else if (action == "down") ui->key(modernmenu::Key::Down);
        else if (action == "right") ui->key(modernmenu::Key::Right);
        else if (action.compare(0, 4, "set=") == 0)
        {
            const int index = graphics::settingNamed(with.substr(0, with.find(':')));
            if (index >= 0)
                game.choices.setValue(index, with.substr(with.find(':') + 1));
        }
        else if (action == "tab") ui->key(modernmenu::Key::NextTab);
        else if (action == "accept") ui->key(modernmenu::Key::Accept);
        else if (action.compare(0, 5, "drag=") == 0)      // from the last place of the mouse
        {
            ui->mouseButton(true);
            ui->mouseMove(x - 9, y);
            ui->mouseMove(x, y);
            ui->mouseButton(false);
            std::printf("slid to %.2f\n", game.slid);
        }
        else if (action.compare(0, 6, "trace=") == 0)     // held down at the first place and drawn over the others, by a hand that trembles; "release" lets go
        {
            std::vector<int> all;
            std::istringstream in(action.substr(6));
            for (std::string one; std::getline(in, one, ':');)
                all.push_back(std::atoi(one.c_str()));
            ui->mouseMove(all[0], all[1]);
            ui->mouseButton(true);
            for (std::size_t i = 2; i + 1 < all.size(); i += 2)
                for (int k = 1; k <= 30; ++k)
                    ui->mouseMove(all[i - 2] + (all[i] - all[i - 2]) * k / 30 + (k % 3 - 1), all[i - 1] + (all[i + 1] - all[i - 1]) * k / 30 + (k % 2 ? 2 : -2));
        }
        else if (action == "release") ui->mouseButton(false);
        else if (action == "live") around.lives = true;
        else if (action == "ranges") around.commandRanges = true;
        else if (action.compare(0, 6, "looks=") == 0) around.commandLooks = with;
        else if (action.compare(0, 6, "route=") == 0) around.commandRoute = with;
        else if (action.compare(0, 5, "scan=") == 0) around.commandScan = with;
        else if (action.compare(0, 6, "clock=") == 0) around.matchLeft = std::atof(with.c_str());
        else if (action == "battle") around.battle = true;
        else if (action == "flies") around.commandFlies = true;
        else if (action.compare(0, 5, "show=") == 0)       // "show=card.ways:1": as the list of the map sets it
            around.shownAs[with.substr(0, with.find(':'))] = with.substr(with.find(':') + 1);
        else if (action.compare(0, 5, "ctrl=") == 0) ui->mouseWheel(static_cast<float>(std::atof(with.c_str())), true);
        else if (action == "check") checks = true;      // after everything from here on: nothing was forgotten in laying it out
        else if (action.compare(0, 6, "moves=") == 0)     // nothing, a pull of 90 frames in circles from there, then the wheel: what each frame costs
        {
            const auto told = [](const char* name, std::vector<double> each) {
                double sum = 0.0;
                for (const double one : each)
                    sum += one;
                std::sort(each.begin(), each.end());
                std::printf("%s: %.2f ms per frame, middle %.2f, one of 20 above %.2f, worst %.2f\n", name, sum / each.size(), each[each.size() / 2], each[each.size() * 19 / 20], each.back());
            };
            std::vector<double> still;
            for (int i = 0; i < 240; ++i)
            {
                const double already = spent;
                draw(1);
                still.push_back(spent - already);
                Sleep(4);
            }
            told("still", still);
            for (int part = 0; part < 2; ++part)
            {
                std::vector<double> each;
                ui->mouseMove(x, y);
                draw(1);
                if (part == 0)
                    ui->mouseButton(true);
                for (int i = 0; i < 90; ++i)
                {
                    if (part == 0)
                        ui->mouseMove(x + static_cast<int>(90.0 * std::sin(i * 0.12)), y + static_cast<int>(70.0 * std::sin(i * 0.17)));
                    else if (i % 12 == 0)
                        ui->mouseWheel(i < 45 ? 1.0f : -1.0f);
                    const double already = spent;
                    draw(1);
                    each.push_back(spent - already);
                    Sleep(3);
                }
                if (part == 0)
                    ui->mouseButton(false);
                told(part ? "wheel" : "pull", each);
            }
        }
        else if (action.compare(0, 5, "film=") == 0)
        {
            step = 0.025f;
            const std::size_t colon = with.find(':');
            const int apart = colon == std::string::npos ? 25 : std::atoi(with.c_str() + colon + 1);
            for (int i = 0; i < std::atoi(with.c_str()); ++i)
            {
                draw(1);
                const std::string name = std::string(argv[2]) + "." + std::to_string(i) + ".bmp";
                writeBitmap(device, name.c_str(), width, height);
                for (int left = apart; left > 0; left -= 25)        // the clock of a page goes on by a fraction of a second at most from one picture to the next
                {
                    Sleep(25);
                    if (left > 25)
                        draw(1);
                }
            }
            step = 1.0f;
            continue;
        }
        else if (action == "twenty")
            for (int i = 0; i < 40; ++i)
            {
                page = page == modernmenu::Page::Corner ? modernmenu::Page::Settings : modernmenu::Page::Corner;
                draw(1);
            }
        else { std::printf("unknown action %s\n", action.c_str()); return 2; }
        if (at < actions.size() && actions.compare(at, 5, "film=") == 0)
            continue;                               // it begins with what this has changed
        Sleep(checks ? 30 : 250);                   // the page asks the game a few times a second
        draw(3);
        std::string first;
        if (checks && ui->layoutDiffers(first))
        {
            std::printf("page: after %s it is not laid out as it should be: %s\n", action.c_str(), first.c_str());
            ++game.complaints;
        }
    }
    Sleep(600);
    draw(40);
    // Ryan, 27 December 2026: whoever chooses where he comes in sees the ground of it. The ring was told to the map and dropped there, and nothing said so.
    // A vehicle has a mark of its own instead.
    if (page == modernmenu::Page::Spawn && pagetexts::shown(".cardMap .chosen .cardPole, .cardMap .cardPlace.chosen.leader .placeMark") && !pagetexts::shown(".cardMap .cardAir.here .airBody"))
    {
        std::printf("page: the place that he has chosen is on the map, and not the ground on which he comes in there\n");
        ++game.complaints;
    }
    for (const std::string& one : pagetexts::ghosts())
    {
        std::printf("page: a circle that has gone is still to be seen: %s\n", one.c_str());
        ++game.complaints;
    }
    const bool written = writeBitmap(device, argv[2], width, height);
    std::printf("%s, %.3f ms per frame, longest %.1f ms; preset %s%s%s%s\n", written && drawn ? "drawn" : "NOT DRAWN", spent / frames,
                longest, game.preset().c_str(), game.opened ? ", opened" : "", game.closed ? ", closed" : "",
                ui->pointerOnPage() ? ", pointer on the page" : "");
    if (!around.last.empty())
        std::printf("asked: %s\n", around.last.c_str());
    delete ui;
    dice::hfe::dx9rend::soft::release();
    dice::hfe::dx9rend::fade::release();
    if (background)
        background->Release();
    const ULONG left = device->Release();
    d3d->Release();
    std::printf("%lu references to the device left, %d complaint(s)\n", left, game.complaints);
    return written && drawn && left == 0 && game.complaints == 0 ? 0 : 1;
}
