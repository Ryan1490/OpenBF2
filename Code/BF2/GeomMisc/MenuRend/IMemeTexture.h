// Client texture and canvas interface to RendDX9. [INFERRED] Interface name and header placement.
// Vector-taking methods require the caller and renderer to share one STL (the rebuilt client and
// its plugins do).
#ifndef GEOM_MENUREND_IMEMETEXTURE_H
#define GEOM_MENUREND_IMEMETEXTURE_H
#include "../../Core/BuildConfig.h"
#if !DEDICATED
#include "../../Core/IBase.h"
#include <utility>
#include <vector>
namespace dice { namespace meme { struct Quad; } }
namespace dice { namespace hfe { namespace geom {
class IMemeTexture : public IBase
{
public:
    virtual void setTexture(const char* name, const char* prefix, int flags) = 0; // +10
    // RendDX9 PE 0x10088860 returns with `retn 0Ch` (three stack arguments) and leaves no result
    // in eax: void. The third argument is never read by the body, and no caller exists in any
    // inspected image (BF2.exe has no IID 80032/CID 81032 immediate; the rebuilt Menu does not
    // call this slot), so its type cannot be observed: `unsigned int` is [CHOSEN, not recovered]
    // under the unobservable-type exception (AGENTS.md).
    virtual void createTexture(unsigned int width, unsigned int height,
                               unsigned int unread) = 0; // +14
    virtual bool drawUV(meme::Quad*, float u0, float v0, float u1, float v1) = 0; // +18
    virtual bool drawOther(IMemeTexture*, meme::Quad*) = 0; // +1C
    virtual const char* getName() const = 0;       // +20
    virtual void setUserObject(void*) = 0;        // +24
    virtual void* getUserObject() const = 0;      // +28
    virtual float getUvWidthCopy() const = 0;     // +2C
    virtual float getUvHeightCopy() const = 0;    // +30
    virtual int getPixelWidth() const = 0;       // +34
    virtual int getPixelHeight() const = 0;      // +38
    virtual int getPageWidth() const = 0;        // +3C
    virtual int getPageHeight() const = 0;       // +40
    virtual unsigned char setByte66(unsigned char) = 0; // +44
    virtual unsigned char getByte66() const = 0;  // +48
    virtual float getUOffset() const = 0;        // +4C
    virtual float getVOffset() const = 0;        // +50
    virtual float getUvWidth() const = 0;        // +54
    virtual float getUvHeight() const = 0;       // +58
    virtual void releaseTexture() = 0;          // +5C
    virtual void unload() = 0;                  // +60
    // The shipped body at +64 (PE 0x10088A20, plain `ret`) emits Debug type 6 "hmm"
    // (MemeTexture.cpp:291), which the host treats as fatal, and returns nothing.
    virtual void unsupportedOperation() = 0;    // +64 [INFERRED] name

    // Canvas points are pairs of floats. The point list crosses the boundary by value, as a
    // std::vector the client and the renderer share (issue #7); the callee owns and frees its copy.
    typedef std::pair<float, float> CanvasPoint;
    typedef std::vector<CanvasPoint> CanvasPointList;

    virtual void plotOutline(CanvasPointList points,
                             unsigned char color) = 0; // +68
    virtual void fillCanvas(unsigned char color) = 0;  // +6C
    virtual void plotAndFill(CanvasPointList points,
                             unsigned char color) = 0; // +70 [INFERRED] name
    virtual void beginShape(unsigned char clearValue) = 0; // +74
    virtual void applyCanvas(short mode) = 0;               // +78
};

// [CHOSEN, not recovered] docs/hud-extended.md. A picture whose dots the game brings itself: the letters of a font. queryInterface answers with it when it is asked for
// this; it is no interface, and only this engine knows it. Blue, green, red and how much is seen, row by row.
const unsigned int kPixelsQuery = 0x4F425058u;
struct MemePixels
{
    bool (*set)(IMemeTexture* picture, int width, int height, const unsigned char* dots);
    bool (*target)(IMemeTexture* picture, int width, int height);       // or one that the renderer draws onto: createTexture without the smaller sizes, which nobody would fill
    bool (*part)(IMemeTexture* picture, int x, int y, int width, int height, const unsigned char* dots, int pitch);    // of what `set` has made, that much anew
};
} } }
#endif
#endif
