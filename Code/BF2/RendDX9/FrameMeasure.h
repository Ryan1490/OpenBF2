// [CHOSEN, not recovered] Per-frame render measurements: processor time, graphics card time, draws and
// triangles. Off unless the environment variable BF2_MEASURE names a settings file; the format of that
// file and of the table it produces is in docs/render-measure.md.

#ifndef RENDDX9_FRAMEMEASURE_H
#define RENDDX9_FRAMEMEASURE_H

namespace dice {
namespace hfe {
namespace dx9rend {
namespace measure {

enum WaitKind { WaitPresent, WaitFence, WaitKindCount };

/// Whether a measurement runs: set by start(), cleared by finish().
extern bool g_enabled;

/// Reads the settings file. Call once, when the renderer is initialized.
void start();
/// Collects the last results and writes the table. Call while the device still exists. Does nothing
/// when the measurement has already stopped at the tick the settings file names.
void finish();
/// Counts a draw that bypasses the renderer's own statistics.
void countDraw(unsigned int triangles);
/// Marks the end of the frame's draws. Returns the mode to pass to present(): 2 shows the frame, as
/// always when no measurement runs, 3 leaves it undisplayed.
unsigned int submit();

void beginFrame();
void endFrame();
void addWait(WaitKind kind, bool begin);

/// Covers one renderFrame call.
class Frame
{
public:
    Frame() { if (g_enabled) beginFrame(); }
    ~Frame() { if (g_enabled) endFrame(); }

private:
    Frame(const Frame&);
    Frame& operator=(const Frame&);
};

/// Covers a call that can block on the display or the graphics card. That time is reported apart from
/// the processor's own work.
class Wait
{
public:
    explicit Wait(WaitKind kind) : m_kind(kind) { if (g_enabled) addWait(m_kind, true); }
    ~Wait() { if (g_enabled) addWait(m_kind, false); }

private:
    Wait(const Wait&);
    Wait& operator=(const Wait&);

    WaitKind m_kind;
};

} // namespace measure
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_FRAMEMEASURE_H
