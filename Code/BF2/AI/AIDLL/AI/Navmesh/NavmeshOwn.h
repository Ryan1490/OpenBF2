// [CHOSEN, not recovered] docs/navmesh.md. The mesh that belongs to a level, its AIPathFinding/Navmesh.bin: made in the editor, with what was
// changed by hand already in it, or by the server that prepares a mod. The game reads it and never writes one.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHOWN_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHOWN_H

#include <string>
#include <vector>

#include "NavmeshEdits.h"
#include "NavmeshFile.h"

namespace dice {
namespace hfe {
namespace ai {

class NavmeshScene;

// Changes when a file of this kind can no longer be read, or its polygons mean something else. Never for a mesh that is only
// made better: somebody has worked on those by hand.
const unsigned int kNavmeshFormat = 1;
const unsigned int kNavmeshOwn = 0x314F4E42u;   // BNO1, what such a file begins with; then its format

// Whether the first eight bytes are those of a file this build can read.
inline bool isOwnOfToday(const unsigned int (&head)[2]) { return head[0] == kNavmeshOwn && head[1] == kNavmeshFormat; }

// What stood in the level when its mesh was made, well enough to tell later what has changed. Another build of the game reads
// the same level with other last digits: a centimetre is no change.
class NavmeshTraces
{
public:
    NavmeshTraces() : m_width(0), m_depth(0), m_low(0.0f), m_step(1.0f) {}
    void take(const NavmeshScene& scene);
    // Where the scene is no longer what it was. How many objects and pieces of ground that makes.
    int compare(const NavmeshScene& scene, std::vector<NavmeshBox>& changes) const;

private:
    friend void writeOwn(const struct NavmeshOwn& own, std::vector<unsigned char>& out);
    friend bool readOwn(const std::vector<unsigned char>& file, struct NavmeshOwn& own);

    struct Object
    {
        unsigned int name;                      // of its template
        unsigned int shape;                     // of what stops somebody: its faces, and how well feet hold on them
        Vec3 at, turned;                        // its place, and one that moves when it is turned
        NavmeshBox box;
    };
    bool isGroundWhole() const;

    std::vector<Object> m_objects;
    // The ground as the level has it: each height in steps from the lowest one, how well feet hold on each of its squares in
    // hundredths, the water over each or over all in fiftieths of a metre.
    int m_width, m_depth;
    float m_low, m_step;
    std::vector<unsigned short> m_heights;
    std::vector<unsigned char> m_holds;
    std::vector<short> m_water;
};

struct NavmeshOwn
{
    std::string shape;                          // the settings it was made with: NavmeshSettings::shape()
    std::string edits;                          // the changes by hand it has in it: NavmeshEdits::text()
    NavmeshTraces traces;
    std::vector<NavmeshPiece> pieces;           // one to a body
};

void writeOwn(const NavmeshOwn& own, std::vector<unsigned char>& out);
// False when the file is not whole, or of another time.
bool readOwn(const std::vector<unsigned char>& file, NavmeshOwn& own);

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
