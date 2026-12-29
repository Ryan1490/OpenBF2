// [CHOSEN, not recovered] docs/modern-menu.md. The pages around a game: main menu, pause, loading and end of a round. Part of
// ModernMenuUi.cpp's side (C++17, RmlUi).
#ifndef MENU_MODERN_HOME_H
#define MENU_MODERN_HOME_H

#include "ModernMenuCard.h"
#include "ModernMenuCareerPage.h"
#include "ModernMenuDrops.h"
#include "ModernMenuHelp.h"
#include "ModernMenuMatch.h"
#include "ModernMenuRecord.h"
#include "ModernMenuGame.h"
#include "ModernMenuRules.h"
#include "ModernMenuSpawn.h"
#include "ModernMenuArsenal.h"
#include "ModernMenuCommand.h"
#include "ModernMenuSquad.h"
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

    // `options` opens the options page; `arrange` lets the player arrange the one that is there.
    Home(Rml::Context& context, Game& game, Text text, std::function<void()> options, std::function<void()> arrange);

    void opens();                           // before a page is read
    void opened(Page page);                 // its document was loaded
    void comesBack();                       // it is there still, and the game had the screen meanwhile
    void mayArrange(bool may) { put(m_mayArrange, may, "mayArrange"); }
    void refresh(Page page, bool still);    // before every frame; `still`: the player wants no movement
    bool turns();                           // much of the page changes at one stroke with this picture; asked once
    bool back();                            // Escape. False when there is nothing to go back from
    bool step(int by);                      // the arrows to the side: from a photo to the next. False when none has the screen
    void touched();                         // a key or a button: the player is here, nothing enters alone
    bool enters();                              // Enter on a page from which he comes in: false on the others
    void accept();                          // Enter, when nothing on the page took it
    bool talkKey(int virtualKey);           // the player's key to write to the others, on the page of the spawn

private:
    void bind();
    void go(const std::string& where);
    void turn(bool solo);                   // the page of matches is that of Solo, or that of Multiplayer
    void act(const std::string& what);
    void say(const std::string& textName);
    void refreshLogin();
    void refreshPlay();
    void findMap();
    void refreshServers();
    void refreshLoading();
    void refreshRound();
    void roundReady();                          // the button of that page, Enter, Space and Escape
    void loginNow();
    void enterProfile();
    void startGame();
    void startList();
    void startMatches(const std::vector<GameSetup>& matches, const GameSetup& last);
    void refreshList();
    void keepSoon();
    std::vector<GameSetup> playable(const std::vector<GameSetup>& matches);
    void openEntry(int place);              // of the list: the page shows its rules, and changes those alone
    void closeEntry();                      // the page has its own again
    std::string rulesTold(const GameSetup& setup) const;        // "Coop, 64, 40 bots, 2 rounds", what differs from the usual
    Rml::String listed(int count, const char* one = "list.one", const char* more = "list.count") const;     // "3 cartes"
    static std::string layoutOf(const GameSetup& setup);
    void readLastMatch();
    void readMatches();
    void keepMatches();                     // writes them when something has changed
    std::shared_ptr<const MapCard> ruled(const std::shared_ptr<const MapCard>& card, const GameSetup& setup);
    void readTips();
    void joinNow();
    void connectNow();
    int  shownMap() const;                  // its place in m_maps
    std::vector<int> sizes() const, sizesOf(const std::string& path) const;
    std::string modeOfSize() const;         // of Solo: the layout for the size that is chosen
    std::string modeName(const GameSetup& setup) const;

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
    std::function<void()> m_arrange;
    bool                  m_mayArrange = false;
    Card                  m_card;
    Spawn                 m_spawn;
    RecordBlock           m_record;         // of a man: on the pages of the squad and of the commander
    MapMenu               m_menu;
    SquadPage             m_squad;
    ArsenalPage           m_arsenal;
    CommandPage           m_command;
    HelpSheet             m_help;               // over either of these two
    MatchBar              m_match;              // on all four of them
    CareerPage            m_career;
    Rml::String           m_cameraVolume = "70%";
    bool                  m_cameraMuted = false, m_cameraBroken = false;
    int                   m_cameraBefore = 70;          // as loud as it was before he took it away
    void                  loud(int percent);            // -1: as it is
    bool                  m_tabbed = false;         // the page of the spawn has one beside it
    bool                  m_tabSquad = false, m_tabArsenal = false, m_tabCommand = false;
    static bool comesIn(Page page) { return page == Page::Spawn || page == Page::Squad || page == Page::Arsenal || page == Page::Command; }
    Rml::DataModelHandle  m_model;
    double                m_next = 0.0;
    double                m_seen = 0.0;     // the time of the last frame
    bool                  m_turns = false;
    double                m_messageUntil = 0.0;

    // ---- what the pages show ----
    void type(const char* field) { m_typeIn = field; }
    void giveKeyboard();

    bool        m_againRead = false;
    std::vector<GameSetup> m_last;          // what is played again: a match, or a list of maps
    Rml::String m_again;                    // its map and bots, for the main menu; empty: none
    std::string m_typeIn;                   // the field that takes the keyboard once the page shows it
    struct ShownMod { Rml::String name, about, version, folder; bool now = false; };
    std::vector<ModChoice> m_modsHere;      // read as the main menu opens
    std::vector<ShownMod>  m_mods;
    int                    m_modPick = -1;
    bool                   m_modsRead = false, m_modsThere = false, m_modOther = false;         // there is more than one; the chosen one is not the one that plays
    void readMods();
    void pickMod(int at);
    Rml::String m_view = "home", m_player, m_title, m_version, m_message, m_weather;
    Rml::String m_shaderCount, m_shaderNote;    // what the engine makes meanwhile
    int         m_shaderPart = 0;               // in percent
    bool        m_shaderWork = false;
    bool        m_running = false;

    std::vector<Named> m_profiles;
    int                m_profile = -1;      // index of the game's list
    bool               m_online = false, m_remembered = false, m_creating = false, m_deleting = false, m_renaming = false, m_remember = false;
    bool               m_entering = false, m_playerOnline = false;
    double             m_enterAt = 0.0;     // the page is seen to go before the game stands still over the files of the profile
    Rml::String        m_draft, m_secret;

    std::vector<MapChoice> m_all;           // every map in every mode
    std::vector<Named>     m_maps, m_modes, m_sizes;
    GameSetup              m_setup;
    Matches                m_matches;
    Rules                  m_rules;
    DropsPanel             m_drops;
    std::string            m_layout;        // whose bots m_setup has
    std::vector<Named>     m_list;          // name: its place
    Rml::String            m_listText, m_listTab, m_editName, m_modeHelp;
    bool                   m_editing = false, m_findsMap = false;       // m_findsMap: the list goes to the map that is shown
    bool                   m_noMaps = false;                            // the side of the page has none in this mod
    bool                   m_solo = true, m_creates = false;            // m_creates: Multiplayer opens where it was, on that page
    GameSetup              m_sides[2];      // the page of the other side, as it was left: Multiplayer's, Solo's
    GameSetup              m_own;           // of the page, while it shows an entry of the list
    bool                   m_botsShown = true;
    bool                   m_shuffled = false, m_adds = false;      // m_adds: m_setup goes into the list once its size is known
    double                 m_keepAt = 0.0;  // when m_matches are to be written; 0: they are
    std::shared_ptr<const MapCard> m_plain, m_ruled;        // the card of the game, and that card under m_ruledFor
    int                    m_ruledFor[2] = { -1, -1 };
    Rml::String            m_mapName, m_mapText, m_picture = "none";

    std::vector<Named>       m_sources;
    std::vector<ServerRow>   m_serverRows;
    std::vector<ShownServer> m_servers;
    long long                m_serversSeen = -1;
    std::string              m_source, m_chosenServer;
    Rml::String              m_search, m_address, m_password, m_serverState;
    bool                     m_hideEmpty = false, m_hideFull = false, m_asksPassword = false, m_serverChosen = false;
    Rml::String              m_filtered;    // the filters the shown list was made with

    Page        m_page = Page::Home;        // of the document that is shown
    Rml::String m_loadMap, m_loadMode, m_loadText;
    Rml::String m_loadTeams, m_loadGoal, m_loadStep, m_loadLeft, m_loadItem, m_loadFirst, m_tip, m_loadWork;
    bool        m_workSeen = false;
    int         m_workPart = 0;
    std::string m_workName;                 // the one that is running
    double      m_workUntil = 0.0;
    std::vector<Named> m_walls, m_facts;    // the pictures behind: its image, and whether it is the one that is seen
    std::vector<Rml::String> m_tips;        // in the order in which they are told
    double      m_loadOpened = 0.0, m_nextFacts = 0.0, m_nextItem = 0.0;
    std::vector<std::string> m_wallsOf;     // the pictures behind, and since when
    double      m_wallsFrom = 0.0;
    std::string m_factsOf;
    ServerRow   m_joined;                   // the server chosen in the list, as it answered then
    bool        m_prepared = false;         // the pictures of this level are made, or need not be
    bool        m_roundTold = false;        // the round on the page counts already for its map
    bool        m_roundWasOver = false, m_roundSent = false, m_roundAuto = false;
    double      m_roundSince = 0.0;
    Rml::String m_roundNext;
    bool        m_wasReady = false, m_touched = false;
    double      m_readySince = 0.0;
    int         m_enterIn = 0;              // seconds; 0: a click enters
    float       m_percent = 0.0f;
    int         m_percentWhole = 0;
    bool        m_ready = false;

    Rml::String              m_leaveTitle, m_leaveAbout;
    int                      m_leavePart = 0;
    Rml::String              m_winner, m_roundMap, m_team0, m_team1;
    std::vector<ShownPlayer> m_side0, m_side1;
};

} // namespace modernmenu

#endif // MENU_MODERN_HOME_H
