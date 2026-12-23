// [CHOSEN, not recovered] docs/sun-shadows.md. The sun's shadows of the whole level, in three depth maps:
// one near the camera, one to a few hundred metres, one for the level. The two around the camera hold the
// level's own geometry and the moving objects; the third holds the level and is drawn again only when
// something in it changed.
//
// The maps replace the directional pass of the LightManager while the shaders in use can read them, which
// is the case with the engine's own (docs/engine-shaders.md). A mod's shaders keep the shipped pass.
#ifndef BF2_GEOM_SUNSHADOWS_H
#define BF2_GEOM_SUNSHADOWS_H

#include "../Math/Mat4.h"
#include "../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace dx9rend { struct EngineTexture; }
namespace geom {

struct LightShadowRecord;

namespace sunshadows {

enum Map { NearMap, FarMap, LevelMap, MapCount };

// openbf2.sunShadows.* (SunShadowsConsole.cpp). Values outside a sensible range are clamped where they
// are used.
struct Settings
{
    bool  enabled;              // 1: of the whole level; 0: of moving objects alone, as the shipped pass draws them
    int   size;                 // side of each map, in texels
    float nearRange;            // metres in front of the camera
    float farRange;             // of a level seen to 600 metres
    float soldierRange;         // how far soldiers cast one; other objects reach farRange
    int   farInterval;          // the far map is drawn every n-th frame
    float lightmapGate;         // where a whole area of a lightmap is darker than 1 / gate, it stays dark; 0 ignores lightmaps
    bool  groundCasts;          // the hills cast too, read when a level starts; the lightmaps hold their shadows
    bool  growsWithView;        // farRange grows with the distance at which the fog of the level closes
};
Settings& settings();

// How far the shadows of this frame reach, metres in front of the camera.
float farRange();

// True when the engine's shaders are there and the graphics card can draw the maps that they read.
bool possible();
// The same for this level, whether or not they are switched on: a night map has shaders of its own (docs/engine-shaders.md).
bool supported();
void shadersChosen();                       // for the level that comes next: whose they are can be seen now

// True when this frame's maps are drawn, or the last frame's were: what the game hands to the shaders
// before the maps of a frame are drawn depends on it.
bool active();

// True while the maps hold the level too. Otherwise the near one alone is drawn, with the moving objects, and
// everything the lightmaps and the hemisphere maps know of the level's shadows still counts.
bool holdLevel();

// Places the maps for this frame. False when they cannot be drawn. `camera` is the camera's world matrix, `sun` the
// direction the light travels, `shippedRange` how far the shipped pass reaches in this level.
bool begin(const Mat4& camera, const Vec3& sun, float shippedRange);

// Makes what the first frame of a level needs, behind the loading screen.
void prepareLevel();

// Whether `map` is drawn this frame.
bool due(Map map);

// Binds and clears `map`, then draws the level's geometry into it.
void drawLevel(Map map);

// The world to clip matrix of `map`, for the moving objects drawn after drawLevel.
const Mat4& viewProjection(Map map);

// Whether an object of this size casts a shadow that `map` is read for. The far map leaves out what lies
// wholly inside the near one.
bool casts(Map map, const Vec3& centre, float radius);

// Fills the record that shaders written for one directional shadow map read, and the map it stands for:
// the near one. nearTexture answers null while the maps are not active.
void fillRecord(LightShadowRecord& record);
dx9rend::EngineTexture* nearTexture();

// The same for the water, which is seen from further away: the far map while there is one.
Map waterMap();
dx9rend::EngineTexture* waterTexture();
Mat4 receiver(Map map);

// Hands the maps to the device for the rest of the frame.
void finish();

// The light's own axes: world position to (across, up, along) in metres. Constant while the sun stands
// still, so what is computed before the maps are placed stays right.
const Mat4& lightSpace();

// Gives an ID3DXEffect the placement of this frame's maps, once per frame and effect. Effects without the
// SunData parameter are left alone.
void applyTo(void* d3dxEffect);

// [CHOSEN, not recovered] docs/weather.md. What of the level lies between `low` and `high` (x and z) drawn into the depth buffer that
// is bound, with a matrix that looks straight down. `texel` in metres, `depthScale` of a metre downwards. False without the level.
bool drawFromAbove(const Mat4& viewProjection, const float* low, const float* high, float texel, float depthScale);
// Whether it can: has the geometry of the level put together where nobody did before.
bool readyFromAbove();
// The box of the ground with what stands on it, and a number that changes with what stands there.
bool groundOf(float* low, float* high);
unsigned int changesOfLevel();
// The part of it, x and z, that has changed since this was last asked. False if there is none.
bool changedArea(float* low, float* high);

// Forgets the level's geometry, at its unloading.
void forgetLevel();

// Releases what a device reset requires.
void releaseDeviceObjects();

} // namespace sunshadows
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_GEOM_SUNSHADOWS_H
