// [CHOSEN, not recovered] docs/career.md. Badges, medals and ribbons of the career: what is counted, what each of them asks for, and how far he is. The numbers, names and
// pictures of the awards are those that every mod has; what they ask for is ours, and a mod can say it otherwise. No engine: Code/Tests/player_awards.cpp.
#ifndef GAME_CAREER_AWARDS_H
#define GAME_CAREER_AWARDS_H

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace career {

enum Count
{
    Kills, KillsAs0, KillsAs1, KillsAs2, KillsAs3, KillsAs4, KillsAs5, KillsAs6,        // the classes in the order of the game: special forces, sniper,
                                                                                        // assault, support, engineer, medic, anti-tank
    KillsKnife, KillsPistol, KillsBlast, KillsArmour, KillsHeli, KillsAir, KillsAntiAir, KillsGround,
    FirstAid, Repairs, Resupplies, Flags, Jumps,
    Points, Teamwork, Deaths,
    TimeAll, TimeCommands, TimeLeads, TimeSquad, TimeArmour, TimeHeli, TimeAir, TimeDrives,         // seconds
    TimeUs, TimeMec, TimeChina, TimeEu, TimeAgainstMec, TimeAgainstChina, TimeAgainstUs,
    First, Second, Third, CleanRounds,      // rounds: the best of all players, ..., and without having killed one of his own
    CountEnd
};
const char* countName(int count);           // "killsKnife": also of its text on the page
int  countNamed(const std::string& name);   // -1: there is none
bool isTime(Count count);

struct Tally                                // of one thing that is counted
{
    long all = 0, best = 0;                 // of the rounds that have ended; best: of one of them
    long round = 0, last = 0;               // of the round that is on, and of the one before it
};

struct Tallies
{
    Tally of[CountEnd];

    void add(Count count, long more) { of[count].round += more; }
    void ends();                            // of a round: it goes into the sum and the best
};

enum Kind { Badge, Medal, Ribbon };

struct Need
{
    Count count = Kills;
    bool  round = false;                    // in one round; else altogether
    long  least = 1;
    int   badges = 0;                       // not 0: this level of the badges of all seven classes, and nothing that is counted
};

struct Award
{
    int  id = 0;                            // as AWARD_Name_<id>
    Kind kind = Badge;
    std::vector<std::vector<Need>> levels;  // a badge has three, everything else one
};

struct Book
{
    std::vector<Award> awards;
    std::vector<long>  accessories;         // killed with a weapon until its first accessory opens, its second, ...; the last number holds for all that follow
};

// Menu/Career.con of a mod, beside the lines of Career.h:
//     Career.award <id> <level> <count> <round|all> <least> [<count> <round|all> <least>] ...
//     Career.noAward <id>
//     Career.accessories <kills> <kills> ...               0 alone: all of them are open
Book standardBook();
void readBook(const std::string& text, Book& book, std::vector<std::string>& complaints);
long forAccessory(const Book& book, int which);             // kills with the weapon; `which` counts from 0

struct When
{
    int         day = 0;                    // 20261223
    std::string place;                      // the level, as its folder is called
};
typedef std::map<int, std::vector<When>> Levels;            // the id of an award: one for each level of it that he has

// Everything that is kept, beside the Record of Career.h.
struct Service
{
    Tallies                     counted;
    Levels                      has;
    std::map<std::string, long> with;       // killed, by the weapon in small letters, whatever is on it
    std::vector<long>           recent;     // the points of the last rounds, the newest at the end
    When                        round;      // the last one, and how long it was
    long                        seconds = 0;
};
const std::size_t kRecent = 10;

// 0 to 1, of the need that is furthest away; `now` and `least` of it. The round that is on counts, too.
double part(const std::vector<Need>& needs, const Service& service, long& now, long& least);

struct Fresh { int id, level; };
// What he has got since the last time; `has` is brought up to date. Awards that follow from others come in the same look.
std::vector<Fresh> got(const Book& book, Service& service, const When& when);

// The awards that he is nearest to, without those that he has not begun.
std::vector<Fresh> soon(const Book& book, const Service& service, std::size_t most);

std::string write(const Service& service);
bool        read(const std::string& text, Service& service);                // false: it is not whole, and `service` stays

} // namespace career
} // namespace hfe
} // namespace dice

#endif // GAME_CAREER_AWARDS_H
