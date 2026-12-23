// [CHOSEN, not recovered] Ryan1490/OpenBF2#21. No world grid or retained object pointers.
#ifndef SOUND_LOCALAMBIENCE_H
#define SOUND_LOCALAMBIENCE_H

#include "AmbienceRole.h"
#include <cmath>

namespace dice { namespace hfe { namespace ambience {

struct Point { float x, y, z; };
enum Event { Shot, Burst, Blast, Overflight };

inline float square(float x) { return x*x; }
inline float separation(Point a, Point b) {
    return square(a.x-b.x) + square(a.y-b.y) + square(a.z-b.z);
}
inline float unit(float x) { return !(x>0) ? 0 : x<1 ? x : 1; }

struct Activity {
    // At 30 Hz a shot lasts up to 12 s, a blast up to 34 s. Unsigned age
    // subtraction also works across the signed engine frame counter boundary.
    struct Patch {
        Point center = {};
        unsigned tick = 0;
        float level = 0, reach = 0;
        Event event = Shot;
    };
    static constexpr unsigned Capacity = 16;
    Patch recent[Capacity] = {};
    unsigned evictions = 0;

    static float duration(Event e) {
        return e == Blast ? 32.0f : e == Burst ? 23.0f : e == Overflight ? 16.0f : 10.0f;
    }

    // Merge sound layers in the same neighbourhood. A single shot cannot
    // replace a blast, or extend its full hold for as long as shooting continues.
    bool hear(unsigned now, Event event, Point source, Point ear, float audible) {
        const float reach = event == Blast ? 125.0f : event == Overflight ? 110.0f : 75.0f;
        const float distance2 = separation(source,ear);
        if (!(distance2 < reach*reach && audible > 0.015f)) return false;
        const float level = unit(audible * 6.0f) * (1.0f - distance2/(reach*reach));
        if (level < 0.04f) return false;
        const bool gun = event == Shot || event == Burst;
        Patch* slot = nullptr;
        unsigned oldest = 0;
        for (auto& p : recent) {
            unsigned age = now - p.tick;
            if (p.level && age > 1080) p.level = 0;
            if (p.level && separation(source,p.center) < 24*24 &&
                (event == p.event || (gun && (p.event == Shot || p.event == Burst)))) {
                if (gun && age >= 2 && age <= 12) event = Burst;
                if (age < 2) {
                    if (level > p.level) p.level = level;
                    return true;
                }
                slot = &p;
                break;
            }
            if (!slot || !p.level || (slot->level && age > oldest)) {
                slot = &p;
                oldest = age;
            }
        }
        if (slot->level && separation(source,slot->center) >= 24*24) ++evictions;
        *slot = Patch{source, now, level, reach, event};
        return true;
    }

    float gain(unsigned now, Control kind, Point at, unsigned seed) const {
        if (kind != Wildlife && kind != Insects) return 1;
        const bool insects = kind == Insects;
        float reduction = 0;
        for (const auto& p : recent) {
            const unsigned age = now - p.tick;
            if (!p.level || age > 1080) continue;
            const float distance2 = separation(at,p.center);
            if (!(distance2 < p.reach*p.reach)) continue;
            float seconds = duration(p.event) + (seed % 31u) * 0.075f;
            if (insects) seconds *= 0.45f;
            const float hold = seconds * 0.23f;
            const float u = unit((age / 30.0f - hold) / (seconds - hold));
            const float amount = p.event == Blast ? 0.96f : p.event == Burst ? 0.85f :
                                 p.event == Overflight ? 0.62f : 0.48f;
            const float loss = amount * p.level * (1 - distance2/(p.reach*p.reach))
                             * (1 - u*u*(3 - 2*u));
            if (loss > reduction) reduction = loss;
        }
        return 1.0f - reduction;
    }
};

// Existing map wind and foliage only. The speed-dependent loop and the
// weather system have their own envelopes, both remain independent.
inline float air(unsigned tick, unsigned seed, float shelter, bool foliage) {
    const float phase = (tick % 1800u) * (6.2831853f / 1800.0f) + (seed % 97u);
    const float gust = 0.5f + 0.3f*std::sin(phase*5) + 0.2f*std::sin(phase*9);
    return (1.0f - (foliage ? 0.10f : 0.065f)*gust) * (1.0f - 0.45f*unit(shelter));
}

inline float approach(float current, float target, int steps) {
    const float rate = target < current ? 0.23f : 0.085f;
    return current + (target-current)*unit(steps*rate);
}

} } }
#endif
