// [CHOSEN, not recovered] docs/navmesh.md. Every number of the navigation mesh, by name for aiSettings.setNavmesh.

#ifndef AI_AIDLL_AI_NAVMESH_NAVMESHSETTINGS_H
#define AI_AIDLL_AI_NAVMESH_NAVMESHSETTINGS_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {

// name, default, least, most, whether the mesh of a level depends on it
#define NAVMESH_SETTINGS(X)                                                                                                 \
    X(SoldierCell, 0.125f, 0.05f, 1.0f, true)           /* metres a side; 0.25 closes doors, 0.15 some ladders */          \
    X(SoldierCellHeight, 0.025f, 0.02f, 0.5f, true)                                                                         \
    X(SoldierRadius, 0.25f, 0.1f, 1.0f, true)                                                                              \
    X(SoldierStanding, 1.7f, 0.5f, 3.0f, true)          /* the headroom he needs */                                        \
    X(SoldierCrouched, 1.4f, 0.5f, 3.0f, true)                                                                             \
    X(SoldierLying, 0.8f, 0.3f, 3.0f, true)                                                                                \
    X(SoldierStep, 0.25f, 0.05f, 1.0f, true)            /* the kerb he walks up */                                         \
    X(SoldierSlope, 0.8f, 0.1f, 2.0f, true)             /* rise over run, on a ground of friction 1 */                     \
    X(WadeDepth, 1.0f, 0.2f, 2.0f, true)                /* he swims in deeper water, his feet this far under */            \
    X(SillWidth, 1.2f, 0.0f, 3.0f, true)                /* of what holds nobody, lower than a step: crossed all the same */   \
    X(VehicleCell, 0.3f, 0.1f, 1.0f, true)                                                                                 \
    X(VehicleCellHeight, 0.1f, 0.02f, 0.5f, true)                                                                          \
    X(VehicleStep, 0.5f, 0.1f, 2.0f, true)                                                                                 \
    X(VehicleSlope, 1.0f, 0.1f, 2.0f, true)             /* the level's own, when that is less */                           \
    X(VehicleDepth, 1.0f, 0.2f, 3.0f, true)             /* the water it fords */                                           \
    X(JeepRadius, 1.2f, 0.5f, 5.0f, true)               /* half its width */                                               \
    X(JeepHeight, 2.4f, 1.0f, 6.0f, true)                                                                                  \
    X(ArmourRadius, 1.6f, 0.5f, 5.0f, true)                                                                                \
    X(ArmourHeight, 2.6f, 1.0f, 6.0f, true)                                                                                \
    X(TankRadius, 2.0f, 0.5f, 5.0f, true)                                                                                  \
    X(TankHeight, 3.0f, 1.0f, 6.0f, true)                                                                                  \
    X(BoatRadius, 1.5f, 0.5f, 10.0f, true)                                                                                 \
    X(BoatHeight, 2.5f, 1.0f, 10.0f, true)                                                                                 \
    X(BoatDepth, 1.0f, 0.3f, 5.0f, true)                                                                                   \
    X(Generate, 0.0f, 0.0f, 1.0f, false)                /* 1: makes one for a level that has none of its own */            \
    X(Threads, 0.0f, 0.0f, 64.0f, false)                /* to make it; 0: as many as the processor runs */                 \
    X(SearchThreads, 2.0f, 0.0f, 16.0f, false)          /* to look for ways; 0: the game does it itself */                 \
    X(SearchesPerFrame, 16.0f, 1.0f, 256.0f, false)     /* the others wait for the next frame */                           \
    X(Log, 1.0f, 0.0f, 2.0f, false)                     /* Navmesh.log: 0 nothing, 1 one load, 2 every change */           \
    X(Keep, 0.0f, 0.0f, 1.0f, false)                    /* keeps the one it has made on disk, and takes it from there */  \
    X(Drive, 1.0f, 0.0f, 1.0f, false)                   /* 0: vehicles and boats keep to the shipped mesh */               \
    X(HoldCourse, 1.0f, 0.0f, 1.0f, false)              /* 0: a driver turns to every target of his gun, as shipped */     \
    X(ShutSpawns, 1.0f, 0.0f, 1.0f, false)              /* 0: bots also come up where nothing leads away from, as shipped */ \
    X(Leaps, 1.0f, 0.0f, 1.0f, false)                   /* 0: nobody jumps off such a place by parachute */                \
    X(Follow, 1.0f, 0.0f, 1.0f, false)                  /* 0: none of the six below */                                     \
    X(Flags, 2.0f, 0.0f, 2.0f, false)                   /* 0: they go as if it were not there, 1: as it stood at the */    \
    X(Guns, 2.0f, 0.0f, 2.0f, false)                    /* start of the game, 2: kept in step while the game goes on */    \
    X(Destructibles, 2.0f, 0.0f, 2.0f, false)                                                                              \
    X(Things, 2.0f, 0.0f, 2.0f, false)                  /* whatever else the running layer puts there */                   \
    X(Parked, 2.0f, 0.0f, 2.0f, false)                  /* vehicles with nobody at the wheel */                            \
    X(Wrecks, 2.0f, 0.0f, 2.0f, false)                                                                                     \
    X(StillFor, 6.0f, 0.0f, 600.0f, false)              /* seconds a vehicle or a wreck keeps its place before it counts */ \
    X(LookEvery, 1.0f, 0.1f, 60.0f, false)              /* seconds between two looks at what stands there */               \
    X(Dump, 0.0f, 0.0f, 1.0f, false)                    /* writes what the mesh is made from next to it */

struct NavmeshSettings
{
#define NAVMESH_FIELD(name, standard, least, most, shapes) float name;
    NAVMESH_SETTINGS(NAVMESH_FIELD)
#undef NAVMESH_FIELD
    std::string folder;             // of the files; empty for the mod's cache
    unsigned char layers;           // Layers: the bodies a mesh is made for, a bit to each; the soldier is always one of them

    NavmeshSettings();
    // False for a name it does not know, or bodies there are none of. Keeps the value within its bounds. The first as a console
    // line has them, Folder and Layers too.
    bool set(const std::string& name, const std::string& value);
    bool set(const std::string& name, float value);
    // What the mesh of a level depends on: as bytes, and as lines of a name and a value.
    void pack(std::vector<unsigned char>& out) const;
    std::string shape() const;
    void read(const std::string& shape);        // whatever else stands in it counts for nothing
    bool makes(int body) const { return ((layers >> body) & 1) != 0; }
    // Where these are not what those are, as "TankRadius 2.5, Layers soldier+tank". `all`: also what the mesh does not depend on.
    std::string unlike(const NavmeshSettings& those, bool all) const;
};

// The mesh somebody goes by who would go by that one: the next wider one on land when a level has none for that body, -1 when it
// has none of those either.
int navmeshBodyFor(int body, unsigned char layers);

// What the AI files of a level let vehicles take, in radians, as VehicleSlope has it; 0 when it makes no sense. In thousandths:
// the engine keeps that slope as a cosine, the editor reads the files, and both have to make the same mesh of the same level.
float navmeshSlope(float radians);

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
