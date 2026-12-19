// [CHOSEN, not recovered] The fast lightmap trace of the editor: the shipped generator's samples, lights and files
// (LightmapGeneration.cpp, TerrainLightSampling.cpp, MeshLightSampling.cpp) with the visibility computed by
// DirectionTracer. LightmapGeneration's traces ask it first; it declines what it does not do and the shipped trace
// runs. Editor flavour only: 1.50 never creates the generator, and the game image keeps no trace of this.
// How it differs from the shipped trace: docs/editor-lightmaps.md.

#ifndef BF2_GEOM_LIGHTMAPGENERATION_FASTLIGHTMAPTRACE_H
#define BF2_GEOM_LIGHTMAPGENERATION_FASTLIGHTMAPTRACE_H

#if defined(BF2_IMAGE_RENDDX9) && defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace world { class LightSource; }
namespace geom {

class LightmapGeneration;
struct OccluderRecord;

// lightmapGeneration.fastTrace: on by default, 0 for the shipped trace.
bool fastLightmapTraceEnabled();
void setFastLightmapTraceEnabled(bool enabled);

// Whether an object's new lightmap keeps the lamp light of the one it replaces where it is the brighter. For a level
// whose lamps went after its lightmaps were made: AIX's Dalian_plant has two of the thirty-three DICE lit it with. Off
// by default: a lamp taken away takes its light with it.
bool fastLightmapTraceKeepsLampLight();
void setFastLightmapTraceKeepsLampLight(bool keep);

// Two files on disk, empty for none (LightmapChanges.h). A whole trace of the terrain or of all objects writes its
// scene at `after`. With `before`, the scene the level's lightmaps were traced with, it traces only what the
// objects that moved, came or went since can reach; the shipped trace, which knows no such part, then never stands in
// for it.
const std::string& fastLightmapTraceSceneBefore();
void setFastLightmapTraceSceneBefore(const std::string& path);
const std::string& fastLightmapTraceSceneAfter();
void setFastLightmapTraceSceneAfter(const std::string& path);

// The folder on disk, with its slash, of the objects' lightmaps to replace that are not where the new ones go: their
// sizes are kept. Empty for none.
const std::string& fastLightmapTraceOldLightmaps();
void setFastLightmapTraceOldLightmaps(const std::string& folder);

// What the last fast trace did and how long each step took, or why it declined.
const std::string& fastLightmapTraceReport();

// Traces the terrain's blocks (`block` -1: every one from m_firstBlock on) and writes their lightmaps. False when
// it declines; otherwise `result` is the trace's answer.
bool fastTraceTerrain(LightmapGeneration& generator, int block, bool& result);

// Traces every (geom, lod) of `records` and writes their lightmaps. `index` and `count` place the call in a list of
// them (-1, -1 for none): the scene is kept between the calls of one list.
bool fastTraceObjects(LightmapGeneration& generator, std::vector<OccluderRecord>& records, int index, int count,
                      bool& result);

// LightmapGeneration.cpp: the objects the shipped traceAllObjects traces, and the ones it lets cast shadows.
void lightmapTracedObjects(std::vector<OccluderRecord>& out);
void lightmapOccluderObjects(LightmapGeneration& generator, std::vector<OccluderRecord>& out);

// The level's enabled point and spot lights that cast static shadows. gatherLights leaves out the dynamic ones, and
// with them the lamps of the stock levels: houselight_big is dynamic, yet DICE's Dalian_plant lightmaps hold its light
// around the two glow3 the level has.
void lightmapLamps(std::vector<world::LightSource*>& out);

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9 && BF2_IMAGE_EDITOR
#endif // BF2_GEOM_LIGHTMAPGENERATION_FASTLIGHTMAPTRACE_H
