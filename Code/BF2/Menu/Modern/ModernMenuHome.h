// [CHOSEN, not recovered] docs/modern-menu.md. The pages around a game: main menu, pause, loading and end of a round. Part of
// ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_HOME_H
#define MENU_MODERN_HOME_H

#include "ModernMenuGame.h"
#include "ModernMenuUi.h"

#include <RmlUi/Core.h>

#include <functional>

namespace modernmenu {

struct Named                                // an entry of a list, or one of a few choices
{
    Rml::String name, label, note;
    bool        chosen = false;
};

struct ShownServer
{
    Rml::String name, map, mode, players, ping;
    int         place = 0;
    bool        locked = false, favourite = false, playable = true, chosen = false;
};

struct ShownPlayer
{
    Rml::String name, score, team, kills, deaths;
    bool        local = false, commander = false;
};

class Home
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    // `options` opens the options page.
    Home(Rml::Context& context, Game& game, Text text, std::function<void()> options);

    void opened(Page page);                 // its document was loaded
    void refresh(Page page);                // before every frame
    bool back();                            // Escape. False when there is nothing to go back from
    void accept();                          // Enter, when nothing on the page took it

private:
    void bind();
    void go(const std::string& view);
    void act(const std::string& what);
    void say(const std::string& textName);
    void refreshLogin();
    void refreshPlay();
    void refreshServers();
    void refreshLoading();
    void refreshRound();
    void loginNow();
    void startGame();
    void readLastMatch();
    void joinNow();
    void connectNow();
    int  shownMap() const;                  // its place in m_maps
    std::vector<int> sizes() const;

    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
    }

    Rml::Context&         m_context;
    Game&                 m_game;
    Text                  m_text;
    std::function<void()> m_options;
    Rml::DataModelHandle  m_model;
    double                m_next = 0.0;
    double                m_messageUntil = 0.0;

    // ---- what the pages show ----
    void type(const char* field) { m_typeIn = field; }
    void giveKeyboard();

    bool        m_againRead = false;
    GameSetup   m_last;
    Rml::String m_again;                    // its map and bots, for the main menu; empty: none
    std::string m_typeIn;                   // the field that takes the keyboard once the page shows it
    Rml::String m_view = "home", m_player, m_title, m_version, m_message;
    bool        m_running = false;

    std::vector<Named> m_profiles;
    int                m_profile = -1;      // index of the game's list
    bool               m_online = false, m_remembered = false, m_creating = false, m_deleting = false, m_remember = false;
    Rml::String        m_draft, m_secret;

    std::vector<MapChoice> m_all;           // every map in every mode
    std::vector<Named>     m_maps, m_modes, m_sizes, m_skills, m_minutes, m_tickets;
    GameSetup              m_setup;
    bool                   m_setupRead = false;
    Rml::String            m_mapName, m_mapText, m_picture = "none";
    int                    m_bots = 16, m_botsMost = 63;

    std::vector<Named>       m_sources;
    std::vector<ServerRow>   m_serverRows;
    std::vector<ShownServer> m_servers;
    long long                m_serversSeen = -1;
    std::string              m_source, m_chosenServer;
    Rml::String              m_search, m_address, m_password, m_serverState;
    bool                     m_hideEmpty = false, m_hideFull = false, m_asksPassword = false, m_serverChosen = false;
    Rml::String              m_filtered;    // the filters the shown list was made with

    Page        m_page = Page::Home;        // of the document that is shown
    Rml::String m_loadMap, m_loadMode, m_loadText, m_loadPicture = "none";
    int         m_percent = 0;
    bool        m_ready = false;

    Rml::String              m_winner, m_roundMap, m_team0, m_team1;
    std::vector<ShownPlayer> m_side0, m_side1;
};

} // namespace modernmenu

#endif // MENU_MODERN_HOME_H
