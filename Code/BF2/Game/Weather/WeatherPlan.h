// [CHOSEN, not recovered] docs/weather.md, "What comes in the course of a round": openbf2.weather.then. The program that decides about the weather keeps
// it. No engine.
#ifndef BF2_GAME_WEATHERPLAN_H
#define BF2_GAME_WEATHERPLAN_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace weather {

struct Turn
{
    std::string kind;
    bool  ofTickets;                    // `when` is the percent of its tickets that a side is down to; else minutes of the round
    float when;
    float lasts;                        // minutes; 0: till the round ends
    bool  again;                        // once more after as many minutes without it
    bool  after;                        // `when` counts from when the line before it has come, or from the beginning of the round for the first one

    Turn() : ofTickets(false), when(0.0f), lasts(0.0f), again(false), after(false) {}
    bool operator==(const Turn& other) const;
};

// The words of a line: "blizzard 10", "blizzard 10 5", "blizzard 10 5 again", "storm 50%", "storm 50% 5", "storm +5". "again +5" is no weather: all of it begins anew
// then, with the weather that the round had at first. False: there is no sense in them.
bool        turnOf(const std::vector<std::string>& words, Turn& turn);
std::string textOf(const Turn& turn);

class Plan
{
public:
    Plan() : m_time(0.0), m_anew(0.0), m_most(0.0f), m_count(0), m_now(-1) {}

    // From now on it goes by these. What time it is in the round stays.
    void take(const std::vector<Turn>& turns);
    void roundBegins();
    // tickets: of the side that has fewer, for its share the most that it had in this round counts as all. True: another one is there now, or none any more.
    bool step(double seconds, float tickets);
    const Turn* now() const { return m_now < 0 ? 0 : &m_turns[m_now].turn; }
    const std::vector<Turn>& turns() const { return m_taken; }
    double minutes() const { return m_time / 60.0; }
    // Seconds that it should take to come or to go: a short one is not to spend its time on that. Below 0: as usual.
    static float changeOf(const Turn& turn);

private:
    struct State
    {
        Turn   turn;
        double from, begun;             // since when the minutes count, and since when it is there; below 0: it is not
        double came;                    // when it came, also when it has gone since; below 0: not yet
        int    place;                   // the last to come is the one that is seen
        bool   over;
        explicit State(const Turn& one) : turn(one), from(0.0), begun(-1.0), came(-1.0), place(0), over(false) {}
    };
    std::vector<Turn>  m_taken;
    std::vector<State> m_turns;
    double m_time, m_anew;              // m_anew: when all of it began anew
    float  m_most;
    int    m_count, m_now;
};

} // namespace weather
} // namespace hfe
} // namespace dice

#endif // BF2_GAME_WEATHERPLAN_H
