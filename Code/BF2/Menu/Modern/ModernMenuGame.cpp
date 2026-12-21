// [CHOSEN, not recovered] docs/modern-menu.md. The engine side of the main menu, the loading page and the end of a round:
// what the Flash pages do through ISwiffHost and the settings. The calls and their order come from BF2CE's menu
// (github.com/AndreasLauvhjell/OpenBF2CE, branch experimental/ce/feature/menu-rmlgui-rewrite, 1a63121ec, GPL-3.0):
// ModernMenuBridge.cpp, ModernMenuData.cpp and ModernMenuPlay.cpp.

#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(_WIN32) && !(defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR)

#include "ModernMenuGame.h"
#include "ModernMenuBridge.h"
#include "ModernMenuGameEngine.h"

#include "../IMenuLogic.h"
#include "../IServerBrowser.h"
#include "../ISwiffHost.h"
#include "../../Core/ClassManager.h"
#include "../../Core/EventManager.h"
#include "../../Game/GameServerSettings.h"
#include "../../Game/GeneralSettings.h"
#include "../../Game/GlobalSettings.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/IGame.h"
#include "../../Game/IModInfo.h"
#include "../../Game/LocalProfileManager.h"
#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Main/BF2Engine.h"
#include "../../Game/Main/Game.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Stream/IStream.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include <windows.h>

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

std::string modeText(const std::string& mode)
{
    const std::string name = lower(mode);
    return "mode." + (name == "sp1" || name == "sp2" || name == "sp3" ? std::string("gpm_cq") : name);
}

// Of a level: bf2 has loadmap.png, others only the pictures of their own loading screen.
std::string pictureOf(const std::string& path)
{
    const IModInfo::Mod* const mod = currentMod();
    for (const char* name : { "loadmap.png", "loadbackground1.png", "favoriteMap.png", "gpm_cq_64_menuMap.png", "gpm_cq_16_menuMap.png",
                              "gpm_coop_16_menuMap.png" })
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

// Whether a level has a layout of that name, by the names in its archive: it is not open while the menu is.
bool hasLayout(const std::string& level, const std::string& layout)
{
    const IModInfo::Mod* const mod = currentMod();
    if (!mod)
        return false;
    const std::string folder = mod->path + "/Levels/" + level, wanted = "gamemodes/" + lower(layout) + "/";
    if (GetFileAttributesA((folder + "/GameModes/" + layout).c_str()) != INVALID_FILE_ATTRIBUTES)
        return true;
    FILE* file = 0;
    if (fopen_s(&file, (folder + "/server.zip").c_str(), "rb") != 0 || !file)
        return false;
    const auto number = [](const std::string& data, std::size_t at, int bytes) {
        std::size_t value = 0;
        for (int i = bytes - 1; i >= 0; --i)
            value = value << 8 | static_cast<unsigned char>(data[at + i]);
        return value;
    };
    const auto read = [file](long from, std::size_t size) {
        std::string data(size, '\0');
        data.resize(std::fseek(file, from, SEEK_SET) == 0 && size ? std::fread(&data[0], 1, size, file) : 0);
        return data;
    };
    std::fseek(file, 0, SEEK_END);
    const long length = std::ftell(file), tail = (std::min)(length, 65557L);     // the end record and its longest comment
    const std::string end = read(length - tail, static_cast<std::size_t>((std::max)(0L, tail)));
    const std::size_t record = end.rfind("PK\5\6");
    std::string names;
    if (record != std::string::npos && record + 22 <= end.size() && number(end, record + 12, 4) < 64u * 1024 * 1024)
        names = read(static_cast<long>(number(end, record + 16, 4)), number(end, record + 12, 4));
    std::fclose(file);
    for (std::size_t at = 0; at + 46 <= names.size() && names.compare(at, 4, "PK\1\2") == 0;)
    {
        const std::size_t name = number(names, at + 28, 2);
        if (lower(names.substr(at + 46, wanted.size())) == wanted)
            return true;
        at += 46 + name + number(names, at + 30, 2) + number(names, at + 32, 2);
    }
    return false;
}

// The layout with bots of a map. dice.bf2.Multiplay.addMapToMapList always takes sp1 to sp3, which only bf2's own maps
// have; maps of mods say that bots can play the mode itself.
std::string botLayer(const std::string& level, const std::string& mode, int size)
{
    const std::string layer = size <= 16 ? "sp1" : size <= 32 ? "sp2" : "sp3";
    return mode != "gpm_coop" && hasLayout(level, layer) ? layer : mode;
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
        if (!manager->login(index, std::string(), secret))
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
        if (!manager || wanted.empty() || wanted.find_first_of("\"\\/:*?<>|") != std::string::npos)
            return "menu.badName";
        if (manager->hasProfile(wanted))
            return "menu.nameTaken";
        return manager->createProfile(wanted, wanted) ? "" : "menu.badName";
    }

    std::string deleteProfile(int index) override
    {
        return profileManager() && profileManager()->deleteProfile(index) ? "" : "menu.deleteFailed";
    }

    void logOut() override { push(13); }            // saves the profile

    // ---- the game that runs ----

    bool running() override { return game != 0; }
    void resume() override { menuLogic ? push(9) : closePause(); }
    void leave() override
    {
        fromPause();
        host()->requestShutdownGame();
    }
    void quit() override
    {
        fromPause();
        host()->requestQuit();
    }
    void originalMenu() override { graphics::choose(graphics::settingNamed("page.menu"), "original"); }

    // ---- a game on this computer ----

    std::vector<modernmenu::MapChoice> maps() override
    {
        std::vector<modernmenu::MapChoice> rows;
        const IModInfo::Mod* const mod = currentMod();
        if (!mod)
            return rows;
        for (const IModInfo::Map& map : mod->maps)
            for (const IModInfo::GameMode& one : map.gameModes)
            {
                modernmenu::MapChoice row;
                row.path = map.path;
                row.name = utf8(map.name.empty() ? map.path : map.name);
                row.mode = lower(one.name);
                row.description = localized(map.briefingLocId, utf8(map.briefing));
                row.picture = pictureOf(map.path);
                for (const IModInfo::MapType& type : one.mapTypes)
                {
                    row.sizes.push_back(type.players);
                    if (type.ai || row.mode == "gpm_coop")
                        row.botSizes.push_back(type.players);
                }
                std::sort(row.sizes.begin(), row.sizes.end());
                std::sort(row.botSizes.begin(), row.botSizes.end());
                if (!row.sizes.empty())
                    rows.push_back(row);
            }
        std::stable_sort(rows.begin(), rows.end(), [](const modernmenu::MapChoice& a, const modernmenu::MapChoice& b) {
            return lower(a.name) < lower(b.name);
        });
        return rows;
    }

    modernmenu::GameSetup setup() override
    {
        modernmenu::GameSetup setup;
        IGameServerSettings* const s = server();
        if (!s || !general())
            return setup;
        setup.botCount = general()->getMaxBots();
        setup.botSkill = general()->getBotSkill();
        setup.minutes = s->getTimeLimit() / 60;
        setup.tickets = s->getTicketRatio();
        setup.friendlyFire = s->getSoldierFF() != 0;
        return setup;
    }

    bool lastMatch(modernmenu::GameSetup& setup) override
    {
        std::vector<std::string> parts(1);
        for (const char letter : graphics::value(graphics::settingNamed("last.match")))
            if (letter == ':')
                parts.push_back(std::string());
            else
                parts.back() += letter;
        if (parts.size() != 9)
            return false;
        setup.map = parts[0];
        setup.mode = parts[1];
        setup.size = std::atoi(parts[2].c_str());
        setup.bots = parts[3] == "1";
        setup.botCount = (std::min)(255, (std::max)(0, std::atoi(parts[4].c_str())));
        setup.botSkill = (std::min)(100, (std::max)(0, std::atoi(parts[5].c_str()))) / 100.0f;
        setup.minutes = (std::max)(0, std::atoi(parts[6].c_str()));
        setup.tickets = (std::max)(1, std::atoi(parts[7].c_str()));
        setup.friendlyFire = parts[8] == "1";
        return true;
    }

    std::string create(const modernmenu::GameSetup& setup) override
    {
        ui::ISwiffHost* const h = host();
        IGameServerSettings* const s = server();
        if (!h || !s || !general())
            return "menu.notReady";
        if (setup.map.empty())
            return "menu.chooseMap";
        if (running())
            return "menu.leaveFirst";
        const bool coop = setup.mode == "gpm_coop";
        h->setGameMode(setup.mode);
        general()->setUseBots(setup.bots);
        general()->setMaxBots(setup.botCount);
        general()->setMaxBotsIncludeHumans(setup.bots && !coop);
        general()->setBotSkill(setup.botSkill);
        s->setInternet(false);
        s->setPassword(std::string());
        s->setMaxPlayers(setup.size);
        s->setRoundsPerMap(setup.bots ? 99 : 2);    // against bots the Flash page has 99
        s->setTimeLimit(setup.minutes * 60);
        s->setTicketRatio(setup.tickets);
        s->setSpawnTime(15.0f);
        s->setScoreLimit(0);
        const int friendly = setup.friendlyFire ? 100 : 0;
        s->setSoldierFF(friendly);
        s->setVehicleFF(friendly);
        s->setSoldierSplashFF(friendly);
        s->setVehicleSplashFF(friendly);
        if (coop)
            s->setCoopBotCount(setup.botCount);
        s->apply();

        h->clearServerEntries();
        h->addServerEntry(setup.map, setup.bots ? botLayer(setup.map, setup.mode, setup.size) : setup.mode, setup.size);
        // dice.bf2.Multiplay.createServer
        std::string address;
        int queryPort = 0, port = 0;
        if (!h->getServerSettingsInfo(address, &queryPort, &port))
            return "menu.notReady";
        h->setSelectedServer("127.0.0.1", queryPort, port);
        h->setFlagEC4(false);                       // a resize leaves it set, and hosting refuses then
        if (!h->hostServer())
            return "menu.notStarted";
        char text[160];
        std::snprintf(text, sizeof(text), "%s:%s:%d:%d:%d:%d:%d:%d:%d", setup.map.c_str(), setup.mode.c_str(), setup.size,
                      setup.bots ? 1 : 0, setup.botCount, static_cast<int>(setup.botSkill * 100.0f + 0.5f), setup.minutes,
                      setup.tickets, setup.friendlyFire ? 1 : 0);
        const int last = graphics::settingNamed("last.match");
        if (graphics::validValue(graphics::setting(last), text))    // a map with a strange name is not remembered
            graphics::choose(last, text);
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

    // ---- between two maps ----

    modernmenu::Loading loading() override
    {
        modernmenu::Loading now;
        ui::ISwiffHost* const h = host();
        if (!h)
            return now;
        now.progress = (std::min)(1.0f, (std::max)(0.0f, h->getLoadingProgress()));
        now.ready = !h->getFlag7B8() && !h->getFlagEA8();       // what getIsLoading reads
        const std::string current = h->getCurrentMapName();
        if (current.empty() || current[0] == '$')
            return now;
        now.mode = modeText(h->getCurrentMapGameMode());
        if (const std::string* const welcome = h->getServerNameString())
            now.welcome = utf8(*welcome);
        if (m_loadingName != current)               // the archives are searched once for each map
        {
            m_loadingName = current;
            m_loadingMap = modernmenu::MapChoice();
            m_loadingMap.name = utf8(current);
            const std::string wanted = plain(current);
            if (const IModInfo::Mod* const mod = currentMod())
                for (const IModInfo::Map& map : mod->maps)
                    if (plain(map.path) == wanted || plain(map.name) == wanted)
                    {
                        m_loadingMap.name = utf8(map.name.empty() ? map.path : map.name);
                        m_loadingMap.description = localized(map.briefingLocId, utf8(map.briefing));
                        m_loadingMap.picture = pictureOf(map.path);
                        break;
                    }
        }
        now.map = m_loadingMap.name;
        now.description = m_loadingMap.description;
        now.picture = m_loadingMap.picture;
        return now;
    }

    void enter() override { push(15); }             // what dice.bf2.Logic.readyToPlay queues

    modernmenu::Round round() override
    {
        modernmenu::Round round;
        const SwiffEndOfRoundInfo* const info = host() ? host()->getEndOfRoundInfo() : 0;
        if (!info)
            return round;
        round.map = utf8(info->mapName);
        round.winner = info->winner;
        for (int t = 0; t < 2; ++t)
        {
            round.team[t] = localized(info->teams[t].name, utf8(info->teams[t].name));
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
        return round;
    }

    // ---- the rest ----

    bool message(std::string& text) override
    {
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

    std::string title() override
    {
        const IModInfo::Mod* const mod = currentMod();
        return mod ? utf8(mod->title.empty() ? mod->name : mod->title) : std::string();
    }

    std::string version() override
    {
        std::string text;
        if (host())
            host()->getVersionString(text);
        return text;
    }

    void sound(const std::string& name) override
    {
        if (host())
            host()->playSound(name);
    }

    bool readFile(const std::string& path, std::string& data) override
    {
        std::string name = path;
        if (!io::fileManager->fileExists(name))
        {
            const IModInfo::Mod* const mod = currentMod();
            name = mod ? mod->path + "/" + path : path;
            if (!mod || !io::fileManager->fileExists(name))
                return false;
        }
        io::IStream* const file = io::fileManager->open(name, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0);
        if (!file)
            return false;
        const int size = file->getAvailableBytes();
        bool read = size > 0 && size < 32 * 1024 * 1024;
        if (read)
        {
            data.resize(static_cast<std::size_t>(size));
            read = file->read(&data[0], static_cast<unsigned int>(size)) == static_cast<unsigned int>(size);
        }
        file->release();
        return read;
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

private:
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
    std::string                              m_loadingName;
    modernmenu::MapChoice                    m_loadingMap;
};

EngineGame g_engineGame;

} // anonymous namespace

modernmenu::Game& engineGame() { return g_engineGame; }
void runCommandLine() { g_engineGame.commandLine(); }

} // namespace modern
} // namespace hfe
} // namespace dice

#endif
