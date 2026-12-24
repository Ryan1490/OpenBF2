// [CHOSEN, not recovered] How often the server answers the hello of one client (OpenBF2Channel.h).
#ifndef GAME_COMMON_OPENBF2HELLO_H
#define GAME_COMMON_OPENBF2HELLO_H

namespace dice {
namespace hfe {
namespace openbf2_channel {

// A client says hello once per map. Every answer waits in a queue without a limit until the client has
// confirmed it, so a program that repeated its hello could fill the memory of the server.
const double kHelloPause = 1.0;                       // seconds, shorter than any loading

class HelloGate
{
public:
    // May this hello be answered? now: seconds of a clock that may start again.
    bool opens(double now)
    {
        if (m_heard && now >= m_at && now - m_at < kHelloPause)
            return false;
        m_heard = true;
        m_at    = now;
        return true;
    }

private:
    bool   m_heard = false;
    double m_at    = 0.0;
};

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_OPENBF2HELLO_H
