// [CHOSEN, not recovered] docs/battle-plan.md. The plan of a commander: steps that begin on a signal, when a flag falls, after a time or when everybody is
// in place, and what each squad does in them. No engine: Code/Tests/battle_plan.cpp. The server keeps it, looks at what makes a step begin and sends each
// squad its part as an order of the game; a client draws it.
#ifndef GAME_ORDERS_BATTLEPLAN_H
#define GAME_ORDERS_BATTLEPLAN_H

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace plan {

const unsigned int kBlock = 0x504C414Eu;    // "PLAN": from the commander to the server, and from the server to his side
const std::size_t kSteps = 8, kParts = 14, kCorners = 8, kBytes = 6000;      // more is refused by the server
const int kSquads = 9;

enum Trigger { OnSignal, OnTaken, OnLost, OnDelay, OnPlaced, OnSpotted, kTriggers };
enum Tool { Arrow, Position, Watch, Meet, Artillery, Crate, Drone, Vehicle, kTools };        // the last four are assets

struct Point { float x = 0.0f, z = 0.0f; };

struct Part
{
    Tool tool = Arrow;
    int  squad = 0;                         // 0: all of them; for an asset it says nothing
    std::vector<Point> path;                // an arrow: from where it was drawn on; everything else: one place
    const Point& goal() const { return path.back(); }
};

struct Step
{
    Trigger when = OnSignal;                // the first one always waits for the signal
    int     flag = -1;                      // the number of a control point, for OnTaken and OnLost
    int     seconds = 30;                   // for OnDelay, after the step before has begun
    std::vector<Part> parts;
};

struct Plan
{
    std::string name;
    std::vector<Step> steps;
    int instead = -1;                       // the step that comes when one does not work out; -1: none
};

const char* triggerName(int trigger);
const char* toolName(int tool);

// Text, one thing a line. What cannot be understood is left out; false: it is no plan at all.
std::string write(const Plan& plan);
bool read(const std::string& text, Plan& plan);

// Whether the server takes it: enough steps and not too many, squads that there are, places within `half` metres of the middle of the level.
bool fits(const Plan& plan, float half, std::string& why);

float metresOf(const Part& part);           // the way
int   secondsOf(const Step& step);          // on foot, for the longest way of it; 0: nobody has to go anywhere

struct Field                                // what the server sees at this moment
{
    double time = 0.0;
    bool   signal = false;                  // he has given it since the last look
    int    team = 0;
    std::map<int, int> flags;               // whose each control point is
    struct Squad { bool there = false; Point at; bool told = false; Point to; } squads[kSquads + 1];    // where its leader is; what the commander has told it lies at `to`
    std::vector<Point> spotted;             // enemies that his side knows of
};

class Runner
{
public:
    void begin(const Plan& plan);           // it waits for the signal
    void stop() { *this = Runner(); }
    bool there() const { return m_there; }
    const Plan& plan() const { return m_plan; }
    int  step() const { return m_step; }    // the one that is on; -1: none yet
    bool done() const { return m_there && m_step + 1 >= last(); }

    int  look(const Field& now);            // the step that begins with this look, or -1
    bool fails(const Field& now);           // "if it goes wrong": he says so, or everybody of the step is gone. True: that step begins now

private:
    int  last() const;                      // how many steps come one after the other: not the one for when it goes wrong
    bool begins(const Step& next, const Field& now) const;

    Plan   m_plan;
    bool   m_there = false;
    int    m_step = -1;
    double m_since = 0.0;
};

// ---- one order after the other, for one squad: docs/commander.md, "One after the other"

const std::size_t kChain = 4;               // that wait

struct Next
{
    Part part;
    int  flag = -1;                         // the control point that its goal is at; -1: none
};

// What a squad does now, and what it does then. The next one begins when that is done: the flag is its side's, or its leader has been at the place for a moment, and where it
// is to hold a position for twenty seconds.
class Chain
{
public:
    void begins(const Next& now) { m_now = now; m_on = true; m_ours = m_known = m_lay = false; m_there = -1.0; }
    bool adds(const Next& next)
    {
        if (!m_on || m_next.size() >= kChain)
            return false;
        m_next.push_back(next);
        return true;
    }
    void clear() { *this = Chain(); }
    bool on() const { return m_on; }
    const std::vector<Next>& waiting() const { return m_next; }
    const Next* look(const Field& now, int squad);          // the one that begins with this look, or 0

private:
    Next m_now;
    std::vector<Next> m_next;
    bool   m_on = false, m_known = false, m_ours = false;   // whose the flag was when it set out
    bool   m_lay = false;                                   // the order has been seen with the squad: once it is gone from there, they are done with it, or have given up
    double m_there = -1.0;                                  // since when its leader is there
};

} // namespace plan
} // namespace hfe
} // namespace dice

#endif // GAME_ORDERS_BATTLEPLAN_H
