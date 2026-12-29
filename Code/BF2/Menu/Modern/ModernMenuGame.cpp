// [CHOSEN, not recovered] docs/modern-menu.md. The engine side of the main menu, the loading page and the end of a round:
// what the Flash pages do through ISwiffHost and the settings. The calls and their order come from BF2CE's menu
// (github.com/AndreasLauvhjell/OpenBF2CE, branch experimental/ce/feature/menu-rmlgui-rewrite, 1a63121ec, GPL-3.0):
// ModernMenuBridge.cpp, ModernMenuData.cpp and ModernMenuPlay.cpp.

#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(_WIN32) && !(defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR)

#include "ModernMenuHeard.h"
#include "ModernMenuGame.h"
#include "ModernMenuAtlas.h"
#include "ModernMenuBridge.h"
#include "ModernMenuPainting.h"
#include "ModernMenuPlayer.h"
#include "ModernMenuShaders.h"
#include "../../Core/Ids.h"
#include "../../Core/LoadTimeline.h"
#include "../../Core/SettingsRepostitory.h"
#include "ModernMenuGameEngine.h"
#include "ModernMenuSpawning.h"
#include "ModernMenuArming.h"
#include "ModernMenuCareer.h"
#include "ModernMenuFighting.h"
#include "ModernMenuOrdering.h"
#include "ModernMenuRadio.h"
#include "ModernMenuCommanding.h"
#include "../../Game/Command/AssetBook.h"
#include "../../Game/Command/CommandEngine.h"
#include "../../Game/Records/RecordEngine.h"
#include "ModernMenuSquads.h"

#include "../BF2HudManager.h"
#include "../MapContacts.h"
#include "../Ref2System.h"
#include "../../External/BFMeme/Node.h"
#include "../../External/BFMeme/Style.h"
#include "../IMenuLogic.h"
#include "../IServerBrowser.h"
#include "../ISwiffHost.h"
#include "../ISwiffRender.h"
#include "../../Core/ClassManager.h"
#include "../../Core/EventManager.h"
#include "../../Core/System.h"             // g_system's clock
#include "../../Game/GameServerSettings.h"
#include "../../Game/MatchRulesEngine.h"
#include "../../Game/GeneralSettings.h"
#include "../../Game/GlobalSettings.h"
#include "../../Game/Career/CareerEngine.h"
#include "../../Game/GameServer/ServerInfo.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGame.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/IModInfo.h"
#include "../../Game/LocalProfileManager.h"
#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Main/BF2Engine.h"
#include "../../Game/Main/Game.h"
#include "../../Game/MapDescription.h"
#include "../../Game/MapHatching.h"
#include "../../Game/GameLogic/ServerGameLogic.h"
#include "../../Game/MapList.h"
#include "../../Game/MapPictures.h"
#include "../../Game/MapPlan.h"
#include "../../Game/Functions/ModLog.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../Game/Functions/ModFolder.h"
#include "../../Game/Pages/PageContents.h"
#include "../../Game/Pages/PagesEngine.h"
#include "../../Game/Weather/WeatherEngine.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/File/ZipPeek.h"
#include "../../IO/Stream/IStream.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Sound/BfSound.h"
#include "../LooseFiles.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <cctype>
#include <list>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>

#include <windows.h>
#include <shlobj.h>

namespace dice {
namespace hfe {
extern ClassManager* classManager;

namespace modern {
namespace {

ui::ISwiffHost* host()
{
    return static_cast<ui::ISwiffHost*>(classManager->getSingleton(std::string("SwiffHost")));
}
ILocalProfileManager* profileManager()
{
    return static_cast<ILocalProfileManager*>(classManager->getSingleton(std::string("LocalProfileManager")));
}
IGameServerSettings* server()
{
    return static_cast<IGameServerSettings*>(classManager->getSingleton(std::string("GameServerSettings")));
}
IGeneralSettings* general() { return static_cast<IGeneralSettings*>(g_generalSettings); }

const IModInfo::Mod* currentMod()
{
    IBase* const info = classManager->getSingleton(std::string("ModInfo"));
    return info ? static_cast<IModInfo*>(info)->getCurrentMod() : 0;
}

std::string lower(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

std::string utf8(const std::wstring& wide)
{
    const int length = static_cast<int>(wide.size());
    const int size = length ? WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), length, 0, 0, 0, 0) : 0;
    std::string text(static_cast<std::size_t>(size), '\0');
    if (size)
        WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), length, &text[0], size, 0, 0);
    return text;
}

// The game keeps names in the code page of Windows.
std::string utf8(const std::string& text)
{
    const int length = static_cast<int>(text.size());
    std::wstring wide(text.size(), L'\0');
    const int size = length ? MultiByteToWideChar(CP_ACP, 0, text.c_str(), length, &wide[0], length) : 0;
    wide.resize(static_cast<std::size_t>(size));
    return utf8(wide);
}

std::string ansi(const std::string& text)
{
    const int length = static_cast<int>(text.size());
    std::wstring wide(text.size(), L'\0');
    const int size = length ? MultiByteToWideChar(CP_UTF8, 0, text.c_str(), length, &wide[0], length) : 0;
    std::string result(static_cast<std::size_t>(size), '\0');
    if (size)
        WideCharToMultiByte(CP_ACP, 0, wide.c_str(), size, &result[0], size, 0, 0);
    return result;
}

// The game's own words for a key, else `otherwise`.
std::string localized(const std::string& key, const std::string& otherwise)
{
    ui::ISwiffHost* const h = host();
    std::wstring wide;
    if (!h || key.empty() || !h->getLocalizedString(wide, key) || wide.empty())
        return otherwise;
    const std::string text = utf8(wide);
    return text == key ? otherwise : text;
}

const char kSolo[] = "solo";                            // how a match of Solo is called, whatever layout it plays

std::string modeText(const std::string& mode)
{
    const std::string name = lower(mode);
    return "mode." + (modernmenu::ofSolo(name) ? std::string("gpm_cq") : name);
}

// "game:" and a file of a level's Info folder, or nothing when it is not there.
std::string infoFile(const std::string& path, const std::string& name)
{
    const IModInfo::Mod* const mod = currentMod();
    const std::string file = "Levels/" + path + "/Info/" + name;
    return io::fileManager->fileExists(file) || (mod && io::fileManager->fileExists(mod->path + "/" + file)) ? "game:" + file
                                                                                                              : std::string();
}

std::string levelFolder(const std::string& level);

// Of what the game makes for a level (Game/MapPictures.h): the file on the disk, or nothing.
std::string madeFile(const std::string& level, const std::string& name)
{
    const std::string file = level.empty() ? std::string() : mappictures::placeOf(level, levelFolder(level)) + name;
    return !file.empty() && GetFileAttributesA(file.c_str()) != INVALID_FILE_ATTRIBUTES ? file : std::string();
}

// The image of it for the pages. A newer file is another image to them: the match that made it shows it already.
std::string madeImage(const std::string& level, const std::string& name)
{
    WIN32_FILE_ATTRIBUTE_DATA about = {};
    const std::string file = madeFile(level, name);
    if (file.empty() || !GetFileAttributesExA(file.c_str(), GetFileExInfoStandard, &about))
        return std::string();
    return "game:@made/" + level + "/" + std::to_string(about.ftLastWriteTime.dwLowDateTime ^ about.nFileSizeLow) + "/" + name;
}

// The pictures of a loading screen: those of the layout, else those of the level.
std::vector<std::string> picturesOf(const std::string& path, const std::string& layout)
{
    std::vector<std::string> all;
    for (int i = 1; i <= 4; ++i)
    {
        const std::string name = "loadbackground" + std::to_string(i);
        std::string one;
        for (const std::string& file : { name + "_" + layout + ".png", name + "_" + layout + ".jpg", name + ".png", name + ".jpg" })
        {
            if (one.empty())
                one = madeImage(path, file);
            if (one.empty())
                one = infoFile(path, file);
        }
        if (!one.empty())
            all.push_back(one);
    }
    if (all.empty())
        all.push_back(infoFile(path, "loadmap.png"));
    if (all.back().empty())
        all.pop_back();
    return all;
}

// The level from above. Not every layout has its own: another size of the mode, then of conquest, shows the same ground.
std::string planOf(const std::string& path, const std::string& mode, int size)
{
    for (const std::string& one : { mode, std::string("gpm_cq") })
        for (int players : { size, 64, 32, 16 })
            for (const std::string& kind : pages::contents().list("loading.plans"))
            {
                std::string name = kind;
                if (name.find('#') != std::string::npos)
                    name.replace(name.find('#'), 1, one + "_" + std::to_string(players));
                const std::string found = infoFile(path, name);
                if (!found.empty())
                    return found;
            }
    return std::string();
}

// Of a level: many have pictures of the loading screen in colour, bf2 only a small grey one.
std::string pictureOf(const std::string& path)
{
    const IModInfo::Mod* const mod = currentMod();
    for (const std::string& name : pages::contents().list("loading.pictures"))
    {
        const std::string file = "Levels/" + path + "/Info/" + name;
        if (io::fileManager->fileExists(file) || (mod && io::fileManager->fileExists(mod->path + "/" + file)))
            return "game:" + file;
    }
    return std::string();
}

void push(int type)
{
    MenuEvent event;
    event.type = type;
    host()->pushEvent(event);
}

std::string levelFolder(const std::string& level)
{
    const IModInfo::Mod* const mod = currentMod();
    return mod ? mod->path + "/Levels/" + level : std::string();
}

// The layouts that a level really has, whatever its .desc says. Read once: the menu asks again and again.
const std::vector<mapinfo::Layout>& layoutsIn(const std::string& level)
{
    static std::map<std::string, std::vector<mapinfo::Layout> > known;
    const std::string folder = levelFolder(level);
    const std::map<std::string, std::vector<mapinfo::Layout> >::const_iterator found = known.find(folder);
    return found != known.end() ? found->second : known[folder] = mapinfo::layoutsOf(io::zippeek::names(folder + "/server.zip"));
}

bool hasLayout(const std::string& level, const std::string& mode, int size)
{
    const std::vector<mapinfo::Layout>& all = layoutsIn(level);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].mode == lower(mode) && (size == 0 || all[i].size == size))
            return true;
    return all.empty();                     // a level that is not packed: its .desc is all there is
}

// Whether there is a level to play behind its .desc, packed or not. Some mods keep an empty one, so that the list of the original menu
// comes out right; whoever starts it ends the game.
bool isThere(const std::string& level)
{
    static std::map<std::string, bool> known;
    const std::string folder = levelFolder(level);
    const std::map<std::string, bool>::const_iterator found = known.find(folder);
    return found != known.end() ? found->second
        : known[folder] = io::fileManager->fileExists(folder + "/server.zip") || io::fileManager->fileExists(folder + "/Init.con");
}

void complain(const std::string& file, const std::vector<std::string>& complaints)
{
    for (std::size_t i = 0; i < complaints.size(); ++i)
        dice::hfe::modlog::wrong("Maps: %s, %s: not understood, left out", file.c_str(), complaints[i].c_str());
}

std::string gameFile(const std::string& path)
{
    std::string data;
    const LooseFiles loose;
    io::IStream* const file = io::fileManager->fileExists(path)
        ? io::fileManager->open(path, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0) : 0;
    if (!file)
        return data;
    const int size = file->getAvailableBytes();
    if (size > 0 && size < 64 * 1024 * 1024)
    {
        data.resize(static_cast<std::size_t>(size));
        if (file->read(&data[0], static_cast<unsigned int>(size)) != static_cast<unsigned int>(size))
            data.clear();
    }
    file->release();
    return data;
}

// Info/map.con of a level, in the language of the pages where Localization/maps.<language>.txt of the mod has its texts.
mapinfo::Description descriptionOf(const std::string& level, const std::string& language)
{
    mapinfo::Description map;
    std::vector<std::string> complaints;
    const std::string file = levelFolder(level) + "/Info/map.con";
    const std::string text = gameFile(file);
    mapinfo::read(text, map, complaints);
    complain(file, complaints);
    static std::string s_language;
    static mapinfo::Texts s_texts;
    if (s_language != language)
    {
        s_language = language;
        s_texts.clear();
        complaints.clear();
        const IModInfo::Mod* const mod = currentMod();
        const std::string all = (mod ? mod->path : std::string()) + "/Localization/maps." + language + ".txt";
        mapinfo::readTexts(gameFile(all), s_texts, complaints);
        complain(all, complaints);
    }
    mapinfo::translate(level, s_texts, map);
    return map;
}

// What openbf2.maps.exportCards writes besides the cards: a .desc for each level that has none or has a map.con, for Battlefield 2
// as it is sold, and the lines that Localization/maps.<language>.txt of the mod still lacks.
void writeDescriptions(const IModInfo::Mod& mod, const std::string& folder, const std::string& language)
{
    const auto write = [](const std::string& path, const std::string& text) {
        std::FILE* const file = std::fopen(path.c_str(), "wb");
        const bool good = file && std::fwrite(text.data(), 1, text.size(), file) == text.size();
        if (!file || std::fclose(file) != 0 || !good)
            std::fprintf(stderr, "Maps: %s could not be written\n", path.c_str());
        return good;
    };
    mapinfo::Texts texts;
    std::vector<std::string> complaints;
    mapinfo::readTexts(gameFile(mod.path + "/Localization/maps." + language + ".txt"), texts, complaints);
    CreateDirectoryA((folder + "/desc").c_str(), 0);
    std::string missing;
    int written = 0;
    for (const IModInfo::Map& map : mod.maps)
    {
        const std::string info = levelFolder(map.path) + "/Info/", own = gameFile(info + "map.con");
        mapinfo::Description told;
        complaints.clear();
        mapinfo::read(own, told, complaints);
        missing += mapinfo::missingTexts(map.path, told, texts);
        if (own.empty() && io::fileManager->fileExists(info + map.path + ".desc"))
            continue;
        mapinfo::Desc desc;
        desc.gameSpyId = map.gameSpyId;
        desc.name = told.name.empty() ? utf8(map.name) : told.name;
        desc.briefing = told.text.empty() ? utf8(map.briefing) : told.text;
        desc.briefingLocId = told.text.empty() ? map.briefingLocId : std::string();
        desc.music = told.music.empty() ? utf8(map.music) : told.music;
        desc.night = told.nightTold ? told.night : map.isNightMap;
        for (const IModInfo::GameMode& mode : map.gameModes)
            for (const IModInfo::MapType& type : mode.mapTypes)
                if (hasLayout(map.path, mode.name, type.players) && !mapinfo::hidden(told, mode.name, type.players))
                {
                    const std::map<std::string, std::string>::const_iterator goal = told.goals.find(lower(mode.name));
                    const bool ours = goal != told.goals.end();
                    const mapinfo::DescSize one = { mode.name, type.players, type.ai, type.type, ours ? std::string() : type.locId,
                                                    ours ? goal->second : utf8(type.description) };
                    desc.sizes.push_back(one);
                }
        written += write(folder + "/desc/" + map.path + ".desc", ansi(mapinfo::descFileOf(desc)));
    }
    const std::string name = folder + "/maps." + language + ".txt";
    if (!missing.empty())
        write(name, missing);
    std::fprintf(stderr, "Maps: %d .desc written into %s/desc; %s\n", written, folder.c_str(),
                 missing.empty() ? "no text waits for a translation" : ("texts to be translated in " + name).c_str());
}

// The .tweak of a thing that a level places. All of a folder are looked for at once, as the folders are not named after them: contents.con has
// first the vehicles, then the weapons that stay where they are, then the buildings, among which are the radar and the drone of the commander.
// `all`: also the names of those of the vehicles.
std::string tweakOf(const std::string& vehicle, std::vector<std::string>* all = 0)
{
    const std::vector<std::string>& folders = pages::contents().list("objects.folders");
    static std::string s_mod;
    static std::map<std::string, std::string> s_paths;
    static std::size_t s_read = 0;              // of the folders
    const IModInfo::Mod* const mod = currentMod();
    if (mod && s_mod != mod->path)
    {
        s_mod = mod->path;
        s_paths.clear();
        s_read = 0;
    }
    const std::string wanted = lower(vehicle);
    std::map<std::string, std::string>::const_iterator found = s_paths.find(wanted);
    while (mod && found == s_paths.end() && s_read < folders.size())
    {
        const std::string folder = folders[s_read++];
        const unsigned long long begun = GetTickCount64();
        std::list<io::FileInfo> files;
        io::fileManager->findFiles(folder, true, files);
        for (const io::FileInfo& file : files)
        {
            const std::string name = lower(file.name);
            const std::size_t slash = name.find_last_of("/\\"), begin = slash == std::string::npos ? 0 : slash + 1;
            if (name.size() > begin + 6 && name.compare(name.size() - 6, 6, ".tweak") == 0)
                s_paths.insert(std::make_pair(name.substr(begin, name.size() - begin - 6), folder + file.name));
        }
        std::fprintf(stderr, "Maps: %d files below %s looked through in %d ms\n", static_cast<int>(files.size()), folder.c_str(),
                     static_cast<int>(GetTickCount64() - begun));
        found = s_paths.find(wanted);
        if (all)
            break;
    }
    for (std::map<std::string, std::string>::const_iterator it = s_paths.begin(); all && it != s_paths.end(); ++it)
        if (!folders.empty() && it->second.compare(0, folders[0].size(), folders[0]) == 0)
            all->push_back(it->first);
    return found == s_paths.end() || all ? std::string() : gameFile(found->second);
}

// Where a picture of the HUD is that has no file of its own: ModernMenuAtlas.h. `name` as atlasName() has it.
const modernmenu::AtlasPart* atlasPart(const std::string& name)
{
    static std::map<std::string, modernmenu::AtlasPart> s_parts;
    static bool s_read = false;
    if (!s_read && hudManager)
    {
        s_read = true;
        for (const std::string& list : hudManager->getAtlasList())
            modernmenu::readAtlas(gameFile("Menu/Atlas/" + list), s_parts);
    }
    const std::map<std::string, modernmenu::AtlasPart>::const_iterator part = s_parts.find(name);
    return part == s_parts.end() ? 0 : &part->second;
}

// "game:" and a picture of the HUD. Scripts say .tga where the archives have .dds.
std::string hudPicture(const std::string& path)
{
    std::string name = "Menu/HUD/Texture/" + path;
    std::replace(name.begin(), name.end(), '\\', '/');
    if (name.size() > 4 && name[name.size() - 4] == '.')
        name.resize(name.size() - 4);
    for (const char* ending : { ".dds", ".tga", ".png" })
        if (io::fileManager->fileExists(name + ending))
            return name.find("/Icons/Minimap/") != std::string::npos && modernmenu::allBlack(gameFile(name + ending)) ? std::string() : "game:" + name + ending;
    return !path.empty() && atlasPart(modernmenu::atlasName(path)) ? "game:@atlas/" + modernmenu::atlasName(path) + ".tga" : std::string();
}

// Whether bots can play a layout. The .desc of some levels says so of layouts that have no strategic areas.
bool botsPlay(const std::string& level, const std::string& mode, int size)
{
    const std::vector<mapinfo::Layout>& all = layoutsIn(level);
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].bots && all[i].mode == lower(mode) && all[i].size == size)
            return true;
    return all.empty();                     // as hasLayout
}

// The layout behind a choice of the page. Co-operative is the mode with bots: where a level has no layout of its own for it in that
// size, they play that of conquest, as bf2's own levels have it for 32 and 64. Solo has sp1 to sp3, or else those of co-operative.
std::string layerOf(const std::string& level, const std::string& mode, int size)
{
    return mode == modernmenu::kCoop && !layoutsIn(level).empty() && !botsPlay(level, mode, size) && botsPlay(level, "gpm_cq", size) ? "gpm_cq" : mode;
}

double loadShare() { return pages::contents().number("loading.partOfLevel"); }        // of the bar, when the pictures of the level come after

const char kMatchesFile[] = "OpenBF2Matches.txt";        // of the profile

std::string levelNow()
{
    std::string name = game ? game->getCurrentMapName() : std::string();
    for (char& one : name)
        one = static_cast<char>(one >= 'A' && one <= 'Z' ? one + 32 : one);
    return name;
}

class EngineGame : public modernmenu::Game
{
public:
    // ---- who plays ----

    std::string player() override
    {
        const LocalProfile* const profile = graphics::profileChosen() ? profileManager()->getCurrentProfile() : 0;
        return profile ? utf8(profile->nick.empty() ? profile->profileName : profile->nick) : std::string();
    }

    std::vector<modernmenu::ProfileRow> profiles() override
    {
        std::vector<modernmenu::ProfileRow> rows;
        const std::vector<LocalProfile> all = localProfiles();
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            modernmenu::ProfileRow row;
            row.index = static_cast<int>(i);
            row.name = utf8(all[i].profileName.empty() ? all[i].nick : all[i].profileName);
            row.online = !all[i].gamespyNick.empty();
            row.remembered = !all[i].password.empty();
            row.last = all[i].name == static_cast<IGlobalSettings*>(g_globalSettings)->getDefaultUser();
            rows.push_back(row);
        }
        return rows;
    }

    std::string login(int index, const std::string& password, bool remember) override
    {
        ILocalProfileManager* const manager = profileManager();
        const std::vector<LocalProfile> all = localProfiles();
        if (!manager || index < 0 || index >= static_cast<int>(all.size()))
            return "menu.loginFailed";
        const std::string secret = password.empty() ? all[index].password : ansi(password);
        const ULONGLONG begun = GetTickCount64();
        const bool in = manager->login(index, std::string(), secret);
        std::printf("ModernMenu: the profile took %u ms\n", static_cast<unsigned int>(GetTickCount64() - begun)), std::fflush(stdout);
        if (!in)
            return all[index].gamespyNick.empty() ? "menu.loginFailed" : "menu.onlineFailed";
        if (!manager->getGamespyNick().empty())     // as profile.loginOnlineAccount of the Flash menu
            manager->setPassword(remember ? secret : std::string(), true);
        manager->saveCurrentProfile();
        return std::string();
    }

    std::string createProfile(const std::string& name) override
    {
        const std::string wanted = ansi(name);
        ILocalProfileManager* const manager = profileManager();
        // The game's own rules, but told in the language of the page: its message is in the game's, and names none of them.
        std::string which;
        if (!manager || !host() || !host()->validateProfileName(wanted, which) || wanted.find_first_of("/:*?<>|") != std::string::npos)
            return "menu.badName";
        if (manager->hasProfile(wanted))
            return "menu.nameTaken";
        return manager->createProfile(wanted, wanted) ? "" : "menu.badName";
    }

    // In its file: the game reads the names of all profiles there each time that it lists them.
    std::string renameProfile(int index, const std::string& name) override
    {
        ILocalProfileManager* const manager = profileManager();
        const std::vector<LocalProfile> all = localProfiles();
        const std::string wanted = ansi(name);
        std::string which;
        if (!manager || index < 0 || index >= static_cast<int>(all.size()))
            return "menu.renameFailed";
        if (!all[index].gamespyNick.empty())
            return "menu.renameOnline";
        if (wanted == all[index].profileName)
            return std::string();
        if (!host() || !host()->validateProfileName(wanted, which) || wanted.find_first_of("/:*?<>|") != std::string::npos)
            return "menu.badName";
        if (manager->hasProfile(wanted))
            return "menu.nameTaken";
        const std::string file = manager->getProfilesPath() + "/" + all[index].name + "/Profile.con";
        std::string text;
        {
            std::ifstream in(file, std::ios::binary);
            text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        const std::string named = modernmenu::renamed(text, wanted);
        if (named.empty())
            return "menu.renameFailed";
        {
            std::ofstream out(file + ".new", std::ios::binary | std::ios::trunc);
            out << named;
            if (!out.flush())
                return "menu.renameFailed";
        }
        return MoveFileExA((file + ".new").c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? "" : "menu.renameFailed";
    }
    bool playerOnline() override { return profileManager() && !profileManager()->getGamespyNick().empty(); }

    std::string deleteProfile(int index) override
    {
        return profileManager() && profileManager()->deleteProfile(index) ? "" : "menu.deleteFailed";
    }

    void logOut() override { push(13); }            // saves the profile

    // ---- the game that runs ----

    bool running() override { return game != 0; }
    void resume() override { menuLogic ? push(9) : closePause(); }
    // The page of the way out is there first: taking a game down has no picture of its own for a second or more, and what is on the
    // screen stays until the menu draws.
    void leave() override { beginToLeave(false); }
    // As the original menu has them under Community.
    std::vector<modernmenu::ModChoice> mods() override
    {
        std::vector<modernmenu::ModChoice> all;
        IBase* const info = classManager->getSingleton(std::string("ModInfo"));
        const std::vector<IModInfo::Mod>* const there = info ? static_cast<IModInfo*>(info)->getModList() : 0;
        const IModInfo::Mod* const now = currentMod();
        for (std::size_t i = 0; there && i < there->size(); ++i)
        {
            const IModInfo::Mod& mod = (*there)[i];
            modernmenu::ModChoice one;
            one.path = mod.path;
            one.folder = mod.path.substr(mod.path.find_last_of("/\\") + 1);
            const auto clean = [](std::string text) {               // " Allied Intent Extended ", and over several lines
                std::string all;
                for (const char letter : text)
                    if (static_cast<unsigned char>(letter) > ' ')
                        all += letter;
                    else if (!all.empty() && all.back() != ' ')
                        all += ' ';
                while (!all.empty() && all.back() == ' ')
                    all.pop_back();
                return all;
            };
            const auto told = [&clean](const std::string& text) {      // or the name of a text of the game, which another mod may not have
                const std::string line = clean(text);
                const bool key = line.find('_') != std::string::npos && line.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == std::string::npos;
                return localized(line, key ? std::string() : utf8(line));
            };
            one.name = told(mod.title);
            if (one.name.empty())
                one.name = one.folder;
            one.about = told(mod.desc);
            one.version = utf8(clean(mod.version));
            one.now = now && now->path == mod.path;
            all.push_back(one);
        }
        std::stable_sort(all.begin(), all.end(), [](const modernmenu::ModChoice& a, const modernmenu::ModChoice& b) { return a.now != b.now ? a.now : lower(a.name) < lower(b.name); });
        return all;
    }

    void startMod(const std::string& path) override
    {
        if (ui::ISwiffHost* const h = host())
            h->requestActivateMod(&path);
    }

    void quit() override
    {
        if (running() && replacesMenu())
            return beginToLeave(true);
        fromPause();
        host()->requestQuit();
    }
    void beginToLeave(bool quits)
    {
        m_leaves = 1;
        m_leaveNext = false;
        m_leavePart = 8;
        m_leaveQuits = quits;
        m_leaveText = quits ? "leave.quit" : "leave.menu";
        m_leftAt = GetTickCount64();
        m_leftLevel = m_loadingMap.name;
    }
    bool leaves()
    {
        // The menu has the screen again, or something has kept the game.
        if (m_leaves && ((m_leaves == 2 && !game) || GetTickCount64() - m_leftAt > (m_leaveNext ? 20000 : 10000)))
            m_leaves = 0;
        return m_leaves != 0;
    }
    void leaveNow()
    {
        if (m_leaves != 1)
            return;
        m_leaves = 2;
        fromPause();
        m_leaveQuits ? host()->requestQuit() : host()->requestShutdownGame();
    }
    // It ends now, whoever wanted that: `part` percent of it are done. Each call draws the page once.
    void endsNow(int part)
    {
        if (m_leaves != 2)
        {
            beginToLeave(false);
            m_leaves = 2;
            m_leaveText = "leave.lost";
        }
        m_leavePart = part;
        ui::ISwiffRender* const render = static_cast<ui::ISwiffRender*>(classManager->getSingleton(std::string("SwiffRender")));
        if (render && render->beginFrame())
            render->endFrame();
    }

    // ---- between two levels: docs/loading.md ----

    // On this computer the next one is known; a server tells it only later.
    bool nextMatch(modernmenu::GameSetup& next)
    {
        if (!gameLogic || !gameLogic->isServer() || !mapList || !mapList->getMapCount())
            return false;
        const int place = static_cast<ServerGameLogic*>(gameLogic)->getNextLevel();
        const MapList::Entry* const entry = mapList->getEntry(place);
        if (!entry)
            return false;
        if (matchrules::chosen() && place >= 0 && place < static_cast<int>(m_started.size()) && lower(m_started[place].map) == lower(entry->name))
            next = m_started[place];
        else if (server() && general())             // it goes on under the settings of this one
        {
            next.tickets = server()->getTicketRatio();
            next.minutes = server()->getTimeLimit() / 60;
            next.botCount = general()->getMaxBots();
            next.open = !matchrules::closed();
            next.rules.choose(matchrules::HurtSoldiers, server()->getSoldierFF() != 0);
        }
        next.map = entry->name;
        next.mode = lower(entry->gameMode);
        next.size = entry->mapSize ? entry->mapSize : next.size;
        next.bots = general() && general()->getUseBots();
        return true;
    }
    void drawsOnce()
    {
        ui::ISwiffRender* const render = static_cast<ui::ISwiffRender*>(classManager->getSingleton(std::string("SwiffRender")));
        if (render && render->beginFrame())
            render->endFrame();
    }
    // The old one is taken down, `share` of it. Retail has no picture for that: what was on the screen last stood still for a second or more.
    void levelEnds(double share)
    {
        if (m_leaves)                               // the whole game is
        {
            if (m_leaves == 2)
                endsNow((std::max)(m_leavePart, 15 + static_cast<int>(60.0 * share)));
            return;
        }
        if (!m_between)
        {
            modernmenu::GameSetup next;
            m_betweenAt = GetTickCount64();
            if (nextMatch(next))
            {
                m_between = true;
                m_planned.assign(1, next);
                m_loadingName.clear();
                m_loadingOld = false;
            }
            else
            {
                beginToLeave(false);
                m_leaves = 2;
                m_leaveNext = true;
                m_leaveText = "leave.next";
                m_leftLevel.clear();
            }
            do                                      // the page of the finished round fades out first
                drawsOnce();
            while (pageFades() && GetTickCount64() - m_betweenAt < 500);
        }
        if (!m_between)
            m_leavePart = static_cast<int>(100.0 * share);
        drawsOnce();
    }
    bool levelChanges()
    {
        if (m_between && (!game || GetTickCount64() - m_betweenAt > 20000))
            m_between = false;                      // no load has come
        return m_between;
    }
    // Not by the menu that is open: that of the finished round is still there while its level goes.
    void loadOpens()
    {
        m_between = false;
        if (m_leaveNext)
            m_leaves = 0;
        m_leaveNext = false;
    }
    std::string leaving(std::string& level, int& percent) override
    {
        level = m_leftLevel;
        percent = m_leavePart;
        return m_leaveText;
    }

    // ---- where and with what he comes into the game ----

    spawning::Help help() const
    {
        spawning::Help help;
        help.picture = [](const std::string& path) {
            static std::map<std::string, std::string> s_known;          // several times a second for each player, and each a search in the archives
            static std::string s_level;
            const std::string level = dice::hfe::settings ? dice::hfe::settings->stringGet("GSLoadLevel", "") : std::string();
            if (level != s_level)                                       // a level brings its own
                s_known.clear(), s_level = level;
            const std::map<std::string, std::string>::const_iterator known = s_known.find(path);
            return known != s_known.end() ? known->second : s_known[path] = hudPicture(path);
        };
        help.text = [](const std::string& key, const std::string& otherwise) { return key.empty() ? otherwise : localized(key, otherwise); };
        return help;
    }
    modernmenu::SpawnScreen spawnScreen() override
    {
        if (!m_atlases.empty() && GetTickCount64() - m_atlasesAt > 4000)
            std::vector<std::pair<std::string, std::string>>().swap(m_atlases);
        radio::frame(levelCard(), help());          // what comes in while a page is open is told there, and is not left for later
        return spawning::screen(levelCard(), help());
    }
    bool squadPage() override { return squading::offered(); }
    void whereNow(std::vector<modernmenu::CardStand>& all) override { squading::whereNow(all); }
    bool beamAt(int zone, double& degrees) override { return commanding::beamAt(zone, degrees); }
    bool swingAt(int zone, double& degrees) override { return commanding::swingAt(zone, degrees); }
    bool pulseAt(int zone, double& way, double& rest) override { return commanding::pulseAt(zone, way, rest); }
    int contactChanges() override { return contacts::changes(); }
    void mapWalk(double& across, double& down) override { player::walk(across, down); }
    void pageTab(int page) override
    {
        squading::turnTo(page);
        arming::turnTo(page);
        commanding::turnTo(page);
    }
    bool arsenalPage() override { return arming::offered(); }
    modernmenu::ArsenalThing arsenalHas(int slot) override { return spawning::stands(slot); }
    modernmenu::ArsenalThing arsenalAs(int slot, const std::string& item) override { return spawning::asItComes(slot, item); }
    modernmenu::ArsenalSheet arsenalSheet(const modernmenu::ArsenalThing& thing) override { return arming::sheet(thing, help()); }
    modernmenu::ArsenalThing arsenalPressed(const modernmenu::ArsenalThing& thing, const std::string& fit) override { return spawning::pressed(thing, fit); }
    void arsenalTakes(const modernmenu::ArsenalThing& thing) override { spawning::equip(thing); }
    dice::hfe::arsenal::Scale arsenalScale() override { return arming::scale(); }
    modernmenu::ArsenalSpot arsenalSpot(const std::string& type) override { return arming::spot(type); }
    std::string arsenalBack(const std::string& chosen) override { return arming::behind(chosen); }
    void arsenalBehind(bool there) override { arming::frame(there); }
    modernmenu::SquadScreen squadScreen() override
    {
        radio::frame(levelCard(), help());
        return squading::screen(levelCard(), help());
    }
    std::vector<modernmenu::FeedLine> feed() override { return spawning::feed(help()); }
    modernmenu::FieldScreen fieldScreen() override
    {
        modernmenu::FieldScreen now = squading::field(help());
        if (now.down || (now.roams && serverInfo && serverInfo->m_block.allowFreeCam))
            now.key = player::keyOf("jump");
        now.killer = fighting::killer(help());
        if (const IModInfo::Mod* const mod = currentMod())
            careering::remember(help(), mod->name);
        return now;
    }
    modernmenu::FieldMoves fieldMoves() override { return fighting::moves(); }
    void mapWord(const std::string& word) override
    {
        if (word == m_mapWord)
            return;
        m_mapWord = word;
        std::wstring wide(word.size(), L'\0');
        wide.resize(static_cast<std::size_t>(word.empty() ? 0 : MultiByteToWideChar(CP_UTF8, 0, word.c_str(), static_cast<int>(word.size()), &wide[0], static_cast<int>(wide.size()))));
        command::setMapWord(wide);
    }
    modernmenu::FieldWheel fieldWheel() override { return ordering::wheel(levelCard(), help()); }
    modernmenu::FieldRadio fieldRadio() override
    {
        radio::frame(levelCard(), help());
        return radio::shown();
    }
    bool commandPage() override { return commanding::offered(); }
    std::vector<modernmenu::CommandAsset> assetsExplained() override { return commanding::explained(help()); }
    modernmenu::CommandScreen commandScreen() override
    {
        radio::frame(levelCard(), help());
        modernmenu::CommandScreen now = commanding::screen(m_loadingCard, help());
        now.log = radio::log();
        return now;
    }
    bool commandOrder(const std::vector<int>& squads, int deed, double x, double z) override { return commanding::order(squads, deed, x, z); }
    void commandUse(int asset, double x, double z, const std::vector<int>& notches, int squad, int heading, const std::vector<std::pair<double, double>>& way) override
    { commanding::use(asset, x, z, notches, squad, heading, way); }
    void commandPick(const std::string& vehicle) override { commanding::pick(vehicle); }
    void commandHolds(int asset) override { commanding::holds(asset); }
    bool cameraBroken() override { return commanding::cameraBroken(); }
    int commandSpots(double x, double z, double within, double& atX, double& atZ, bool tells) override { return commanding::spots(x, z, within, atX, atZ, tells); }
    void commandMark(const std::string& what, double x, double z) override { commanding::mark(what, x, z); }
    void commandSay(const std::string& what, const std::vector<int>& squads) override { commanding::say(what, squads); }
    std::string commandSign(const std::string& what) override { return commanding::signOf(what, help()); }
    void commandAnswer(const std::string& ask, bool yes) override { commanding::answer(ask, yes); }
    void commandAdvise(int number, bool yes) override { commanding::advise(number, yes); }
    void commandRepair(int post) override { commanding::repair(post); }
    void commandPost(bool takes) override { commanding::post(takes); }
    void commandVote() override { commanding::vote(); }
    std::string commandFilter(const std::string& chosen) override
    {
        static const int s_setting = graphics::settingNamed("camera.filter");
        if (!chosen.empty())
            graphics::choose(s_setting, chosen);
        return graphics::value(s_setting);
    }
    bool commandThen(const std::vector<int>& squads, bool holds, double x, double z) override { return commanding::then(squads, holds, x, z); }
    bool shiftHeld() override { return (GetKeyState(VK_SHIFT) & 0x8000) != 0; }
    bool scanLine(modernmenu::ScanShow& now) override { return commanding::scanLine(now); }
    void commandSky(bool on, double x, double z, double wide, double high) override { commanding::sky(on, x, z, wide, high); }
    bool commandShip(bool on) override { return commanding::ship(on); }
    bool commandPoint(double across, double down, double& x, double& z) override { return commanding::pointAt(across, down, x, z); }
    void fieldWords(const std::vector<std::string>& deeds, const std::vector<std::string>& means) override { radio::words(deeds, means); }
    void squadAskFor(const std::string& id, double x, double z) override
    {
        command::Order order;
        order.kind = command::OrderAsk;
        order.own = id;
        order.asset = -1;
        order.hasPlace = true;
        order.x = static_cast<float>(x);
        order.y = spawning::groundAt(static_cast<float>(x), static_cast<float>(z));
        order.z = static_cast<float>(z);
        radio::asked(id, Vec3{ order.x, order.y, order.z });
        command::send(order);
    }
    void squadSet(const std::string& id, const std::vector<int>& notches) override { commanding::wished(id, notches); }
    bool squadOrder(int deed, int means, double x, double z, const std::vector<int>& bots) override { return ordering::gives(x, z, deed, means, bots, m_loadingCard.get()); }
    void squadLead(int player) override { squading::lead(player); }
    void squadTake() override { squading::take(); }
    void squadStays() override { squading::stays(); }
    double timeLeft() override { return radio::timeLeft(); }
    void squadFree(int player) override { squading::frees(player); }
    void squadRemove(int player) override { squading::remove(player); }
    void squadInvite(int player) override { squading::invite(player); }
    void squadMute(int player, bool on) override { squading::mute(player, on); }
    void squadAnswer(bool yes) override { squading::answer(yes); }
    void spawnSide(int team) override { spawning::side(team); }
    void spawnClass(int place) override { spawning::kit(place); }
    void spawnItem(int slot, const std::string& item) override { spawning::item(slot, item); }
    void spawnAt(int group) override { spawning::at(group); }
    void spawnLook(int player) override { spawning::look(player); }
    bool spawnViews() override { return spawning::views(); }
    int  cameraVolume(int percent) override
    {
        static const int s_setting = graphics::settingNamed("sound.camera");
        if (percent >= 0)
            graphics::choose(s_setting, std::to_string(percent));
        return std::atoi(graphics::value(s_setting).c_str());
    }
    bool arsenalViews() override { return spawning::views(true); }
    void spawnView(const modernmenu::SpawnView& view) override { spawning::view(view); }
    void spawnSquad(int id) override { spawning::squad(id); }
    void squadNamed(const std::string& name) override { spawning::squadNamed(name); }
    void spawnFit(int slot, const std::string& name) override { spawning::fit(slot, name); }
    void spawnLock(bool locks) override { spawning::lock(locks); }
    void spawnCommand(bool takes) override { spawning::command(takes); }
    void spawnSay(int to, const std::string& text) override { spawning::say(to, ansi(text)); }
    void spawnAnswer(bool yes) override { spawning::answer(yes); }
    int talkKey(int key) override
    {
        wchar_t name[64];
        const UINT place = MapVirtualKeyW(static_cast<UINT>(key), MAPVK_VK_TO_VSC);
        if (!place || GetKeyNameTextW(static_cast<LONG>(place << 16), name, 64) <= 0)
            return -1;
        const std::string pressed = utf8(std::wstring(name));
        return pressed == player::keyOf("sayAll") ? modernmenu::SpawnLine::All : pressed == player::keyOf("sayTeam") ? modernmenu::SpawnLine::Side
             : pressed == player::keyOf("saySquad") ? modernmenu::SpawnLine::Squad : -1;
    }
    void spawnNow(bool wants) override { spawning::now(wants); }
    void spawnClose() override { spawning::close(); }
    void spawnDismiss() override { spawning::dismiss(); }
    void spawnEnd() override { spawning::end(); }
    void spawnRoam() override { spawning::roam(); }
    void spawnAlone(bool on) override { spawning::alone(on); }
    void spawnOpen() override { spawning::openNext(); }
    bool recordServed() override { return records::served(); }
    unsigned int recordLook(int player) override
    {
        records::look(player);
        return records::number();
    }
    modernmenu::RecordScreen record() override { return fighting::record(help()); }
    modernmenu::CareerScreen career() override
    {
        const IModInfo::Mod* const mod = currentMod();
        return playerOnline() || !mod ? modernmenu::CareerScreen() : careering::screen(help(), mod->name);
    }
    unsigned careerVersion() override { return playerOnline() ? 0 : careering::version(); }
    bool careerOpen(int place) override
    {
        const IModInfo::Mod* const mod = currentMod();
        return mod && !playerOnline() && careering::open(place, mod->name);
    }
    void forgetCareer() override { hfe::career::reset(); }

    void originalMenu() override { graphics::choose(graphics::settingNamed("page.menu"), "original"); }
    std::string weather() override
    {
        static const bool s_tests = std::getenv("BF2_MENU_TESTS") != 0;
        if (!s_tests || !game || !weather::decides())
            return std::string();
        const int kind = weather::ordered();
        return kind < 0 ? "menu.weatherOwn" : kind < weather::KindCount ? "rule.weather" + std::to_string(matchrules::FirstWeather + kind)
                                                                       : weather::kinds().nameOf(kind);     // one of the mod's
    }
    void nextWeather() override
    {
        const int kind = weather::ordered() + 1;
        if (!weather::decides())
            return;
        if (kind < weather::kinds().size())
            weather::call(weather::kinds().nameOf(kind), 0.0f);
        else
            weather::stop(0.0f);
    }

    // ---- a game on this computer ----

    std::vector<modernmenu::MapChoice> maps() override
    {
        std::vector<modernmenu::MapChoice> rows;
        const IModInfo::Mod* const mod = currentMod();
        if (!mod)
            return rows;
        for (const IModInfo::Map& map : mod->maps)
        {
            if (!isThere(map.path))
            {
                dice::hfe::modlog::wrong("Maps: %s has neither a server.zip nor an Init.con: left out", map.path.c_str());
                continue;
            }
            const mapinfo::Description own = descriptionOf(map.path, pageLanguage());
            modernmenu::MapChoice row;
            row.path = map.path;
            row.name = !own.name.empty() ? own.name : utf8(map.name.empty() ? map.path : map.name);
            row.description = !own.text.empty() ? own.text : localized(map.briefingLocId, utf8(map.briefing));
            row.picture = pictureOf(map.path);
            modernmenu::MapChoice coop = row;
            coop.mode = modernmenu::kCoop;
            std::vector<modernmenu::MapChoice> others;
            for (const IModInfo::GameMode& one : map.gameModes)
            {
                row.mode = lower(one.name);
                row.sizes.clear();
                if (modernmenu::ofSolo(row.mode))               // below
                    continue;
                for (const IModInfo::MapType& type : one.mapTypes)
                {
                    if (mapinfo::hidden(own, row.mode, type.players))
                        continue;
                    if (!hasLayout(map.path, one.name, type.players))
                    {
                        dice::hfe::modlog::wrong("Maps: %s says %s for %d players, which is not in its server.zip: left out", map.path.c_str(), one.name.c_str(), type.players);
                        continue;
                    }
                    if (row.mode != modernmenu::kCoop)
                        row.sizes.push_back(type.players);
                    if (row.mode != modernmenu::kCoop && (!type.ai || row.mode != "gpm_cq"))
                        continue;
                    if (botsPlay(map.path, row.mode, type.players))
                        coop.sizes.push_back(type.players);
                    else
                        dice::hfe::modlog::wrong("Maps: %s says that bots play %s for %d players, but has no strategic areas there: no bots", map.path.c_str(), one.name.c_str(), type.players);
                }
                if (!row.sizes.empty())
                    others.push_back(row);
            }
            others.insert(others.begin(), coop);
            const std::size_t people = others.size();
            for (const mapinfo::Layout& one : layoutsIn(map.path))      // whether or not the .desc says so: those of the game do not
            {
                if (!modernmenu::ofSolo(one.mode) || mapinfo::hidden(own, one.mode, one.size))
                    continue;
                if (!one.bots)
                {
                    std::fprintf(stderr, "Maps: %s has %s for %d players, but no strategic areas there: left out of Solo\n", map.path.c_str(), one.mode.c_str(),
                                 one.size);
                    continue;
                }
                std::size_t at = people;
                while (at < others.size() && others[at].mode != one.mode)
                    ++at;
                if (at == others.size())
                {
                    others.push_back(coop);
                    others[at].mode = one.mode;
                    others[at].sizes.clear();
                }
                others[at].sizes.push_back(one.size);
            }
            if (others.size() == people)                                // it has none: its bots know the layouts of co-operative
                others.push_back(coop);
            for (std::size_t i = people; i < others.size(); ++i)
                others[i].solo = true;
            for (modernmenu::MapChoice& one : others)
            {
                std::sort(one.sizes.begin(), one.sizes.end());
                one.sizes.erase(std::unique(one.sizes.begin(), one.sizes.end()), one.sizes.end());
                if (!one.sizes.empty())
                    rows.push_back(one);
            }
        }
        std::stable_sort(rows.begin(), rows.end(), [](const modernmenu::MapChoice& a, const modernmenu::MapChoice& b) {
            return lower(a.name) < lower(b.name);
        });
        return rows;
    }

    std::shared_ptr<const modernmenu::MapCard> card(const modernmenu::GameSetup& setup) override
    {
        if (setup.map.empty())
            return std::shared_ptr<const modernmenu::MapCard>();
        return cardOf(setup.map, layerOf(setup.map, setup.mode, setup.size), setup.size, setup.open ? setup.mode : std::string(kSolo));
    }
    // Six of them a call: the files of a large mod take a tenth of a second and more together.
    const std::vector<modernmenu::CardRide>& ridesOfMod(bool& done) override
    {
        const IModInfo::Mod* const mod = currentMod();
        const std::string of = (mod ? mod->path : std::string()) + "/" + pageLanguage();
        if (of != m_ridesOf)
        {
            m_ridesOf = of;
            m_rides.clear();
            m_rideNames.clear();
            tweakOf(std::string(), &m_rideNames);
        }
        modernmenu::CardFiles files;
        files.tweak = [](const std::string& vehicle) { return tweakOf(vehicle); };
        files.picture = [](const std::string& path) { return hudPicture(path); };
        files.text = [](const std::string& text, const std::string& otherwise) { return localized(text, otherwise); };
        for (int i = 0; i < 6 && !m_rideNames.empty(); ++i)
        {
            const modernmenu::CardRide ride = modernmenu::rideOf(m_rideNames.back(), files);
            m_rideNames.pop_back();
            if (!ride.kind.empty())
                m_rides.insert(std::upper_bound(m_rides.begin(), m_rides.end(), ride, [](const modernmenu::CardRide& a, const modernmenu::CardRide& b) {
                    return a.kind != b.kind ? a.kind < b.kind : a.name != b.name ? a.name < b.name : a.vehicle < b.vehicle; }), ride);
        }
        done = m_rideNames.empty();
        return m_rides;
    }

    // The five of the game, and what the mod has made beside them. A level can have others of its own; those are not switched off from here.
    std::vector<modernmenu::AssetOffer> assetsOfMod() override
    {
        const IModInfo::Mod* const mod = currentMod();
        const std::string of = mod ? mod->path + "|" + pages::contents().word("assets.folder") : std::string();
        if (of == m_assetsOf || !io::fileManager)
            return m_assets;
        m_assetsOf = of;
        m_assets.clear();
        const std::string folder = pages::contents().word("assets.folder");
        std::vector<std::string> names = filesIn(folder);
        std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
        command::AssetBook book;
        for (const std::string& name : names)
            if (name.size() > 4 && lower(name.substr(name.size() - 4)) == ".con")
            {
                book.read(gameFile(folder + name), name);
                book.read(gameFile(folder + name.substr(0, name.size() - 4) + ".tweak"), name.substr(0, name.size() - 4) + ".tweak");
            }
        book.finish();
        for (const command::AssetSheet& sheet : book.all())
            if (!sheet.removed)
                m_assets.push_back({ sheet.id, sheet.name.empty() ? "order." + sheet.id : sheet.name, std::string(), sheet.kind == command::KindVehicle ? std::string("vehicle") : sheet.needs });
        return m_assets;
    }

    int standard(const std::string& rule) override
    {
        return matchrules::serverStandard(rule == "downTime" ? matchrules::DownTime : rule == "startDelay" ? matchrules::StartDelay : matchrules::RuleCount);
    }
    void showOnCard(const std::string& setting, const std::string& how) override { graphics::choose(graphics::settingNamed(setting), how); }
    std::string cardShows(const std::string& setting) override { return graphics::value(graphics::settingNamed(setting)); }

    modernmenu::Matches matches() override
    {
        std::string text;
        modernmenu::Matches matches;
        if (graphics::profileText(kMatchesFile, text))
            matches = modernmenu::matchesOf(text);
        if (matches.last.map.empty())               // where it was before that file
            modernmenu::setupOf(graphics::value(graphics::settingNamed("last.match")), matches.last);
        return matches;
    }

    void keep(const modernmenu::Matches& matches) override { graphics::keepProfileText(kMatchesFile, modernmenu::textOf(matches)); }

    std::string create(const std::vector<modernmenu::GameSetup>& matches) override
    {
        if (!host() || !server() || !general())
            return "menu.notReady";
        if (matches.empty() || matches[0].map.empty())
            return "menu.chooseMap";
        if (running())
            return "menu.leaveFirst";
        m_planned = matches;
        m_begins = 1;
        m_loadingName.clear();
        return std::string();
    }
    bool begins()
    {
        // The game has something to tell, or nothing for long: the menu again.
        if (m_begins == 2 && (!host() || host()->getMessageId() || host()->getMessageCount() > 0 || GetTickCount64() - m_begunAt > 30000))
            begun();
        return m_begins != 0;
    }
    void begun() { m_begins = 0; }
    void beginNow()
    {
        if (m_begins != 1)
            return;
        m_begins = 2;
        m_begunAt = GetTickCount64();
        const std::vector<modernmenu::GameSetup> matches = m_planned;
        m_refusal = startMatch(matches[0], matches);
        if (m_refusal.empty())
            return;
        std::fprintf(stderr, "ModernMenu: %s, %s, %d players: %s\n", matches[0].map.c_str(), matches[0].mode.c_str(), matches[0].size,
                     m_refusal.c_str());
        begun();
    }

    // `setup` is the first of them.
    std::string startMatch(const modernmenu::GameSetup& setup, const std::vector<modernmenu::GameSetup>& matches)
    {
        ui::ISwiffHost* const h = host();
        IGameServerSettings* const s = server();
        if (!h || !s || !general())
            return "menu.notReady";
        if (setup.map.empty())
            return "menu.chooseMap";
        if (running())
            return "menu.leaveFirst";
        const std::string first = layerOf(setup.map, setup.mode, setup.size);
        const bool coop = first == modernmenu::kCoop;
        using namespace matchrules;
        const matchrules::Rules& rules = setup.rules;
        const int bots = setup.botCount < 0 ? setup.size : setup.botCount;      // the level's scripts say it after that
        h->setGameMode(first);
        general()->setUseBots(setup.bots);
        general()->setMaxBots(bots);
        // One who joins takes the place of a bot: the number is that of all players then.
        general()->setMaxBotsIncludeHumans(setup.bots && (setup.open || (!coop && setup.botCount < 0)));
        if (rules[LevelOne] >= 0)
            general()->setBotSkill(rules[LevelOne] / 4.0f);
        s->setInternet(false);
        s->setPassword(std::string());
        int places = 1;                             // enough for the largest map of the list
        for (const modernmenu::GameSetup& one : matches)
            places = (std::max)(places, one.bots ? (std::min)(64, (std::max)(one.size, one.botCount + 1)) : one.size);
        s->setMaxPlayers(places);
        s->setRoundsPerMap(rules[Rounds] ? rules[Rounds] : 99);
        s->setTimeLimit(setup.minutes * 60);
        s->setTicketRatio(setup.tickets);
        s->setSpawnTime(static_cast<float>(rules[SpawnTime]));
        s->setScoreLimit(0);
        s->setSoldierFF(rules[HurtSoldiers] ? 100 : 0);
        s->setVehicleFF(rules[HurtVehicles] ? 100 : 0);
        s->setSoldierSplashFF(rules[BlastSoldiers] ? 100 : 0);
        s->setVehicleSplashFF(rules[BlastVehicles] ? 100 : 0);
        s->setFriendlyFireWithMines(rules[Mines] != 0);
        s->setNoVehicles(rules[Vehicles] == OnFoot);
        if (coop)
            s->setCoopBotCount(bots);
        s->apply();

        h->clearServerEntries();
        std::vector<matchrules::Planned> maps;
        for (const modernmenu::GameSetup& one : matches)
        {
            const std::string layer = layerOf(one.map, one.mode, one.size);
            h->addServerEntry(one.map, layer, one.size);
            const std::shared_ptr<const modernmenu::MapCard> known = card(one);
            maps.push_back({ one.map, layer, one.size, one.rules, one.botCount, one.minutes, one.tickets, one.bots,
                             command::drops::alike(command::drops::matchOf(one.drops).map, one.map) ? one.drops : std::string(), one.without,
                             known ? known->defaults : matchrules::Defaults() });
        }
        matchrules::setOwnLines([](const std::string& rule) { return pages::contents().word("match." + rule + ".line"); });
        // dice.bf2.Multiplay.createServer
        std::string address;
        int queryPort = 0, port = 0;
        if (!h->getServerSettingsInfo(address, &queryPort, &port))
            return "menu.notReady";
        h->setSelectedServer("127.0.0.1", queryPort, port);
        h->setFlagEC4(false);                       // a resize leaves it set, and hosting refuses then
        MapList::s_ownMatch = true;
        const bool started = h->hostServer();
        MapList::s_ownMatch = false;
        std::fprintf(stderr, "ModernMenu: %s, %s, %d players, %d map(s): %s\n", setup.map.c_str(), setup.mode.c_str(), setup.size,
                     static_cast<int>(matches.size()), started ? "started" : "refused");
        if (!started)
            return "menu.notStarted";
        matchrules::choose(rules, setup.bots, setup.botCount, setup.open);      // hosting has just forgotten those of the match before
        matchrules::plan(maps);
        m_started = matches;
        return std::string();
    }

    // ---- servers ----

    void browse(const std::string& source) override
    {
        if (ui::IServerBrowser* const list = browser())
            list->stopUpdate();
        m_source = source;
        m_asked.clear();
        ui::IServerBrowser* const list = browser();
        if (!list)
            return;
        list->reset();
        if (saved())
            for (const GeneralServerEntry& entry : savedServers())
                m_asked.push_back(std::make_pair(entry.address, entry.queryPort));
        else
            list->startUpdate(true);                // SwiffHost::update carries it on
    }

    bool browsing() override
    {
        ui::IServerBrowser* const list = browser();
        return list && (!m_asked.empty() || list->isBrowsing());
    }

    bool servers(std::vector<modernmenu::ServerRow>& rows, long long& revision) override
    {
        ui::IServerBrowser* const list = browser();
        if (!list)
            return false;
        if (!m_asked.empty())                       // one per call: the question waits for that server's answer
        {
            list->queryAddress(m_asked.back().first, m_asked.back().second, false);
            list->update();
            m_asked.pop_back();
        }
        ui::ServerBrowserRecordList* const records = list->getRecords();
        if (!records)
            return false;
        const long long now = ((static_cast<long long>(records->revision) * 1000 + m_changes) * 1000
                               + static_cast<long long>(m_asked.size())) * 16 + static_cast<long long>(m_source.size() % 16);
        if (now == revision)
            return false;
        revision = now;
        rows.clear();
        if (saved())
            for (const GeneralServerEntry& entry : savedServers())      // also one that does not answer
            {
                modernmenu::ServerRow row;
                row.name = utf8(entry.name);
                row.address = entry.address;
                row.queryPort = entry.queryPort;
                for (const ui::ServerBrowserRecord& record : records->records)
                    if (record.entry.address == entry.address && record.entry.queryPort == entry.queryPort
                        && record.entry.maxPlayers > 0)
                        fill(record.entry, row);
                rows.push_back(row);
            }
        else
            for (const ui::ServerBrowserRecord& record : records->records)
            {
                modernmenu::ServerRow row;
                fill(record.entry, row);
                rows.push_back(row);
            }
        for (modernmenu::ServerRow& row : rows)
            row.favourite = general() && general()->isFavouriteServer(row.address, row.queryPort);
        std::stable_sort(rows.begin(), rows.end(), [](const modernmenu::ServerRow& a, const modernmenu::ServerRow& b) {
            return a.players != b.players ? a.players > b.players : a.ping < b.ping;
        });
        return true;
    }

    std::string join(const std::string& address, int hostPort, int queryPort, const std::string& password) override
    {
        ui::ISwiffHost* const h = host();
        if (!h || address.empty())
            return "menu.badAddress";
        if (running())
            return "menu.leaveFirst";
        if (ui::IServerBrowser* const list = browser())
            list->stopUpdate();
        m_planned.clear();
        h->setJoinPassword(ansi(password));
        h->setFlagEC4(false);
        return h->joinServer(address, hostPort, queryPort) ? "" : "menu.notStarted";
    }

    void setFavourite(const modernmenu::ServerRow& row, bool favourite) override
    {
        if (!general())
            return;
        if (favourite)
            general()->addFavouriteServer(row.address, row.queryPort, ansi(row.name));
        else
            general()->removeFavouriteServer(row.address, row.queryPort);
        ++m_changes;
        if (graphics::profileChosen())
            profileManager()->saveCurrentProfile();
    }

    // ---- the cards as pictures ----

    bool sheetWanted()
    {
        const std::string wanted = mappictures::cardsFolder();
        const IModInfo::Mod* const mod = currentMod();
        if (wanted.empty() || !mod)
            return false;
        if (!m_sheets.empty())
            return true;
        m_sheetFolder = wanted;
        if (wanted == "1")
        {
            char documents[MAX_PATH] = "";
            SHGetFolderPathA(0, CSIDL_PERSONAL, 0, 0, documents);
            m_sheetFolder = std::string(documents) + "/Battlefield 2/Infomaps/" + mod->path.substr(mod->path.find_last_of("/\\") + 1);
        }
        std::replace(m_sheetFolder.begin(), m_sheetFolder.end(), '\\', '/');
        for (std::size_t at = m_sheetFolder.find('/'); at != std::string::npos; at = m_sheetFolder.find('/', at + 1))
            CreateDirectoryA(m_sheetFolder.substr(0, at).c_str(), 0);
        CreateDirectoryA(m_sheetFolder.c_str(), 0);
        writeDescriptions(*mod, m_sheetFolder, pageLanguage());
        std::set<std::string> known;
        for (const IModInfo::Map& map : mod->maps)
            if (known.insert(lower(map.path)).second)
                for (const mapinfo::Layout& layout : layoutsIn(map.path))
                {
                    modernmenu::GameSetup one;
                    one.map = map.path;
                    one.mode = layout.mode;
                    one.size = layout.size;
                    one.bots = false;               // the layout itself, and not that of the bots
                    m_sheets.push_back(one);
                }
        m_sheetAt = m_sheetFrames = m_sheetsKept = 0;
        if (m_sheets.empty())
            mappictures::askForCards(std::string());
        return !m_sheets.empty();
    }

    bool sheet(modernmenu::GameSetup& setup) override
    {
        if (!sheetWanted())
            return false;
        setup = m_sheets[m_sheetAt];
        return true;
    }

    void sheetWasDrawn(bool (*save)(const char* file, int widest), int width)
    {
        if (m_sheets.empty() || ++m_sheetFrames < 4)        // the pictures of the page are there from the second one on
            return;
        const modernmenu::GameSetup& one = m_sheets[m_sheetAt];
        const std::string file = m_sheetFolder + "/" + one.map + "_" + one.mode + "_" + std::to_string(one.size) + ".jpg";
        const bool kept = save && save(file.c_str(), width);
        m_sheetsKept += kept ? 1 : 0;
        m_sheetFrames = 0;
        if (kept && ++m_sheetAt < static_cast<int>(m_sheets.size()))
            return;
        std::fprintf(stderr, "Maps: %d of %d cards written to %s\n", m_sheetsKept, static_cast<int>(m_sheets.size()), m_sheetFolder.c_str());
        mappictures::askForCards(std::string());
        m_sheets.clear();
    }

    // ---- between two maps ----

    modernmenu::Loading loading() override
    {
        modernmenu::Loading now = loadingNow();
        now.progress = glided(now.progress);
        return now;
    }

    // The bar glides to the place that the load has reached: neither a long step nor the last one makes it jump.
    double glided(double place)
    {
        const double now = g_system ? g_system->getWallClockTime() : 0.0;
        const double passed = (std::min)(2.0 / 60.0, (std::max)(0.0, now - m_glidedAt));
        m_glidedAt = now;
        if (place < m_glided - 0.05)                // another load
            m_glided = place;
        else if (place > m_glided)
            m_glided = (std::min)(place, m_glided + (std::max)((place - m_glided) * (1.0 - std::exp(-passed / 0.2)), 0.1 * passed));
        return m_glided;
    }

    // What the pages tell of a level. Its archives are searched once for each layout; `called`: the mode that the card has for it.
    void levelIs(const std::string& current, const std::string& mode, int size, const std::string& called)
    {
        const std::string layout = plain(current) + "/" + mode + "/" + std::to_string(size);
        if (m_loadingName == layout)
            return;
        m_loadingName = layout;
        m_loadingPictures.clear();
        m_loadingPath.clear();
        m_loadingCard.reset();
        m_loadingGoal.clear();
        m_makes = false;
        m_loadingMode = mode;
        m_loadingCalled = called;
        m_loadingLayout = mode + "_" + std::to_string(size);
        m_loadingMap = modernmenu::MapChoice();
        m_loadingMap.name = utf8(current);
        const std::string wanted = plain(current);
        if (const IModInfo::Mod* const mod = currentMod())
            for (const IModInfo::Map& map : mod->maps)
                if (plain(map.path) == wanted || plain(map.name) == wanted)
                {
                    m_loadingMap.name = utf8(map.name.empty() ? map.path : map.name);
                    m_loadingMap.description = localized(map.briefingLocId, utf8(map.briefing));
                    const std::string played = mode.compare(0, 2, "sp") == 0 ? std::string("gpm_cq") : mode;
                    m_loadingPath = map.path;
                    m_makes = mappictures::needed(map.path, mod->path + "/Levels/" + map.path);
                    m_loadingPictures = picturesOf(map.path, m_loadingLayout);
                    if (m_loadingPictures.size() > 1)       // another one first each time
                        std::rotate(m_loadingPictures.begin(), m_loadingPictures.begin() + GetTickCount() / 16 % m_loadingPictures.size(), m_loadingPictures.end());
                    m_loadingCard = cardOf(map.path, mode, size, called);
                    const mapinfo::Description own = descriptionOf(map.path, pageLanguage());
                    if (!own.name.empty())
                        m_loadingMap.name = own.name;
                    if (!own.text.empty())
                        m_loadingMap.description = own.text;
                    for (const IModInfo::GameMode& one : map.gameModes)
                        for (const IModInfo::MapType& type : one.mapTypes)
                            if (lower(one.name) == played && (type.players == size || m_loadingGoal.empty()))
                                m_loadingGoal = localized(type.locId, utf8(type.description));
                    if (own.goals.count(played))
                        m_loadingGoal = own.goals.find(played)->second;
                    break;
                }
    }

    // docs/kits.md. The page of a load has made it. Where the mod keeps that page of its own, the first one in the match that wants it does.
    const std::shared_ptr<const modernmenu::MapCard>& levelCard()
    {
        const std::string level = levelNow();
        if (!level.empty() && hfe::settings && (!replacesMenu() || plain(m_loadingPath) != plain(level)))
        {
            const std::string mode = lower(hfe::settings->stringGet("GSGameMode", "gpm_cq"));
            const bool ownBots = game->queryInterface(IID_IGameServer) && general() && general()->getUseBots();
            levelIs(level, mode, hfe::settings->intGet("GSMaxNrOfPlayers", 64),
                    matchrules::closed() ? std::string(kSolo) : ownBots && mode == "gpm_cq" ? std::string(modernmenu::kCoop) : mode);
        }
        return m_loadingCard;
    }

    modernmenu::Loading loadingNow()
    {
        if (m_waits)                                // the match has begun, and its menu is gone
        {
            const bool taking = mappictures::taking();
            m_heldLoading.ready = !taking;
            m_heldLoading.picture = taking ? (std::min)(mappictures::done() + 1, mappictures::total()) : 0;
            m_heldLoading.pictureOf = taking ? mappictures::total() : 0;
            m_heldLoading.minimapPart = taking ? mappictures::minimapPart() : -1.0f;
            m_heldLoading.progress = taking ? (std::max)(m_heldLoading.progress, loadShare() + (1.0 - loadShare()) * mappictures::allParts()) : 1.0;
            m_heldLoading.secondsLeft = taking ? mappictures::secondsLeft() : -1.0;
            if (!taking && !m_shows)                // what was just made is on the page at once
            {
                m_shows = true;
                m_heldLoading.pictures = m_loadingPictures = picturesOf(m_loadingPath, m_loadingLayout);
                if (const std::shared_ptr<const modernmenu::MapCard> card = cardOf(m_loadingPath, m_loadingMode, m_heldLoading.size, m_loadingCalled))
                    m_heldLoading.card = m_loadingCard = card;
            }
            return m_heldLoading;
        }
        modernmenu::Loading now;
        ui::ISwiffHost* const h = host();
        if (!h)
            return now;
        const bool ahead = m_begins || m_between;   // nothing is loaded yet
        if (!ahead)
        {
            now.progress = loadtimeline::shown();
            now.secondsLeft = loadtimeline::secondsLeft();
            now.phase = loadtimeline::phase();
            now.item = loadtimeline::item(now.count, now.usual);
            now.firstTime = loadtimeline::firstTime();
            now.work = loadtimeline::work(now.workPart);
            now.ready = !h->getFlag7B8() && !h->getFlagEA8();       // what getIsLoading reads
        }
        if (m_loadingOld && (h->getFlag7B8() || !m_planned.empty()))    // the next one; the last picture of this one needs nothing new
        {
            m_loadingOld = false;
            m_loadingName.clear();
        }
        // Until the load tells its level, that is the match which was asked for.
        std::string current = ahead ? std::string() : h->getCurrentMapName(), mode = lower(h->getCurrentMapGameMode());
        now.size = h->getCurrentMapSize();
        const bool told = !current.empty() && current[0] != '$';
        if (told)
            m_planned.clear();
        else if (m_planned.empty())
            return now;
        else
        {
            const modernmenu::GameSetup& first = m_planned[0];
            current = first.map;
            mode = lower(layerOf(first.map, first.mode, first.size));
            now.size = first.size;
            now.ready = false;
        }
        // With bots on this computer it is co-operative, whichever layout they play.
        const bool ownBots = told ? game && game->queryInterface(IID_IGameServer) && general() && general()->getUseBots() : m_planned[0].bots;
        const bool alone = told ? matchrules::closed() : !m_planned[0].open;
        const std::string called = alone ? std::string(kSolo) : ownBots && mode == "gpm_cq" ? std::string(modernmenu::kCoop) : mode;
        now.mode = modeText(called);
        if (const std::string* const welcome = h->getServerNameString())
            now.welcome = utf8(*welcome);
        levelIs(current, mode, now.size, called);
        now.map = m_loadingMap.name;
        now.description = m_loadingMap.description;
        now.level = m_loadingPath;
        if (mappictures::wanted())
            now.pictures = m_loadingPictures;
        now.card = m_loadingCard;
        now.ticketRatio = !told ? m_planned[0].tickets : h->getServerInfoTicketRatio() > 0 ? h->getServerInfoTicketRatio() : 100;
        now.goal = m_loadingGoal;
        if (!told || (game && game->queryInterface(IID_IGameServer) && server() && general()))
        {
            now.own = true;
            if (m_makes)                            // the bar goes on with them, and never back
            {
                now.progress *= loadShare();
                now.secondsLeft += now.secondsLeft >= 0.0 ? pages::contents().number("loading.pictureSeconds") : 0.0;
            }
            const std::vector<modernmenu::GameSetup>& maps = told ? m_started : m_planned;
            if ((!told || matchrules::chosen()) && !maps.empty())
            {
                const int place = told ? matchrules::planned() : 0, places = static_cast<int>(maps.size());
                now.setup = maps[place > 0 && place < places ? place : 0];
                if (places > 1)
                {
                    now.place = (std::max)(0, place) + 1;
                    now.places = places;
                    now.next = nameOfMap(maps[now.place % places].map);
                }
            }
            else
            {
                now.setup.bots = general()->getUseBots() || mode == "gpm_coop";
                now.setup.botCount = general()->getMaxBots();
                now.setup.minutes = server()->getTimeLimit() / 60;
                now.setup.tickets = server()->getTicketRatio();
                now.setup.rules.choose(matchrules::HurtSoldiers, server()->getSoldierFF() != 0);
            }
        }
        for (int t = 0; t < 2; ++t)
            now.team[t] = m_loadingCard && !m_loadingCard->team[t].empty() ? m_loadingCard->team[t]
                        : game && told ? std::string(h->getTeamName(t)) : std::string();
        return now;
    }

    std::string keyOf(const std::string& action) override { return player::keyOf(action); }
    std::string commandKey(const std::string& deed) override
    {
        const std::string own = graphics::value(graphics::settingNamed("command.key." + deed));          // "land" and "ship" have none
        return own.empty() ? commanding::keyMeant(deed) : own;
    }
    bool entersAlone() override { return graphics::value(graphics::settingNamed("page.autoEnter")) == "1"; }
    void loaded() override
    {
        if (graphics::value(graphics::settingNamed("page.quietEnd")) == "1" || !g_bfSound)
            return;
        if (m_musicBefore < 0.0f)
            m_musicBefore = g_bfSound->getVolumeForGroup(1);
        g_bfSound->setVolumeForGroup(1, m_musicBefore * 0.35f);
        play("mapReady", "message");
    }
    void countDown() override
    {
        if (graphics::value(graphics::settingNamed("page.quietEnd")) != "1")
            play("mapReadyCount", "");
    }
    bool makesPictures() override
    {
        const IModInfo::Mod* const mod = currentMod();
        if (m_waits || !m_makes || !mod)
            return false;
        m_heldLoading = loadingNow();
        m_heldLoading.item.clear();
        if (!m_heldLoading.own || !mappictures::begin(m_loadingPath, mod->path + "/Levels/" + m_loadingPath))
            return m_makes = false;
        m_waits = true;
        m_shows = false;
        silence(true);
        toPlay();                               // the level is drawn only in a running game
        return true;
    }
    void enter() override
    {
        if (m_waits && mappictures::taking())
            return;
        musicAsBefore();
        play("mapEnter", "accept");
        if (!m_waits)
            toPlay();
        stopWaiting();
    }
    void toPlay()
    {
        m_loadingOld = true;                    // the files of the level may be others the next time
        push(15);                               // what dice.bf2.Logic.readyToPlay queues
    }
    bool waits() const { return m_waits; }
    void stopWaiting()
    {
        m_waits = false;
        silence(false);
    }
    // The game that runs below the page is not heard: its effects are group 0 and its voices 2, those of the menu 3.
    void silence(bool on)
    {
        if (!g_bfSound || on == m_silent)
            return;
        m_silent = on;
        for (int i = 0; i < 2; ++i)
        {
            if (on)
                m_loud[i] = g_bfSound->getVolumeForGroup(2 * i);
            g_bfSound->setVolumeForGroup(2 * i, on ? 0.0f : m_loud[i]);
        }
    }

    modernmenu::Round round() override
    {
        modernmenu::Round round;
        const SwiffEndOfRoundInfo* const info = host() ? host()->getEndOfRoundInfo() : 0;
        if (!info)
            return round;
        round.map = m_loadingCard && !m_loadingCard->title.empty() ? m_loadingCard->title : utf8(info->mapName);
        round.level = m_loadingPath;
        round.winner = info->winner;
        for (int t = 0; t < 2; ++t)
        {
            round.team[t] = localized(info->teams[t].name, utf8(info->teams[t].name));
            round.side[t] = m_loadingCard ? m_loadingCard->team[t] : std::string();
            for (const SwiffEndOfRoundPlayer& one : info->teams[t].players)
            {
                modernmenu::RoundPlayer row;
                row.name = utf8(one.name);
                row.score = one.score;
                row.teamScore = one.teamScore;
                row.kills = one.kills;
                row.deaths = one.deaths;
                row.commander = one.isCommander;
                row.local = one.isLocalPlayer;
                round.players[t].push_back(row);
            }
        }
        const int kEndOfRound = 2;                              // IGameLogic::getGameStatus
        round.over = gameLogic && gameLogic->getGameStatus() == kEndOfRound;
        round.seconds = round.over ? static_cast<int>(std::ceil(gameLogic->getTimeToNextStateChange())) : 0;
        return round;
    }
    // As the film of the original screen says it: dice.bf2.Logic.readyToPlay, and its box.
    void roundReady() override
    {
        if (host() && !(game && game->isPlayingDemo()))
            push(15);
    }
    bool roundAuto() override { return general() && general()->getAutoReady(); }
    void setRoundAuto(bool on) override
    {
        if (!general())
            return;
        general()->setAutoReady(on);
        if (profileManager())
            profileManager()->saveCurrentProfile();
    }

    // ---- the rest ----

    bool message(std::string& text) override
    {
        musicAsBefore();                            // a match that ended before the player entered it
        stopWaiting();
        if (!m_refusal.empty())
        {
            text = "@" + m_refusal;
            m_refusal.clear();
            return true;
        }
        ui::ISwiffHost* const h = host();
        if (!h)
            return false;
        const int id = h->getMessageId();
        if (id)
        {
            h->setMessageId(0);                     // told once, as dice.bf2.Logic.getActivateReason does
            if (id != 20)                           // back to the menu on purpose
            {
                text = localized(reasonKey(id), std::string());
                if (text.empty())
                    text = "@menu.disconnected";
                return true;
            }
        }
        SwiffHostMessage message;
        if (h->getMessageCount() <= 0 || !h->popLastMessage(message, true) || message.text.empty())
            return false;
        text = localized("LOCERROR_" + message.text, utf8(message.text));
        return true;
    }

    std::string gameText(const std::string& key, const std::string& otherwise) override { return localized(key, otherwise); }
    // addHudNode: a group that the mod has made with hudBuilder. 600 units of the HUD are 1080 lines of a page.
    static meme::Node* groupOf(const std::string& node)
    {
        menu::Ref2System* const system = hudManager ? hudManager->getSystem() : 0;
        return system ? dynamic_cast<meme::Node*>(system->findNamedObject(node.c_str())) : 0;
    }
    bool hudGroup(const std::string& node, double& width, double& height) override
    {
        meme::Node* const group = groupOf(node);
        meme::Rect area;
        if (!group || !hudManager->getSystem()->groupArea(group, area))
            return false;
        width = 1.8 * area.width;
        height = 1.8 * area.height;
        return true;
    }
    void drawHudGroup(const std::string& node, const float* area) override
    {
        if (meme::Node* const group = groupOf(node))
            hudManager->getSystem()->paintGroup(group, area);
    }
    void pointAtHudGroup(const std::string& node, const float* area, float x, float y, int button) override
    {
        if (meme::Node* const group = groupOf(node))
            hudManager->getSystem()->pointAtGroup(group, area, x, y, button);
    }
    void pageAct(const std::string& button) override
    {
        const std::string line = pages::book().commandOf(button);
        std::string out;
        if (!line.empty() && io::mainConsole)
            io::mainConsole->executeLine(line + "\n", out, false, false, false, false, false);
    }

    std::string title() override
    {
        const IModInfo::Mod* const mod = currentMod();
        if (!mod)
            return std::string();
        // The two original mods name a text of the game, as "MODDESC_BF2_TITLE"; the others write their title.
        const bool key = mod->title.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == std::string::npos;
        return localized(mod->title, utf8(mod->title.empty() || (key && mod->title.find('_') != std::string::npos) ? mod->name : mod->title));
    }

    modernmenu::ShaderWork shaderWork() override { return shaders::work(); }

    std::string version() override
    {
        std::string text;
        if (host())
            host()->getVersionString(text);
        return text;
    }

    // Played at once: what a menu is asked for (ISwiffHost::playSound) is answered while there is one, so in a match the pages were silent.
    void sound(const std::string& name) override { heard::play(name, dice::hfe::pages::contents().number("sounds.volume")); }

    bool hasFile(const std::string& path) override { return io::fileManager && io::fileManager->fileExists(path); }

    std::vector<std::string> filesIn(const std::string& folder) override
    {
        std::vector<std::string> names;
        std::list<io::FileInfo> files;
        if (io::fileManager)
            io::fileManager->findFiles(folder, true, files);
        for (const io::FileInfo& file : files)
            if (!file.isDirectory)
                names.push_back(file.name);
        return names;
    }

    bool readFile(const std::string& path, std::string& data) override
    {
        if (path.compare(0, 8, "@client/") == 0)    // of a level whose archive is not mounted yet
        {
            const std::size_t slash = path.find('/', 8);
            const std::string level = path.substr(8, slash - 8), inside = slash == std::string::npos ? std::string() : path.substr(slash + 1);
            if (inside == "Hud/Minimap/ingameMap.dds")      // the one of its Info folder goes first (Menu/MinimapTexture.h)
                data = gameFile("Levels/" + level + "/Info/ingameMap.dds");
            if (data.empty() && !inside.empty())
                data = io::zippeek::read(levelFolder(level) + "/client.zip", inside);
            return !data.empty();
        }
        if (path.compare(0, 6, "@made/") == 0)      // "@made/<level>/<when>/<name>"
        {
            const std::size_t level = path.find('/', 6), name = level == std::string::npos ? level : path.find('/', level + 1);
            const std::string made = name == std::string::npos ? std::string() : madeFile(path.substr(6, level - 6), path.substr(name + 1));
            std::FILE* const from = made.empty() ? 0 : std::fopen(made.c_str(), "rb");
            if (!from)
                return false;
            std::fseek(from, 0, SEEK_END);
            const long size = std::ftell(from);
            std::fseek(from, 0, SEEK_SET);
            data.resize(size > 0 ? static_cast<std::size_t>(size) : 0);
            const bool all = size > 0 && std::fread(&data[0], 1, data.size(), from) == data.size();
            std::fclose(from);
            return all;
        }
        if (path.compare(0, 7, "@paint/") == 0)
            return painting::read(path.substr(7), data);
        if (path.compare(0, 7, "@atlas/") == 0)     // cut out of a large picture, which is wanted for a few of them in a row
        {
            const modernmenu::AtlasPart* const part = atlasPart(path.substr(7, path.rfind('.') - 7));
            if (!part)
                return false;
            std::vector<std::pair<std::string, std::string>>::iterator sheet = std::find_if(m_atlases.begin(), m_atlases.end(),
                [part](const std::pair<std::string, std::string>& one) { return one.first == part->file; });
            if (sheet == m_atlases.end())
            {
                if (m_atlases.size() > 3)
                    m_atlases.erase(m_atlases.begin());
                m_atlases.push_back(std::make_pair(part->file, gameFile(part->file)));
                sheet = m_atlases.end() - 1;
            }
            m_atlasesAt = GetTickCount64();
            data = modernmenu::cutOut(sheet->second, *part);
            return !data.empty();
        }
        for (const std::string& kind : { std::string("@hatching/"), std::string("@outside/") })         // MapCard::hatching, with stripes and without
            if (path.compare(0, kind.size(), kind) == 0)
            {
                mapinfo::Plan plan = m_cardPlan;
                const int pixels = mapinfo::squareOf(path, kind + m_cardKey, plan);
                data = mapinfo::hatchingOf(plan, m_cardLegs, pixels, kind == "@hatching/");
                return !data.empty();
            }
        std::string name = path;
        if (!io::fileManager->fileExists(name))
        {
            const IModInfo::Mod* const mod = currentMod();
            name = mod ? mod->path + "/" + path : path;
            if (!mod || !io::fileManager->fileExists(name))
                return false;
        }
        data = gameFile(name);
        return !data.empty();
    }

    // +joinServer, +hostServer and +playNow of the command line, once after the login: the script of the Flash menu does it.
    void commandLine()
    {
        ui::ISwiffHost* const h = host();
        const int page = h ? h->getPage() : 0;
        if (page == 0 || !graphics::profileChosen())
            return;
        h->setPage(0);
        if (running())
            return;
        h->setFlagEC4(false);
        if (page == 1)
            h->playNow();                           // tells itself when no server fits
        else if (page == 2 || page == 3)
        {
            if (h->getJoinPassword().empty())
                h->setJoinPassword(h->getPasswordSetting());
            h->joinServer(h->getJoinAddressSetting(), h->getPortSetting(), 0);
        }
        else if (page == 4 || page == 5)
        {
            std::string address;
            int queryPort = 0, port = 0;
            if (h->getServerSettingsInfo(address, &queryPort, &port))
            {
                h->setSelectedServer("127.0.0.1", queryPort, port);
                h->hostServer();
            }
        }
    }

    // Whether the pictures of the loading page have been read: a repaint inside the opening of a file must not open others.
    bool loadingSettled()
    {
        ui::ISwiffHost* const h = host();
        return h && !m_loadingOld && m_loadingName == plain(h->getCurrentMapName()) + "/" + lower(h->getCurrentMapGameMode()) + "/"
                                     + std::to_string(h->getCurrentMapSize());
    }

private:
    void musicAsBefore()
    {
        if (m_musicBefore >= 0.0f && g_bfSound)
            g_bfSound->setVolumeForGroup(1, m_musicBefore);
        m_musicBefore = -1.0f;
    }

    // A sound of Menu/MenuSounds.con, or the one that every mod has when this mod does not have ours.
    void play(const char* name, const char* otherwise)
    {
        const std::string sounds = gameFile("Menu/MenuSounds.con");
        const char* const known = sounds.find(std::string("addMenuSound ") + name + " ") != std::string::npos ? name : otherwise;
        if (*known && g_bfSound)
            g_bfSound->playSound(known);
    }

    // The requests of a menu are answered while there is one (BF2Engine::renderMenu): the main menu is opened for them.
    static void fromPause()
    {
        if (menuLogic)
            return;
        closePause();
        eventManager->postEvent(static_cast<EventCategory>(10), 11, 0, 0.001f);
    }

    static std::vector<LocalProfile> localProfiles()
    {
        std::vector<LocalProfile> all;
        if (profileManager())
            profileManager()->getLocalProfiles(all, true);
        return all;
    }

    static std::string pageLanguage()
    {
        std::string language = graphics::value(graphics::settingNamed("page.language"));
        return lower(language == "game" ? hfe::settings->stringGet("GSLanguage", "English") : language);
    }

    // Made once, and again when the archive of the level or the language of the pages is another one. `mode` is the layout, `called`
    // the mode that the card has for it.
    std::shared_ptr<const modernmenu::MapCard> cardOf(const std::string& level, const std::string& mode, int size, const std::string& called)
    {
        const std::string archive = levelFolder(level) + "/server.zip";
        WIN32_FILE_ATTRIBUTE_DATA file = {};
        GetFileAttributesExA(archive.c_str(), GetFileExInfoStandard, &file);
        const std::string stamp = std::to_string(file.ftLastWriteTime.dwLowDateTime ^ file.ftLastWriteTime.dwHighDateTime ^ file.nFileSizeLow);
        const std::string ground = madeImage(level, "ingameMap.dds");
        const std::string key = level + "/" + mode + "/" + std::to_string(size) + "/" + called + "/" + pageLanguage() + "/" + stamp
                              + "/" + std::to_string(std::hash<std::string>()(ground + madeImage(level, "loadbackground1.jpg")) & 0xFFFFFF);
        if (m_card && key == m_cardKey)
            return m_card;

        modernmenu::CardFiles files;
        files.level = [&](const std::string& path) {
            const std::string packed = io::zippeek::read(archive, path);
            return packed.empty() ? gameFile("Levels/" + level + "/" + path) : packed;
        };
        files.game = [](const std::string& path) {
            for (int i = 0; i < modfolder::kScripts; ++i)           // of this mod alone, not what bf2 has there
                if (path == modfolder::nameOf(static_cast<modfolder::Script>(i)))
                    return modfolder::textOf(static_cast<modfolder::Script>(i));
            return path == "openbf2.con" && modfolder::olderFunctions().empty() ? std::string() : gameFile(path);
        };
        files.tweak = [](const std::string& vehicle) { return tweakOf(vehicle); };
        files.picture = [](const std::string& path) { return hudPicture(path); };
        files.text = [](const std::string& text, const std::string& otherwise) { return localized(text, otherwise); };
        const mapinfo::Description own = descriptionOf(level, pageLanguage());
        const std::shared_ptr<modernmenu::MapCard> card(new modernmenu::MapCard(modernmenu::cardOf(mode, size, files, own, m_cardPlan, m_cardLegs)));
        for (int i = 0; i < functions::kFunctions; ++i)         // those that a file of the mod declares by being there
            if (functions::has(static_cast<functions::Id>(i)))
                card->defaults.said.insert(std::make_pair("openbf2." + lower(functions::all()[i].name), std::to_string(functions::number(static_cast<functions::Id>(i)))));
        card->level = level;
        card->mode = modeText(called);
        card->title = own.name;
        if (const IModInfo::Mod* const mod = currentMod())
            for (const IModInfo::Map& map : mod->maps)
                if (card->title.empty() && lower(map.path) == lower(level))
                    card->title = utf8(map.name.empty() ? map.path : map.name);
        if (card->zoom > 0.0)
        {
            card->ground = ground.empty() ? "game:@client/" + level + "/Hud/Minimap/ingameMap.dds" : ground;
            if (m_cardPlan.area.size() > 2 || !m_cardLegs.empty())
                card->hatching = "game:@hatching/" + key + ".tga";
        }
        else                                    // no scripts to be read: the picture of the level's Info folder, if there is one
            card->ground = planOf(level, mode.compare(0, 2, "sp") == 0 ? std::string("gpm_cq") : mode, size);
        card->photos = picturesOf(level, mode + "_" + std::to_string(size));
        m_cardKey = key;
        return m_card = card;
    }

    // As the pages call it.
    static std::string nameOfMap(const std::string& level)
    {
        const std::string own = descriptionOf(level, pageLanguage()).name;
        if (!own.empty())
            return own;
        if (const IModInfo::Mod* const mod = currentMod())
            for (const IModInfo::Map& map : mod->maps)
                if (lower(map.path) == lower(level) && !map.name.empty())
                    return utf8(map.name);
        return utf8(level);
    }

    static std::string plain(const std::string& name)
    {
        std::string text = lower(name);
        std::replace(text.begin(), text.end(), ' ', '_');
        return text;
    }

    // The ids of the Flash menu's start script. The game has its own words for each: "LOCERROR_" + key.
    static std::string reasonKey(int id)
    {
        static const struct { int id; const char* key; } kReasons[] = {
            { 1, "kicked" }, { 2, "banned" }, { 3, "connection" }, { 4, "cdkey" }, { 5, "cdkeynotvalid" },
            { 6, "modifiedcontent" }, { 7, "invalidexe" }, { 8, "olderversion" }, { 9, "newerversion" }, { 10, "serverreset" },
            { 11, "invalidsrvpassword" }, { 12, "invalidsrvpassword" }, { 13, "serverfull" }, { 14, "srvpunkbuster" },
            { 15, "connectionfailed" }, { 21, "mapmissing" }, { 22, "punkbuster" }, { 23, "dataacritical" },
            { 24, "reservedslots" }, { 25, "keydisabled" }, { 26, "xpack1notinstalled" }, { 27, "xpack1cdkey" },
            { 28, "mapNotAuthorized" }, { 29, "mapNotAuthorizedBP2" }, { 30, "modnotfound" } };
        for (const auto& reason : kReasons)
            if (reason.id == id)
                return std::string("LOCERROR_") + reason.key;
        return std::string();
    }

    ui::IServerBrowser* browser() { return host() ? host()->getServerList(m_source) : 0; }
    bool saved() const { return m_source == "favourites" || m_source == "history"; }

    std::vector<GeneralServerEntry> savedServers() const
    {
        std::vector<GeneralServerEntry> all;
        IGeneralSettings* const g = general();
        if (!g)
            return all;
        if (m_source == "favourites")
            for (int i = 0; i < g->getNumFavouriteServers(); ++i)
                all.push_back(*g->getFavouriteServer(i));
        else
            for (int i = 0; i < g->getServerHistoryCount(); ++i)
                all.push_back(*g->getServerHistory(i));
        return all;
    }

    static void fill(const ui::ServerBrowserEntry& entry, modernmenu::ServerRow& row)
    {
        row.name = utf8(entry.hostName);
        row.map = utf8(entry.mapName) + (entry.mapSize ? " " + std::to_string(entry.mapSize) : std::string());
        row.mode = modeText(entry.gameMode);
        row.mod = utf8(entry.gameVariant);
        row.address = entry.address;
        row.players = entry.numPlayers;
        row.places = entry.maxPlayers;
        row.ping = entry.ping;
        row.queryPort = entry.queryPort;
        row.hostPort = entry.hostPort;
        row.locked = entry.password;
        std::string mod = host()->getModName();
        mod.erase(0, mod.find_last_of("/\\") == std::string::npos ? 0 : mod.find_last_of("/\\") + 1);
        row.playable = (entry.gameVersion == "0.0" || entry.gameVersion == host()->getVersionStringValue())
                    && (entry.gameVariant.empty() || lower(entry.gameVariant) == lower(mod));
    }

    std::string                              m_source = "inet";
    std::vector<std::pair<std::string, int>> m_asked;       // saved servers still to be asked
    long long                                m_changes = 0;
    float                                    m_musicBefore = -1.0f;     // its volume, while it is turned down
    std::string                              m_loadingName;
    bool                                     m_loadingOld = false;      // it was entered: the next load reads its files again
    modernmenu::MapChoice                    m_loadingMap;
    std::vector<std::string>                 m_loadingPictures;
    std::string                              m_loadingPath;     // the folder of the level, by its name alone
    std::string                              m_mapWord;
    std::vector<modernmenu::GameSetup>       m_started;         // the maps of this match, while matchrules::chosen() is not null
    std::vector<modernmenu::GameSetup>       m_sheets;          // whose cards are wanted as pictures
    std::string                              m_sheetFolder;
    int                                      m_sheetAt = 0, m_sheetFrames = 0, m_sheetsKept = 0;
    modernmenu::Loading                      m_heldLoading;     // while the pictures of the level are taken
    double                                   m_glided = 0.0, m_glidedAt = 0.0;  // the part of its bar that is shown, and since when
    bool                                     m_makes = false;   // they are going to be
    bool                                     m_waits = false;   // the page is over the running game
    bool                                     m_shows = false;   // the page has what was made
    int                                      m_begins = 0;      // 1: the loading page is to be there first; 2: the match is started, its menu to come
    unsigned long long                       m_begunAt = 0;
    std::string                              m_refusal;         // why it was not, for the main menu
    std::vector<modernmenu::GameSetup>       m_planned;         // what it was asked for, until the load tells its level
    std::string                              m_loadingMode, m_loadingCalled, m_loadingLayout;
    int                                      m_leaves = 0;      // 1: its page comes; 2: the game is taken down
    int                                      m_leavePart = 0;
    bool                                     m_leaveNext = false;   // only its level: the server has another one next
    bool                                     m_between = false;     // the same on this computer: levelEnds()
    ULONGLONG                                m_betweenAt = 0;
    bool                                     m_leaveQuits = false;
    std::string                              m_leaveText, m_leftLevel;
    ULONGLONG                                m_leftAt = 0;
    bool                                     m_silent = false;
    float                                    m_loud[2] = { 1.0f, 1.0f };
    std::string                              m_loadingGoal;
    std::shared_ptr<const modernmenu::MapCard> m_loadingCard, m_card;   // m_card: the last one that was made, and what it was made of
    std::string                              m_cardKey;
    std::vector<modernmenu::CardRide>        m_rides;           // ridesOfMod
    std::vector<std::string>                 m_rideNames;       // that are still to be read
    std::string                              m_ridesOf;         // the mod and the language
    std::vector<modernmenu::AssetOffer>      m_assets;
    std::string                              m_assetsOf = "?";
    std::vector<std::pair<std::string, std::string>> m_atlases;                  // large pictures of the HUD, for a moment
    ULONGLONG                m_atlasesAt = 0;
    mapinfo::Plan                            m_cardPlan;
    std::vector<mapinfo::Leg>                m_cardLegs;
};

EngineGame g_engineGame;

} // anonymous namespace

modernmenu::Game& engineGame() { return g_engineGame; }
void runCommandLine() { g_engineGame.commandLine(); }
bool loadingSettled() { return g_engineGame.loadingSettled(); }
bool pageWaits() { return g_engineGame.waits(); }
void stopWaiting() { g_engineGame.stopWaiting(); }
bool pageLeaves() { return g_engineGame.leaves(); }
std::string levelNamed() { return levelNow(); }
void leaveNow() { g_engineGame.leaveNow(); }
void leavingGame(int part)
{
    if (replacesMenu() && game && graphics::active())
        g_engineGame.endsNow(part);
}
void levelEnds(double share)
{
    if (replacesMenu() && game && graphics::active())
        g_engineGame.levelEnds(share);
}
bool levelChanges() { return g_engineGame.levelChanges(); }
void loadOpens() { g_engineGame.loadOpens(); }
bool pageBegins() { return g_engineGame.begins(); }
void beginNow() { g_engineGame.beginNow(); }
void begun() { g_engineGame.begun(); }
bool sheetsWanted() { return g_engineGame.sheetWanted(); }
void sheetDrawn(bool (*save)(const char* file, int widest), int width) { g_engineGame.sheetWasDrawn(save, width); }

} // namespace modern
} // namespace hfe
} // namespace dice

#endif
