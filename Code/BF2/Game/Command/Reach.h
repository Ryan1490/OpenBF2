// [CHOSEN, not recovered] docs/commander.md. How much of his post a commander has where he is: he does not go to fight with all that it gives him. The rule
// alone, no engine: Code/Tests/command_reach.cpp.
#ifndef GAME_COMMAND_REACH_H
#define GAME_COMMAND_REACH_H

#include <algorithm>

#include "CommandLink.h"

namespace dice {
namespace hfe {
namespace command {

// The more, the better. OnlyVoice: the orders to squads, as any leader has them.
enum Reach { OnlyVoice, InTouch, AtPost };

struct ReachRule
{
    float post = 0.0f;                          // metres to an installation of his that stands; 0: no limit, as in the original game
    float link = 0.0f;                          // up to where he still has a crate and a vehicle; 0: two and a half times as far

    bool  isOn() const { return post > 0.0f; }
    float touch() const { return link > 0.0f ? (std::max)(link, post) : 2.5f * post; }
};

// `had`: his side has ever had one on this map, else there is nothing to be near to. `metres`: to the nearest one that serves him, below 0: none stands.
// `up`: he is alive and on his feet; who is not has at most what a radio gives.
inline Reach reachAt(const ReachRule& rule, bool had, bool up, float metres)
{
    if (!rule.isOn() || !had)
        return AtPost;
    if (metres < 0.0f)
        return OnlyVoice;
    if (!up)
        return InTouch;
    return metres <= rule.post ? AtPost : metres <= rule.touch() ? InTouch : OnlyVoice;
}

inline bool reaches(Reach reach, int asset) { return reach == AtPost || (reach == InTouch && (asset == AssetCrate || asset == AssetVehicle)); }
inline float waitTimes(Reach reach) { return reach == AtPost ? 1.0f : 2.0f; }       // how much longer from one crate to the next

// What he gains he has at once; what he loses, after a while, for somebody who only goes around his guns.
class ReachWatch
{
public:
    static constexpr double kGrace = 10.0;

    Reach now(Reach found, double time)
    {
        if (!m_known || found >= m_has || time < m_since || time - m_since >= kGrace)
        {
            m_has = found;
            m_since = time;
            m_known = true;
        }
        m_found = found;
        return m_has;
    }
    // Seconds until he loses something, 0: he does not.
    double left(double time) const { return m_known && m_found < m_has ? (std::max)(0.0, kGrace - (time - m_since)) : 0.0; }
    void clear() { m_known = false; }

private:
    bool   m_known = false;
    Reach  m_has = AtPost, m_found = AtPost;
    double m_since = 0.0;
};

} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_REACH_H
