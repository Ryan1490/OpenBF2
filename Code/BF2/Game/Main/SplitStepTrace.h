// [TEMP] [CHOSEN, not recovered] Evidence for docs/split-step.md, written to SplitStep.log. Off unless asked for:
//   BF2_SPLIT_LOG=1    every two seconds, the longest frame between two steps and the cost of each part;
//   BF2_SPLIT_LOG=2    the same, four seconds in parts and four seconds whole, in turn;
//   BF2_SPLIT_CHECK=1  what the frames drawn between two parts of a step changed in the world, and how far from its
//                      place each object was drawn while its collisions waited.
// [RETIRE-WHEN: split-step-validated] Remove once steps in parts have been validated in play.

#ifndef GAME_MAIN_SPLITSTEPTRACE_H
#define GAME_MAIN_SPLITSTEPTRACE_H

#include "../../Core/WeakPtr.h"
#include "../../Math/Vec3.h"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {

namespace world { class IObject; class IPlayer; }

class SplitStepTrace
{
public:
    enum Part { Rules, World, Collisions, Services, Whole, PartCount };

    /// Null unless one of the variables above is set.
    static SplitStepTrace* instance();

    /// Brackets one part of a step.
    class Scope
    {
    public:
        explicit Scope(Part part);
        ~Scope();
    private:
        Part   m_part;
        double m_start;
    };

    void frame(double now);                                     // the head of a frame
    bool wantsWhole() const { return m_wantsWhole; }
    void step(double now, int steps, bool rulesWereDone);       // the clock is read and steps are due
    void ahead() { ++m_ahead; }                                 // a step brought forward
    // A frame drawn while collisions wait: the objects in view where the step left them, then where they are drawn,
    // then how far the frame was between two steps.
    void drawing(const std::vector<world::IObject*>& inView);
    void corrected();
    void drawn(float fraction);

private:
    struct Body
    {
        world::IObject* object;
        const char*     state;          // of the soldier it is, or hangs on
        unsigned int    flags;
        float           transform[16];
        float           speeds[6];
        float           hitPoints;
    };
    struct Mind
    {
        world::IObject* vehicle;
        bool            alive;
        std::vector<float> input;
    };
    struct Change
    {
        Change() : count(0), largest(0.0f) {}
        int   count;
        float largest;
    };
    struct Drawn
    {
        WeakPtr<world::IObject> object;
        Vec3  bare, corrected;
        float distance;
        float fraction;
        bool  own;                                              // what carries the player's camera
    };

    SplitStepTrace(std::FILE* file, int log, bool check);

    void enter(Part part);
    void leave(Part part, double seconds);
    void capture(std::map<unsigned int, Body>& bodies, std::map<world::IPlayer*, Mind>& minds) const;
    void compare();
    void note(const std::string& key, float size);
    void measureDrawn();
    void print(double now);

    std::FILE* m_file;
    int        m_log;
    bool       m_check;
    bool       m_checked;       // this step is: one in eight, the comparison being slow
    int        m_checkTurn;

    // Frames
    bool   m_wantsWhole;
    double m_nextTurn, m_nextPrint, m_ignoreUntil;
    double m_lastHead, m_reading, m_longest, m_frameSum, m_shotSum;
    int    m_frames, m_steps, m_shots, m_late, m_ahead, m_caughtUp;
    bool   m_started;
    std::vector<double> m_worst;
    double m_partSum[PartCount];
    int    m_partCount[PartCount];

    // World
    const char* m_after;                                        // the part that ended last, null when nothing is kept
    std::map<unsigned int, Body>     m_bodies;
    std::map<world::IPlayer*, Mind>  m_minds;
    std::map<std::string, Change>    m_changes;
    std::vector<Drawn> m_drawn;
    std::vector<float> m_errors[2], m_ownErrors[2];             // pixels on a 1440-line screen: bare, corrected
    int    m_compared;
    friend class Scope;
};

} // namespace hfe
} // namespace dice

#endif
