// [CHOSEN, not recovered] docs/commander.md. Whether what a commander uses, and what stands at a flag, still serves its side. The rule alone, no engine:
// Code/Tests/post_flags.cpp.
#ifndef GAME_COMMAND_FLAGWATCH_H
#define GAME_COMMAND_FLAGWATCH_H

#include <map>

namespace dice {
namespace hfe {
namespace command {

class FlagWatch
{
public:
    static constexpr double kNobody = 10.0;     // seconds that a flag may be nobody's: an enemy who only comes by does not turn everything off
    static constexpr double kBack = 15.0;       // that it takes to serve again once the flag is back

    // `side`: whose the post is; `flag`: whose its flag is now, 0: nobody's.
    bool serves(unsigned int post, int side, int flag, double now)
    {
        One& one = m_all[post];
        if (!one.known || one.flag != flag || now < one.since)
        {
            one.since = one.known ? now : now - 1.0e6;      // as it was when the round began it has always been
            one.known = true;
            one.flag = flag;
        }
        if (flag == side)
            one.cut = one.cut && now - one.since < kBack;
        else if (flag != 0)
            one.cut = true;
        else
            one.cut = one.cut || now - one.since >= kNobody;
        return !one.cut;
    }
    void clear() { m_all.clear(); }

private:
    struct One { bool known = false, cut = false; int flag = 0; double since = 0.0; };
    std::map<unsigned int, One> m_all;
};

} // namespace command
} // namespace hfe
} // namespace dice

#endif // GAME_COMMAND_FLAGWATCH_H
