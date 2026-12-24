// [CHOSEN, not recovered] Rules of the hello between our client and our server (OpenBF2Channel.h), without
// any engine type: Code/Tests/openbf2_hello.cpp runs them alone.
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

// Who holds the controls of a vehicle, seen from this program.
enum Hand { HandNobody, HandBot, HandHere, HandElsewhere };

// Do both sides move that vehicle by the same rules? The game of a driver foresees his own motion. An EA client
// does it without the settings that only we know, and an EA server moves him without them: applied on one side
// alone, they set the vehicle back at every correction. understands: the other side announced that it knows them.
inline bool movesAlike(bool server, Hand hand, bool understands)
{
    return understands || (server && hand != HandElsewhere);
}

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_OPENBF2HELLO_H
