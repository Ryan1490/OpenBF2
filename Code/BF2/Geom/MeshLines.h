// [CHOSEN, not recovered] docs/jobs.md. The lines that meshes trace as they are drawn (the height over what is below, the height over
// what throws shade, the roof, the glow of a lamp, the lights around), as queries that can be answered before the meshes are drawn.

#ifndef GEOM_MESHLINES_H
#define GEOM_MESHLINES_H

#include "../Scene/Object/LineBatch.h"

namespace dice {
namespace hfe {
namespace world {
class IObject;
class ObjectPredicator;
}
namespace geom {

class BundledMesh;
class SkinnedMesh;
class StaticMesh;

// The three lines of updateHeightOverTerrain, from `position` to `y` above it (below it when negative).
world::LineQuery heightLine(const Vec3& position, float y, const void* root);
world::LineQuery sunHeightLine(const Vec3& position, float y);
world::LineQuery roofLine(const Vec3& position, float y, const void* root);

// The same three for a root of this visual bounding radius.
void askHeightLines(const world::LineBatch& batch, const Vec3& position, float radius, const void* root);

// ObjectManager::intersectLine with `filter`, which accepts what the query accepts; or its answer, when the geometry pass asked for
// this very line beforehand.
bool traceMeshLine(const world::LineQuery& query, world::ObjectPredicator* filter, bool includeTerrain, bool terrainTwoSided,
                   world::IObject*& hitObject, Vec3& hitPoint, Vec3& hitNormal, int& hitPart);

// Each asks for the lines that its draw is about to trace; `lights` is what lightLinesAreNeeded answered.
void skinnedMeshAskLines(SkinnedMesh& mesh, bool lights, const world::LineBatch& batch);      // SkinnedMesh.cpp
void bundledMeshAskLines(BundledMesh& mesh, bool lights, const world::LineBatch& batch);      // BundledMeshHeight.cpp
void staticMeshAskLines(StaticMesh& mesh, const world::LineBatch& batch);         // StaticMesh.cpp

// Whether any light may call for a line in this pass, then the lines of gatherLightsForGeometry with these arguments.
bool lightLinesAreNeeded();                                                       // XpLightManager.cpp, with the next one
void askLightLines(void* geometry, unsigned int required, int maxLights, const world::LineBatch& batch);

// ObjectDrawer's geometry pass, from before its first mesh to after its last one.
class MeshLinePass
{
public:
    MeshLinePass();
    ~MeshLinePass();
    void ask(world::IObject* const* begin, world::IObject* const* end);
    void run();

private:
    MeshLinePass(const MeshLinePass&);
    MeshLinePass& operator=(const MeshLinePass&);

    const world::LineBatch* m_batch;        // 0 when lines are not asked for
};

} // namespace geom
} // namespace hfe
} // namespace dice

#endif
