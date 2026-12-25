// [CHOSEN, not recovered] docs/hud-extended.md, "A key that turns the gun". It brings the gun of a seat to a contact of the radar in the way that the mouse does: as fast as the
// turret turns and no faster, without a shot, and only until the player moves the mouse himself. Without the engine: Code/Tests/gun_turn.cpp.
#ifndef GAME_GAMECLIENT_GUNTURN_H
#define GAME_GAMECLIENT_GUNTURN_H

#include <algorithm>
#include <cmath>
#include <string>

namespace dice {
namespace hfe {

namespace io { class PlayerInput; }
namespace world { class IPlayer; }

namespace gunturn {

// One axis. How much a turret turns for one count of the mouse is another number for each of them, and some turn the other way: it finds out as it goes.
class Axis
{
public:
    void begin() { *this = Axis(); }
    // `off`: degrees that are missing, before this step. The input for it.
    float step(double off, double seconds)
    {
        if (m_known && seconds > 0.0)
        {
            const double turned = m_off - off, wanted = m_off > 0.0 ? 1.0 : -1.0;
            if (m_off * off < 0.0 && std::fabs(off) < 20.0)
                m_gain *= 0.55;                                         // it went past
            else if (std::fabs(off) > 1.0 && turned * wanted < 0.6 * std::fabs(off) * seconds)
                m_gain = (std::min)(6.0, m_gain * (1.0 + 2.5 * seconds));      // too slow
            m_wrong = turned * wanted < -0.02 && std::fabs(off) > 1.0 ? m_wrong + seconds : 0.0;
            if (m_wrong > 0.2)
            {
                m_way = -m_way;
                m_wrong = 0.0;
            }
        }
        m_off = off;
        m_known = true;
        if (std::fabs(off) < 0.25)
            return 0.0f;
        return static_cast<float>(m_way * (std::max)(-4.0, (std::min)(4.0, off * m_gain)));
    }

private:
    double m_off = 0.0, m_gain = 0.05, m_wrong = 0.0, m_way = 1.0;
    bool   m_known = false;
};

class Turn
{
public:
    void begin()
    {
        m_across.begin();
        m_up.begin();
        m_on = true;
        m_time = m_there = 0.0;
        m_least = 1.0e9;
        m_since = 0.0;
    }
    void ends() { m_on = false; }
    bool on() const { return m_on; }
    // `across`, `up`: degrees to where it should point, to the right and upwards. `own`: how much he moves the mouse himself. False: it has ended.
    bool step(double across, double up, double seconds, double own, float& x, float& y)
    {
        const double off = std::fabs(across) + std::fabs(up);
        m_time += seconds;
        m_there = std::fabs(across) < 0.8 && std::fabs(up) < 0.8 ? m_there + seconds : 0.0;
        if (off < m_least - 0.3)
        {
            m_least = off;
            m_since = m_time;
        }
        // It is there; it does not get nearer, for its turret goes no further; or he wants to aim himself.
        if (!m_on || m_there > 0.15 || m_time - m_since > 1.6 || m_time > 20.0 || own > 1.5)
            return m_on = false;
        x = m_across.step(across, seconds);
        y = m_up.step(up, seconds);
        return true;
    }

private:
    Axis   m_across, m_up;
    bool   m_on = false;
    double m_time = 0.0, m_there = 0.0, m_least = 1.0e9, m_since = 0.0;
};

#if !DEDICATED
bool offered();                                     // the mod has it
bool pressed(const std::string& key);               // a key as the options name it; true: it was for this
void apply(world::IPlayer* player, io::PlayerInput& input);         // each sample of his input, before anybody else gets it
bool turns();
#endif

} // namespace gunturn
} // namespace hfe
} // namespace dice

#endif // GAME_GAMECLIENT_GUNTURN_H
