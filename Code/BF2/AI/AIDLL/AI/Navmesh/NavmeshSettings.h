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
    X(Threads, 0.0f, 0.0f, 64.0f, false)                /* to make it; 0: as many as the processor runs */                 \
    X(SearchThreads, 2.0f, 0.0f, 16.0f, false)          /* to look for ways; 0: the game does it itself */                 \
    X(SearchesPerFrame, 16.0f, 1.0f, 256.0f, false)     /* the others wait for the next frame */                           \
    X(Log, 1.0f, 0.0f, 2.0f, false)                     /* Navmesh.log: 0 nothing, 1 one load, 2 every change */           \
    X(Keep, 1.0f, 0.0f, 1.0f, false)                    /* keeps the mesh of a level on disk */                            \
    X(Follow, 1.0f, 0.0f, 1.0f, false)                  /* goes round what the running layer adds */                       \
    X(Dump, 0.0f, 0.0f, 1.0f, false)                    /* writes what the mesh is made from next to it */

struct NavmeshSettings
{
#define NAVMESH_FIELD(name, standard, least, most, shapes) float name;
    NAVMESH_SETTINGS(NAVMESH_FIELD)
#undef NAVMESH_FIELD
    std::string folder;             // of the files; empty for the mod's cache

    NavmeshSettings();
    // False for a name it does not know. Keeps the value within its bounds.
    bool set(const std::string& name, float value);
    // What the mesh of a level depends on.
    void pack(std::vector<unsigned char>& out) const;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif
