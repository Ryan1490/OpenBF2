#pragma once
// [CHOSEN, not recovered] docs/bot-waves.md: the dead bots of a side come back together, every so many seconds.
// Rules alone, without the engine: AIStrategic/SAI.cpp asks them on each of its rounds over the dead.

#include <cmath>
#include <map>

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// aiSettings.spawnWaves <seconds>, 0: each after his own wait, as retail. Forgotten with the level (BF2AI::clear).
inline float& spawnWaves()
{
    static float seconds = 0.0f;
    return seconds;
}

const double kFreshRound = 5.0;             // seconds: who dies this early was cleared away by the new round
const float kSoonReady = 1.0f;              // seconds the server may still hold one who is called

class SpawnWaves
{
public:
    void roundBegins(double time)
    {
        m_dead.clear();
        m_next = -1.0;
        m_began = time;
    }

    void died(int bot, double time)
    {
        if (!(time >= m_began && time < m_began + kFreshRound))
            m_dead[bot] = false;
    }
    void lives(int bot) { m_dead.erase(bot); }

    // Before the bots are asked about. `every` seconds between two waves, 0: none. True: one goes now.
    bool begins(double time, float every)
    {
        m_every = every > 0.0f ? every : 0.0f;
        m_goes = false;
        if (m_every == 0.0f)
        {
            m_dead.clear();
            m_next = -1.0;
            return false;
        }
        // The first one, another interval, or a clock that started again.
        if (m_next < 0.0 || m_next > time + m_every)
            m_next = time + m_every;
        if (time < m_next)
            return false;
        m_next += m_every * (std::floor((time - m_next) / m_every) + 1.0);
        return m_goes = true;
    }

    // Whether he may look for a place to come back to. `wait`: seconds until the server would let him, which stays the
    // least there is. One who is down waits for a medic. Who has not died in this round is never held back.
    bool mayReturn(int bot, float wait, bool down)
    {
        const std::map<int, bool>::iterator it = m_dead.find(bot);
        if (m_every == 0.0f || it == m_dead.end())
            return true;
        if (m_goes && !down && wait <= kSoonReady)
            it->second = true;              // and until he lives: the place he finds may be taken before he gets there
        return it->second;
    }

    double next() const { return m_next; }

private:
    std::map<int, bool> m_dead;             // whether a wave has called him
    double m_next = -1.0, m_began = -1000.0;
    float m_every = 0.0f;
    bool m_goes = false;
};

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
