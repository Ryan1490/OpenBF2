// [CHOSEN, not recovered] [TEMP] Test tool, not part of the game. Draws a page of Code/BF2/Menu/Modern with the real list
// of settings and an invented game behind it, writes a picture and says what the page costs. Actions, separated by
// commas: "corner", "confirm", "preset=High", "click=x:y", "hold=x:y" (a click of a quarter of a second, begun
// as soon as the mouse is there), "move=x:y", "wheel=-3", "down", "right", "waits", "twenty". "film=12" writes the next twelve
// frames, one every 25 ms, beside the picture: how one page gives way to the next. "words" says which words of the page
// cannot be read whole, then puts the mouse on everything that answers to it, one after the other, and says it again;
// "press=Bots" is a click on the thing that says so.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>

#include "../../BF2/RendDX9/PageFade.h"
#include "../../BF2/RendDX9/SoftBackground.h"
#include "../../BF2/Game/GraphicsSettings.h"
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

namespace graphics = dice::hfe::graphics;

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

    // PAGE_MOD_LINES: a file as a mod has it in Menu/Pages, about the page that it names, with "pageBuilder.page" in it.
    const dice::hfe::pages::Book* book(unsigned& said, bool& outlined) override
    {
        static dice::hfe::pages::Book s_book;
        static bool s_read = false;
        const char* const path = std::getenv("PAGE_MOD_LINES");
        if (path && !s_read)
        {
            std::string text;
            std::vector<std::string> complaints;
            if (std::FILE* const file = std::fopen(path, "rb"))
            {
                char piece[4096];
                for (size_t got; (got = std::fread(piece, 1, sizeof(piece), file)) != 0;)
                    text.append(piece, got);
                std::fclose(file);
            }
            s_book.read(text, complaints);
            for (const std::string& complaint : complaints)
                log(complaint);
        }
        s_read = true;
        said = s_book.version();
        outlined = std::getenv("PAGE_OUTLINE") != nullptr;
        return &s_book;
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
                { "light", "graphics" }, { "weather", "graphics" }, { "pictures", "maps" }, { "entering", "maps" }, { "card", "maps" }, { "bots", "maps" },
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
        const std::vector<std::string> places = offered(index);
        const std::string group = graphics::setting(index).group, name = graphics::setting(index).name;
        if (name == "style.name")
            return choices.value(index);
        if (std::string(graphics::setting(index).values) == "1 0" && choices.value(index).empty())
            return "1";
        const bool style = group == "style" || group == "colours" || group == "card";       // the first value is the usual one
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
        one.rules[dice::hfe::matchrules::LevelOne] = one.rules[dice::hfe::matchrules::LevelTwo] = 3;
        one.rules[dice::hfe::matchrules::Vehicles] = dice::hfe::matchrules::OnFoot;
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
        from.level = [&](const std::string& path) { return whole("@server/" + setup.map + "/" + path); };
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
    bool squadLeads = true, squadIdle = false;
    int  squadUntil = 0;
    bool squadPage() override { return true; }
    void pageTab(int page) override { std::printf("tab %d\n", page); }
    void squadLead(int player) override { std::printf("lead %d\n", player); }
    void squadTake() override { std::printf("take\n"); }
    void squadRemove(int player) override { std::printf("remove %d\n", player); }
    void squadInvite(int player) override { std::printf("invite %d\n", player); }
    void squadMute(int player, bool on) override { std::printf("mute %d %d\n", player, on ? 1 : 0); }
    void squadAnswer(bool yes) override { std::printf("answer %d\n", yes ? 1 : 0); }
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
        for (int id = 1; id < 5; ++id)
        {
            if (spawnInSquad && id == 1)
                continue;
            modernmenu::SquadOther other;
            other.id = id;
            other.name = id == 1 ? "Alpha" : id == 2 ? "Bravo" : id == 3 ? "Charlie" : "Delta";
            other.asks = id == 2;
            for (int i = 0; i < (id == 3 ? 6 : id + 1); ++i)
                other.men.push_back(man(50 + 10 * id + i, i == 0 ? "J. Persson" : i == 1 ? "M. Evans" : i == 2 ? "K. Olsen" : i == 3 ? "P. Hayes" : i == 4 ? "R. Berg" : "L. Mori", i == 0 ? "Medic" : "Support", "", 3, 1.0, -1, 0, 0));
            other.men[0].leader = true;
            other.men.back().bot = true;
            other.open = other.men.size() < 6;
            now.others.push_back(other);
        }
        if (!spawnInSquad)
            return now;
        now.number = 1;
        now.name = "Alpha";
        now.leads = squadLeads;
        now.leader = squadLeads ? "" : "R. Lopez";
        now.locked = spawnLocked;
        now.idle = squadIdle;
        now.untilNamed = now.untilSpawn = squadUntil;
        now.men.push_back(man(2, "J. Hartling", "Engineer", "", 0, 0.0, 71, 20, -90));
        now.men.push_back(man(3, "R. Lopez", "Anti-Tank", "P90", 1, 0.34, 62, 110, -30));
        now.men.push_back(man(4, "J. Persson", "Medic", "M4", 3, 0.8, 58, 40, -60));
        now.men.push_back(man(5, "S. Lindgren", "Support", "", 3, 0.95, 1240, 240, 40));
        now.men.push_back(man(6, "D. Mod", "Engineer", "", 4, 0.0, -1, 0, 0));
        now.men[0].left = 12;
        now.men[1].leader = !squadLeads;
        now.men[2].talks = true;
        now.men[3].vehicle = "M1A2 ABRAMS";
        now.men[4].bot = true;
        now.free.push_back(man(30, "A. Nowak", "Sniper", "", 3, 1.0, -1, 0, 0));
        now.free.push_back(man(31, "T. Kowalski", "Assault", "", 3, 1.0, -1, 0, 0));
        now.fromCommander.kind = 5;
        now.fromCommander.place = "Reactors";
        now.fromCommander.x = 230.0;
        now.fromCommander.z = 60.0;
        now.fromCommander.metres = spawnAlive ? 190 : -1;
        now.fromCommander.asks = squadLeads;
        now.fromLeader.kind = 6;
        now.fromLeader.place = "Main Entrance";
        now.fromLeader.x = -150.0;
        now.fromLeader.z = 40.0;
        return now;
    }
    int fieldLevel = 1, fieldList = 0, fieldSays = 0;
    modernmenu::FieldScreen fieldScreen() override
    {
        modernmenu::FieldScreen now;
        const bool alive = spawnAlive;
        spawnAlive = true;
        now.men = squadScreen().men;
        spawnAlive = alive;
        now.shown = true;
        now.says = fieldSays;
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
        return now;
    }
    modernmenu::SpawnScreen spawnScreen() override
    {
        modernmenu::SpawnScreen now;
        modernmenu::GameSetup setup;
        setup.map = levelShown;
        setup.mode = layoutMode;
        setup.size = layoutSize;
        now.card = card(setup);
        now.team[0] = now.card->team[0];
        now.team[1] = now.card->team[1];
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
        now.mayRoam = !now.mayEnd;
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
            now.people.push_back(one);
        }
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
        int group = 1;
        for (const modernmenu::CardFlag& flag : now.card->flags)
            if (flag.team == now.side)
            {
                modernmenu::SpawnPlace place;
                place.group = group++;
                place.name = flag.name;
                place.flag = static_cast<int>(&flag - now.card->flags.data());
                place.x = (flag.x - now.card->left - now.card->zoom / 2.0) * now.card->metres;
                place.z = (now.card->top + now.card->zoom / 2.0 - flag.y) * now.card->metres;
                place.open = group != 4;
                now.places.push_back(place);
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
            place.x = spot.first;
            place.z = spot.second;
            for (const modernmenu::CardVehicle& vehicle : now.card->vehicles)
                if (!place.leader && vehicle.kind == "helicopter")
                    place.icon = vehicle.icon;
            now.places.push_back(place);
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
        now.lines = said;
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
        now.name = "Staff Sergeant";
        now.next = "Gunnery Sergeant";
        now.picture = "game:Menu/External/FlashMenu/images/ranks/front/rank_5.png";
        now.nextPicture = "game:Menu/External/FlashMenu/images/ranks/front/rank_6.png";
        now.points = 5120;
        now.from = 5000;
        now.until = 8000;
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
    void showOnCard(const std::string& part, bool on) override
    {
        const std::size_t at = hidden.find(part);
        if (on && at != std::string::npos)
            hidden.erase(at, part.size());
        else if (!on)
            hidden += "," + part;
    }
    bool cardShows(const std::string& part) override { return hidden.find(part) == std::string::npos; }
    std::shared_ptr<const modernmenu::MapCard> shown;
    std::map<std::string, std::string> texts;
    std::string shownKey, hidden = ",hatching,grid,inset,reach", layoutMode = "gpm_coop", levelShown;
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
        now.setup.rules[dice::hfe::matchrules::LevelOne] = 2;
        now.setup.rules[dice::hfe::matchrules::LevelTwo] = 3;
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
        else if (action == "field") field = true;
        else if (action == "cost")                      // for the processor alone
        {
            const double already = spent;
            draw(600);
            std::printf("cost: %.3f ms per frame\n", (spent - already) / 600.0);
        }
        else if (action == "discreet") around.fieldLevel = 0;
        else if (action == "says") around.fieldSays = 2;
        else if (action == "full") around.fieldLevel = 2;
        else if (action == "nosquad") around.spawnInSquad = false;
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
        else if (action.compare(0, 7, "layout=") == 0)     // layout=GreatWall:gpm_coop:16
        {
            const size_t first = with.find(':'), second = with.find(':', first + 1);
            around.levelShown = with.substr(0, first);
            around.layoutMode = with.substr(first + 1, second - first - 1);
            around.layoutSize = std::atoi(with.c_str() + second + 1);
        }
        else if (action.compare(0, 5, "hide=") == 0) around.hidden = with;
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
        else if (action.compare(0, 6, "moves=") == 0)     // a pull of 90 frames in circles from there, then the wheel: what each frame costs
        {
            for (int part = 0; part < 2; ++part)
            {
                double sum = 0.0, worst = 0.0;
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
                    sum += spent - already;
                    worst = std::max(worst, spent - already);
                    Sleep(3);
                }
                if (part == 0)
                    ui->mouseButton(false);
                std::printf("%s: %.2f ms per frame, worst %.2f ms\n", part ? "wheel" : "pull", sum / 90.0, worst);
            }
        }
        else if (action.compare(0, 5, "film=") == 0)
        {
            step = 0.025f;
            for (int i = 0; i < std::atoi(with.c_str()); ++i)
            {
                draw(1);
                const std::string name = std::string(argv[2]) + "." + std::to_string(i) + ".bmp";
                writeBitmap(device, name.c_str(), width, height);
                Sleep(25);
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
        Sleep(250);                                 // the page asks the game a few times a second
        draw(3);
    }
    Sleep(600);
    draw(40);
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
