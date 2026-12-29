// [CHOSEN, not recovered] docs/effects.md, "Tracers that shine". What the renderer asks the game about the tracers in the air, by an event of category 11 as in EffectLines.h.
#ifndef RENDMISC_TRACERVIEWS_H
#define RENDMISC_TRACERVIEWS_H

namespace dice {
namespace hfe {

const unsigned int kTracersEvent = 63;                  // TracersAsk

// A line of light, from its head back to where it was a moment before.
struct TracerView
{
    float       head[3], tail[3];
    float       colour[3];                              // times how bright it burns now
    float       core, halo;                             // metres, from its middle
    float       haloBright;
    float       left;                                   // of its light at the tail, 0 to 1
    float       widest;                                 // of what burns, as one sees it: metres one metre away. A beam at the end of one's own barrel would fill the picture
    float       glow, glowSize;                         // what spills over its edges: how strong, how large; 1 as usual
    float       lights, lightBright;                    // metres that it lights, 0: nothing; how brightly, 1 as usual
    const void* owner;                                  // another one for each of them
};

// The smoke that a heavy one leaves, from its younger end to the older one.
struct TracerSmoke
{
    float young[3], old[3];
    float ages[2];                                      // seconds of the two ends, over all that it lasts: 0 to 1
    float covers, thin, wide;                           // how much of what is behind it; metres from its middle when it is new, and in the end
};

struct TracersAsk
{
    unsigned          size = sizeof(TracerView);
    bool              draws = false;                    // this renderer draws them: the game leaves out their meshes
    const TracerView* views = 0;                        // these come back; good until the next question
    int               count = 0;
    const TracerSmoke* smokes = 0;
    int               threads = 0;
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_TRACERVIEWS_H
