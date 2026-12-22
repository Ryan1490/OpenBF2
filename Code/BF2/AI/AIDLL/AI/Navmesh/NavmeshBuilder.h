// [CHOSEN, not recovered] docs/navmesh.md. Makes one square of the mesh with Recast. Reads the scene only: any number of
// threads may build at once, and the same scene always gives the same bytes.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHBUILDER_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHBUILDER_H

#include <map>
#include <string>
#include <vector>

#include "NavmeshContract.h"
#include "NavmeshMemory.h"
#include "NavmeshSettings.h"

class rcContext;
struct rcCompactHeightfield;
struct rcHeightfield;
struct rcSpan;

namespace dice {
namespace hfe {
namespace ai {

class NavmeshScene;
struct NavmeshAdditions;
struct NavmeshEdits;

// Changes with anything that makes the same scene give another mesh.
const unsigned int kNavmeshVersion = 8;

// The area of a polygon.
enum NavmeshArea
{
    AreaClosed,
    AreaStand,
    AreaCrouch,
    AreaLie,
    AreaSwim,
    AreaBrink,                      // upright, with a drop or a slope that holds nobody a step aside, or where his feet slip
    AreaJoin                        // the first of the ways added over what cannot be walked, one to each Crossing
};

// Its flags.
enum NavmeshFlag
{
    FlagOpen = 1,
    FlagOutside = 2,                // of the combat area
    FlagDear = 4,                   // a metre costs twice as much there
    FlagDearer = 8                  // four times; both: eight times
};

// What a metre costs on a polygon by its flags, against one that nobody has marked.
inline float navmeshPrice(unsigned short flags)
{
    return (flags & FlagDear ? 2.0f : 1.0f) * (flags & FlagDearer ? 4.0f : 1.0f);
}

// Bodies made from the same cells.
enum NavmeshLayer
{
    LayerSoldier,
    LayerVehicles,
    LayerBoat,
    kNavmeshLayers
};

// How a layer is cut into squares.
struct NavmeshGrid
{
    float originX, originZ, size;
    int across, along;

    int count() const { return across * along; }
};

typedef std::vector<unsigned char> NavmeshTile;         // a Detour tile, empty when nobody goes there

// What carries him over a cell that holds nobody: the nearest floor, how high it is and how far, in cells.
struct NavmeshSill
{
    int floor, x, z, away;
};
typedef std::map<const rcSpan*, NavmeshSill> NavmeshSills;

class NavmeshBuilder
{
public:
    NavmeshBuilder(const NavmeshScene& scene, const NavmeshSettings& settings);

    static NavmeshLayer layerOf(int body);
    NavmeshGrid gridOf(int layer) const;
    float radiusOf(int body) const;
    float heightOf(int body) const;
    // Whether the settings have a mesh made for any body of that layer.
    bool makes(int layer) const;
    // Fills the tiles of the layer's bodies, leaves the others alone; those the settings leave out stay empty. `error` says what Recast refused, or that there is no
    // memory left.
    bool build(int layer, int x, int z, const NavmeshAdditions* additions, NavmeshTile (&out)[kNavmeshBodies],
               std::string& error) const;
    // The square alone, for what reaches beyond one: its border, in metres.
    float border(int layer) const;
    // Once a batch of squares is made: gives back the memory they were made in.
    void rest() const { m_memory.rest(); }

private:
    struct Cells;
    bool make(int layer, int x, int z, const NavmeshAdditions* additions, NavmeshTile (&out)[kNavmeshBodies],
              std::string& error) const;
    bool fill(int layer, unsigned char bodies, const NavmeshAdditions* additions, const Cells& cells, rcHeightfield& field, NavmeshSills& sills,
              std::string& error) const;
    void addGround(rcContext& context, int layer, const Cells& cells, rcHeightfield& field) const;
    void addSolids(rcContext& context, int layer, const NavmeshAdditions* additions, const Cells& cells,
                   rcHeightfield& field) const;
    void setPostures(const Cells& cells, rcCompactHeightfield& open) const;
    void setBrinks(const Cells& cells, const rcHeightfield& field, const std::vector<unsigned char>& unsure,
                   rcCompactHeightfield& open) const;
    void addPlanks(rcContext& context, unsigned char bodies, const NavmeshEdits& edits, const Cells& cells, rcHeightfield& field) const;
    bool cut(int body, const NavmeshAdditions* additions, const Cells& cells, rcCompactHeightfield& open, NavmeshTile& out,
             std::string& error) const;

    const NavmeshScene& m_scene;
    const NavmeshSettings m_settings;
    std::vector<float> m_holds;     // by material, the least y of a normal that holds a soldier
    std::vector<bool> m_slick;      // by material: an edge of it gives his feet no hold
    mutable NavmeshMemory m_memory;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
