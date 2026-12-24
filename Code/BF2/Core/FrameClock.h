// [CHOSEN, not recovered] Measurement only, off unless BF2_FRAME_LOG is set: where the main thread
// spends a frame. Every two seconds FrameTime.log gets one line for the frames that carried a
// 30 Hz simulation step and one for those that did not - the difference between the two is the
// hitch a player feels. Stages may nest (Sound runs inside Tick).
// Projectiles: a third line, "proj", gives per-second counts (launches, updates, collision checks,
// explosions and the objects they examined, network bits) and the mean projectiles updated per tick.

#ifndef CORE_FRAMECLOCK_H
#define CORE_FRAMECLOCK_H

#include <chrono>

namespace dice {
namespace hfe {
namespace frameclock {

enum Stage
{
    Tick, Logic, Bots, Events, Players, Objects, Physics, Collision, Network, Sound, SoundRays, FrameObjects, Render,
    Projectiles, PointPhysics, Explosions,
    StageCount
};

enum Counter
{
    ProjectileLaunches, ProjectileUpdates, ProjectileChecks, ProjectileHits, ExplosionCount, ExplosionTargets,
    ProjectileNetBits,
    CounterCount
};

bool armed();
void add(Stage stage, double ms);
void count(Counter counter, int amount);
void mark(const char* what);                    // a line of its own among the numbers: when something has begun
inline void count(Counter counter) { count(counter, 1); }
void frame(int ticks);              // the end of a main-loop frame

class Scope
{
public:
    explicit Scope(Stage stage) : m_stage(stage), m_armed(armed())
    {
        if (m_armed)
            m_start = std::chrono::steady_clock::now();
    }
    ~Scope()
    {
        if (m_armed)
            add(m_stage, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count());
    }

private:
    Scope(const Scope&);
    Scope& operator=(const Scope&);

    Stage m_stage;
    bool  m_armed;
    std::chrono::steady_clock::time_point m_start;
};

} // namespace frameclock
} // namespace hfe
} // namespace dice

#endif // CORE_FRAMECLOCK_H
