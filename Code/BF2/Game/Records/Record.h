// [CHOSEN, not recovered] docs/records.md. What each player has done in the round that is on, for himself, the leader of his squad and the commander of his
// side. The server counts it from what the engine does and from no script. No engine here: Code/Tests/match_record.cpp.
#ifndef GAME_RECORDS_RECORD_H
#define GAME_RECORDS_RECORD_H

#include <deque>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace records {

const unsigned int kAskBlock = 0x52454341u;             // "RECA", client to server: whose sheet he looks at
const unsigned int kSheetBlock = 0x52454353u;           // "RECS", server to client

enum Deed { Killed, Fell, Helped, Destroyed, Took, Healed, Revived, Repaired, Supplied, OwnSide, kDeeds };
const char* deedName(int deed);                         // "killed": also of its texts

struct Weapon                                           // of his, with whatever is on it
{
    std::string name;                                   // as combat::Hit has it: "usrif_scar+acog", "v:ustnk_m1a2"
    int    shots = 0, hits = 0, kills = 0;              // shots: 0 where the engine does not count them
    double metres = 0.0;                                // to what he has hit, on average
};

struct Moment
{
    enum What { Kill, Death, Wound, Wreck, Flag, Heal, Revive, Repair, Supply, Spawn, OwnSide, kWhats };
    int         ago = 0;                                // seconds
    What        what = Kill;
    std::string who, with;                              // a player, a vehicle, a flag; the weapon
    int         amount = 0;                             // hit points, metres
};
const char* whatName(int what);

struct Load { std::string name; int rounds = 0, more = 0, whole = 0; };        // in it, in his bags, and with how many he came in

struct Sheet
{
    int  player = -1;                                   // -1: none
    int  lives = -1;                                    // seconds since he came in; -1: he is dead
    int  points = 0, usualPoints = 0;
    int  deeds[kDeeds] = {};
    double usual[kDeeds] = {};                          // of his side, on average
    std::vector<Weapon> weapons;                        // the one that he uses most first
    std::vector<Moment> moments;                        // of two minutes, the newest first
    int  health = 0, breath = -1;                       // in a hundred
    int  underFire = -1;                                // seconds since somebody has hit him; -1: not in his life
    std::vector<Load> loads;
};

std::string write(const Sheet& sheet);
bool read(const std::string& text, Sheet& sheet);       // false: no sheet, and `sheet` stays

class Book
{
public:
    void clear() { m_all.clear(); }
    void leaves(int player) { m_all.erase(player); }

    void hit(int by, int to, double now, double damage, const std::string& weapon, double metres, bool kills, bool enemy, const std::string& byName, const std::string& toName);
    void wrecks(int by, double now, const std::string& machine, const std::string& weapon, double metres);
    void did(int player, Deed deed, Moment::What what, double now, const std::string& who);        // help, and flags
    void spawns(int player, double now, const std::string& where);
    void dies(int player, double now);                  // whatever it was; `hit` tells who did it

    // What the engine counts itself: shots and hits with a weapon, by its name without what is on it.
    void shots(int player, const std::map<std::string, std::pair<int, int>>& fired);

    Sheet of(int player, const std::vector<int>& side, double now) const;       // without what only the engine knows

private:
    struct Event { double at; Moment moment; };
    struct Own
    {
        int    deeds[kDeeds] = {};
        std::map<std::string, Weapon> weapons;
        std::map<std::string, std::pair<int, int>> fired;
        std::deque<Event> events;
        std::map<int, double> hurtBy;                   // in this life: how much
        double lives = -1.0, underFire = -1.0;
    };
    void tell(Own& own, double now, const Moment& moment);

    std::map<int, Own> m_all;
};

} // namespace records
} // namespace hfe
} // namespace dice

#endif // GAME_RECORDS_RECORD_H
