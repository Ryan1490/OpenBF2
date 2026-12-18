// [CHOSEN, not recovered] Where a level load spends its time: one entry per load, appended to
// LoadTime.log in the client's working directory. The parts come from the progress events that the
// engine posts anyway. Main thread only. docs/loading.md

#ifndef CORE_LOADTIMELINE_H
#define CORE_LOADTIMELINE_H

#include <string>

namespace dice {
namespace hfe {
namespace loadtimeline {

// Starts the entry of a level load. One that an aborted load left open is written first, as interrupted.
void begin(const std::string& level);

// Counts a loading-screen repaint and the seconds it took, or a repaint that was left out. Ignored
// outside a load, like the calls below.
void repainted(double seconds);
void repaintSkipped();

// Adds a line to the entry, for a subsystem that has its own figures.
void note(const std::string& text);

// Writes the entry.
void end();

} // namespace loadtimeline
} // namespace hfe
} // namespace dice

#endif // CORE_LOADTIMELINE_H
