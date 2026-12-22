// [CHOSEN, not recovered] docs/graphics-settings.md. The moment of a frame when a page of the client may draw over it:
// everything is drawn, the interface included, and nothing is presented yet. The renderer posts it as an event, so its
// two exports stay the only ones (RendDX9Abi/RendDX9.def).
#ifndef RENDMISC_OVERLAYFRAME_H
#define RENDMISC_OVERLAYFRAME_H

namespace dice {
namespace hfe {

// Of the renderer's events, category 11.
const unsigned int kOverlayFrameEvent = 40;

struct OverlayFrame
{
    void* device;                           // IDirect3DDevice9; the back buffer is its render target
    int   width, height;
    bool  world;                            // a frame of the game; false for one of the menus
    // Lays the picture so far over itself, out of focus and pale: `strength` 0 to 1, and wholly inside `sheet` (left, top,
    // right, bottom in pixels; may be null).
    void (*soften)(float strength, const float* sheet);
    // The picture so far, before any page, as a .jpg of at most `widest` pixels. False when the file cannot be written.
    bool (*save)(const char* file, int widest);
    // The middle of it, `side` x `side` pixels from the top left, 0xRRGGBB. False when it is smaller than that.
    bool (*read)(int side, unsigned* points);
    void (*film)();                         // the film of the main menu over everything (RendDX9/MenuFilm.h)
    // Keeps the picture so far; fade() lays it over those of later frames, `strength` 0 to 1, moved `across` the screen and
    // `larger` than it. It is gone after a frame that asked for neither (RendDX9/PageFade.h).
    bool (*keep)();
    void (*fade)(float strength, float across, float larger);
    bool  open;                             // only while the event is handed out: a listener reached later draws nothing
    mutable bool covers;                    // said by the listener: a page lies over the picture, and over the console in it
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_OVERLAYFRAME_H
