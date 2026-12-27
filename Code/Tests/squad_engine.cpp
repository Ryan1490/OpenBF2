// [CHOSEN, not recovered] The judge of docs/squads.md on a server of a few lines: naming a leader, a leader who does nothing, who was removed, what
// each player is told. The real SquadEngine.cpp is compiled into this file; the large interfaces around it are replaced by the little
// that it uses. No network, no game files.
// cl /std:c++14 /permissive /EHsc squad_engine.cpp ..\BF2\Game\Squads\SquadRules.cpp && squad_engine
#include <cstdio>
#include <list>
#include <map>
#include <set>
#include <string>
#include <vector>

#define GAME_IGAME_H
#define GAME_IGAMELOGIC_H
#define GAME_OBJECTS_IPLAYER_H
#define SCENE_OBJECT_PLAYERMANAGER_H
#define CORE_EVENTMANAGER_H
#define CORE_SYSTEM_H
#define GAME_COMMON_GAMEEVENT_H
#define GAME_GAMELOGIC_ACTIONBUFFER_H
#define GAME_PAGES_PAGESENGINE_H
#define CORE_IDS_H
#define GAME_GAMESERVER_GAMESERVER_H
#define GAME_GAMECLIENT_GAMECLIENT_H
#define GAME_GAMESERVER_SERVERSETTINGS_H
#define GAME_COMMAND_COMMANDSERVER_H

#include "../BF2/Core/IBase.h"
#include "../BF2/Game/IEventListener.h"
#include "../BF2/Game/GameLogic/SquadManager/ISquadManager.h"
#include "../BF2/Game/GameLogic/SquadManager/SquadOrder.h"

static std::vector<std::string> s_said;                             // to whom, and the HUD event

namespace dice {
namespace hfe {

const unsigned int IID_IGameServer = 1, IID_IGameClient = 2;

struct PlayerAction
{
    short         m_axis[6] = {0, 0, 0, 0, 0, 0};
    unsigned int  m_buttonMaskLow = 0, m_buttonMaskHigh = 0;
    unsigned char m_flag = 0;
};
struct ActionBuffer { PlayerAction m_current; };

namespace world {
class IObject;

class IPlayer
{
public:
    IObject* getVehicle() { return 0; }          // no marks here: squad_rules has them
    int          id = 0, team = 0, squad = 0;
    bool         bot = false, leads = false, alive = true, down = false, commands = false;
    std::string  name;
    ActionBuffer hands;

    int  getId() const { return id; }
    int  getTeam() const { return team; }
    int  getSquadId() const { return squad; }
    bool getIsAIPlayer() const { return bot; }
    bool getIsSquadLeader() const { return leads; }
    bool getIsAlive() const { return alive; }
    bool getIsManDown() const { return down; }
    bool getIsCommander() const { return commands; }
    const std::string& getName() const { return name; }
    ActionBuffer* getActionBuffer() { return &hands; }
};
class PlayerManager
{
public:
    std::list<IPlayer*> all;
    IPlayer*            local = 0;

    const std::list<IPlayer*>& getPlayers() { return all; }
    IPlayer* getLocalHumanPlayer() { return local; }
    IPlayer* getPlayerFromId(int id)
    {
        for (IPlayer* one : all)
            if (one->id == id)
                return one;
        return 0;
    }
    int getNrOfPlayersInSquad(int team, int squad)
    {
        int count = 0;
        for (IPlayer* one : all)
            count += one->team == team && one->squad == squad ? 1 : 0;
        return count;
    }
};
PlayerManager* playerManager = new PlayerManager;
} // namespace world

class EventManager
{
public:
    void postEvent(EventCategory, unsigned int id, void*, float) { s_said.push_back("host " + std::to_string(id)); }
};
EventManager* eventManager = new EventManager;

class PostRemoteEvent
{
public:
    unsigned int id;
    PostRemoteEvent(EventCategory, unsigned int event, bool, void*, unsigned int, float) : id(event) {}
};

class IGame
{
public:
    void* queryInterface(unsigned int) const { return const_cast<IGame*>(this); }
    void  sendGameEventIfConnected(int player, PostRemoteEvent* event)
    {
        s_said.push_back(std::to_string(player) + " " + std::to_string(event->id));
        delete event;
    }
};
IGame* game = new IGame;

class IGameLogic
{
public:
    bool isServer() const { return true; }
};
IGameLogic* gameLogic = new IGameLogic;

class System
{
public:
    double now = 1000.0;
    double getExactTime() { return now; }
};
System* g_system = new System;

namespace pages { static bool s_on = true; inline bool feature(const char*) { return s_on; } }
namespace command
{
static bool s_bots = false;                     // the system of the commander is on
static std::set<int> s_called;
inline bool serves() { return s_bots; }
inline void called(int bot) { s_called.insert(bot); }
}

class ServerSettings
{
public:
    float down = 15.0f;
    float getManDownTime() const { return down; }
};
ServerSettings* serverSettings = new ServerSettings;

// ---- the connections, and what goes over them
class IGameServer {};
class GameServer : public IGameServer
{
public:
    static std::set<int> connected, reads;
    static std::map<int, std::vector<std::string> > sent;
    void* getClient(int player) { return connected.count(player) ? this : 0; }
    bool  knowsKits(int player) { return reads.count(player) != 0; }
    void  sendDataBlock(int player, unsigned int, const void* data, unsigned int size, bool) { sent[player].push_back(std::string(static_cast<const char*>(data), size)); }
};
std::set<int> GameServer::connected, GameServer::reads;
std::map<int, std::vector<std::string> > GameServer::sent;
class IGameClient {};
class GameClient : public IGameClient
{
public:
    void sendBlock(unsigned int, const void*, int) {}
};

// ---- the squads
struct SquadOf : ISquadInfo
{
    std::string name;
    int         points = 0;                     // how often a leader became a spawn point
    const std::string& getSquadName() { return name; }
    bool getIsPrivate() { return false; }
    bool getIsAccepted(SquadOrderType, OrderType) { return false; }
    int  getSquadId() { return 0; }
    SquadOrder* getSquadOrders() { return 0; }
    SquadOrder* getCommanderOrders() { return 0; }
    SquadOrder* getRequest(SquadOrderType) { return 0; }
    int  getSpawnGroupId() { return 0; }
    void addSquadLeaderSpawnPoint(world::IPlayer*);
    void removeSquadLeaderSpawnPoint(world::IPlayer*) {}
};
class Squads : public ISquadManager
{
public:
    SquadOf squads[3][10];
    void  addRef() {}
    int   getRef() { return 1; }
    int   release() { return 1; }
    void* queryInterface(unsigned int) const { return 0; }
    void  reset() {}
    void  reAddDynamicSpawnGroups() {}
    void  sendSquadManagerState(int) {}
    bool  setSquadName(int, int, int, const std::string&, bool) { return true; }
    void  setIsPrivate(int, int, bool, bool) {}
    bool  setIsAccepted(int, int, bool, OrderType, SquadOrderType, bool) { return true; }
    ISquadInfo* getSquadInfo(int team, int squad) { return &squads[team][squad]; }
    void  inviteToSquad(int, int, int, bool, bool) {}
    bool  addToSquad(int team, int squad, int player)
    {
        world::IPlayer* const one = world::playerManager->getPlayerFromId(player);
        if (!one || one->team != team || !one->alive || one->down)
            return false;
        one->squad = squad;
        one->leads = false;
        return true;
    }
    void  removeFromSquad(int, int, int, bool) {}
    bool  setSquadLeader(int team, int squad, int player, bool)
    {
        for (world::IPlayer* one : world::playerManager->all)
            if (one->team == team && one->squad == squad)
            {
                one->leads = one->id == player;
                if (one->leads && one->alive)
                    squads[team][squad].addSquadLeaderSpawnPoint(one);
            }
        return true;
    }
    int   getSquadLeader(int team, int squad)
    {
        for (world::IPlayer* one : world::playerManager->all)
            if (one->team == team && one->squad == squad && one->leads)
                return one->id;
        return -1;
    }
    int   getFirstUnusedSquad(int) const { return 9; }
    void  issueSquadOrder(int, int, SquadOrder&, bool) {}
    void  issueCommanderOrder(int, int, SquadOrder&, bool) {}
    void  issueRequest(int, int, SquadOrder&, bool) {}
    void  resetSquad(int, int) {}
    bool  findNewSquadLeader(int, int, int) { return false; }
    void  applyForCommander(int, int) {}
    int   popNextCommanderApplicant(int) { return -1; }
    void  acceptCommander(int, int) {}
    void  declineCommander(int, int) {}
    void  resignCommander(int) {}
    void  setCommander(int, int) {}
    int   getCommander(int) { return -1; }
    void* getCommanderCam(int) { return 0; }
    void  setCommanderToSoldierMode(int) {}
    void  setCommanderToOverheadCamMode(int) {}
    void  setCommanderOverheadCamZoomMode(int, bool) {}
    void  removeCommanderApplicant(int, int) {}
    void  addOrderMarker(int, SquadOrder&) {}
    void  removeAllOrderMarkers() {}
    void  removeOrderMarker(int) {}
    void  updateOrderMarkers(world::IPlayer*) {}
};
static Squads s_squads;
IBase* squadManager = &s_squads;

} // namespace hfe
} // namespace dice

#undef DEDICATED
#define DEDICATED 1                             // the arm that asks another server needs the client of the engine
#include "../BF2/Game/Squads/SquadEngine.cpp"

namespace dice {
namespace hfe {
namespace functions {

const Book& book()                          // of a mod that has all of it
{
    static const Book s_nothing;
    static Book s_book;
    if (!pages::s_on)
        return s_nothing;                   // of one that has none of it
    static bool s_read = false;
    if (!s_read)
    {
        s_read = true;
        std::string wrong;
        for (const char* const line : { "squads.idleLeader 180", "squads.nameAgain 60", "squads.spawnAfter 20", "squads.marks 60" })
        {
            const std::string text = line;
            s_book.say(OfMod, text.substr(0, text.find(' ')), text.substr(text.find(' ') + 1), "the check", wrong);
        }
    }
    return s_book;
}

} // namespace functions
} // namespace hfe
} // namespace dice

using namespace dice::hfe;

void SquadOf::addSquadLeaderSpawnPoint(world::IPlayer* leader)     // as Squad.cpp asks
{
    if (!squads::holdsBack(*leader))
        ++points;
}

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

static world::IPlayer* add(int id, int squad, const char* name, bool leads = false, bool bot = false, int team = 1)
{
    world::IPlayer* const player = new world::IPlayer;
    player->id = id;
    player->team = team;
    player->squad = squad;
    player->name = name;
    player->leads = leads;
    player->bot = bot;
    world::playerManager->all.push_back(player);
    if (!bot && id != 255)
    {
        GameServer::connected.insert(id);
        GameServer::reads.insert(id);
    }
    return player;
}

// Seconds go by, in the steps of a server. `who` keeps his hands moving.
static void wait(double seconds, world::IPlayer* who = 0)
{
    for (double end = g_system->now + seconds; g_system->now < end;)
    {
        g_system->now += 0.25;
        if (who)
            ++who->hands.m_current.m_axis[0];
        squads::step();
    }
}
static void asks(world::IPlayer* player, const squads::Wish& wish)
{
    const std::string text = write(wish);
    squads::wishReceived(player, text.data(), static_cast<unsigned int>(text.size()));
}
static squads::Lead told(int player)
{
    squads::Lead lead;
    if (!GameServer::sent[player].empty())
        read(GameServer::sent[player].back(), lead);
    return lead;
}

int main()
{
    world::IPlayer* const ann = add(10, 1, "Ann", true);
    world::IPlayer* const bob = add(11, 1, "Bob");
    world::IPlayer* const cid = add(12, 1, "Cid");
    world::IPlayer* const old = add(13, 1, "Old");
    add(14, 1, "Bot", false, true);
    world::IPlayer* const eve = add(20, 2, "Eve", true);
    world::IPlayer* const foe = add(30, 1, "Foe", true, false, 2);
    GameServer::reads.erase(13);                // a client that knows none of our blocks

    wait(1.0, ann);
    check(GameServer::sent[11].size() == 1 && told(11).speaks && told(11).change == 0 && !told(11).idle, "each player is told once how things are");
    check(told(11).lies == 15, "and for how long one lies there");
    check(GameServer::sent[13].empty(), "a client that has not answered our blocks gets none");
    wait(100.0, ann);
    check(GameServer::sent[11].size() == 1, "and nothing more while nothing changes");

    asks(bob, squads::wishToName(12));
    check(ann->leads, "a member names nobody");
    asks(ann, squads::wishToName(20));
    asks(ann, squads::wishToName(30));
    asks(ann, squads::wishToName(14));
    asks(ann, squads::wishToName(99));
    check(ann->leads && eve->leads && foe->leads, "nor the leader who is not in his squad, or a bot");
    asks(ann, squads::wishToName(11));
    check(bob->leads && !ann->leads && s_squads.squads[1][1].points == 0, "he names a member, at whom the squad cannot come in yet");
    wait(1.0, bob);
    check(told(12).spawn >= 19 && told(12).change >= 59 && told(12).speaks, "the squad is told for how long");
    const std::size_t sent = GameServer::sent[12].size();
    wait(18.0, bob);
    check(s_squads.squads[1][1].points == 0 && GameServer::sent[12].size() == sent, "a client counts down by itself");
    asks(bob, squads::wishToName(10));
    check(bob->leads, "not again within a minute");
    wait(3.0, bob);
    check(s_squads.squads[1][1].points == 1, "after 20 seconds the squad can");
    wait(45.0, bob);
    asks(bob, squads::wishToName(10));
    check(ann->leads, "after a minute he names the next one");
    wait(1.0, ann);

    asks(cid, squads::wishToTake());
    check(ann->leads, "nobody takes the lead from who does something");
    wait(170.0);
    check(!told(12).idle, "not yet");
    wait(15.0);
    check(told(12).idle && told(11).idle && !told(10).idle, "after three quiet minutes the members are told");
    asks(eve, squads::wishToTake());
    check(ann->leads && eve->leads, "somebody of another squad cannot take it");
    const int points = s_squads.squads[1][1].points;
    asks(cid, squads::wishToTake());
    check(cid->leads && !ann->leads, "a member can");
    wait(1.0);
    check(!told(11).idle || told(11).change > 0, "and then the minute holds");
    cid->alive = false;
    wait(25.0);
    check(points == 2 && s_squads.squads[1][1].points == points, "a new leader who has died is no spawn point");
    cid->alive = true;

    // Who has been removed.
    s_said.clear();
    squads::removed(1, 1, 13);
    old->squad = 0;
    check(squads::keepsOut(1, 1, *old) && s_said.size() == 1 && s_said[0] == "13 12", "who was removed stays out, and is told that the squad is closed");
    check(!squads::keepsOut(1, 2, *old) && !squads::keepsOut(1, 1, *eve), "of that squad only, and he alone");
    old->id = 77;
    check(squads::keepsOut(1, 1, *old), "also when he comes back with another number");
    squads::invited(1, 1, 77);
    check(!squads::keepsOut(1, 1, *old), "an invitation lets him in");
    squads::removed(1, 2, 77);
    eve->squad = 0;
    check(!squads::keepsOut(1, 2, *old), "a squad that nobody is in any more is another one");
    squads::removed(1, 1, 77);
    squads::roundBegins();
    check(!squads::keepsOut(1, 1, *old), "and a new round forgets");
    squads::removed(1, 1, 14);
    check(!squads::keepsOut(1, 1, *world::playerManager->getPlayerFromId(14)), "bots are the business of the AI");
    eve->squad = 2;
    squads::removed(1, 2, 77);
    wait(1.0);
    check(squads::keepsOut(1, 2, *old), "as long as the squad is there");
    eve->squad = 0;
    wait(1.0);
    world::IPlayer* const dan = add(15, 2, "Dan", true);
    wait(1.0);
    check(!squads::keepsOut(1, 2, *old), "whoever makes a squad with the same number later has removed nobody");

    // What ends with a squad, a player and a round.
    asks(dan, squads::wishToTake());
    world::IPlayer* const fay = add(16, 2, "Fay");
    asks(dan, squads::wishToName(16));
    check(fay->leads && squads::holdsBack(*fay), "the lead of the second squad goes over");
    squads::playerLeft(16);
    fay->name = "Gus";
    check(!squads::holdsBack(*fay), "the next player with his number begins anew");
    dan->squad = fay->squad = 0;
    wait(1.0);
    dan->squad = 2;
    dan->leads = true;
    fay->squad = 2;
    fay->leads = false;
    asks(dan, squads::wishToName(16));
    check(fay->leads, "and so does another squad with the same number");
    dan->squad = fay->squad = 0;
    wait(175.0);
    squads::roundBegins();
    wait(10.0);
    check(!told(11).idle, "the quiet time of a leader does not go on into the next round");

    // A leader calls bots.
    world::IPlayer* const zed = add(40, 3, "Zed", true), * const lon = add(41, 3, "Lon", false, true), * const kay = add(42, 4, "Kay", true, true),
                   * const joe = add(43, 4, "Joe", false, true), * const ray = add(44, 5, "Ray", true), * const his = add(45, 5, "His", false, true);
    check(!squads::calls(1, 3, 43) && joe->squad == 4, "without the system of the commander a bot is called as in retail");
    command::s_bots = true;
    check(squads::calls(1, 3, 43) && joe->squad == 3 && command::s_called.count(43) == 1, "a bot of another bot's squad comes, and stays");
    check(squads::calls(1, 3, 42) && kay->squad == 3 && !kay->leads, "his leader, too");
    check(squads::calls(1, 3, 45) && his->squad == 5, "a bot of another player's squad stays with him");
    check(!squads::calls(1, 3, 44) && ray->squad == 5, "a player is asked, as in retail");
    kay->squad = 4;
    kay->alive = false;
    check(squads::calls(1, 3, 42) && kay->squad == 4, "who waits to come back is not there yet");
    wait(5.0);
    kay->alive = true;
    wait(1.0);
    check(kay->squad == 3, "he comes once he stands");
    kay->squad = 4;
    kay->down = true;
    squads::calls(1, 3, 42);
    wait(61.0);
    kay->down = false;
    wait(1.0);
    check(kay->squad == 4, "nobody waits for longer than a minute");
    kay->alive = false;
    squads::calls(1, 3, 42);
    squads::roundBegins();
    kay->alive = true;
    wait(1.0);
    check(kay->squad == 4, "nor into the next round");
    asks(zed, squads::wishToName(41));
    check(lon->leads && !zed->leads, "a leader may leave the lead to a bot");
    check(squads::calls(1, 3, 42) && kay->squad == 4, "a bot calls nobody");
    command::s_bots = false;

    // The player who hosts the match, and a mod without all this.
    world::IPlayer* const host = add(255, 1, "Host");
    world::playerManager->local = host;
    wait(1.0);
    check(squads::lead().speaks && GameServer::sent.count(255) == 0, "the host is told without a network");
    squads::removed(1, 1, 255);
    s_said.clear();
    check(squads::keepsOut(1, 1, *host) && s_said.size() == 1 && s_said[0] == "host 12", "and is kept out like the others");
    pages::s_on = false;
    wait(1.0);
    check(!squads::lead().speaks, "a mod may do without");
    const bool led = cid->leads;
    wait(61.0);
    asks(cid, squads::wishToName(10));
    check(cid->leads == led, "then nobody is named");

    if (s_failed)
        std::printf("%d FAILED\n", s_failed);
    else
        std::printf("squad engine: all checks passed\n");
    return s_failed ? 1 : 0;
}
