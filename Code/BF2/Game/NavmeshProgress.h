// [CHOSEN, not recovered] docs/navmesh.md. Which levels of a mod get a navigation mesh of their own, and how far that is: what the
// server that makes them, the menu and the editor say to each other. Plain text, no engine.

#ifndef GAME_NAVMESHPROGRESS_H
#define GAME_NAVMESHPROGRESS_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace navmesh {

struct LevelProgress
{
    enum State { Waiting, Making, Written, Kept, Skipped, Failed };

    std::string name;
    State state;
    int percent;                        // while it is made
    double seconds;
    unsigned int bytes;                 // of its Navmesh.bin
    std::vector<std::string> flags, vehicles;   // that nobody gets to
    std::string note;                   // why it failed or was left alone, or what else there is to say

    LevelProgress() : state(Waiting), percent(0), seconds(0.0), bytes(0) {}
};

struct Progress
{
    bool over;
    bool stopped;                       // before the last of them
    std::vector<LevelProgress> levels;

    Progress() : over(false), stopped(false) {}
    int count(LevelProgress::State state) const;
    // The one being made, -1 for none.
    int current() const;
    // Stopped: what is not made yet will not be.
    void giveUp();
    std::string text() const;
    // False, and nothing changed, for a text that is not whole: somebody may be writing it.
    bool read(const std::string& text);
};

// Whether AI files with that text have bots go by such a mesh.
bool selectsMeshes(const std::string& aiFile);

const char* nameOf(LevelProgress::State state);
// One line for people: what came of it, how long that took, how large it is.
std::string describe(const LevelProgress& level);

// A level of the mod, as far as that matters here.
struct LevelFound
{
    std::string name;
    int size;                           // the largest it has for co-operative play, 0 for none: bots play nothing else
    bool isMods;                        // it lies in the mod's own folder
    bool hasAi, hasMesh;
    bool packs;                         // that lies beside its archives, and can go into them

    LevelFound() : size(0), isMods(true), hasAi(true), hasMesh(false), packs(false) {}
};

struct LevelOrder
{
    std::size_t rank;                   // in the list that was found
    bool named;                         // asked for by its name: made even if it has one
};

// What was asked for: "all", or names with commas between them. Those to make in `orders`; the others in `rest`, with why. A name
// the mod does not know is one of them. `all` leaves alone what has a mesh already.
void choose(const std::string& asked, const std::vector<LevelFound>& found, std::vector<LevelOrder>& orders,
            std::vector<LevelProgress>& rest);

} // namespace navmesh
} // namespace hfe
} // namespace dice

#endif
