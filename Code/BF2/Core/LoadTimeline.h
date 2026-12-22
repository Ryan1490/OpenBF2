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

// For the loading page of Menu/Modern: the part of the load that is behind, 0 to 1, as steady as the last load of the
// level allows (LoadForecast.h); the seconds that are left; and the phase, "Textures" for example. A screen that has just
// opened stands at 0 until its load begins.
void screenOpened();
double shown();
double secondsLeft();
std::string phase();

// The file that the load opens, by its name alone, and how many it has opened in this phase; `usual` is how many there
// were the last time, 0 when that is not known. FileManager tells of each one.
void opened(const std::string& path);
std::string item(int& count, int& usual);
bool firstTime();                           // no finished load of the level in LoadTime.log: its shaders are compiled now

// Work that a level needs only once, with a name of its own in the log: "Navmesh", from the mesh of the bots. Told again and
// again while it lasts; a count of 0 ends it. work() gives its name, empty for none, and the part that is done, 0 to 1.
void working(const std::string& name, int done, int count);
std::string work(double& part);

// Adds a line to the entry, for a subsystem that has its own figures.
void note(const std::string& text);

// Writes the entry.
void end();

// Writes an entry that is still open as interrupted and stops listening. The event manager ends the
// program with a fatal message when a listener outlives the engine, so the engine's shutdown calls this.
void shutdown();

} // namespace loadtimeline
} // namespace hfe
} // namespace dice

#endif // CORE_LOADTIMELINE_H
