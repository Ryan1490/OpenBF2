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
    void (*film)();                         // the film of the main menu over everything (RendDX9/MenuFilm.h)
    bool  open;                             // only while the event is handed out: a listener reached later draws nothing
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_OVERLAYFRAME_H
