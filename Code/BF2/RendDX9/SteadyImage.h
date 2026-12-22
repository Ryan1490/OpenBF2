// [CHOSEN, not recovered] docs/steady-image.md. Three things that keep the image still while the camera moves, and the settings of a fourth:
// smaller levels for the textures that lack them, soft edges on fences and leaves of static meshes, and a
// short fade where a mesh changes its level of detail.
#ifndef BF2_RENDDX9_STEADYIMAGE_H
#define BF2_RENDDX9_STEADYIMAGE_H

#include <string>

namespace dice {
namespace hfe {
namespace dx9rend {

struct EngineTexture;

namespace steady {

// openbf2.image.* (RendererConsole.cpp).
struct Settings
{
    bool  textureMips;          // read when a texture is loaded
    bool  softCutouts;
    float detailFade;           // seconds; 0 switches at once
    float detailDistance;       // the distances of all levels of detail are multiplied by it, 0.25 to 4
    bool  fineColors;           // DeepPicture.h
};
Settings& settings();

// The renderer's own factor for the distances of every mesh (Renderer +0x84C) is the one of the player's quality
// level times detailDistance. Either changes it.
void setQualityDetailDistance(float factor);
void setDetailDistance(float factor);

// ---- textures ----

// The levels a texture of this family (its mip class) gets when its file has one. 1 leaves it as it is.
unsigned int wantedMipLevels(int mipClass, unsigned int format, unsigned int width, unsigned int height,
                             unsigned int smallest);

// Starts making levels 1 to count - 1 of `texture` from `data`, on another thread. The texture must have room for
// them and is kept until they are in place.
void startMipLevels(EngineTexture* texture, unsigned int format, unsigned int width, unsigned int height,
                    unsigned int count, const void* data, unsigned int size);

// Puts the levels started so far in place, waiting for those that are not ready. Call before a frame is drawn.
void finishMipLevels();

// ---- cut-out textures ----

// Around the drawing of the static meshes' queues.
void beginWorldPass(bool canSoften);
void endWorldPass();

// Whether the effect of this name draws a cut-out texture whose edge is to be softened.
bool softens(const std::string& effectName);

// ---- levels of detail ----

// A mesh that was on screen in the last frame changes from `leaving` to `entering`.
void detailChanged(const void* mesh, int geometry, int leaving, int entering);

// For a mesh about to queue its draws in level `lod`: from here to detailQueued, the entries get the samples that
// belong to this level. Answers the level that is still fading out and must be queued too, or -1.
int  detailQueueing(const void* mesh, int geometry, int lod);
void detailQueued();
bool detailFading(const void* mesh);        // both levels of detail of the mesh are being drawn

// The samples of the entries queued now; ~0 for all.
unsigned int queuedSamples();

} // namespace steady
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_STEADYIMAGE_H
