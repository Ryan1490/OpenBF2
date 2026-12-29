// [CHOSEN, not recovered] docs/smoke-volume.md. What the renderer gets of the smoke that fills rooms, by an event of category 11 as in EffectLines.h.
#ifndef RENDMISC_SMOKEVIEWS_H
#define RENDMISC_SMOKEVIEWS_H

namespace dice {
namespace hfe {

const unsigned int kSmokeViewsEvent = 54;              // SmokeViewsAsk

const unsigned int kSmokeBlocksEvent = 55;             // SmokeBlocksAsk

struct SmokeBlocksAsk                                   // of the names over the heads of players
{
    const float* from;
    const float* to;
    bool         friendly;                              // one of his own
    bool         blocks;                                // comes back
};

struct SmokeHoleView
{
    float a[3], radius;                                 // metres; a ball, or all along the way to b
    float b[3], left;                                   // 1: open, 0: closed again
    float glow;                                         // of a tracer that has just gone through, 0 to 1
};

struct SmokeView
{
    enum { Holes = 12 };
    unsigned             number;                        // its cells never change: another number, other cells
    const unsigned char* texels;                        // Volume::texels
    int                  across, high;                  // cells along x and z, and upwards
    float                cell, wayStep;                 // metres
    float                low[3];                        // the corner of the first cell
    float                front, edge;                   // metres of way
    float                thick;                         // more than 1 in a small closed room
    float                lasts;                         // 1; on its way to 0 while it thins out
    float                clear;                         // metres that one sees into it
    float                colour[3];
    float                ground;                        // how much of the colour of the ground there it takes on
    float                age;                           // seconds
    float                from[3], reach;                // where it comes out; metres of way when all of it is out
    float                boxLow[3], boxHigh[3];         // nothing of it is outside now, what rolls out of its cells included
    float                allLow[3], allHigh[3];         // the same when all of it is out
    float                wind[2];                       // metres a second along x and z, in the open
    float                rises;                         // metres a second that what one sees of it rolls upwards
    int                  holes;
    SmokeHoleView        hole[Holes];
};

struct SmokeViewsAsk
{
    unsigned         size = sizeof(SmokeView);
    bool             draws = false;                     // this renderer shows them; otherwise the effect of the mod plays
    float            sun[3] = { 0.0f, 1.0f, 0.0f };     // the way to it, one metre
    bool             on = false;                        // comes back: the mod has smoke that fills rooms
    const SmokeView* views = 0;                         // come back; good until the next update of the game
    int              count = 0;
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_SMOKEVIEWS_H
