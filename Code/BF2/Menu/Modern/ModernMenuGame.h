// [CHOSEN, not recovered] docs/modern-menu.md. What the main menu, the pause menu, the loading page and the end of a round
// ask of the game. Like ModernMenuUi.h it is read by both sides, so no engine types here.
#ifndef MENU_MODERN_GAME_H
#define MENU_MODERN_GAME_H

#include <string>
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

// A game on this computer.
struct GameSetup
{
    std::string map, mode;
    int         size = 16;
    bool        bots = true;                // false: other computers of the network can join
    int         botCount = 16;
    float       botSkill = 0.5f;            // 0 to 1
    int         minutes = 0;                // 0: no limit
    int         tickets = 100;              // percent
    bool        friendlyFire = false;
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
    std::string map, mode, description, picture, welcome;
    float       progress = 0.0f;            // 0 to 1
    bool        ready = false;              // the player can enter
};

struct RoundPlayer
{
    std::string name;
    int         score = 0, teamScore = 0, kills = 0, deaths = 0;
    bool        commander = false, local = false;
};

struct Round
{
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

    virtual std::vector<MapChoice> maps() = 0;
    virtual GameSetup setup() = 0;                              // as it was the last time
    virtual bool lastMatch(GameSetup& setup) = 0;       // what create() was last given; false: nothing yet
    virtual std::string create(const GameSetup& setup) = 0;

    virtual void browse(const std::string& source) = 0;         // "inet", "lan", "favourites" or "history"
    virtual bool browsing() = 0;
    virtual bool servers(std::vector<ServerRow>& rows, long long& revision) = 0;    // false: as before
    virtual std::string join(const std::string& address, int hostPort, int queryPort, const std::string& password) = 0;
    virtual void setFavourite(const ServerRow& server, bool favourite) = 0;

    virtual Loading loading() = 0;
    virtual void enter() = 0;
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
