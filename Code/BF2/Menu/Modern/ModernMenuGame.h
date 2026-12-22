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
    std::vector<int> sizes;                 // players, smallest first
    std::vector<int> botSizes;              // of those with bots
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
    int                      winner = 0;    // 0: a draw
    std::vector<RoundPlayer> players[2];
};

// Every function that can fail returns the name of a text for the player, empty when it went well.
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
    virtual void quit() = 0;
    virtual void originalMenu() = 0;
    // The weather of a match that this player decides about: the name of its text, "" where he does not; and the next one.
    virtual std::string weather() { return std::string(); }
    virtual void nextWeather() {}

    virtual std::vector<MapChoice> maps() = 0;
    virtual std::shared_ptr<const MapCard> card(const GameSetup& setup) = 0;    // the same one until something of it changes
    virtual bool sheet(GameSetup& setup) = 0;                   // the layout whose card is wanted on Page::Sheet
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

    virtual bool message(std::string& text) = 0;                // why the last game ended, in the game's own words
    virtual std::string gameText(const std::string& key, const std::string& otherwise) = 0;
    virtual std::string title() = 0;                            // of the running mod
    virtual std::string version() = 0;
    virtual void sound(const std::string& name) = 0;            // Menu/MenuSounds.con
    virtual bool readFile(const std::string& path, std::string& data) = 0;          // of the game and its archives
};

} // namespace modernmenu

#endif // MENU_MODERN_GAME_H
