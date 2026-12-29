// [CHOSEN, not recovered] docs/commander.md, "What the drone shows". Whom a drone has found, as the map of the original game shows it: his mark comes when the beam
// goes over him, goes along with him for 0.3 seconds, fades in the 0.5 after them and is gone until the beam comes round again (BF2.exe 0x007827A0, 0x0077A900). It
// never goes from where one was to where another one is. Each has the arrow of that map, and a radar, which knows no more than places, has it from two of them. No engine in it:
// Code/Tests/map_contacts.cpp.
#ifndef MENU_SWEEPSHOW_H
#define MENU_SWEEPSHOW_H

#include <algorithm>
#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace contacts {

const double kHolds = 0.3, kFades = 0.5, kKept = 3.5;       // kKept: so long he keeps his place in a list, for the beam comes back
// Of a radar that only says where somebody was when its beam went over him: so long that is all there, so long it grows faint, and what is left of it until the radar forgets him
// or finds him again. Without that the sign of a jet stood for five seconds where a man was by then.
const double kFresh = 0.8, kAges = 4.2, kOld = 0.3;

inline double wrapped(double degrees) { return degrees - 360.0 * std::floor(degrees / 360.0); }

struct Beam                                 // of one drone, by the clock of the server
{
    enum Way { Round, Sector, Pulse, Steady };
    int    id = 0;
    double x = 0.0, z = 0.0, metres = 0.0;
    Way    way = Round;
    double heading = 0.0, half = 35.0;      // of a sector: degrees from north, clockwise, and to either side
    double since = 0.0, period = 1.5708;    // seconds
    double wave = 0.45;                     // of a pulse: the part of the period in which it goes from the middle to the edge
};

inline double phase(const Beam& one, double time)      // 0 to 1: how much of a turn is over, or of the time from one pulse to the next
{
    const double turns = one.period > 0.0 ? (time - one.since) / one.period : 0.0;
    return turns - std::floor(turns);
}

// Where it points, degrees from north, clockwise. Round goes from the south against the clock, as that of the game does.
inline double points(const Beam& one, double time)
{
    const double part = phase(one, time);
    if (one.way == Beam::Sector)
        return wrapped(one.heading - one.half + 2.0 * one.half * std::fabs(2.0 * part - 1.0));
    return wrapped(180.0 - 360.0 * part);
}

// When it goes over a place: that moment which is nearest to `about`.
inline double passes(const Beam& one, double x, double z, double about)
{
    if (one.way == Beam::Steady || !(one.period > 0.0))
        return about;
    const double is = 57.29577951308232 * std::atan2(x - one.x, z - one.z);
    double parts[2] = { 0.0, 0.0 };
    int count = 1;
    if (one.way == Beam::Round)
        parts[0] = wrapped(180.0 - is) / 360.0;
    else if (one.way == Beam::Sector)
    {
        const double off = (std::max)(-one.half, (std::min)(one.half, std::remainder(is - one.heading, 360.0)));
        parts[0] = 0.25 - 0.25 * off / one.half;        // it sets out at the right edge
        parts[1] = 1.0 - parts[0];
        count = 2;
    }
    else if (one.way == Beam::Pulse && one.metres > 0.0)
        parts[0] = one.wave * (std::min)(1.0, std::hypot(x - one.x, z - one.z) / one.metres);
    double best = about, away = 1.0e9;
    for (int i = 0; i < count; ++i)
    {
        const double turns = (about - one.since) / one.period - parts[i], at = one.since + one.period * (std::floor(turns + 0.5) + parts[i]);
        if (std::fabs(at - about) < away)
        {
            away = std::fabs(at - about);
            best = at;
        }
    }
    return best;
}

struct Told                                 // as it has been measured
{
    unsigned int key = 0;
    double x = 0.0, z = 0.0;
    bool   looks = false;                   // a drone has him: it knows where he looks, and that is `turn`
    double turn = 0.0;                      // degrees from north, clockwise
    int    kind = 0;
    double measured = 0.0;                  // when a beam was there last
    double echoed = -1.0;                   // with `looks`: when a radar had him as well, which does not know that. -1: none has
};

// looks: `turn` is known. It is where he looks as long as a drone tells it, else where he goes, and where he went last once he stands.
struct Shown { unsigned int key = 0; double x = 0.0, z = 0.0, turn = 0.0; bool looks = false; int kind = 0; double alpha = 0.0; };

class Show
{
public:
    // `now` by the same clock. What is told comes a little after it was so: the beam and the marks are both shown `late` seconds behind.
    void tell(const std::vector<Told>& all, const std::vector<Beam>& beams, double now, double late)
    {
        m_late = late;
        for (One& one : m_all)
            one.told = false;
        for (const Told& it : all)
        {
            One* known = 0;
            for (One& one : m_all)
                if (one.is.key == it.key)
                    known = &one;
            if (!known)
            {
                m_all.push_back(One());
                known = &m_all.back();
                known->is.key = it.key;
                ++m_changes;
            }
            One& one = *known;
            const bool first = !one.last;
            bool anew = first;
            one.told = true;
            one.last = now;
            one.is.kind = it.kind;
            if (it.looks)
            {
                if (!one.drone || it.measured - one.measured > 0.4)     // what comes over the network says it to a tenth of a second
                {
                    anew = one.drone = true;
                    one.measured = it.measured;
                    const Beam* const by = over(beams, it.x, it.z);
                    one.lit = by ? passes(*by, it.x, it.z, it.measured - 0.05) : it.measured;
                    one.always = by && by->way == Beam::Steady;
                    if (now - late - one.lit > 0.15)
                        one.lit = now - late;           // it has come too late for that
                    if (one.lit - (now - late) > 0.6)
                        one.lit = now - late;
                }
                one.seen = now;
            }
            if (!it.looks || it.echoed >= 0.0)
            {
                const double when = it.looks ? it.echoed : it.measured;
                if (!one.echo || when - one.echoed > 0.4)
                {
                    anew = one.echo = true;
                    one.echoed = when;
                    one.heard = now - late;
                }
                one.hears = now;
            }
            else if (now - one.hears > kFades)
                one.echo = false;
            // Where he goes, by where he was two metres ago: places come in quarters of one.
            const double gone[2] = { it.x - one.step[0], it.z - one.step[1] };
            const bool goes = !first && gone[0] * gone[0] + gone[1] * gone[1] >= 4.0;
            if (it.looks || goes)
            {
                one.face = it.looks ? it.turn : 57.29577951308232 * std::atan2(gone[0], gone[1]);
                m_changes += !one.is.looks && !first;
                one.is.looks = true;
            }
            if (first || it.looks || goes)
            {
                one.step[0] = it.x;
                one.step[1] = it.z;
            }
            const double shown = alphaOf(one, now), away = std::hypot(it.x - one.to[0], it.z - one.to[1]);
            if (anew || shown <= 0.0 || away > 60.0)
            {
                one.from[0] = one.to[0] = it.x;
                one.from[1] = one.to[1] = it.z;
                one.from[2] = one.to[2] = one.face;
                one.at = now;
            }
            else if (it.x != one.to[0] || it.z != one.to[1] || one.face != one.to[2])
            {
                double here[3];
                place(one, now, here);
                std::copy(here, here + 3, one.from);
                one.lasts = (std::max)(0.05, (std::min)(0.3, now - one.at));
                one.at = now;
                one.to[0] = it.x;
                one.to[1] = it.z;
                one.to[2] = here[2] + std::remainder(one.face - here[2], 360.0);
            }
        }
        const std::size_t before = m_all.size();
        m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [now](const One& one) { return !one.told && now - one.last > (one.drone && !one.always ? kKept : kFades); }), m_all.end());
        m_changes += before != m_all.size();
    }

    // Everybody who has a place in the list, also who is not to be seen at this moment: alpha 0.
    void shown(double now, std::vector<Shown>& all) const
    {
        all.clear();
        for (const One& one : m_all)
        {
            Shown is = one.is;
            double here[3];
            place(one, now, here);
            is.x = here[0];
            is.z = here[1];
            is.turn = wrapped(here[2]);
            is.alpha = alphaOf(one, now);
            all.push_back(is);
        }
    }

    int changes() const { return m_changes; }           // another one has come, or one has gone
    double late() const { return m_late; }
    void clear() { m_changes += !m_all.empty(); m_all.clear(); }

private:
    struct One
    {
        Shown  is;
        bool   told = false;
        double last = 0.0;
        bool   drone = false, always = false;           // a drone has found him: when, from when on his mark is lit, and when it was told last
        double measured = 0.0, lit = 0.0, seen = 0.0;
        bool   echo = false;                            // and so of a radar
        double echoed = 0.0, heard = 0.0, hears = 0.0;
        double step[2] = { 0.0, 0.0 }, face = 0.0;      // where he was when his direction was known last, and which it is
        double from[3] = { 0.0, 0.0, 0.0 }, to[3] = { 0.0, 0.0, 0.0 }, at = 0.0, lasts = 0.1;
    };

    // Whom both have found is there as the one shows him that shows more of him.
    double alphaOf(const One& one, double now) const
    {
        const auto faded = [](double since) { return (std::max)(0.0, (std::min)(1.0, 1.0 - since / kFades)); };
        const double time = now - m_late;
        double is = 0.0;
        if (one.drone && time >= one.lit)
            is = one.always ? faded(now - one.seen) : faded(time - one.lit - kHolds);
        if (one.echo && time >= one.heard)
            is = (std::max)(is, faded(now - one.hears) * (std::max)(kOld, (std::min)(1.0, 1.0 - (1.0 - kOld) * (time - one.heard - kFresh) / kAges)));
        return is;
    }
    static void place(const One& one, double now, double* here)
    {
        const double part = (std::max)(0.0, (std::min)(1.0, (now - one.at) / one.lasts));
        for (int i = 0; i < 3; ++i)
            here[i] = one.from[i] + (one.to[i] - one.from[i]) * part;
    }
    static const Beam* over(const std::vector<Beam>& beams, double x, double z)
    {
        const Beam* best = 0;
        double nearest = 0.0;
        for (const Beam& one : beams)
        {
            const double away = std::hypot(x - one.x, z - one.z);
            if (away <= one.metres * 1.1 + 10.0 && (!best || away < nearest))
            {
                best = &one;
                nearest = away;
            }
        }
        return best;
    }

    std::vector<One> m_all;
    double           m_late = 0.0;
    int              m_changes = 0;
};

} // namespace contacts
} // namespace hfe
} // namespace dice

#endif // MENU_SWEEPSHOW_H
