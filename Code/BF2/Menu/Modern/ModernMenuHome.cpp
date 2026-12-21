// [CHOSEN, not recovered] See ModernMenuHome.h and docs/modern-menu.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuHome.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace modernmenu {
namespace {

const int kMostServers = 200;

std::string word(const Rml::VariantList& with, size_t place)
{
    return place < with.size() ? with[place].Get<Rml::String>() : std::string();
}
int number(const Rml::VariantList& with, size_t place) { return std::atoi(word(with, place).c_str()); }

std::string lower(std::string text)
{
    for (char& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

bool same(const Named& a, const Named& b) { return a.name == b.name && a.label == b.label && a.note == b.note && a.chosen == b.chosen; }

bool same(const ShownServer& a, const ShownServer& b)
{
    return a.name == b.name && a.map == b.map && a.mode == b.mode && a.players == b.players && a.ping == b.ping && a.place == b.place
        && a.locked == b.locked && a.favourite == b.favourite && a.playable == b.playable && a.chosen == b.chosen;
}

bool same(const ShownPlayer& a, const ShownPlayer& b)
{
    return a.name == b.name && a.score == b.score && a.team == b.team && a.kills == b.kills && a.deaths == b.deaths
        && a.local == b.local && a.commander == b.commander;
}

template <class T> bool replace(std::vector<T>& where, std::vector<T>& with)
{
    bool all = where.size() == with.size();
    for (size_t i = 0; all && i < with.size(); ++i)
        all = same(where[i], with[i]);
    if (!all)
        where.swap(with);
    return !all;
}

Rml::String picture(const std::string& file)
{
    return file.empty() ? Rml::String("none") : "image( \"" + file + "\" cover center center )";
}

int nearest(const std::vector<int>& values, int wanted)
{
    int best = values.empty() ? 0 : values[0];
    for (int value : values)
        if (std::abs(value - wanted) < std::abs(best - wanted))
            best = value;
    return best;
}

} // anonymous namespace

Home::Home(Rml::Context& context, Game& game, Text text, std::function<void()> options)
    : m_context(context), m_game(game), m_text(std::move(text)), m_options(std::move(options))
{
    bind();
}

void Home::bind()
{
    Rml::DataModelConstructor model = m_context.CreateDataModel("menu");
    model.RegisterTransformFunc("t", [this](const Rml::VariantList& with) { return Rml::Variant(m_text(word(with, 0))); });
    if (auto named = model.RegisterStruct<Named>())
    {
        named.RegisterMember("name", &Named::name);
        named.RegisterMember("label", &Named::label);
        named.RegisterMember("note", &Named::note);
        named.RegisterMember("chosen", &Named::chosen);
    }
    model.RegisterArray<std::vector<Named>>();
    if (auto server = model.RegisterStruct<ShownServer>())
    {
        server.RegisterMember("name", &ShownServer::name);
        server.RegisterMember("map", &ShownServer::map);
        server.RegisterMember("mode", &ShownServer::mode);
        server.RegisterMember("players", &ShownServer::players);
        server.RegisterMember("ping", &ShownServer::ping);
        server.RegisterMember("place", &ShownServer::place);
        server.RegisterMember("locked", &ShownServer::locked);
        server.RegisterMember("favourite", &ShownServer::favourite);
        server.RegisterMember("playable", &ShownServer::playable);
        server.RegisterMember("chosen", &ShownServer::chosen);
    }
    model.RegisterArray<std::vector<ShownServer>>();
    if (auto player = model.RegisterStruct<ShownPlayer>())
    {
        player.RegisterMember("name", &ShownPlayer::name);
        player.RegisterMember("score", &ShownPlayer::score);
        player.RegisterMember("team", &ShownPlayer::team);
        player.RegisterMember("kills", &ShownPlayer::kills);
        player.RegisterMember("deaths", &ShownPlayer::deaths);
        player.RegisterMember("local", &ShownPlayer::local);
        player.RegisterMember("commander", &ShownPlayer::commander);
    }
    model.RegisterArray<std::vector<ShownPlayer>>();

    model.Bind("view", &m_view);
    model.Bind("player", &m_player);
    model.Bind("title", &m_title);
    model.Bind("version", &m_version);
    model.Bind("message", &m_message);
    model.Bind("running", &m_running);
    model.Bind("profiles", &m_profiles);
    model.Bind("online", &m_online);
    model.Bind("remembered", &m_remembered);
    model.Bind("creating", &m_creating);
    model.Bind("again", &m_again);
    model.Bind("deleting", &m_deleting);
    model.Bind("remember", &m_remember);
    model.Bind("draft", &m_draft);
    model.Bind("secret", &m_secret);
    model.Bind("maps", &m_maps);
    model.Bind("modes", &m_modes);
    model.Bind("sizes", &m_sizes);
    model.Bind("skills", &m_skills);
    model.Bind("minutes", &m_minutes);
    model.Bind("tickets", &m_tickets);
    model.Bind("bots", &m_setup.bots);
    model.Bind("friendly", &m_setup.friendlyFire);
    model.Bind("mapName", &m_mapName);
    model.Bind("mapText", &m_mapText);
    model.Bind("picture", &m_picture);
    model.Bind("botCount", &m_bots);
    model.Bind("botMost", &m_botsMost);
    model.Bind("sources", &m_sources);
    model.Bind("servers", &m_servers);
    model.Bind("search", &m_search);
    model.Bind("address", &m_address);
    model.Bind("password", &m_password);
    model.Bind("serverState", &m_serverState);
    model.Bind("hideEmpty", &m_hideEmpty);
    model.Bind("hideFull", &m_hideFull);
    model.Bind("asksPassword", &m_asksPassword);
    model.Bind("serverChosen", &m_serverChosen);
    model.Bind("loadMap", &m_loadMap);
    model.Bind("loadMode", &m_loadMode);
    model.Bind("loadText", &m_loadText);
    model.Bind("loadPicture", &m_loadPicture);
    model.Bind("percent", &m_percent);
    model.Bind("ready", &m_ready);
    model.Bind("winner", &m_winner);
    model.Bind("roundMap", &m_roundMap);
    model.Bind("team0", &m_team0);
    model.Bind("team1", &m_team1);
    model.Bind("side0", &m_side0);
    model.Bind("side1", &m_side1);

    const auto on = [&](const char* name, std::function<void(const Rml::VariantList&)> action) {
        model.BindEventCallback(name, [this, action](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& with) {
            m_game.sound("buttonPress");
            action(with);
            m_next = 0.0;                       // the answer in this very frame
        });
    };
    on("go", [this](const Rml::VariantList& with) { go(word(with, 0)); });
    on("act", [this](const Rml::VariantList& with) { act(word(with, 0)); });

    on("pickProfile", [this](const Rml::VariantList& with) {
        m_profile = number(with, 0);
        put(m_creating, false, "creating");
        put(m_deleting, false, "deleting");
        m_secret.clear();
        m_model.DirtyVariable("secret");
        type("secret");
    });
    on("login", [this](const Rml::VariantList&) { loginNow(); });
    on("create", [this](const Rml::VariantList&) {
        put(m_deleting, false, "deleting");
        put(m_creating, true, "creating");
        type("draft");
    });
    on("remove", [this](const Rml::VariantList&) { put(m_deleting, true, "deleting"); });
    on("removeNow", [this](const Rml::VariantList&) {
        put(m_deleting, false, "deleting");
        say(m_game.deleteProfile(m_profile));
        m_profile = -1;
    });
    on("cancel", [this](const Rml::VariantList&) { back(); });

    on("pickMap", [this](const Rml::VariantList& with) {
        m_setup.map = word(with, 0);
        for (const MapChoice& map : m_all)
            if (map.path == m_setup.map && map.mode == m_setup.mode)
                return;
        for (const MapChoice& map : m_all)
            if (map.path == m_setup.map)
            {
                m_setup.mode = map.mode;
                return;
            }
    });
    on("mode", [this](const Rml::VariantList& with) { m_setup.mode = word(with, 0); });
    on("players", [this](const Rml::VariantList& with) { m_setup.size = number(with, 0); });
    on("against", [this](const Rml::VariantList& with) { put(m_setup.bots, word(with, 0) == "1", "bots"); });
    on("skill", [this](const Rml::VariantList& with) { m_setup.botSkill = static_cast<float>(number(with, 0)) / 100.0f; });
    on("minute", [this](const Rml::VariantList& with) { m_setup.minutes = number(with, 0); });
    on("ticket", [this](const Rml::VariantList& with) { m_setup.tickets = number(with, 0); });
    on("friendlyFire", [this](const Rml::VariantList&) { put(m_setup.friendlyFire, !m_setup.friendlyFire, "friendly"); });
    on("fewer", [this](const Rml::VariantList&) { m_setup.botCount -= 1; });
    on("more", [this](const Rml::VariantList&) { m_setup.botCount += 1; });
    on("start", [this](const Rml::VariantList&) { startGame(); });
    model.BindEventCallback("botRail", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        Rml::Element* const rail = event.GetCurrentElement();
        const float width = rail ? rail->GetBox().GetSize().x : 0.0f;
        if (width <= 0.0f)
            return;
        const float x = event.GetParameter<float>("mouse_x", 0.0f) - rail->GetAbsoluteOffset(Rml::BoxArea::Content).x;
        m_setup.botCount = 1 + static_cast<int>(std::max(0.0f, std::min(1.0f, x / width)) * (m_botsMost - 1) + 0.5f);
        m_next = 0.0;
    });

    on("source", [this](const Rml::VariantList& with) {
        m_source = word(with, 0);
        m_serversSeen = -1;
        m_chosenServer.clear();
        m_game.browse(m_source);
    });
    on("again", [this](const Rml::VariantList&) {
        m_serversSeen = -1;
        m_game.browse(m_source);
    });
    on("empty", [this](const Rml::VariantList&) { put(m_hideEmpty, !m_hideEmpty, "hideEmpty"); });
    on("full", [this](const Rml::VariantList&) { put(m_hideFull, !m_hideFull, "hideFull"); });
    on("pickServer", [this](const Rml::VariantList& with) {
        const size_t place = static_cast<size_t>(number(with, 0));
        if (place < m_serverRows.size())
            m_chosenServer = m_serverRows[place].address + ":" + std::to_string(m_serverRows[place].queryPort);
        put(m_asksPassword, false, "asksPassword");
    });
    on("favourite", [this](const Rml::VariantList& with) {
        const size_t place = static_cast<size_t>(number(with, 0));
        if (place < m_serverRows.size())
            m_game.setFavourite(m_serverRows[place], !m_serverRows[place].favourite);
    });
    on("join", [this](const Rml::VariantList&) { joinNow(); });
    on("connect", [this](const Rml::VariantList&) { connectNow(); });
    on("enter", [this](const Rml::VariantList&) { m_game.enter(); });
    m_model = model.GetModelHandle();
}

// ---- moving about ----

void Home::opened(Page page)
{
    m_page = page;
    m_next = 0.0;
    m_all.clear();                              // the mod may have changed
    if (page == Page::Home)
    {
        put(m_view, Rml::String("home"), "view");
        m_againRead = false;
    }
}

// Only a map that this mod still has, with bots or players in that size.
void Home::readLastMatch()
{
    m_againRead = true;
    GameSetup last;
    Rml::String again;
    if (m_game.lastMatch(last))
    {
        if (m_all.empty())
            m_all = m_game.maps();
        for (const MapChoice& map : m_all)
        {
            const std::vector<int>& sizes = last.bots ? map.botSizes : map.sizes;
            if (lower(map.path) != lower(last.map) || map.mode != last.mode
                || std::find(sizes.begin(), sizes.end(), last.size) == sizes.end())
                continue;
            again = map.name + (last.bots ? ", " + std::to_string(last.botCount) + " " + m_text("menu.botsShort") : std::string());
            m_last = last;
            break;
        }
    }
    put(m_again, again, "again");
}

void Home::go(const std::string& view)
{
    if (view == "servers" && m_source.empty())
    {
        m_source = "inet";
        m_game.browse(m_source);
    }
    m_typeIn.clear();
    put(m_view, Rml::String(view), "view");
}

void Home::act(const std::string& what)
{
    if (what == "options")
        m_options();
    else if (what == "again" && !m_again.empty())
        say(m_game.create(m_last));
    else if (what == "original")
        m_game.originalMenu();
    else if (what == "quit")
        m_game.quit();
    else if (what == "resume")
        m_game.resume();
    else if (what == "leave")
        m_game.leave();
    else if (what == "logout")
    {
        m_profile = -1;
        m_game.logOut();
    }
}

bool Home::back()
{
    m_next = 0.0;
    if (m_page == Page::Loading || m_page == Page::Round)
        return true;                            // nowhere to go back to
    if (m_creating || m_deleting || m_asksPassword)
    {
        put(m_creating, false, "creating");
        put(m_deleting, false, "deleting");
        put(m_asksPassword, false, "asksPassword");
        return true;
    }
    if (m_view == "play" || m_view == "servers")
    {
        put(m_view, Rml::String("home"), "view");
        return true;
    }
    if (m_game.running())
    {
        m_game.resume();
        return true;
    }
    return false;
}

void Home::accept()
{
    if (m_page == Page::Loading)
    {
        if (m_ready)
            m_game.enter();
    }
    else if (m_page != Page::Home)
        return;
    else if (m_view == "login")
        loginNow();
    else if (m_view == "servers")
        m_asksPassword ? joinNow() : m_address.empty() ? joinNow() : connectNow();
}

void Home::say(const std::string& textName)
{
    if (textName.empty())
        return;
    put(m_message, Rml::String(textName[0] == '@' ? m_text(textName.substr(1)) : m_text(textName)), "message");
    m_messageUntil = Rml::GetSystemInterface()->GetElapsedTime() + 8.0;
}

// ---- once a frame ----

void Home::giveKeyboard()
{
    if (m_typeIn.empty())
        return;
    for (int i = 0; i < m_context.GetNumDocuments(); ++i)
        if (Rml::Element* field = m_context.GetDocument(i)->GetElementById(m_typeIn))
            if (field->IsVisible(true) && field->Focus())
                m_typeIn.clear();
}

void Home::refresh(Page page)
{
    giveKeyboard();
    const double now = Rml::GetSystemInterface()->GetElapsedTime();
    if (page == Page::Loading)
        refreshLoading();                       // few frames are drawn then, and each counts
    if (now < m_next)
        return;
    m_next = now + 0.15;
    put(m_player, Rml::String(m_game.player()), "player");
    put(m_title, Rml::String(m_game.title()), "title");
    put(m_version, Rml::String(m_game.version()), "version");
    put(m_running, m_game.running(), "running");
    if (!m_message.empty() && now > m_messageUntil)
        put(m_message, Rml::String(), "message");
    if (page == Page::Home || page == Page::Pause)
    {
        std::string text;
        if (m_game.message(text))
        {
            put(m_message, Rml::String(text[0] == '@' ? m_text(text.substr(1)) : text), "message");
            m_messageUntil = now + 15.0;
        }
    }
    if (page == Page::Round)
        refreshRound();
    if (page != Page::Home)
        return;
    if (m_player.empty())
        put(m_view, Rml::String("login"), "view");
    else if (m_view == "login")
        put(m_view, Rml::String("home"), "view");
    if (m_view == "home" && !m_againRead && !m_running)
        readLastMatch();
    if (m_view == "login")
        refreshLogin();
    else if (m_view == "play")
        refreshPlay();
    else if (m_view == "servers")
        refreshServers();
}

void Home::refreshLogin()
{
    std::vector<Named> rows;
    const std::vector<ProfileRow> all = m_game.profiles();
    if (m_profile < 0 && !all.empty())
    {
        m_profile = all[0].index;
        for (const ProfileRow& one : all)
            if (one.last)
                m_profile = one.index;
    }
    bool online = false, remembered = false;
    for (const ProfileRow& one : all)
    {
        const bool chosen = one.index == m_profile;
        rows.push_back({ std::to_string(one.index), one.name, m_text(one.online ? "menu.onlineProfile" : "menu.localProfile"), chosen });
        if (chosen)
        {
            online = one.online;
            remembered = one.remembered;
        }
    }
    if (all.empty() && !m_creating)
    {
        put(m_creating, true, "creating");
        type("draft");
    }
    if (replace(m_profiles, rows))
        m_model.DirtyVariable("profiles");
    put(m_online, online, "online");
    if (remembered && !m_remembered)
        put(m_remember, true, "remember");
    put(m_remembered, remembered, "remembered");
}

void Home::loginNow()
{
    if (m_creating)
    {
        const std::string failed = m_game.createProfile(m_draft);
        if (!failed.empty())
            return say(failed);
        put(m_creating, false, "creating");
        m_draft.clear();
        m_model.DirtyVariable("draft");
        m_profile = -1;
        return;
    }
    if (m_profile < 0)
        return;
    say(m_game.login(m_profile, m_secret, m_remember));
    m_secret.clear();
    m_model.DirtyVariable("secret");
}

// ---- a game on this computer ----

int Home::shownMap() const
{
    for (size_t i = 0; i < m_all.size(); ++i)
        if (m_all[i].path == m_setup.map && m_all[i].mode == m_setup.mode)
            return static_cast<int>(i);
    return -1;
}

std::vector<int> Home::sizes() const
{
    const int place = shownMap();
    if (place < 0)
        return std::vector<int>();
    return m_setup.bots ? m_all[place].botSizes : m_all[place].sizes;
}

void Home::refreshPlay()
{
    if (m_all.empty())
        m_all = m_game.maps();
    if (!m_setupRead)
    {
        m_setupRead = true;
        const std::string map = m_setup.map, mode = m_setup.mode;
        m_setup = m_game.setup();
        m_setup.map = map;
        m_setup.mode = mode;
        m_setup.bots = true;
        m_model.DirtyVariable("bots");
        m_model.DirtyVariable("friendly");
    }
    GameSetup last;
    if (m_setup.map.empty() && m_game.lastMatch(last))
    {
        m_setup.map = last.map;                 // the page opens on it
        m_setup.mode = last.mode;
        m_setup.size = last.size;
    }
    if (shownMap() < 0 && !m_all.empty())
    {
        // The first map that can be played with bots.
        const MapChoice* first = &m_all[0];
        for (const MapChoice& map : m_all)
            if (first->botSizes.empty() && !map.botSizes.empty())
                first = &map;
        m_setup.map = first->path;
        m_setup.mode = first->mode;
    }
    // Bots know only some modes of a map: one of those then.
    const auto known = [this](const MapChoice& map) { return !m_setup.bots || !map.botSizes.empty(); };
    if (sizes().empty())
        for (const MapChoice& map : m_all)
            if (map.path == m_setup.map && known(map))
            {
                m_setup.mode = map.mode;
                break;
            }
    const std::vector<int> offered = sizes();
    if (!offered.empty() && std::find(offered.begin(), offered.end(), m_setup.size) == offered.end())
        m_setup.size = nearest(offered, m_setup.size);
    put(m_botsMost, std::max(1, m_setup.mode == "gpm_coop" ? 63 : m_setup.size - 1), "botMost");
    m_setup.botCount = std::max(1, std::min(m_botsMost, m_setup.botCount));
    put(m_bots, m_setup.botCount, "botCount");

    std::vector<Named> maps, modes, sizeNames, skills, minutes, tickets;
    for (const MapChoice& map : m_all)
    {
        if (maps.empty() || maps.back().name != map.path)
            maps.push_back({ map.path, map.name, m_text(map.botSizes.empty() ? "menu.noBots" : "menu.withBots"), map.path == m_setup.map });
        else if (!map.botSizes.empty())
            maps.back().note = m_text("menu.withBots");
        if (map.path == m_setup.map && (known(map) || offered.empty()))
            modes.push_back({ map.mode, m_text("mode." + map.mode), "", map.mode == m_setup.mode });
    }
    for (int size : offered)
        sizeNames.push_back({ std::to_string(size), std::to_string(size), "", size == m_setup.size });
    const int skill = nearest({ 0, 50, 100 }, static_cast<int>(m_setup.botSkill * 100.0f + 0.5f));
    for (int one : { 0, 50, 100 })
        skills.push_back({ std::to_string(one), m_text("menu.skill" + std::to_string(one)), "", one == skill });
    const int minute = nearest({ 0, 20, 40, 60 }, m_setup.minutes);
    for (int one : { 0, 20, 40, 60 })
        minutes.push_back({ std::to_string(one), one ? std::to_string(one) + " min" : m_text("menu.noLimit"), "", one == minute });
    const int ticket = nearest({ 100, 150, 200, 300 }, m_setup.tickets);
    for (int one : { 100, 150, 200, 300 })
        tickets.push_back({ std::to_string(one), std::to_string(one) + " %", "", one == ticket });
    m_setup.minutes = minute;
    m_setup.tickets = ticket;
    if (replace(m_maps, maps)) m_model.DirtyVariable("maps");
    if (replace(m_modes, modes)) m_model.DirtyVariable("modes");
    if (replace(m_sizes, sizeNames)) m_model.DirtyVariable("sizes");
    if (replace(m_skills, skills)) m_model.DirtyVariable("skills");
    if (replace(m_minutes, minutes)) m_model.DirtyVariable("minutes");
    if (replace(m_tickets, tickets)) m_model.DirtyVariable("tickets");

    const int place = shownMap();
    put(m_mapName, place < 0 ? Rml::String() : Rml::String(m_all[place].name), "mapName");
    put(m_mapText, place < 0 ? Rml::String() : Rml::String(m_all[place].description), "mapText");
    put(m_picture, picture(place < 0 ? std::string() : m_all[place].picture), "picture");
}

void Home::startGame()
{
    if (sizes().empty())
        return say(m_setup.bots ? "menu.noBotsHere" : "menu.chooseMap");
    say(m_game.create(m_setup));
}

// ---- servers ----

void Home::refreshServers()
{
    std::vector<Named> sources;
    for (const char* name : { "inet", "lan", "favourites", "history" })
        sources.push_back({ name, m_text(std::string("menu.") + name), "", m_source == name });
    if (replace(m_sources, sources))
        m_model.DirtyVariable("sources");

    m_game.servers(m_serverRows, m_serversSeen);
    const std::string wanted = lower(m_search);
    std::vector<ShownServer> rows;
    int fitting = 0;
    bool chosen = false;
    for (size_t i = 0; i < m_serverRows.size(); ++i)
    {
        const ServerRow& row = m_serverRows[i];
        if ((m_hideEmpty && row.players == 0) || (m_hideFull && row.places && row.players >= row.places))
            continue;
        if (!wanted.empty() && lower(row.name + " " + row.map + " " + row.mod).find(wanted) == std::string::npos)
            continue;
        if (++fitting > kMostServers)
            continue;
        ShownServer shown;
        shown.name = row.name.empty() ? row.address : row.name;
        shown.map = row.map;
        shown.mode = row.mode.empty() ? std::string() : m_text(row.mode);
        shown.players = row.places ? std::to_string(row.players) + " / " + std::to_string(row.places) : std::string("-");
        shown.ping = row.ping > 0 ? std::to_string(row.ping) : std::string("-");
        shown.place = static_cast<int>(i);
        shown.locked = row.locked;
        shown.favourite = row.favourite;
        shown.playable = row.playable;
        shown.chosen = m_chosenServer == row.address + ":" + std::to_string(row.queryPort);
        chosen = chosen || shown.chosen;
        rows.push_back(shown);
    }
    if (replace(m_servers, rows))
        m_model.DirtyVariable("servers");
    put(m_serverChosen, chosen, "serverChosen");
    std::string state = m_text(m_game.browsing() ? "menu.searching" : m_serverRows.empty() ? "menu.noServer" : "menu.serverCount");
    const size_t at = state.find('#');
    if (at != std::string::npos)
        state.replace(at, 1, std::to_string(fitting));
    put(m_serverState, Rml::String(state), "serverState");
}

void Home::joinNow()
{
    for (const ServerRow& row : m_serverRows)
    {
        if (m_chosenServer != row.address + ":" + std::to_string(row.queryPort))
            continue;
        if (row.locked && !m_asksPassword)
        {
            put(m_asksPassword, true, "asksPassword");
            return type("password");
        }
        put(m_asksPassword, false, "asksPassword");
        say(m_game.join(row.address, row.hostPort, row.queryPort, m_password));
        m_password.clear();
        m_model.DirtyVariable("password");
        return;
    }
}

// "192.168.1.10" or "192.168.1.10:16567".
void Home::connectNow()
{
    std::string address = m_address;
    address.erase(std::remove(address.begin(), address.end(), ' '), address.end());
    int port = 16567;
    const size_t colon = address.rfind(':');
    if (colon != std::string::npos)
    {
        port = std::atoi(address.c_str() + colon + 1);
        address.erase(colon);
    }
    if (address.empty() || port < 1 || port > 65535)
        return say("menu.badAddress");
    say(m_game.join(address, port, 29900, m_password));
    m_password.clear();
    m_model.DirtyVariable("password");
}

// ---- between two maps ----

void Home::refreshLoading()
{
    const Loading now = m_game.loading();
    put(m_loadMap, Rml::String(now.map), "loadMap");
    put(m_loadMode, Rml::String(now.mode.empty() ? std::string() : m_text(now.mode)), "loadMode");
    put(m_loadText, Rml::String(now.description.empty() ? now.welcome : now.description), "loadText");
    put(m_loadPicture, picture(now.picture), "loadPicture");
    put(m_percent, static_cast<int>(now.progress * 100.0f + 0.5f), "percent");
    put(m_ready, now.ready, "ready");
}

void Home::refreshRound()
{
    const Round round = m_game.round();
    const std::string winner = round.winner == 1 || round.winner == 2 ? round.team[round.winner - 1] : std::string();
    std::string text = m_text(winner.empty() ? "menu.draw" : "menu.winner");
    const size_t at = text.find('#');
    if (at != std::string::npos)
        text.replace(at, 1, winner);
    put(m_winner, Rml::String(text), "winner");
    put(m_roundMap, Rml::String(round.map), "roundMap");
    put(m_team0, Rml::String(round.team[0]), "team0");
    put(m_team1, Rml::String(round.team[1]), "team1");
    std::vector<ShownPlayer> sides[2];
    for (int t = 0; t < 2; ++t)
        for (const RoundPlayer& one : round.players[t])
        {
            ShownPlayer row;
            row.name = one.name;
            row.score = std::to_string(one.score);
            row.team = std::to_string(one.teamScore);
            row.kills = std::to_string(one.kills);
            row.deaths = std::to_string(one.deaths);
            row.local = one.local;
            row.commander = one.commander;
            sides[t].push_back(row);
        }
    if (replace(m_side0, sides[0])) m_model.DirtyVariable("side0");
    if (replace(m_side1, sides[1])) m_model.DirtyVariable("side1");
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
