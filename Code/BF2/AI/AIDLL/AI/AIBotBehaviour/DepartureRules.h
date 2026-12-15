// [CHOSEN, not recovered] docs/retail-fixes.md: Drivers wait for passengers.
// Plain arithmetic, tested by Code/Tests/departure_rules.cpp.
#ifndef AI_AIDLL_AI_AIBOTBEHAVIOUR_DEPARTURERULES_H
#define AI_AIDLL_AI_AIBOTBEHAVIOUR_DEPARTURERULES_H

namespace dice {
namespace hfe {
namespace ai {
namespace departure {

// BF2142 1.51 (AIDLL.dll 0x100D1CB0, "Wait For Passengers"): 75 m, 10 s (0x10067BA8), aircraft only.
const float  kPassengerRange = 75.0f;
const double kWaitTime = 10.0;
// [CHOSEN] A swimmer needs longer: past the 10 s the driver waits for one who still comes closer.
const double kLongestWait = 30.0;
const double kProgressTime = 4.0;
const float  kProgressMetres = 2.0f;

// What the driver sees at one moment.
struct Surroundings
{
    Surroundings() : freeSeats(0), nearest(-1.0f), moving(false), underFire(false) {}
    int   freeSeats;
    float nearest;      // metres to the closest passenger to come, negative without one
    bool  moving;
    bool  underFire;
};

// One bot's departure from one vehicle. It waits once; after that it drives off for good.
class Departure
{
public:
    Departure() : m_vehicle(0xFFFFFFFFu), m_since(0.0), m_last(0.0), m_left(0.0), m_gone(false), m_closest(-1.0f),
                  m_progress(0.0), m_freeSeats(0) {}

    // The bot is on foot: the next vehicle starts anew, also when it is the same one.
    void walk() { m_vehicle = 0xFFFFFFFFu; }

    // Seconds it waited, up to when it drove off.
    double waited() const { return (m_gone ? m_left : m_last) - m_since; }

    bool waits(unsigned int vehicle, double now, const Surroundings& seen)
    {
        if (vehicle != m_vehicle || now < m_last)
        {
            m_vehicle = vehicle;
            m_since = now;
            m_gone = false;
            m_closest = -1.0f;
            m_freeSeats = seen.freeSeats;
        }
        m_last = now;
        if (m_gone)
            return false;
        // Somebody got in: the next one starts from farther away.
        if (seen.freeSeats != m_freeSeats)
        {
            m_freeSeats = seen.freeSeats;
            m_closest = -1.0f;
        }
        if (seen.nearest >= 0.0f && (m_closest < 0.0f || seen.nearest < m_closest - kProgressMetres))
        {
            m_closest = seen.nearest;
            m_progress = now;
        }
        const double waitedFor = now - m_since;
        const bool comes = seen.nearest >= 0.0f && seen.nearest <= kPassengerRange;
        const bool comesCloser = now - m_progress < kProgressTime;
        m_gone = seen.freeSeats <= 0 || !comes || seen.moving || seen.underFire || waitedFor >= kLongestWait
              || (waitedFor >= kWaitTime && !comesCloser);
        if (m_gone)
            m_left = now;
        return !m_gone;
    }

private:
    unsigned int m_vehicle;
    double       m_since;
    double       m_last;
    double       m_left;
    bool         m_gone;
    float        m_closest;
    double       m_progress;
    int          m_freeSeats;
};

} // namespace departure
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTBEHAVIOUR_DEPARTURERULES_H
