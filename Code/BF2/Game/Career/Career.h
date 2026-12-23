// [CHOSEN, not recovered] docs/career.md. What a player has done in the matches of his own computer, the rank that it gives him and the weapons
// that he has opened with it. The ranks of the original game came from a service of EA that is gone. Plain values, nothing of the engine:
// Code/Tests/player_career.cpp. CareerEngine.cpp counts, keeps and applies them.
#ifndef GAME_CAREER_CAREER_H
#define GAME_CAREER_CAREER_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace career {

const int kClasses = 7;                     // of a kit, as the game counts them
const int kRanks = 22;                      // 0 to 21, whose names and pictures every mod has

struct Numbers                              // of one match, or of all of them
{
    long   points, teamwork, kills, deaths, teamKills;
    double seconds;                         // alive or waiting, while a round is on

    Numbers() : points(0), teamwork(0), kills(0), deaths(0), teamKills(0), seconds(0.0) {}
    void add(const Numbers& more);
    bool operator==(const Numbers& other) const;
};

struct Record
{
    Numbers all;
    long    rounds, won, best;              // best: the points of one round
    int     levels[kClasses];               // how many of the weapons that a class can unlock he has opened, one after the other

    Record();
    bool operator==(const Record& other) const;
};

// Menu/Career.con of a mod:
//     Career.rank <1 to 21> <points>
//     Career.unlocks <1 to 21> <how many weapons that rank opens>
//     Career.points <per cent of the points that a round gives>
struct Rules
{
    long points[kRanks];
    int  unlocks[kRanks];
    int  share;                             // per cent

    Rules();                                // those of the original game
};
// Each line that cannot be understood is told, and the others count. A rank that would come before the one below it takes the place after it.
void readRules(const std::string& text, Rules& rules, std::vector<std::string>& complaints);

int  rankOf(const Rules& rules, long points);
long pointsOf(const Rules& rules, int rank);            // that it takes; -1: there is no such rank
int  opened(const Record& record);                      // weapons
int  toOpen(const Rules& rules, const Record& record);  // that he may still choose

// One weapon more of that class, of which its kits have `highest`. False: he has none to choose, or all of them.
bool open(const Rules& rules, Record& record, int place, int highest);

// The text of his file. What cannot be read leaves `record` as it was.
std::string write(const Record& record);
bool        read(const std::string& text, Record& record);

// The counters of the game begin again with every round. This tells what has come since the last look.
class Meter
{
public:
    Meter() : m_begun(false) {}
    void    begins() { m_begun = false; m_round = Numbers(); }          // another match, or another player
    Numbers take(const Numbers& now, double seconds);                   // seconds: since the last look, and only while a round is on
    const Numbers& round() const { return m_round; }                    // of the round that is on

private:
    bool    m_begun;
    Numbers m_last, m_round;
};

} // namespace career
} // namespace hfe
} // namespace dice

#endif // GAME_CAREER_CAREER_H
