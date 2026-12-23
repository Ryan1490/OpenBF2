// [CHOSEN, not recovered] docs/combat.md. Who has done how much to whom: what the server remembers of a life, and the numbers that the one who
// shoots sees for a moment. No engine: Code/Tests/combat_log.cpp
#ifndef GAME_COMBAT_COMBATLOG_H
#define GAME_COMBAT_COMBATLOG_H

#include <map>
#include <string>
#include <utility>
#include <vector>
#include <functional>

namespace dice {
namespace hfe {
namespace combat {

enum Flag { Head = 1, Blast = 2, Kills = 4, Machine = 8 };          // Machine: a vehicle or a gun, not a soldier

struct Hit
{
    int    by = -1, to = -1;                // numbers of players; `to` -1: nobody is in it
    int    thing = 0;                       // the number of the object that was hit
    float  damage = 0.0f;                   // of the hit points that it still had
    int    flags = 0;
    double at = 0.0;                        // seconds
    float  metres = 0.0f;
    float  x = 0.0f, y = 0.0f, z = 0.0f;    // where it was hit
    std::string weapon;                     // its template
};

struct Fight                                // of one against one other, in the life of the other
{
    float  damage = 0.0f;
    int    hits = 0, heads = 0;
    std::vector<int> shots;                 // the last ones, as they are shown
    double first = 0.0, last = 0.0;
    float  metres = 0.0f;                   // of the last one
    std::string weapon;                     // likewise
};

struct Death                                // what somebody is told who has been killed
{
    int    by = -1;
    int    life = 0;                        // percent, of the one who did it
    Fight  got, gave;                       // from him; and what the dead one had done to him
};

const std::size_t kShots = 6;               // that are told one by one

class Log
{
public:
    void hit(const Hit& hit);
    Fight between(int by, int to) const;
    void lives(int player);                 // a new life: what had been done to him counts no more
    void leaves(int player);
    void clear() { m_fights.clear(); }

private:
    std::map<std::pair<int, int>, Fight> m_fights;      // by whom, to whom
};

// ---- what the one who shoots sees

enum class Show { Never, Total, Each };
Show showNamed(const std::string& name);    // "never", "each"; else "total": one number for each man, which grows

struct Number
{
    int    to = -1, thing = 0;
    int    amount = 0;
    int    flags = 0;
    double begun = 0.0, last = 0.0;         // seconds; `last`: when something was added
    float  x = 0.0f, y = 0.0f, z = 0.0f;    // in the world, above the one who was hit; it stays there
    bool   placed = true;                   // false: he cannot be seen, so nothing says where he is
    int    above = 0;                       // how many newer ones the same one has
    double stays = 0.0;                     // seconds after `last`
    float  rest = 0.0f;                     // of a hit point, until there is a whole one
};

class Numbers
{
public:
    void add(const Hit& hit, Show show, bool placed);
    void step(double now);                  // those that have been seen long enough go
    const std::vector<Number>& all() const { return m_all; }
    void clear() { m_all.clear(); }

    static float  seen(const Number& number, double now);           // 0 to 1

private:
    void rank();
    std::vector<Number> m_all;
};

// ---- what is heard then

int worth(int flags);                       // of several hits at once the greatest is heard
// Of the sounds that the mod has: KillIndication, HeadshotIndication, VehicleIndication, HitIndication. One that it has not is replaced by the next plainer one; empty: nothing.
std::string soundFor(int flags, const std::function<bool(const char*)>& has);
std::string soundOf(const std::string& command);        // "sound.playSound <name>", as the buttons of a HUD have it: the name; anything else: empty

// ---- his own life: the part of the bar that he has just lost stays for a moment, then runs out

class Loss
{
public:
    void step(float life, double now);      // 0 to 1; a new life begins full
    void begin(float life) { m_life = m_late = life; m_amount = 0.0f; m_at = -10.0; }
    float late() const { return m_late; }
    float lost(double now) const;           // of the whole life, by the hits of the last moment; 0: nothing to tell
    float seen(double now) const;           // of that number, 0 to 1

private:
    float  m_life = 1.0f, m_late = 1.0f, m_amount = 0.0f;
    double m_at = -10.0, m_now = 0.0;
};

// ---- the one who has killed him is looked at

enum class Look { Never, Key, Auto };       // Key: he is told who it was, and his key takes him there
Look lookNamed(const std::string& name);    // "never", "key", "auto"

class Killer
{
public:
    void dies(double now) { *this = Killer(); m_told = true; m_at = m_since = now; }     // the server has said who it was
    void lives() { *this = Killer(); }
    // Once for every picture. `may`: the seconds that the server lets him look, 0: not at all, -1: until he is back. `down`: he waits for a medic.
    void step(double now, int may, Look look, bool down);
    bool press(double now);                 // his key: there, and back again; false: it does nothing now
    void skip() { m_on = false; m_over = m_skipped = true; }                              // he wants to choose his place

    bool told() const { return m_told; }
    bool may() const;                       // his key does something
    bool watches() const { return m_on; }
    bool shows(double now) const;           // who it was
    bool holds(double now) const;           // the page of the spawn waits for that
    double left(double now) const;          // seconds that he may still look; negative: until he is back

private:
    bool   m_told = false, m_on = false, m_over = false, m_skipped = false, m_down = false;
    int    m_may = 0;
    Look   m_look = Look::Key;
    double m_at = 0.0, m_since = 0.0, m_begun = -1.0;
};

} // namespace combat
} // namespace hfe
} // namespace dice

#endif // GAME_COMBAT_COMBATLOG_H
