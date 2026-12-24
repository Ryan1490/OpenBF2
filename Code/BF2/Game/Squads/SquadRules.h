// [CHOSEN, not recovered] docs/squads.md. What the squad page and the list in the field show of a mate, who may lead a squad and
// who may come back to it. The rules alone, without the engine: Code/Tests/squad_rules.cpp.
#ifndef GAME_SQUADS_SQUADRULES_H
#define GAME_SQUADS_SQUADRULES_H

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace squads {

// ---- how a mate is

struct Mate
{
    int   player = -1;
    bool  alive = false;
    bool  down = false;                         // he lies there and can be helped up
    bool  asks = false;                         // for a medic, for ammunition...: a moment ago
    bool  leader = false, bot = false;
    float health = 0.0f;                        // 0..1
};

enum class State { Down, Hurt, Asks, Fine, Away };      // Away: he waits to come back

State stateOf(const Mate& mate);
inline bool needs(State state) { return state == State::Down || state == State::Hurt || state == State::Asks; }

// Who needs something comes first, else as in the squad. By state alone: a list that moved with every point of health would jump
// away under the pointer.
std::vector<std::size_t> byNeed(const std::vector<Mate>& mates);

// ---- how much of it is shown in the field

enum class Level { Discreet, Normal, Full };            // of all parts at a time
enum class Show { Usual, Never, Needed, Always };       // of one part. Usual: as the level has it
enum class Row { None, Bar, Whole };

Level levelNamed(const std::string& name);              // Normal for a stranger
Show showNamed(const std::string& name);                // Usual for a stranger
Row rowOf(Level level, Show show, State state);         // of the list of the squad

// ---- a leader calls a bot

// Later: he lies there or waits to come back, and the game lets nobody change his squad then.
enum class Call { Now, Later, Never };
struct Called
{
    bool mate = false;                          // of the side of the squad
    bool here = false;                          // in it already
    bool commands = false;
    bool led = false;                           // his own leader is a player, and another one than who calls
    bool stands = false;
};
Call callOf(const Called& bot, int men);        // men: of the squad that calls

// ---- who leads

struct Rules
{
    int change = 60;                            // seconds between two changes that the squad makes itself
    int spawn = 20;                             // until the squad may come in at the new leader: else it would jump from one to the next
    int idle = 180;                             // a leader who does nothing for so long may be replaced. 0: never
};

struct Squad
{
    int team, number;
    bool operator<(const Squad& other) const { return team != other.team ? team < other.team : number < other.number; }
};

enum class Answer { Yes, NotLeader, NotMember, TooSoon, Busy };

// The changes that a squad makes itself. Those of the game (the leader leaves, a squad is made) are none of its business.
class Leads
{
public:
    // `who` hands the lead to `to`; `leader` has it now.
    Answer name(const Rules& rules, double now, const Squad& squad, int leader, int who, int to, bool member, bool bot);
    // `who` takes it from a leader who has been quiet for so many seconds.
    Answer take(const Rules& rules, double now, const Squad& squad, int leader, int who, bool member, double quietFor);

    // Whole seconds that are left, 0 for none. `leader`: who has the lead now; what was given to somebody else does not hold for him.
    int untilChange(const Rules& rules, double now, const Squad& squad, int leader) const;
    int untilSpawn(const Rules& rules, double now, const Squad& squad, int leader) const;

    void keepOnly(const std::set<Squad>& there);        // a number goes to the next squad: what was with the one before does not hold for it
    void leaves(int player);                            // so does that of a player
    void clear() { m_changes.clear(); }

private:
    struct Change { int leader; double at; };
    int left(int seconds, double now, const Squad& squad, int leader) const;

    std::map<Squad, Change> m_changes;
};

// Since when a player has done nothing. `hands`: whatever changes with each key and each movement of his mouse.
class Quiet
{
public:
    void   sample(int player, unsigned int hands, double now);
    double since(int player, double now) const;         // seconds
    void   leaves(int player) { m_players.erase(player); }
    void   clear() { m_players.clear(); }

private:
    struct One { unsigned int hands; double at; };
    std::map<int, One> m_players;
};

// How long a mate who lies there can still be helped up, as a client sees it: the server tells the time from the fall on, not when each one fell.
// Who was not looked at for a while may have lain there longer.
class Falls
{
public:
    int  left(int player, bool down, int lies, double now);     // whole seconds of `lies`; -1: nobody knows
    void clear() { m_players.clear(); }

private:
    struct One { bool down, known; double seen, fell; };
    std::map<int, One> m_players;
};

// Whom a leader has removed. By name, which one player has at a time on a server: the number of a player goes to the next one, and
// who connects again gets another.
class Removals
{
public:
    void add(const Squad& squad, const std::string& name) { m_names[squad].insert(name); }
    bool has(const Squad& squad, const std::string& name) const;
    void forgive(const Squad& squad, const std::string& name);
    void emptied(const Squad& squad) { m_names.erase(squad); }
    void keepOnly(const std::set<Squad>& there);
    void clear() { m_names.clear(); }

private:
    std::map<Squad, std::set<std::string> > m_names;
};

} // namespace squads
} // namespace hfe
} // namespace dice

#endif // GAME_SQUADS_SQUADRULES_H
