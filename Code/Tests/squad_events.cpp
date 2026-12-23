// [CHOSEN, not recovered] The squad and commander events on a server of a few lines: what reaches the squad manager and who
// is told (docs/retail-fixes.md). The real sources of the events are compiled into this file; the large interfaces around
// them are replaced by the little that they use. No network, no game files.
// cl /std:c++14 /permissive /EHsc squad_events.cpp && squad_events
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
#define GAME_GAMELOGIC_SQUADMANAGER_SQUADMANAGER_H
#define GAME_GAMELOGIC_SQUADMANAGER_TEAM_H
#define CORE_EVENTMANAGER_H
#define AI_AIINTERFACE_AIINSTANCE_H
#define CORE_SYSTEM_H
#define CORE_DEBUG_H
#define IO_NETWORK_BITSTREAM_H

#include "../BF2/Core/IBase.h"
#include "../BF2/Game/IEventListener.h"
#include "../BF2/Game/GameLogic/SquadManager/ISquadManager.h"
#include "../BF2/Game/GameLogic/SquadManager/SquadOrder.h"

static std::vector<std::string> s_calls;                            // of the squad manager
static std::vector<std::string> s_posts;                            // into the event manager: "category event"
static std::vector<std::pair<int, int> > s_sent;                    // connection, type of the event

static std::string line(const char* what, int a, int b, int c = -1)
{
    char text[80];
    std::snprintf(text, sizeof text, "%s %d %d %d", what, a, b, c);
    return text;
}

namespace dice {
namespace hfe {

class GameEvent;

namespace io {
class BitStream
{
public:
    void readBits(void*, unsigned int) {}
    void writeBits(const void*, unsigned int) {}
    void skipBits(unsigned int) {}
    bool hasError() { return false; }
    void clearError() {}
};
} // namespace io

namespace world {
class IPlayer
{
public:
    int  id, team, squad;
    bool bot, leads;

    int  getId() const { return id; }
    int  getTeam() const { return team; }
    int  getSquadId() const { return squad; }
    bool getIsAIPlayer() const { return bot; }
    bool getIsSquadLeader() const { return leads; }
};

class PlayerManager
{
public:
    std::list<IPlayer*> all;

    const std::list<IPlayer*>& getPlayers() { return all; }
    IPlayer* getLocalHumanPlayer() { return 0; }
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

class IGame
{
public:
    void* queryInterface(unsigned int) const { return const_cast<IGame*>(this); }
    void  sendGameEventIfConnected(unsigned int id, GameEvent* event);
};
IGame* game = new IGame;

class IGameLogic
{
public:
    bool isServer() const { return true; }
};
IGameLogic* gameLogic = new IGameLogic;

class EventNode
{
public:
    EventNode() : m_next(0) {}
    virtual ~EventNode() {}
    virtual void release() { delete this; }
    virtual int  getType() const = 0;
    EventNode*   m_next;
};
class NotificationEventNode : public EventNode
{
public:
    NotificationEventNode() : m_id(0), m_data(0) {}
    virtual int  getType() const { return -1; }
    unsigned int m_id;
    void*        m_data;
};
class EventManager
{
public:
    void postEvent(EventCategory category, EventNode* node, float)
    {
        s_posts.push_back(line("post", category, static_cast<int>(static_cast<NotificationEventNode*>(node)->m_id)));
    }
    void postEvent(EventCategory category, unsigned int id, void*, float)
    {
        s_posts.push_back(line("post", category, static_cast<int>(id)));
    }
};
EventManager* eventManager = new EventManager;

class System
{
public:
    double now = 100.0;
    double getExactTime() { return now; }
};
System* g_system = new System;

enum { DEBUGTYPE_6 = 6 };
class Debug
{
public:
    Debug(int, const char*, int, const char* = "") {}
    template <class T> Debug& operator<<(const T&) { return *this; }
};

namespace ai {
IBase* g_aiInstance = 0;
struct Bots { bool isBotsGame() { return true; } };
static Bots s_bots;
inline Bots* aiInstance() { return &s_bots; }
} // namespace ai

// ---- the squads

class Squad;
struct Election
{
    int asked = -1;
    int getProposedCommander() const { return asked; }
};
class Team
{
public:
    Election m_commanderManager;
};

struct SquadOf : ISquadInfo
{
    std::string name;
    bool        hasOrder = false, hasCommanderOrder = false, hasRequest[4] = {false, false, false, false};
    SquadOrder  order = SquadOrder();

    const std::string& getSquadName() { return name; }
    bool getIsPrivate() { return false; }
    bool getIsAccepted(SquadOrderType, OrderType) { return false; }
    int  getSquadId() { return 0; }
    SquadOrder* getSquadOrders() { return hasOrder ? &order : 0; }
    SquadOrder* getCommanderOrders() { return hasCommanderOrder ? &order : 0; }
    SquadOrder* getRequest(SquadOrderType type) { return hasRequest[static_cast<int>(type)] ? &order : 0; }
    int  getSpawnGroupId() { return 0; }
    void addSquadLeaderSpawnPoint(world::IPlayer*) {}
    void removeSquadLeaderSpawnPoint(world::IPlayer*) {}
};

class SquadManager : public ISquadManager
{
public:
    std::map<int, int> leaders;                                     // team * 100 + squad
    int                commander[3] = {-1, -1, -1};
    Team               teams[3];
    SquadOf            squads[3][10];
    bool               full = false;

    Team* getTeam(int team) { return team == 1 || team == 2 ? &teams[team] : 0; }

    void  addRef() {}
    int   getRef() { return 1; }
    int   release() { return 1; }
    void* queryInterface(unsigned int) const { return 0; }
    void  reset() {}
    void  reAddDynamicSpawnGroups() {}
    void  sendSquadManagerState(int) {}
    bool  setSquadName(int team, int squad, int player, const std::string&, bool) { s_calls.push_back(line("name", team, squad, player)); return true; }
    void  setIsPrivate(int, int, bool, bool) {}
    bool  setIsAccepted(int, int, bool, OrderType, SquadOrderType, bool) { return true; }
    ISquadInfo* getSquadInfo(int team, int squad) { return getTeam(team) && squad >= 0 && squad < 10 ? &squads[team][squad] : 0; }
    void  inviteToSquad(int team, int squad, int player, bool invite, bool) { s_calls.push_back(line(invite ? "invite" : "uninvite", team, squad, player)); }
    bool  addToSquad(int team, int squad, int player) { s_calls.push_back(line("join", team, squad, player)); return !full; }
    void  removeFromSquad(int team, int squad, int player, bool) { s_calls.push_back(line("remove", team, squad, player)); }
    bool  setSquadLeader(int team, int squad, int player, bool) { s_calls.push_back(line("lead", team, squad, player)); return true; }
    int   getSquadLeader(int team, int squad)
    {
        const std::map<int, int>::const_iterator at = leaders.find(team * 100 + squad);
        return at == leaders.end() ? -1 : at->second;
    }
    int   getFirstUnusedSquad(int) const { return 9; }
    void  issueSquadOrder(int team, int squad, SquadOrder& order, bool) { s_calls.push_back(line("order", team, squad, order.orderId)); }
    void  issueCommanderOrder(int team, int squad, SquadOrder& order, bool) { s_calls.push_back(line("command", team, squad, order.orderId)); }
    void  issueRequest(int team, int squad, SquadOrder& order, bool) { s_calls.push_back(line("request", team, squad, order.orderId)); }
    void  resetSquad(int, int) {}
    bool  findNewSquadLeader(int, int, int) { return false; }
    void  applyForCommander(int team, int player) { s_calls.push_back(line("apply", team, player)); teams[team].m_commanderManager.asked = player; }
    int   popNextCommanderApplicant(int) { return -1; }
    void  acceptCommander(int team, int player)
    {
        s_calls.push_back(line("accept", team, player));
        if (teams[team].m_commanderManager.asked == player)
            commander[team] = player;
    }
    void  declineCommander(int team, int player) { s_calls.push_back(line("decline", team, player)); }
    void  resignCommander(int team) { s_calls.push_back(line("resign", team, -1)); commander[team] = -1; }
    void  setCommander(int, int) {}
    int   getCommander(int team) { return getTeam(team) ? commander[team] : -1; }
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
static SquadManager s_squads;
IBase* squadManager = &s_squads;

} // namespace hfe
} // namespace dice

// ---- the events as they are; helpers that several of them have get a name each
#include "../BF2/Game/Common/GameEvent.cpp"
#include "../BF2/Game/GameEvents/SquadRights.cpp"
#include "../BF2/Game/GameEvents/SquadEvents.cpp"
#include "../BF2/Game/GameEvents/JoinSquadEvent.cpp"
#include "../BF2/Game/GameEvents/LeaveSquadEvent.cpp"
#include "../BF2/Game/GameEvents/SetSquadLeaderEvent.cpp"
#include "../BF2/Game/GameEvents/InviteEvent.cpp"
#include "../BF2/Game/GameEvents/ChangeSquadNameEvent.cpp"
#include "../BF2/Game/GameEvents/SetAcceptOrderEvent.cpp"
#define squadManagerIface ofCommanderEvent
#include "../BF2/Game/GameEvents/CommanderEvent.cpp"
#undef squadManagerIface
#define squadManagerIface ofIssueSquadOrderEvent
#include "../BF2/Game/GameEvents/IssueSquadOrderEvent.cpp"
#undef squadManagerIface
#define squadManagerIface ofRequestEvent
#include "../BF2/Game/GameEvents/RequestEvent.cpp"
#undef squadManagerIface

using namespace dice::hfe;

void IGame::sendGameEventIfConnected(unsigned int id, GameEvent* event)
{
    s_sent.push_back(std::make_pair(static_cast<int>(id), event->getType()));
    event->release();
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

// Runs an event as from this connection. Whether the squad manager was asked for anything.
static bool runs(GameEvent* event, int connection)
{
    s_calls.clear();
    s_posts.clear();
    s_sent.clear();
    event->executeServer(connection);
    event->release();
    return !s_calls.empty();
}
static int sentTo(int connection)
{
    int count = 0;
    for (const std::pair<int, int>& one : s_sent)
        count += one.first == connection ? 1 : 0;
    return count;
}

static void add(int id, int team, int squad, bool bot, bool leads)
{
    world::IPlayer* const player = new world::IPlayer;
    player->id = id;
    player->team = team;
    player->squad = squad;
    player->bot = bot;
    player->leads = leads;
    world::playerManager->all.push_back(player);
    if (leads)
        s_squads.leaders[team * 100 + squad] = id;
}

// Side 1: squad 1 of a bot (10) with 11 and the bot 12; squad 2 of 20 with 21 and the bot 22; 30 is in none.
// Side 2: squad 2 of 40 with the bot 41; 45 is in none.
static void people()
{
    add(10, 1, 1, true, true);
    add(11, 1, 1, false, false);
    add(12, 1, 1, true, false);
    add(20, 1, 2, false, true);
    add(21, 1, 2, false, false);
    add(22, 1, 2, true, false);
    add(30, 1, 0, false, false);
    add(40, 2, 2, false, true);
    add(41, 2, 2, true, false);
    add(45, 2, 0, false, false);
}

static void membership()
{
    check(runs(new LeaveSquadEvent(1, 21, 2, false), 21), "a member leaves");
    check(runs(new LeaveSquadEvent(1, 22, 2, true), 20), "a leader removes his bot");
    check(!runs(new LeaveSquadEvent(1, 12, 1, true), 20), "but nobody of another squad");
    check(!runs(new LeaveSquadEvent(2, 41, 2, true), 20), "nor of the other side's squad 2");
    check(!runs(new LeaveSquadEvent(1, 22, 2, true), 21), "a member removes nobody");
    check(!runs(new LeaveSquadEvent(1, 22, 2, true), 99), "nor does a connection without a player");

    check(runs(new SetSquadLeaderEvent(1, 11, 1), 11), "a member takes the lead of a bot");
    check(!runs(new SetSquadLeaderEvent(1, 21, 2), 21), "not of a player");
    check(!runs(new SetSquadLeaderEvent(1, 30, 1), 30), "not without being in the squad");
    check(!runs(new SetSquadLeaderEvent(1, 30, 5), 30), "nor of an empty one");
    check(!runs(new SetSquadLeaderEvent(1, 45, 1), 45), "nor from the other side");

    check(runs(new InviteEvent(1, 30, 2, true), 20) && runs(new InviteEvent(1, 30, 2, false), 20), "a leader invites, and takes it back");
    check(!runs(new InviteEvent(1, 30, 2, true), 21), "a member does not invite");
    check(runs(new InviteEvent(1, 30, 2, false), 30), "who was asked says no");
    check(!runs(new InviteEvent(1, 30, 2, false), 21), "nobody else says it for him");

    check(runs(new ChangeSquadNameEvent(1, 5, 30, "Five"), 30), "a player makes a squad");
    check(!runs(new ChangeSquadNameEvent(1, 5, 21, "Five"), 30), "not with somebody else in it");
    check(!runs(new ChangeSquadNameEvent(2, 5, 30, "Five"), 30), "not for the other side");

    check(!runs(new JoinSquadEvent(2, 30, 2), 30), "nobody joins a squad of the other side");
}

static void toldToWhoJoins()
{
    s_squads.squads[1][1].hasOrder = true;
    s_squads.squads[1][1].hasRequest[2] = true;
    check(runs(new JoinSquadEvent(1, 30, 1), 30) && sentTo(30) == 6 && s_sent.size() == 6, "who joins is told both orders and the four requests");
    int orders = 0, gone = 0;
    for (const std::pair<int, int>& one : s_sent)
    {
        orders += one.second == 24 ? 1 : 0;
        gone += one.second == 27 ? 1 : 0;
    }
    check(orders == 2 && gone == 4, "two that are there, four that are not");
    s_squads.full = true;
    check(runs(new JoinSquadEvent(1, 30, 1), 30) && s_sent.empty(), "nothing when the squad does not take him");
    s_squads.full = false;
}

static CommanderEvent* commander(int action, int team, int player)
{
    return new CommanderEvent(static_cast<CommanderEvent::CommanderEventTypes>(action), team, player);
}

static void command()
{
    check(!runs(commander(4, 2, 30), 30), "nobody applies for the command of the other side");
    s_squads.teams[2].m_commanderManager.asked = 30;
    check(!runs(commander(0, 2, 30), 30) && s_squads.commander[2] == -1, "nor takes it");
    s_squads.teams[2].m_commanderManager.asked = -1;
    check(!runs(commander(4, 1, 30), 21), "nor applies for another player");

    check(runs(commander(4, 1, 30), 30), "a player applies on his side");
    check(!runs(commander(1, 1, 21), 21), "only who was asked declines");
    check(runs(commander(0, 1, 30), 30) && s_squads.commander[1] == 30, "he accepts");
    check(sentTo(30) == 12 && s_sent.size() == 12, "and is told the orders of the two squads that have players");
    check(runs(commander(0, 1, 30), 30) && s_sent.empty(), "once");
    check(!runs(commander(2, 1, 21), 21) && runs(commander(2, 1, 30), 30), "he alone resigns");
    s_squads.teams[1].m_commanderManager.asked = 21;
    check(runs(commander(1, 1, 21), 21), "who was asked declines");
    s_squads.teams[1].m_commanderManager.asked = -1;
}

static bool gives(int connection, int team, int squad, int kind, int number, int target = 0)
{
    SquadOrder order = SquadOrder();
    order.orderId = number;
    order.targetNetId = static_cast<unsigned short>(target);
    return runs(new IssueSquadOrderEvent(team, squad, &order, static_cast<OrderType>(kind)), connection);
}

static void orders()
{
    s_squads.commander[1] = 30;
    bool all = true;
    for (int number = 4; number <= 9; ++number)
        all = gives(20, 1, 2, 0, number) && gives(30, 1, 1, 1, number) && all;
    for (int number = 0; number <= 3; ++number)
        all = gives(20, 1, 2, 2, number) && all;
    check(all, "the orders of the game reach the squad");
    check(gives(20, 1, 2, 0, 10, 77) && !gives(20, 1, 2, 0, 10), "a control point with its object only");
    bool none = true;
    for (int number = 0; number < 256; ++number)
    {
        if (number > 10 || number < 4)
            none = !gives(20, 1, 2, 0, number, 77) && none;
        if (number > 10)
            none = !gives(30, 1, 1, 1, number, 77) && none;
        if (number > 3)
            none = !gives(20, 1, 2, 2, number, 77) && none;
    }
    check(none, "numbers that the game does not have reach nobody");
    check(!gives(21, 1, 2, 0, 5) && !gives(20, 1, 1, 0, 5) && !gives(20, 2, 2, 0, 5) && !gives(20, 1, 2, 1, 5), "orders of who has no say");

    // A client that gets such an order from a server keeps it off its own squads too.
    SquadOrder order = SquadOrder();
    order.orderId = 9;
    GameEvent* const request = new IssueSquadOrderEvent(1, 2, &order, static_cast<OrderType>(2));
    s_calls.clear();
    request->executeClient();
    request->release();
    check(s_calls.empty(), "nor on the client");
    s_squads.commander[1] = -1;
}

static bool wakesBots(int connection, int team, int squad)
{
    runs(new RequestEvent(team, squad, static_cast<RequestEvent::RequestTypes>(1)), connection);
    for (const std::string& one : s_posts)
        if (one == line("post", ECAI, 16))
            return true;
    return false;
}

static void requests()
{
    int nothing = 0;
    ai::g_aiInstance = reinterpret_cast<IBase*>(&nothing);
    s_squads.commander[1] = 30;
    check(wakesBots(20, 1, 2) && wakesBots(30, 1, 1), "the leader and the commander ask the bots for a new order");
    check(!wakesBots(21, 1, 2) && !wakesBots(20, 1, 1) && !wakesBots(20, 2, 2) && !wakesBots(99, 1, 2), "nobody else does");
    s_squads.commander[1] = -1;
    ai::g_aiInstance = 0;
}

struct Counted : GameEvent
{
    static int alive;
    Counted() { ++alive; }
    ~Counted() { --alive; }
    int  getType() const { return 24; }
    bool deSerialize(io::BitStream*) { return true; }
    bool serialize(io::BitStream*) { return true; }
};
int Counted::alive = 0;

static void whoIsTold()
{
    s_sent.clear();
    squadevents::sendToTeam(1, new Counted);
    check(sentTo(11) == 1 && sentTo(20) == 1 && sentTo(21) == 1 && sentTo(30) == 1 && sentTo(129) == 1 && s_sent.size() == 5,
          "an order goes to the players of the side and to a demo: no bot, nobody of the other side");
    check(Counted::alive == 0, "and is deleted after the last one");

    add(129, 2, 0, true, false);
    s_sent.clear();
    squadevents::sendToTeam(1, new Counted);
    check(sentTo(129) == 1, "a bot may have the number of the demo");
    world::playerManager->all.back()->bot = false;
    s_sent.clear();
    squadevents::sendToTeam(1, new Counted);
    check(sentTo(129) == 0, "a player of the other side with that number is not told");
    delete world::playerManager->all.back();
    world::playerManager->all.pop_back();
    check(Counted::alive == 0, "nothing is left behind");
}

static void howOften()
{
    const int counted[] = {16, 17, 19, 22, 23, 24, 25, 27, 28, 50};
    int ran = 0;
    for (int i = 0; i < 500; ++i)
        ran += squadevents::mayRun(20, counted[i % 10]) ? 1 : 0;
    check(ran == squadrights::Allowance::kBurst, "the ten requests are counted together");
    check(squadevents::mayRun(21, 24), "each client for himself");
    bool all = true;
    for (int type = 0; type < 120; ++type)
    {
        bool one = false;
        for (int request : counted)
            one = one || request == type;
        if (!one)
            all = squadevents::mayRun(20, type) && all;
    }
    check(all, "other events are none of its business");
    g_system->now += 1.0;
    ran = 0;
    for (int i = 0; i < 500; ++i)
        ran += squadevents::mayRun(20, 24) ? 1 : 0;
    check(ran == squadrights::Allowance::kPerSecond, "and a second later some more run");
}

int main()
{
    people();
    membership();
    toldToWhoJoins();
    command();
    orders();
    requests();
    whoIsTold();
    howOften();
    if (s_failed)
        std::printf("%d FAILED\n", s_failed);
    else
        std::printf("squad events: all checks passed\n");
    return s_failed ? 1 : 0;
}
