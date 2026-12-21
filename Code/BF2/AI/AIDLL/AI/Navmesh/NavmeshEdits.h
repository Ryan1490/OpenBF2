// [CHOSEN, not recovered] docs/navmesh.md. What the maker of a level has changed in its navigation mesh by hand: the lines of
// its AI/Navmesh.ai. They are laid over what the engine makes, so that making it again loses nothing of them.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHEDITS_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHEDITS_H

#include <string>
#include <vector>

#include "NavmeshContract.h"

namespace dice {
namespace hfe {
namespace ai {

const unsigned char kAllBodies = 31;            // a bit to each NavmeshBody
const unsigned char kAllVehicles = 1 << BodyJeep | 1 << BodyArmour | 1 << BodyTank;

// soldier, jeep, armour, tank, boat, vehicles (the three on land), all. 0 for anything else.
unsigned char navmeshBodies(const std::string& name);
std::string navmeshBodiesName(unsigned char bodies);

struct NavmeshBox
{
    Vec3 low, high;
};
void navmeshWiden(NavmeshBox& box, const Vec3& by);

// One dab of a brush. Where two meet the later one counts.
struct NavmeshDab
{
    enum Kind { Close, Open, Avoid };
    Kind kind;
    Vec3 at;
    float radius;
    float times;                    // Avoid: what a metre costs there, 2, 4 or 8
    unsigned char bodies;

    // Whether that place lies under it: as far up and down as it is wide, and a man's height more.
    bool covers(float x, float y, float z) const;
};

// A floor laid from one place to another: a ramp over some steps, a board over a gap.
struct NavmeshPlank
{
    Vec3 from, to;
    float width;
    unsigned char bodies;           // one for any vehicle is there for all of them

    // Its corners, in order.
    void corners(Vec3 (&out)[4]) const;
};

// A way between two places that nobody can walk.
struct NavmeshAddedWay
{
    Vec3 from, to;
    unsigned char crossing;         // Crossing: walk, jump or fall
    bool bothWays;
    unsigned char bodies;
};

// Objects of this template stop nobody.
struct NavmeshIgnored
{
    std::string name;               // lower case
    unsigned char bodies;
};

struct NavmeshEdits
{
    std::vector<NavmeshDab> dabs;
    std::vector<NavmeshPlank> planks;
    std::vector<NavmeshAddedWay> ways;
    std::vector<NavmeshIgnored> ignored;

    bool empty() const { return dabs.empty() && planks.empty() && ways.empty() && ignored.empty(); }
    std::size_t size() const { return dabs.size() + planks.size() + ways.size() + ignored.size(); }
    void clear();
    // `name` in lower case.
    bool ignores(const std::string& name, unsigned char bodies) const;
    // What has to be made again once these take the place of `before`. `names`: of the objects that stop somebody again, or
    // no longer; who has the level knows where they stand.
    void changes(const NavmeshEdits& before, std::vector<NavmeshBox>& boxes, std::vector<std::string>& names) const;

    // One line of the file: closeNavmesh, openNavmesh, avoidNavmesh, layNavmesh, joinNavmesh, ignoreNavmesh. Centimetres
    // count, less than that does not. False with what is wrong about it; nothing is added then, so that no line can harm the
    // game.
    bool add(const std::string& command, const std::vector<std::string>& values, std::string& wrong);
    static bool knows(const std::string& command);

    // Their lines, and back from a whole file. `wrong`: one entry to each line that was left out, with its number.
    std::string text() const;
    void read(const std::string& text, std::vector<std::string>& wrong);
    // That file with these in place of those it has. Every other line of it stays; one that says nothing, for being mistyped,
    // as a remark.
    std::string rewrite(const std::string& text) const;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
