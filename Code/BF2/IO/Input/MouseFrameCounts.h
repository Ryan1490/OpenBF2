// [CHOSEN, not recovered] Mouse X/Y counts per rendered frame, beside the per-tick sampling of
// MouseDevice. The mouse device adds the counts of every poll; the HUD pointer takes them once per
// frame (Menu/BF2HudManagerInput.cpp). The tick samples are not changed.
//
// Kept outside MouseDevice so the retail class layout and interface stay untouched; there is one
// system mouse, and the device and its reader run on the main thread. A port whose mouse device
// never reports here keeps the retail per-tick pointer.
#ifndef IO_INPUT_MOUSEFRAMECOUNTS_H
#define IO_INPUT_MOUSEFRAMECOUNTS_H

namespace dice {
namespace hfe {
namespace io {
namespace mouseframe {

struct State
{
    long x;
    long y;
    unsigned long lastSequence;
    bool haveSequence;
    bool haveSource;
};

inline State& state()
{
    static State value = { 0, 0, 0, false, false };
    return value;
}

// True once a mouse device has polled and reports its counts here.
inline bool hasSource() { return state().haveSource; }

// Hands out the counts collected since the previous call and clears them.
inline void take(long& x, long& y)
{
    State& value = state();
    x = value.x;
    y = value.y;
    value.x = 0;
    value.y = 0;
}

} // namespace mouseframe
} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_INPUT_MOUSEFRAMECOUNTS_H
