// [CHOSEN, not recovered] See ModernMenuHome.h and docs/modern-menu.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuHome.h"
#include "ModernMenuWords.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace modernmenu {

using dice::hfe::pages::contents;

namespace {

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

bool has(const std::vector<int>& values, int wanted) { return std::find(values.begin(), values.end(), wanted) != values.end(); }

int nearest(const std::vector<int>& values, int wanted)
{
    int best = values.empty() ? 0 : values[0];
    for (int value : values)
        if (std::abs(value - wanted) < std::abs(best - wanted))
            best = value;
    return best;
}

} // anonymous namespace

Home::Home(Rml::Context& context, Game& game, Text text, std::function<void()> options, std::function<void()> arrange)
    : m_context(context), m_game(game), m_text(std::move(text)), m_options(std::move(options)), m_arrange(std::move(arrange)), m_card(game, context, m_text),
      m_spawn(game, m_card, m_text, [this](const char* field) { type(field); }, [this](const char* id) {
          Rml::Element* found = nullptr;
          for (int i = 0; !found && i < m_context.GetNumDocuments(); ++i)
              found = m_context.GetDocument(i)->GetElementById(id);
          return found;
      }),
      m_record(game, m_text), m_menu([this](const char* id) {
          Rml::Element* found = nullptr;
          for (int i = 0; !found && i < m_context.GetNumDocuments(); ++i)
              found = m_context.GetDocument(i)->GetElementById(id);
          return found;
      }),
      m_squad(game, m_card, m_record, m_menu, m_text, [this] { return m_context.GetDimensions(); }),
      m_arsenal(game, m_text, [this](const char* id) {
          Rml::Element* found = nullptr;
          for (int i = 0; !found && i < m_context.GetNumDocuments(); ++i)
              found = m_context.GetDocument(i)->GetElementById(id);
          return found;
      }),
      m_command(game, m_card, m_record, m_menu, m_text, [this] { return m_context.GetDimensions(); }, [this](const char* id) {
          Rml::Element* found = nullptr;
          for (int i = 0; !found && i < m_context.GetNumDocuments(); ++i)
              found = m_context.GetDocument(i)->GetElementById(id);
          return found;
      }),
      m_help(context, m_text),
      m_career(game, m_text),
      m_rules(m_setup, m_matches, m_text),
      m_drops(m_setup, m_matches, m_text)
{
    bind();
}

void Home::bind()
{
    Rml::DataModelConstructor model = m_context.CreateDataModel("menu");
    model.RegisterTransformFunc("t", [this](const Rml::VariantList& with) { return Rml::Variant(m_text(word(with, 0))); });
    model.RegisterTransformFunc("caps", [](const Rml::VariantList& with) { return Rml::Variant(capitals(word(with, 0))); });
    if (auto named = model.RegisterStruct<Named>())
    {
        named.RegisterMember("name", &Named::name);
        named.RegisterMember("label", &Named::label);
        named.RegisterMember("note", &Named::note);
        named.RegisterMember("chosen", &Named::chosen);
    }
    model.RegisterArray<std::vector<Named>>();
    AssetDials::bind(model);                    // the pages of the commander and of a leader both show them
    m_card.bind(model);
    m_menu.bind(model);
    m_match.bind(model);
    m_spawn.bind(model);
    m_squad.bind(model);
    m_spawn.without([this](const std::string& key) { return m_page == Page::Squad ? m_squad.takes(key) : m_page == Page::Command && m_command.takes(key); });
    m_arsenal.bind(model);
    m_command.bind(model);
    m_help.bind(model);
    model.BindEventCallback("helpOpen", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        std::vector<CommandAsset> assets;
        if (m_page == Page::Command)
            assets = m_command.seen().assets;
        for (const SquadMeans& one : m_page == Page::Squad ? m_squad.seen().means : std::vector<SquadMeans>())
            assets.push_back(one.asset);
        if (assets.empty() && m_tabCommand)         // he gives no orders himself: what a commander can do is explained to him all the same
            assets = m_game.assetsExplained();
        if (m_page == Page::Squad || m_page == Page::Command)
            m_help.open(m_page == Page::Command, assets, m_page == Page::Command ? m_command.held() : m_squad.held());
    });
    model.Bind("tabbed", &m_tabbed);
    // docs/cameras.md: the slider beside the picture of a camera
    model.Bind("camVolume", &m_cameraVolume);
    model.BindEventCallback("camLoud", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        Rml::Element* const rail = event.GetCurrentElement();
        const float wide = rail ? rail->GetBox().GetSize(Rml::BoxArea::Content).x : 0.0f;
        if (wide < 1.0f)
            return;
        const float part = (event.GetParameter<float>("mouse_x", 0.0f) - rail->GetAbsoluteOffset(Rml::BoxArea::Content).x) / wide;
        const int percent = 5 * static_cast<int>(std::lround(20.0f * std::max(0.0f, std::min(1.0f, part))));
        if (percent != std::atoi(m_cameraVolume.c_str()))
            loud(percent);
    });
    model.Bind("camMuted", &m_cameraMuted);
    model.Bind("camBroken", &m_cameraBroken);
    model.BindEventCallback("camMute", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("press");
        const int now = m_game.cameraVolume(-1);
        loud(now > 0 ? 0 : std::max(5, m_cameraBefore));
        if (now > 0)
            m_cameraBefore = now;
    });
    model.BindEventCallback("camWheel", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        const float by = event.GetParameter<float>("wheel_delta_y", 0.0f);
        if (by != 0.0f)
            loud(std::max(0, std::min(100, m_game.cameraVolume(-1) + (by < 0.0f ? 5 : -5))));
        event.StopPropagation();
    });
    model.Bind("tabSquad", &m_tabSquad);
    model.Bind("tabArsenal", &m_tabArsenal);
    model.Bind("tabCommand", &m_tabCommand);
    m_rules.bind(model, [this](bool click) {
        if (click)
            m_game.say("slide");
        m_next = 0.0;
    });
    m_drops.rides([this](bool& done) -> const std::vector<CardRide>& { return m_game.ridesOfMod(done); });
    m_drops.bind(model, [this](bool click) {
        if (click)
            m_game.say("slide");
        m_next = 0.0;
    });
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

    if (auto mod = model.RegisterStruct<ShownMod>())
    {
        mod.RegisterMember("name", &ShownMod::name);
        mod.RegisterMember("about", &ShownMod::about);
        mod.RegisterMember("version", &ShownMod::version);
        mod.RegisterMember("folder", &ShownMod::folder);
        mod.RegisterMember("now", &ShownMod::now);
    }
    model.RegisterArray<std::vector<ShownMod>>();
    model.Bind("mods", &m_mods);
    model.Bind("modPicked", &m_modPick);
    model.Bind("modsThere", &m_modsThere);
    model.Bind("modOther", &m_modOther);

    model.Bind("view", &m_view);
    model.Bind("player", &m_player);
    model.Bind("title", &m_title);
    model.Bind("version", &m_version);
    model.Bind("message", &m_message);
    model.Bind("weather", &m_weather);
    model.Bind("shaderWork", &m_shaderWork);
    model.Bind("shaderPart", &m_shaderPart);
    model.Bind("shaderCount", &m_shaderCount);
    model.Bind("shaderNote", &m_shaderNote);
    model.Bind("running", &m_running);
    m_career.bind(model);
    m_record.bind(model);
    model.Bind("profiles", &m_profiles);
    model.Bind("online", &m_online);
    model.Bind("remembered", &m_remembered);
    model.Bind("creating", &m_creating);
    model.Bind("again", &m_again);
    model.Bind("solo", &m_solo);
    model.Bind("noMaps", &m_noMaps);
    model.Bind("deleting", &m_deleting);
    model.Bind("renaming", &m_renaming);
    model.Bind("entering", &m_entering);
    model.Bind("playerOnline", &m_playerOnline);
    model.Bind("remember", &m_remember);
    model.Bind("draft", &m_draft);
    model.Bind("secret", &m_secret);
    model.Bind("maps", &m_maps);
    model.Bind("modes", &m_modes);
    model.Bind("sizes", &m_sizes);
    model.Bind("bots", &m_setup.bots);
    model.Bind("mapName", &m_mapName);
    model.Bind("mapText", &m_mapText);
    model.Bind("picture", &m_picture);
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
    model.Bind("loadTeams", &m_loadTeams);
    model.Bind("loadGoal", &m_loadGoal);
    model.Bind("loadStep", &m_loadStep);
    model.Bind("loadLeft", &m_loadLeft);
    model.Bind("loadItem", &m_loadItem);
    model.Bind("loadWork", &m_loadWork);
    model.Bind("workSeen", &m_workSeen);
    model.Bind("workPart", &m_workPart);
    model.Bind("loadFirst", &m_loadFirst);
    model.Bind("percentWhole", &m_percentWhole);
    model.Bind("walls", &m_walls);
    model.Bind("facts", &m_facts);
    model.Bind("leaveTitle", &m_leaveTitle);
    model.Bind("leaveAbout", &m_leaveAbout);
    model.Bind("leavePart", &m_leavePart);
    model.Bind("list", &m_list);
    model.Bind("listText", &m_listText);
    model.Bind("listTab", &m_listTab);
    model.Bind("editing", &m_editing);
    model.Bind("editName", &m_editName);
    model.Bind("modeHelp", &m_modeHelp);
    model.Bind("shuffled", &m_shuffled);
    model.Bind("tip", &m_tip);
    model.Bind("mayArrange", &m_mayArrange);
    model.Bind("percent", &m_percent);
    model.Bind("ready", &m_ready);
    model.Bind("enterIn", &m_enterIn);
    model.Bind("winner", &m_winner);
    model.Bind("roundMap", &m_roundMap);
    model.Bind("roundNext", &m_roundNext);
    model.Bind("roundAuto", &m_roundAuto);
    model.BindEventCallback("roundReady", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { roundReady(); });
    model.BindEventCallback("roundByItself", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.setRoundAuto(!m_roundAuto);
    });
    model.Bind("team0", &m_team0);
    model.Bind("team1", &m_team1);
    model.Bind("side0", &m_side0);
    model.Bind("side1", &m_side1);

    const auto on = [&](const char* name, std::function<void(const Rml::VariantList&)> action) {
        model.BindEventCallback(name, [this, action](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& with) {
            action(with);
            m_next = 0.0;                       // the answer in this very frame
            m_turns = true;
        });
    };
    on("go", [this](const Rml::VariantList& with) { go(word(with, 0)); });
    on("act", [this](const Rml::VariantList& with) { act(word(with, 0)); });
    on("modPick", [this](const Rml::VariantList& with) { pickMod(number(with, 0)); });
    on("modStart", [this](const Rml::VariantList&) {
        if (m_modOther && !m_running)
            m_game.startMod(m_modsHere[m_modPick].path);
    });
    on("arrange", [this](const Rml::VariantList&) { m_arrange(); });
    on("pageAct", [this](const Rml::VariantList& with) { m_game.pageAct(word(with, 0)); });

    on("pickProfile", [this](const Rml::VariantList& with) {
        m_profile = number(with, 0);
        put(m_creating, false, "creating");
        put(m_renaming, false, "renaming");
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
    on("rename", [this](const Rml::VariantList&) {
        for (const ProfileRow& one : m_game.profiles())
            if (one.index == m_profile)
            {
                m_draft = one.name;
                m_model.DirtyVariable("draft");
                put(m_renaming, true, "renaming");
                type("draft");
            }
    });
    on("removeNow", [this](const Rml::VariantList&) {
        put(m_deleting, false, "deleting");
        say(m_game.deleteProfile(m_profile));
        m_profile = -1;
    });
    on("cancel", [this](const Rml::VariantList&) { back(); });

    on("pickMap", [this](const Rml::VariantList& with) {
        closeEntry();
        m_setup.map = word(with, 0);
        if (shownMap() >= 0)
            return;
        for (const MapChoice& map : m_all)
            if (map.path == m_setup.map && map.solo == m_solo)
            {
                chooseMode(m_setup, map.mode);
                return;
            }
    });
    // A map that the bots do not know shows co-operative too, and says why it cannot be chosen.
    on("mode", [this](const Rml::VariantList& with) {
        const std::string mode = word(with, 0);
        for (const MapChoice& map : m_all)
            if (map.path == m_setup.map && map.mode == mode && map.solo == m_solo)
            {
                if (mode != m_setup.mode)
                    chooseMode(m_setup, mode);
                return;
            }
        say("menu.noBotsHere");
    });
    on("players", [this](const Rml::VariantList& with) { m_setup.size = number(with, 0); });
    on("start", [this](const Rml::VariantList&) { startGame(); });
    on("startList", [this](const Rml::VariantList&) { startList(); });
    on("addMap", [this](const Rml::VariantList& with) {        // the event goes on to pickMap; refreshPlay finds its size
        closeEntry();
        m_setup.map = word(with, 0);
        m_adds = true;
    });
    on("listAdd", [this](const Rml::VariantList&) { m_adds = true; });
    on("listPick", [this](const Rml::VariantList& with) { openEntry(number(with, 0)); });
    on("listBack", [this](const Rml::VariantList&) { closeEntry(); });
    on("listEverywhere", [this](const Rml::VariantList&) {
        rulesForList(m_matches, m_setup);
        keepSoon();
    });
    on("listMove", [this](const Rml::VariantList& with) {
        moveInList(m_matches, number(with, 0), number(with, 1));
        keepSoon();
    });
    on("listDrop", [this](const Rml::VariantList& with) {
        dropFromList(m_matches, number(with, 0));
        keepSoon();
    });
    on("listClear", [this](const Rml::VariantList&) {
        m_matches.list.clear();
        m_matches.edited = -1;
        keepSoon();
    });
    on("listShuffle", [this](const Rml::VariantList&) {
        m_matches.shuffled = !m_matches.shuffled;
        keepSoon();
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
    m_card.use(m_model);
    m_rules.use(m_model);
    m_drops.use(m_model);
    m_spawn.use(m_model);
    m_menu.use(m_model);
    m_squad.use(m_model);
    m_arsenal.use(m_model);
    m_command.use(m_model);
    m_help.use(m_model);
}

void Home::loud(int percent)
{
    const int now = m_game.cameraVolume(percent);
    put(m_cameraVolume, Rml::String(std::to_string(now) + "%"), "camVolume");
    put(m_cameraMuted, now <= 0, "camMuted");
}

// ---- moving about ----

void Home::opens() { m_card.begins(); }

void Home::opened(Page page)
{
    m_help.close();
    if (m_page == Page::Squad && page != Page::Squad)
        m_squad.leaves();
    if (m_page == Page::Arsenal && page != Page::Arsenal)
        m_arsenal.leaves();
    if (m_page == Page::Command && page != Page::Command)
        m_command.leaves();
    m_page = page;
    m_card.loaded();
    m_turns = false;
    m_roundTold = m_roundWasOver = m_roundSent = false;
    m_roundSince = Rml::GetSystemInterface()->GetElapsedTime();
    if (page == Page::Loading)
    {
        m_tips.clear();                         // the keys may have changed
        m_factsOf.clear();
        m_wasReady = m_touched = m_prepared = false;
    }
    if (comesIn(page))
        m_spawn.opened();
    else                                        // the next card is of a level that nobody is in yet
    {
        m_card.side(0);
        m_card.places(std::vector<SpawnPlace>(), 0, std::function<void(int)>());
        m_card.people(std::vector<CardPerson>());
        m_card.air(std::vector<CardRing>());
        m_card.jammed(false);
    }
    if (page == Page::Squad)
        m_squad.opened();
    if (page == Page::Arsenal)
        m_arsenal.opened();
    if (page == Page::Command)
        m_command.opened();
    m_next = 0.0;
    m_all.clear();                              // the mod may have changed
    m_layout.clear();
    if (page == Page::Home)
    {
        put(m_view, Rml::String("home"), "view");
        m_againRead = false;
    }
}

// As it begins when it is loaded: not with the man, the squad or the tool that he had when he closed it.
void Home::comesBack()
{
    m_help.close();
    if (m_page == Page::Squad)
    {
        m_squad.leaves();
        m_squad.opened();
    }
    else if (m_page == Page::Arsenal)
    {
        m_arsenal.leaves();
        m_arsenal.opened();
    }
    else if (m_page == Page::Command)
    {
        m_command.leaves();
        m_command.opened();
    }
    m_next = 0.0;
}

void Home::readMatches()
{
    keepMatches();                              // of the profile before, if it is another one now
    m_matches = m_game.matches();
    turnTo(m_matches, !m_solo);
}

// Solo and Multiplayer have each their own maps, list and last match.
void Home::turn(bool solo)
{
    closeEntry();
    if (m_setup.map.empty())
        readMatches();
    else
        m_sides[m_solo] = m_setup;
    m_setup = m_sides[solo].map.empty() ? lastOf(m_matches, !solo) : m_sides[solo];
    m_setup.open = !solo;
    m_layout.clear();                           // its bots are read again
    turnTo(m_matches, !solo);
    put(m_solo, solo, "solo");
    m_model.DirtyVariable("bots");
}

void Home::openEntry(int place)
{
    if (place < 0 || place >= static_cast<int>(m_matches.list.size()))
        return;
    if (m_matches.edited < 0)
        m_own = m_setup;
    m_setup = m_matches.list[place];
    m_setup.open = m_own.open;                                  // the same for the whole list
    m_matches.edited = place;
    m_layout = layoutOf(m_setup);                               // the bots are its own
    m_rules.showTab("match");
}

void Home::closeEntry()
{
    if (m_matches.edited < 0)
        return;
    editList(m_matches, m_setup);
    keepSoon();
    m_matches.edited = -1;
    m_setup = m_own;
    m_layout = layoutOf(m_setup);
    m_rules.showTab("list");
}

void Home::keepMatches()
{
    if (m_keepAt > 0.0)
        m_game.keep(m_matches);
    m_keepAt = 0.0;
}

// The card without the vehicles that the rules leave out; the same one while neither changes.
std::shared_ptr<const MapCard> Home::ruled(const std::shared_ptr<const MapCard>& card, const GameSetup& setup)
{
    using namespace dice::hfe::matchrules;
    if (!card || (setup.rules[Vehicles] == EveryVehicle && setup.rules[VehicleDelay] == 100))
        return card;
    if (card != m_plain || setup.rules[Vehicles] != m_ruledFor[0] || setup.rules[VehicleDelay] != m_ruledFor[1])
    {
        m_plain = card;
        m_ruledFor[0] = setup.rules[Vehicles];
        m_ruledFor[1] = setup.rules[VehicleDelay];
        m_ruled = std::make_shared<const MapCard>(underRules(*card, setup.rules));
    }
    return m_ruled;
}

// Only a map that this mod still has, with bots or players in that size.
void Home::readLastMatch()
{
    m_againRead = true;
    readMatches();
    const GameSetup last = m_matches.last;
    Rml::String again;
    if (!last.map.empty())
    {
        if (m_all.empty())
            m_all = m_game.maps();
        for (const MapChoice& map : m_all)
        {
            if (lower(map.path) != lower(last.map) || map.mode != last.mode || map.solo == last.open
                || std::find(map.sizes.begin(), map.sizes.end(), last.size) == map.sizes.end())
                continue;
            again = map.name + (last.bots && last.botCount >= 0 ? ", " + std::to_string(last.botCount) + " " + m_text("menu.botsShort") : std::string());
            m_last.assign(1, last);
            break;
        }
    }
    turnTo(m_matches, last.open);
    if (m_matches.listWasLast)
    {
        const std::vector<GameSetup> list = playable(matchesOfList(m_matches, last, Rml::Math::RandomInteger(1 << 30)));
        if (list.size() > 1)
        {
            again = listed(static_cast<int>(list.size()));
            m_last = list;
        }
    }
    put(m_again, again, "again");
}

void Home::go(const std::string& where)
{
    const bool matches = where == "solo" || where == "create" || (where == "multi" && m_creates);
    const std::string view = matches ? "play" : where == "multi" ? "servers" : where;
    if (where == "career")
    {
        if (!m_career.there())
            return;
        m_career.opened();
    }
    if (matches)
        turn(where == "solo");
    if (where == "create" || where == "servers")
        m_creates = matches;
    if (view == "servers" && m_source.empty())
    {
        m_source = "inet";
        m_game.browse(m_source);
    }
    m_typeIn.clear();
    m_findsMap = view == "play";
    put(m_view, Rml::String(view), "view");
}

void Home::readMods()
{
    m_modsRead = true;
    m_modsHere = m_game.mods();
    m_mods.clear();
    for (const ModChoice& one : m_modsHere)
    {
        ShownMod shown;
        shown.name = one.name;
        shown.about = one.about;
        shown.version = one.version;
        shown.folder = one.folder;
        shown.now = one.now;
        m_mods.push_back(shown);
    }
    m_model.DirtyVariable("mods");
    put(m_modsThere, m_mods.size() > 1, "modsThere");
    pickMod(0);
}

void Home::pickMod(int at)
{
    if (at < 0 || at >= static_cast<int>(m_modsHere.size()))
        at = -1;
    put(m_modPick, at, "modPicked");
    put(m_modOther, at >= 0 && !m_modsHere[at].now, "modOther");
}

// Once the page has the rows.
void Home::findMap()
{
    Rml::ElementList rows;
    for (int i = 0; i < m_context.GetNumDocuments(); ++i)
        if (Rml::Element* const list = m_context.GetDocument(i)->GetElementById("maps"))
            list->GetElementsByClassName(rows, "pick");
    for (Rml::Element* const row : rows)
        if (row->IsClassSet("chosen") && row->GetBox().GetSize().y > 0.0f)
        {
            row->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Center, Rml::ScrollAlignment::Nearest));
            m_findsMap = false;
        }
}

void Home::act(const std::string& what)
{
    if (what == "options")
        m_options();
    else if (what == "again" && !m_again.empty())
        startMatches(m_last, m_matches.last);
    else if (what == "original")
        m_game.originalMenu();
    else if (what == "quit")
        m_game.quit();
    else if (what == "resume")
        m_game.resume();
    else if (what == "weather")
        m_game.nextWeather();
    else if (what == "leave")
        m_game.leave();
    else if (what == "logout")
    {
        m_profile = -1;
        m_game.logOut();
    }
}

bool Home::turns()
{
    const bool asked[] = { m_turns, m_card.turns(), m_rules.turns() };      // all three, whatever the first says
    m_turns = false;
    return asked[0] || asked[1] || asked[2];
}

bool Home::back()
{
    if (m_help.close())
        return true;
    m_next = 0.0;
    m_turns = true;
    if (m_page == Page::Round)
        roundReady();
    if (m_page == Page::Loading || m_page == Page::Round)
        return true;                            // nowhere to go back to
    if (m_card.back(!comesIn(m_page)))
        return true;
    if (m_page == Page::Spawn || m_page == Page::Arsenal)
        return m_spawn.back();                  // or the pause page opens over it
    if (m_page == Page::Squad)
        return m_spawn.back() || m_squad.back();
    if (m_page == Page::Command)
        return (m_spawn.talks() && m_spawn.back()) || m_command.back() || m_spawn.back();
    if (m_creating || m_deleting || m_renaming || m_asksPassword)
    {
        put(m_creating, false, "creating");
        put(m_renaming, false, "renaming");
        put(m_deleting, false, "deleting");
        put(m_asksPassword, false, "asksPassword");
        return true;
    }
    if (m_view == "play" && m_rules.back())
        return true;
    if (m_view == "play" && m_matches.edited >= 0)
    {
        closeEntry();
        return true;
    }
    if (m_view == "play" || m_view == "servers" || m_view == "career" || m_view == "mods")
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

bool Home::step(int by) { return m_card.step(by); }

void Home::touched()
{
    m_spawn.again();
    if (m_page == Page::Loading && m_ready)
        m_touched = true;
}

bool Home::talkKey(int virtualKey)
{
    if (m_help.isOpen())                        // it lies over the page whose keys these are
        return (virtualKey >= '0' && virtualKey <= '9') || (virtualKey >= 'A' && virtualKey <= 'Z');
    if (m_page == Page::Command && !m_spawn.talks()
        && (virtualKey >= '1' && virtualKey <= '9' ? m_command.number(virtualKey - '0') : m_command.pressed(virtualKey)))
        return true;
    if (m_page == Page::Squad && !m_spawn.talks() && m_squad.pressed(virtualKey))
        return true;
    // On the page of the commander most letters do something of their own; what is left of these three writes.
    const int to = comesIn(m_page) && m_page != Page::Arsenal && !m_spawn.talks() ? m_game.talkKey(virtualKey) : -1;
    if (to < 0)
        return false;
    m_spawn.talk(to);
    return true;
}

bool Home::enters()
{
    if (!comesIn(m_page))
        return false;
    accept();
    return true;
}

void Home::accept()
{
    if (m_help.close())
        return;
    if (m_page == Page::Loading)
    {
        if (m_ready)
            m_game.enter();
    }
    else if (m_page == Page::Round)
        roundReady();
    else if (comesIn(m_page))
        m_spawn.sends() || (m_page == Page::Command && m_command.departs()) ? void() : m_spawn.go(true);
    else if (m_page != Page::Home)
        return;
    else if (m_view == "login")
        loginNow();
    else if (m_view == "play" && m_rules.names())
        m_rules.save();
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

void Home::refresh(Page page, bool still)
{
    giveKeyboard();
    put(m_cameraBroken, m_game.cameraBroken(), "camBroken");
    if (m_findsMap && page == Page::Home && m_view == "play")
        findMap();
    const double now = Rml::GetSystemInterface()->GetElapsedTime();
    m_card.move(still ? 60.0 : now - m_seen);
    m_seen = now;
    if (m_entering && now >= m_enterAt)
        enterProfile();
    if (page == Page::Loading)
        refreshLoading();                       // few frames are drawn then, and each counts
    if (page == Page::Leaving)
    {
        std::string level;
        int percent = 0;
        put(m_leaveTitle, Rml::String(m_text(m_game.leaving(level, percent))), "leaveTitle");
        put(m_leaveAbout, Rml::String(level), "leaveAbout");
        put(m_leavePart, percent, "leavePart");
        put(m_title, Rml::String(m_game.title()), "title");
        return;
    }
    GameSetup setup;
    if (page == Page::Sheet && m_game.sheet(setup))
        m_card.show(m_game.card(setup), 100);
    m_card.clock(comesIn(page) ? m_game.timeLeft() : 0.0);
    if (!comesIn(page))
        m_match.show(m_model, nullptr);
    if (comesIn(page))
    {
        m_spawn.refresh(page == Page::Spawn);
        m_match.show(m_model, &m_spawn.now());
        put(m_tabSquad, m_game.squadPage(), "tabSquad");
        put(m_tabArsenal, m_game.arsenalPage(), "tabArsenal");
        put(m_tabCommand, m_game.commandPage(), "tabCommand");
        put(m_tabbed, m_tabSquad || m_tabArsenal || m_tabCommand, "tabbed");
    }
    if (page == Page::Squad || page == Page::Command)
        loud(-1);
    if (page == Page::Squad)
        m_squad.refresh(m_spawn.now(), now);
    if (page == Page::Arsenal)
        m_arsenal.refresh(m_spawn.now(), now);
    if (page == Page::Command)
        m_command.refresh(m_spawn.now(), now);
    if (now < m_next)
        return;
    m_next = now + 0.15;
    put(m_player, Rml::String(m_game.player()), "player");
    put(m_playerOnline, !m_player.empty() && m_game.playerOnline(), "playerOnline");
    put(m_title, Rml::String(m_game.title()), "title");
    put(m_version, Rml::String(m_game.version()), "version");
    put(m_running, m_game.running(), "running");
    const std::string weather = m_game.weather();
    put(m_weather, Rml::String(weather.empty() ? weather : m_text(weather)), "weather");
    const ShaderWork made = page == Page::Home && !m_running ? m_game.shaderWork() : ShaderWork();
    m_turns = m_turns || (made.stage != ShaderWork::None) != m_shaderWork;
    put(m_shaderWork, made.stage != ShaderWork::None, "shaderWork");
    if (m_shaderWork)
    {
        put(m_shaderPart, made.percent(), "shaderPart");
        put(m_shaderCount, Rml::String(made.count()), "shaderCount");
        put(m_shaderNote, Rml::String(m_text(made.stage == ShaderWork::Listing ? "shaders.listing" : made.stage == ShaderWork::Paused ? "shaders.paused" : "shaders.play")), "shaderNote");
    }
    if (!m_message.empty() && now > m_messageUntil)
    {
        put(m_message, Rml::String(), "message");
        m_turns = true;
    }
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
    if (m_player.empty() != (m_view == "login"))
    {
        put(m_view, Rml::String(m_player.empty() ? "login" : "home"), "view");
        m_turns = true;
    }
    if (m_view == "home" && !m_againRead && !m_running)
        readLastMatch();
    if (m_view == "home" && !m_modsRead && !m_running)
        readMods();
    if (m_view == "mods" && m_running)
        go("home");
    if ((m_view == "home" || m_view == "career") && !m_career.refresh(m_model, m_player) && m_view == "career")
        go("home");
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
    if (m_renaming)
    {
        const std::string failed = m_game.renameProfile(m_profile, m_draft);
        if (!failed.empty())
            return say(failed);
        put(m_renaming, false, "renaming");
        m_draft.clear();
        m_model.DirtyVariable("draft");
        return;
    }
    if (m_profile < 0 || m_entering)
        return;
    put(m_entering, true, "entering");
    m_enterAt = Rml::GetSystemInterface()->GetElapsedTime() + 0.25;
}

void Home::enterProfile()
{
    put(m_entering, false, "entering");
    say(m_game.login(m_profile, m_secret, m_remember));
    m_secret.clear();
    m_model.DirtyVariable("secret");
}

// ---- a game on this computer ----

int Home::shownMap() const
{
    for (size_t i = 0; i < m_all.size(); ++i)
        if (m_all[i].path == m_setup.map && m_all[i].mode == m_setup.mode && m_all[i].solo == m_solo)
            return static_cast<int>(i);
    return -1;
}

// In Solo a map is chosen by its size, whichever of its layouts has it.
std::vector<int> Home::sizes() const { return sizesOf(m_setup.map); }

std::vector<int> Home::sizesOf(const std::string& path) const
{
    std::vector<int> all;
    for (const MapChoice& map : m_all)
        if (map.path == path && map.solo == m_solo && (m_solo || map.mode == m_setup.mode))
            all.insert(all.end(), map.sizes.begin(), map.sizes.end());
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    return all;
}

// The one that the game takes for that size, where the level has it there; else the first that has it.
std::string Home::modeOfSize() const
{
    const std::string usual = m_setup.size <= 16 ? "sp1" : m_setup.size <= 32 ? "sp2" : "sp3";
    std::string found;
    for (const MapChoice& map : m_all)
        if (map.solo && map.path == m_setup.map && has(map.sizes, m_setup.size) && (found.empty() || map.mode == usual))
            found = map.mode;
    return found;
}

std::string Home::modeName(const GameSetup& setup) const { return m_text(setup.open || ofSolo(setup.mode) ? "mode." + setup.mode : "mode.solo"); }

std::string Home::layoutOf(const GameSetup& setup) { return setup.map + "/" + setup.mode + "/" + std::to_string(setup.size); }

void Home::refreshPlay()
{
    if (m_all.empty())
        m_all = m_game.maps();
    if (shownMap() < 0)
    {
        // Another mode of the map, else the first map that can be played with bots.
        const MapChoice* first = nullptr;
        for (const MapChoice& map : m_all)
            if (map.solo == m_solo && (!first || (!m_solo && first->mode != kCoop && map.mode == kCoop)))
                first = &map;
        for (const MapChoice& map : m_all)
            if (map.solo == m_solo && lower(map.path) == lower(m_setup.map))
            {
                first = &map;
                break;
            }
        m_setup.map = first ? first->path : std::string();
        if (first)
            chooseMode(m_setup, first->mode);
    }
    const std::vector<int> offered = sizes();
    if (!offered.empty() && !has(offered, m_setup.size))
        m_setup.size = nearest(offered, m_setup.size);
    if (m_solo && shownMap() >= 0 && !has(m_all[shownMap()].sizes, m_setup.size))
        chooseMode(m_setup, modeOfSize());
    // Each map has bots of its own: Matches::maps.
    const std::string layout = layoutOf(m_setup);
    if (layout != m_layout)
    {
        m_layout = layout;
        recallBots(m_matches, m_setup);
    }
    const bool changed = editList(m_matches, m_setup);
    const bool added = m_adds && !offered.empty() && addToList(m_matches, m_setup);
    if (added || changed)
        keepSoon();
    if (added)
        m_rules.showTab("list");
    m_adds = false;
    refreshList();
    if (m_botsShown != m_setup.bots)
        m_model.DirtyVariable("bots");
    m_botsShown = m_setup.bots;

    std::vector<Named> maps, modes, sizeNames;
    for (const MapChoice& map : m_all)
    {
        if (map.solo != m_solo)
            continue;
        if (maps.empty() || maps.back().name != map.path)
        {
            std::string all;                    // the sizes that it has in the mode of the page
            for (const int size : sizesOf(map.path))
                all += (all.empty() ? "" : "  \xC2\xB7  ") + std::to_string(size);
            maps.push_back({ map.path, map.name, all.empty() ? m_text(m_setup.mode + ".missing") : all + " " + m_text("load.players"), map.path == m_setup.map });
        }
        if (map.path == m_setup.map && (!m_solo || has(map.sizes, m_setup.size)))
            modes.push_back({ map.mode, m_text("mode." + map.mode), "", map.mode == m_setup.mode });
    }
    if (m_solo && modes.size() < 2)             // the size says it all
        modes.clear();
    if (!m_solo && !modes.empty() && modes[0].name != kCoop)        // pale: the bots do not know this map
        modes.insert(modes.begin(), Named{ kCoop, m_text(std::string("mode.") + kCoop), "off", false });
    for (const int size : offered)
        sizeNames.push_back({ std::to_string(size), std::to_string(size), "", size == m_setup.size });
    put(m_noMaps, maps.empty(), "noMaps");
    const std::string help = "mode." + (m_solo ? std::string("solo") : m_setup.mode) + ".help";
    put(m_modeHelp, Rml::String(m_text(help) == help ? std::string() : m_text(help)), "modeHelp");
    const std::shared_ptr<const MapCard> card = shownMap() < 0 ? std::shared_ptr<const MapCard>() : m_game.card(m_setup);
    m_card.show(ruled(card, m_setup), m_setup.tickets);
    const std::string sides[2] = { card && !card->team[0].empty() ? m_card.teamName(card->team[0]) : std::string(),
                                   card && !card->team[1].empty() ? m_card.teamName(card->team[1]) : std::string() };
    m_rules.show(card.get(), sides, m_game.standard("downTime"), m_game.standard("startDelay"), m_view == "play" ? m_game.assetsOfMod() : std::vector<AssetOffer>(), m_matches.edited >= 0);
    const double time = Rml::GetSystemInterface()->GetElapsedTime();
    if (m_rules.types())
        type("configName");
    m_drops.show(card.get(), sides, m_view == "play" && m_rules.tab() == "command");
    if (int(m_rules.changed()) | int(m_drops.changed()))            // both, whatever the first says
        m_keepAt = time + 1.0;
    else if (m_keepAt > 0.0 && time > m_keepAt)
        keepMatches();
    if (replace(m_maps, maps)) m_model.DirtyVariable("maps");
    if (replace(m_modes, modes)) m_model.DirtyVariable("modes");
    if (replace(m_sizes, sizeNames)) m_model.DirtyVariable("sizes");

    const int place = shownMap();
    put(m_mapName, place < 0 ? Rml::String() : Rml::String(m_all[place].name), "mapName");
    put(m_mapText, place < 0 ? Rml::String() : Rml::String(m_all[place].description), "mapText");
    put(m_picture, picture(place < 0 ? std::string() : m_all[place].picture), "picture");
}

void Home::keepSoon()
{
    m_keepAt = Rml::GetSystemInterface()->GetElapsedTime() + 1.0;
    m_next = 0.0;
}

// Those that this mod still has, with bots if there are to be some.
std::vector<GameSetup> Home::playable(const std::vector<GameSetup>& matches)
{
    if (m_all.empty())
        m_all = m_game.maps();
    std::vector<GameSetup> fine;
    for (const GameSetup& one : matches)
        for (const MapChoice& map : m_all)
        {
            if (lower(map.path) == lower(one.map) && map.mode == one.mode && map.solo != one.open && has(map.sizes, one.size))
            {
                fine.push_back(one);
                break;
            }
        }
    return fine;
}

Rml::String Home::listed(int count, const char* one, const char* more) const
{
    std::string text = m_text(count == 1 ? one : more);
    const size_t at = text.find('#');
    if (at != std::string::npos)
        text.replace(at, 1, std::to_string(count));
    return text;
}

void Home::refreshList()
{
    std::vector<Named> rows;
    int fine = 0;
    for (size_t i = 0; i < m_matches.list.size(); ++i)
    {
        const GameSetup& one = m_matches.list[i];
        std::string name = one.map;
        for (const MapChoice& map : m_all)
            if (lower(map.path) == lower(one.map))
                name = map.name;
        const bool plays = !playable(std::vector<GameSetup>(1, one)).empty();
        fine += plays;
        if (static_cast<int>(i) == m_matches.edited)
            put(m_editName, Rml::String(std::to_string(i + 1) + ".  " + name), "editName");
        rows.push_back({ std::to_string(i), std::to_string(i + 1) + ".  " + name,
                         plays ? rulesTold(one) : modeName(one) + " " + std::to_string(one.size) + ", " + m_text("list.cannot"),
                         static_cast<int>(i) == m_matches.edited });
    }
    put(m_editing, m_matches.edited >= 0, "editing");
    if (replace(m_list, rows))
        m_model.DirtyVariable("list");
    put(m_listText, fine ? Rml::String(m_text("list.start") + " (" + listed(fine) + ")") : Rml::String(), "listText");
    put(m_listTab, rows.empty() ? Rml::String(m_text("rule.tab.list")) : Rml::String(m_text("rule.tab.list") + " \xC2\xB7 " + std::to_string(rows.size())),
        "listTab");
    put(m_shuffled, m_matches.shuffled, "shuffled");
}

std::string Home::rulesTold(const GameSetup& setup) const
{
    using namespace dice::hfe::matchrules;
    const dice::hfe::matchrules::Rules standard;
    const std::string dot = "  \xC2\xB7  ";
    std::string told = modeName(setup) + " " + std::to_string(setup.size);
    if (setup.bots)
    {
        told += dot + (setup.botCount < 0 ? m_text("list.botsOfMap") : std::to_string(setup.botCount) + " " + m_text("menu.botsShort"));
        const int one = setup.rules[LevelOne], two = setup.rules[LevelTwo];
        if (one >= 0 || two >= 0)
        {
            const std::string names[] = { m_text(one < 0 ? "rule.default" : "level." + std::to_string(one)), m_text(two < 0 ? "rule.default" : "level." + std::to_string(two)) };
            told += ", " + names[0] + (one == two ? std::string() : " / " + names[1]);
        }
        if (setup.rules[Range] != standard[Range])
            told += ", " + m_text("list.range") + " " + std::to_string(setup.rules[Range]) + " %";
    }
    if (setup.tickets != 100)
        told += dot + std::to_string(setup.tickets) + " % " + m_text("list.tickets");
    if (setup.minutes)
        told += dot + std::to_string(setup.minutes) + " min";
    told += dot + std::string(listed(setup.rules[Rounds], "list.round", "list.rounds"));
    for (const Rule rule : { Vehicles, Weather, Kits })
        if (setup.rules[rule] != standard[rule])
            told += dot + m_text(std::string("rule.") + offer(rule).name + std::to_string(setup.rules[rule]));
    if (setup.rules[SpawnTime] != standard[SpawnTime])
        told += dot + m_text("rule.spawnTime") + " " + std::to_string(setup.rules[SpawnTime]) + " s";
    if (setup.rules[Realistic])
        told += dot + m_text("rule.realistic");
    if (setup.rules[HurtSoldiers] || setup.rules[HurtVehicles] || setup.rules[BlastSoldiers] || setup.rules[BlastVehicles])
        told += dot + m_text("list.friendly");
    return told;
}

// `last` is what the page opens on the next time, and whose rules the list has when it is started again.
void Home::startMatches(const std::vector<GameSetup>& matches, const GameSetup& last)
{
    const std::string refusal = m_game.create(matches);
    if (refusal.empty())
    {
        const GameSetup kept = last;                            // it may be the one that is replaced
        played(m_matches, kept);
        m_matches.listWasLast = matches.size() > 1;
        m_keepAt = 1.0;
        keepMatches();
    }
    say(refusal);
}

void Home::startGame()
{
    if (sizes().empty())
        return say("menu.chooseMap");
    startMatches(std::vector<GameSetup>(1, m_setup), m_setup);
}

void Home::startList()
{
    const std::vector<GameSetup> list = playable(matchesOfList(m_matches, m_setup, Rml::Math::RandomInteger(1 << 30)));
    if (list.empty())
        return say("list.empty");
    startMatches(list, list.size() > 1 ? m_setup : list[0]);
}

// ---- servers ----

void Home::refreshServers()
{
    std::vector<Named> sources;
    for (const std::string& name : contents().list("servers.from"))
        sources.push_back({ name, m_text("menu." + name), "", m_source == name });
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
        if (++fitting > contents().whole("servers.most"))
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
        m_joined = row;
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
    m_joined = ServerRow();
    say(m_game.join(address, port, 29900, m_password));
    m_password.clear();
    m_model.DirtyVariable("password");
}

// ---- between two maps ----

void Home::refreshLoading()
{
    Loading now = m_game.loading();
    if (now.ready && !m_prepared)
    {
        m_prepared = true;
        if (m_game.makesPictures())
            now = m_game.loading();
    }
    put(m_loadMap, Rml::String(now.map), "loadMap");
    put(m_loadMode, Rml::String(now.mode.empty() ? std::string() : m_text(now.mode)), "loadMode");
    put(m_loadText, Rml::String(now.description.empty() ? now.welcome : now.description), "loadText");
    put(m_percent, static_cast<float>(std::floor(now.progress * 5000.0) / 50.0), "percent");
    put(m_percentWhole, static_cast<int>(now.progress * 100.0), "percentWhole");
    put(m_ready, now.ready, "ready");

    if (now.ready && !m_wasReady)
    {
        m_readySince = Rml::GetSystemInterface()->GetElapsedTime();
        m_nextFacts = 0.0;                          // with the pictures that were made meanwhile
        m_turns = true;
        m_game.loaded();
    }
    m_wasReady = now.ready;
    int enterIn = 0;
    if (now.ready && !m_touched && m_game.entersAlone())
    {
        const double left = contents().number("loading.entersAfter") - (Rml::GetSystemInterface()->GetElapsedTime() - m_readySince);
        enterIn = static_cast<int>(std::ceil(left));
        if (left <= 0.0)
        {
            m_touched = true;                       // asked once
            m_game.enter();
        }
        else if (enterIn != m_enterIn)
            m_game.countDown();
    }
    put(m_enterIn, std::max(0, enterIn), "enterIn");

    // The names of the files run by: ten in a second can be followed, sixty cannot.
    const double moment = Rml::GetSystemInterface()->GetElapsedTime();
    if (moment >= m_nextItem)
    {
        m_nextItem = moment + 0.1;
        std::string item = now.item;
        if (!item.empty() && now.count)
            item += "   " + std::to_string(now.count) + (now.usual >= now.count ? " / " + std::to_string(now.usual) : std::string());
        put(m_loadItem, Rml::String(now.ready ? std::string() : item), "loadItem");

        // What is made only once for this map: it says so while it lasts, and that it is there for a moment after.
        if (!now.work.empty() || !m_workName.empty())
        {
            const bool over = now.work.empty();
            std::string name = lower(over ? m_workName : now.work);
            put(m_loadWork, Rml::String(m_text("load.work." + name + (over ? ".done" : ""))), "loadWork");
            put(m_workPart, over ? 100 : static_cast<int>(now.workPart * 100.0), "workPart");
            m_workName = now.work;
            m_workUntil = moment + 1.5;
        }
        put(m_workSeen, moment < m_workUntil, "workSeen");
    }

    // The rest changes a few times in a load; the bar alone moves in every frame.
    const double time = Rml::GetSystemInterface()->GetElapsedTime();
    if (time < m_nextFacts && now.map == m_factsOf)
        return;
    if (now.map != m_factsOf)
        m_loadOpened = time;
    m_nextFacts = time + 0.25;
    m_factsOf = now.map;

    m_card.show(now.own ? ruled(now.card, now.setup) : now.card, now.own ? now.setup.tickets : now.ticketRatio);
    std::vector<Named> walls, facts;
    if (now.pictures != m_wallsOf)
    {
        m_wallsOf = now.pictures;
        m_wallsFrom = time;
    }
    const double since = time - m_wallsFrom;
    const size_t seen = now.pictures.empty() ? 0 : static_cast<size_t>(since / 6.0) % now.pictures.size();
    // Each is read shortly before its turn: four at once held up the first page by half a second and take 80 MB.
    const size_t read = static_cast<size_t>((since + 1.5) / 6.0) + 1;
    for (size_t i = 0; i < now.pictures.size() && i < read; ++i)
        walls.push_back({ picture(now.pictures[i]), "", since > 3.0 ? "moves" : "", i == seen });
    while (walls.size() < m_walls.size())               // the views of the page ask for each one that was there once
        walls.push_back({ "none", "", "", false });
    if (replace(m_walls, walls))
        m_model.DirtyVariable("walls");

    put(m_loadTeams, Rml::String(now.team[0].empty() || now.team[1].empty() ? std::string()
                                 : m_card.teamName(now.team[0]) + "  " + m_text("load.against") + "  " + m_card.teamName(now.team[1])), "loadTeams");
    put(m_loadGoal, Rml::String(now.goal), "loadGoal");
    const auto fact = [&facts, this](const char* label, const std::string& value) { facts.push_back({ m_text(label), value, "", false }); };
    if (now.size > 0)
    {
        if (now.places > 1)
            fact("load.list", std::to_string(now.place) + " / " + std::to_string(now.places) + ", " + m_text("load.next") + " " + now.next);
        fact("load.size", std::to_string(now.size) + " " + m_text("load.players"));
    }
    if (now.own)
    {
        using namespace dice::hfe::matchrules;
        const dice::hfe::matchrules::Rules& rules = now.setup.rules;
        if (now.setup.bots)
        {
            // What the level and the mod say where the player has chosen nothing.
            const Defaults map = now.card ? now.card->defaults : Defaults();
            const int count = now.setup.botCount < 0 ? map.bots : now.setup.botCount, one = rules[LevelOne] < 0 ? map.level[0] : rules[LevelOne],
                      two = rules[LevelTwo] < 0 ? map.level[1] : rules[LevelTwo];
            fact("load.bots", count < 0 ? m_text("rule.default") : std::to_string(count));
            const std::string levels[] = { m_text(one < 0 ? "rule.default" : "level." + std::to_string(one)), m_text(two < 0 ? "rule.default" : "level." + std::to_string(two)) };
            fact("load.skill", levels[0] == levels[1] ? levels[0] : levels[0] + " / " + levels[1]);
        }
        fact("load.minutes", now.setup.minutes ? std::to_string(now.setup.minutes) + " min" : m_text("menu.noLimit"));
        const std::string own[] = { now.card ? Card::ticketsOf(*now.card, 0, now.setup.tickets) : std::string(),
                                    now.card ? Card::ticketsOf(*now.card, 1, now.setup.tickets) : std::string() };
        if (!own[0].empty() && !own[1].empty())
            fact("load.tickets", own[0] == own[1] ? own[0] : own[0] + " / " + own[1]);
        const bool hurts = rules[HurtSoldiers] || rules[HurtVehicles] || rules[BlastSoldiers] || rules[BlastVehicles] || rules[Mines];
        fact("load.friendly", m_text(hurts ? "load.yes" : "load.no"));
        if (rules[Vehicles] != EveryVehicle)
            fact("load.vehicles", m_text("rule.vehicles" + std::to_string(rules[Vehicles])));
        if (rules[Realistic])
            fact("load.realistic", m_text("load.yes"));
    }
    else
    {
        if (!now.welcome.empty() && !now.description.empty())
            fact("load.server", now.welcome);
        if (m_joined.places > 0)
        {
            fact("load.online", std::to_string(m_joined.players) + " / " + std::to_string(m_joined.places));
            fact("load.ping", std::to_string(m_joined.ping) + " ms");
        }
    }
    if (const Tally* const tally = tallyOf(m_matches, now.level))
    {
        std::string told = m_text("load.tallyOf");
        for (const int number : { tally->played, tally->won, tally->best })
            if (told.find('#') != std::string::npos)
                told.replace(told.find('#'), 1, std::to_string(number));
        fact("load.tally", told);
    }
    if (replace(m_facts, facts))
        m_model.DirtyVariable("facts");

    const std::string step = now.phase.empty() ? std::string() : m_text("step." + now.phase);
    const bool fromAbove = now.minimapPart >= 0.0;
    std::string taken = fromAbove ? m_text("load.minimap") : now.pictureOf ? m_text("load.picture") : std::string();
    if (taken.find('#') != std::string::npos)
        taken.replace(taken.find('#'), 1, fromAbove ? std::to_string(static_cast<int>(now.minimapPart * 100.0)) + " %"
                                                    : std::to_string(now.picture) + " / " + std::to_string(now.pictureOf));
    put(m_loadStep, Rml::String(!taken.empty() ? taken : now.ready ? m_text("load.ready") : step == "step." + now.phase ? m_text("load.step") : step), "loadStep");
    const int left = static_cast<int>(std::ceil(now.secondsLeft));
    std::string text = left > 0 && !now.ready ? m_text("load.left") : std::string();
    if (text.find('#') != std::string::npos)
        text.replace(text.find('#'), 1, std::to_string(left));
    put(m_loadLeft, Rml::String(text), "loadLeft");
    put(m_loadFirst, Rml::String(now.firstTime && !now.ready ? m_text("load.first") : std::string()), "loadFirst");

    if (m_tips.empty())
        readTips();
    if (!m_tips.empty())
        put(m_tip, m_tips[static_cast<size_t>((time - m_loadOpened) / 8.0) % m_tips.size()], "tip");
}

// tip.1, tip.2 and so on, "{jump}" being the key of that action. Another one comes first at each load.
void Home::readTips()
{
    for (int i = 1; ; ++i)
    {
        const std::string name = "tip." + std::to_string(i);
        std::string text = m_text(name);
        if (text == name)
            break;
        bool whole = true;
        for (size_t at; whole && (at = text.find('{')) != std::string::npos;)
        {
            const size_t end = text.find('}', at);
            std::string key = end == std::string::npos ? std::string() : m_game.keyOf(text.substr(at + 1, end - at - 1));
            if (!key.empty() && key[0] == '@')
                key = m_text(key.substr(1));
            whole = !key.empty();                       // no key for it: this tip is not told
            if (whole)
                text.replace(at, end + 1 - at, key);
        }
        if (whole)
            m_tips.push_back(text);
    }
    if (!m_tips.empty())
        std::rotate(m_tips.begin(), m_tips.begin() + static_cast<long>(std::time(nullptr) % static_cast<long long>(m_tips.size())), m_tips.end());
}

void Home::roundReady()
{
    m_game.say("play");
    m_roundSent = true;
    m_game.roundReady();
}

void Home::refreshRound()
{
    const Round round = m_game.round();
    std::string next = m_text(round.over && round.seconds > 0 ? "round.next" : "round.runs");
    const size_t number = next.find('#');
    if (number != std::string::npos)
        next.replace(number, 1, std::to_string(round.seconds));
    put(m_roundNext, Rml::String(next), "roundNext");
    put(m_roundAuto, m_game.roundAuto(), "roundAuto");
    // Never before the next round has begun: until then the scores are what there is to see.
    const double shown = Rml::GetSystemInterface()->GetElapsedTime() - m_roundSince;
    m_roundWasOver = m_roundWasOver || round.over;
    if (m_roundAuto && !m_roundSent && !round.over && shown > (m_roundWasOver ? contents().number("round.leavesWhenNext") : contents().number("round.leavesAfter")))
    {
        m_roundSent = true;
        m_game.roundReady();
    }
    // As the other pages call them; a side of a mod that they do not know has its name from the game.
    std::string sideNames[2];
    for (int t = 0; t < 2; ++t)
    {
        const std::string own = round.side[t].empty() ? std::string() : m_card.teamName(round.side[t]);
        sideNames[t] = own.empty() || own == round.side[t] ? round.team[t] : own;
    }
    const std::string winner = round.winner == 1 || round.winner == 2 ? sideNames[round.winner - 1] : std::string();
    std::string text = m_text(winner.empty() ? "menu.draw" : "menu.winner");
    const size_t at = text.find('#');
    if (at != std::string::npos)
        text.replace(at, 1, winner);
    put(m_winner, Rml::String(text), "winner");
    put(m_roundMap, Rml::String(round.map), "roundMap");
    put(m_team0, Rml::String(sideNames[0]), "team0");
    put(m_team1, Rml::String(sideNames[1]), "team1");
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
    if (!m_roundTold && !round.level.empty())
        for (int t = 0; t < 2; ++t)
            for (const RoundPlayer& one : round.players[t])
                if (one.local)
                {
                    m_roundTold = true;
                    m_matches = m_game.matches();       // the profile may be another one than the page has read
                    addToTally(m_matches, round.level, round.winner == t + 1, one.score);
                    m_keepAt = 1.0;
                    keepMatches();
                }
    if (replace(m_side0, sides[0])) m_model.DirtyVariable("side0");
    if (replace(m_side1, sides[1])) m_model.DirtyVariable("side1");
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
