// [CHOSEN, not recovered] docs/modern-menu.md. What the main menu, the pause menu, the loading page and the end of a round
// ask of the game. Like ModernMenuUi.h it is read by both sides, so no engine types here.
#ifndef MENU_MODERN_GAME_H
#define MENU_MODERN_GAME_H

#include "ModernMenuCards.h"
#include "ModernMenuSetup.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace modernmenu {

struct ProfileRow
{
    int         index = 0;
    std::string name;
    bool        online = false;             // logs in to an account, with a password
    bool        remembered = false;         // which the profile holds; it never reaches the pages
    bool        last = false;               // played the last time
};

// A map in one mode. `picture` is "game:<file>".
struct MapChoice
{
    std::string      path, name, mode, description, picture;
    std::vector<int> sizes;                 // players, smallest first; of kCoop those that bots can play
    bool             solo = false;          // a layout for one player and his bots: sp1 to sp3, or kCoop where the level has none of them
};

struct ServerRow
{
    std::string name, map, mode, mod, address;
    int         players = 0, places = 0, ping = 0;
    int         queryPort = 0, hostPort = 0;
    bool        locked = false, favourite = false;
    bool        playable = true;            // this version and the running mod
};

struct Loading
{
    std::string level;                      // its folder; empty: not one of this mod
    std::string map, mode, description, welcome;
    std::vector<std::string> pictures;      // of the level, shown one after the other
    std::shared_ptr<const MapCard> card;
    int         ticketRatio = 100;          // of a server elsewhere
    std::string goal;                       // how this layout is won, in the game's own words
    std::string team[2];                    // short names, "US"; empty until the level has told them
    int         size = 0;                   // players that the layout is made for
    double      progress = 0.0;             // 0 to 1
    double      secondsLeft = -1.0;         // negative: not known
    std::string phase;                      // LoadTime.log's name of what is loaded now
    std::string item;                       // the file, by its name alone
    int         count = 0, usual = 0;       // files of this phase so far, and in the last load of the level
    bool        firstTime = false;          // the level was never loaded here: shaders are compiled
    bool        ready = false;              // the player can enter
    std::string work;                       // what is made only once for this map, "Navmesh", and the part that is done
    double      workPart = 0.0;
    int         picture = 0, pictureOf = 0; // which of the pictures of the level is being taken (Game/MapPictures.h)
    double      minimapPart = -1.0;         // 0 to 1 while its minimap is made
    bool        own = false;                // a match on this computer, set up as `setup`
    GameSetup   setup;
    int         place = 0, places = 0;      // in the list of maps; 0: there is none
    std::string next;                       // the map after this one
};

struct RoundPlayer
{
    std::string name;
    int         score = 0, teamScore = 0, kills = 0, deaths = 0;
    bool        commander = false, local = false;
};

struct Round
{
    std::string level;                      // its folder
    std::string              map, team[2];
    std::string              side[2];       // "US", as on the card; empty when there is none
    int                      winner = 0;    // 0: a draw
    std::vector<RoundPlayer> players[2];
    bool                     over = false;  // the next one has not begun yet
    int                      seconds = 0;   // until it does, when that is known
};

// Every function that can fail returns the name of a text for the player, empty when it went well.
struct SpawnItem
{
    std::string id, name, icon;             // id: the template; icon: an image
    std::string why;                        // the name of the text that says why it cannot be had; empty: it can
    double      weight = 0.0;
    bool        chosen = false;
};

struct SpawnFit                              // an accessory of the weapon that is chosen for a place
{
    std::string id, name, icon;
    std::string type;                       // "optic": the text "fit.optic", or as it is; of one type he has one
    bool        chosen = false;
};

struct SpawnSlot
{
    int                    slot = 0;        // ObjectTemplate.itemIndex
    std::string            kind;            // the name of a text: "slot.3", or "slot." and what the file of the mod says
    std::vector<SpawnItem> items;           // one: there is nothing to choose
    std::vector<SpawnFit>  fits;            // those of one type after each other
};

struct SpawnClass
{
    std::string name, icon;
};

struct SpawnPlace
{
    int         group = 0;
    std::string name;                       // of the flag, or of the leader of the squad
    double      x = 0.0, z = 0.0;           // in the world
    bool        open = true, leader = false;
};

struct SpawnMate
{
    int         player = 0;
    std::string name, icon;                 // of his class
    bool        alive = false, leader = false;
};

struct SpawnView                            // the thing of his kit that he turns with the mouse
{
    int   slot = -1;                        // SpawnSlot::slot
    float left = 0.0f, top = 0.0f, width = 1.0f, height = 1.0f;     // where, of the window: 0 to 1
    float aspect = 1.0f;                    // of the window, width by height
    float turn = 0.0f, tilt = 0.0f;         // degrees; 0: its right side
    float larger = 1.0f;                    // 1: as large as there is room
};

struct SpawnSquad                           // of his side, for one who is in none
{
    int         id = 0;                     // 1 to 9
    std::string name;
    int         members = 0;
    bool        open = true;                // false: full
    bool        asks = false;               // locked: its leader is asked
};

struct SpawnLine                            // of the chat
{
    enum From { Match, Side, Enemy, Squad, All = Enemy };      // to whom: Side, Squad or All

    std::string text;                       // with the name of who says it, as the HUD has it
    int         from = Match;
};

struct SpawnScreen
{
    std::string team[2];                    // "US"
    int         side = 0;                   // 1 or 2
    std::vector<SpawnClass> classes;
    int         chosen = -1;                // of them
    std::vector<SpawnSlot>  slots;
    double      weight = 0.0, maxWeight = 0.0;
    std::vector<SpawnPlace> places;
    int         place = 0;                  // SpawnPlace::group; 0: none
    std::string squad;                      // its name; empty: in none
    std::vector<SpawnMate>  mates;
    std::vector<SpawnSquad> squads;
    bool        squadless = false;          // he may join one or make one
    bool        mayJoin = true;             // false: he has died once and is not back yet. A rule of the game
    bool        mayCreate = true;           // false: his side has the nine squads that there can be
    bool        leads = false, locked = false;      // his squad; locked: whoever wants to join it asks him
    std::string commander;                  // of his side, when that is somebody else
    bool        canCommand = false, commands = false;
    std::vector<SpawnLine> lines;           // the last ones, the newest at the end
    std::string question;                   // an invitation to a squad, a vote...: spawnAnswer
    double      wait = 0.0;                 // seconds until he may
    bool        asked = false;              // he wants to as soon as he may
    bool        alive = false;              // he is in the game and chooses for the next time
    std::shared_ptr<const MapCard> card;    // with the flags and tickets of now
};

// The shaders that the engine makes ahead while the player is at the main menu. He need not wait for them.
struct ShaderWork
{
    enum Stage { None, Listing, Running, Paused };

    Stage stage = None;
    int   done = 0, total = 0;              // total: 0 until all are listed

    int percent() const { return total <= 0 || done <= 0 ? 0 : done >= total ? 100 : static_cast<int>(100.0 * done / total); }
    std::string count() const { return total > 0 ? std::to_string(done) + " / " + std::to_string(total) : std::string(); }
};

class Game
{
public:
    virtual ~Game() {}

    virtual std::string player() = 0;                           // empty before a profile is chosen
    virtual std::vector<ProfileRow> profiles() = 0;
    virtual std::string login(int index, const std::string& password, bool remember) = 0;
    virtual std::string createProfile(const std::string& name) = 0;
    virtual std::string deleteProfile(int index) = 0;
    virtual void logOut() = 0;

    virtual bool running() = 0;
    virtual void resume() = 0;
    virtual void leave() = 0;
    virtual bool alive() { return false; }                      // his soldier is in the match
    virtual void giveUp() {}                                    // and dies, so that he can come in anew
    virtual void quit() = 0;
    virtual void originalMenu() = 0;
    // Page::Leaving, between a game and the main menu: the name of its text, the level that is left, and how much of that is done.
    virtual std::string leaving(std::string& level, int& percent) { level.clear(); percent = 0; return "leave.menu"; }

    // The weather of a match, for tests alone (BF2_MENU_TESTS): whoever could call another one in a match would choose what the others
    // see. The name of its text, "" where there is nothing to choose; and the next one.
    virtual std::string weather() { return std::string(); }
    virtual void nextWeather() {}

    virtual std::vector<MapChoice> maps() = 0;
    virtual std::shared_ptr<const MapCard> card(const GameSetup& setup) = 0;    // the same one until something of it changes
    virtual bool sheet(GameSetup& setup) = 0;                   // the layout whose card is wanted on Page::Sheet
    // Seconds that the server has for "downTime" or "startDelay" where the player chooses nothing; -1: not told.
    virtual int standard(const std::string&) { return -1; }
    virtual void showOnCard(const std::string& part, bool on) = 0;
    virtual bool cardShows(const std::string& part) = 0;        // "hatching", "grid", "names", "inset", "vehicles", "delays"
    virtual Matches matches() = 0;                              // of the profile, out of its file
    virtual void keep(const Matches& matches) = 0;
    virtual std::string create(const std::vector<GameSetup>& matches) = 0;     // one, or a list of maps that follow each other

    virtual void browse(const std::string& source) = 0;         // "inet", "lan", "favourites" or "history"
    virtual bool browsing() = 0;
    virtual bool servers(std::vector<ServerRow>& rows, long long& revision) = 0;    // false: as before
    virtual std::string join(const std::string& address, int hostPort, int queryPort, const std::string& password) = 0;
    virtual void setFavourite(const ServerRow& server, bool favourite) = 0;

    virtual Loading loading() = 0;
    // The level is there. True: pictures of it are made first, once for each level, and loading() is not ready until then.
    virtual bool makesPictures() { return false; }
    virtual bool entersAlone() = 0;                             // the player wants no click once the level is ready
    virtual void loaded() = 0;                                  // once, when it is: a sound, and quieter music
    virtual void countDown() = 0;                               // each second before entering alone
    virtual void enter() = 0;
    virtual std::string keyOf(const std::string& action) = 0;       // as BindingRow::first; empty: none
    virtual Round round() = 0;
    virtual void roundReady() {}                                // he has seen it: the match goes on. A game on this computer stands still until then
    virtual bool roundAuto() { return false; }                  // that by itself, once the next round has begun: a setting of his profile
    virtual void setRoundAuto(bool) {}

    // ---- where and with what the player comes into the game: Page::Spawn, docs/kits.md
    virtual SpawnScreen spawnScreen() { return SpawnScreen(); }
    virtual void spawnSide(int) {}                              // 1 or 2
    virtual void spawnClass(int) {}                             // in SpawnScreen::classes
    virtual void spawnItem(int, const std::string&) {}          // a place of the kit and SpawnItem::id
    virtual void spawnAt(int) {}                                // SpawnPlace::group
    virtual void spawnSquad(int) {}                             // SpawnSquad::id to join it, 0 to make one, -1 to leave his
    virtual void spawnFit(int, const std::string&) {}           // SpawnSlot::slot; on or off the weapon there
    virtual void spawnLock(bool) {}                             // the squad that he leads
    virtual void spawnAnswer(bool) {}
    virtual void spawnSay(int, const std::string&) {}           // SpawnLine::Side, Squad or All
    virtual int  talkKey(int) { return -1; }                    // the player's key for one of these, by its number in Windows; -1: another key
    virtual void spawnCommand(bool) {}                          // he applies for commander, or resigns
    virtual void spawnLook(int) {}                              // SpawnMate::player whose shoulder is looked over; -1: nobody's
    virtual bool spawnViews() { return false; }                 // whether a thing can stand before him in three dimensions
    virtual void spawnView(const SpawnView&) {}                 // before every picture while one does
    virtual void spawnNow(bool) {}                              // as soon as he may; false: he changes something first
    virtual void spawnClose() {}                                // a player who is in the game goes on

    virtual bool message(std::string& text) = 0;                // why the last game ended, in the game's own words
    virtual std::string gameText(const std::string& key, const std::string& otherwise) = 0;
    virtual void pageAct(const std::string&) {}                 // a button that the mod has put on a page: docs/pages.md, addButton
    // A group that the mod has made with hudBuilder (addHudNode): how large it is in lines of a screen of 1080, and drawn over the page or
    // pointed at, in pixels: left, top, width, height. `button`: 1 goes down, 2 comes up, 0 neither.
    virtual bool hudGroup(const std::string&, double&, double&) { return false; }
    virtual void drawHudGroup(const std::string&, const float*) {}
    virtual void pointAtHudGroup(const std::string&, const float*, float, float, int) {}
    virtual std::string title() = 0;                            // of the running mod
    virtual std::string version() = 0;
    virtual ShaderWork shaderWork() { return ShaderWork(); }
    virtual void sound(const std::string& name) = 0;            // Menu/MenuSounds.con
    virtual bool readFile(const std::string& path, std::string& data) = 0;          // of the game and its archives
};

} // namespace modernmenu

#endif // MENU_MODERN_GAME_H
