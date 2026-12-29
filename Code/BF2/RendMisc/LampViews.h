// [CHOSEN, not recovered] docs/lamps.md. What the renderer asks the game about the lamps of a level, by events of category 11 as in EffectLines.h.
#ifndef RENDMISC_LAMPVIEWS_H
#define RENDMISC_LAMPVIEWS_H

namespace dice {
namespace hfe {

const unsigned int kLampsEvent = 60;                    // LampsAsk
const unsigned int kLevelFacesEvent = 61;               // LevelFacesAsk
const unsigned int kLampShotsEvent = 62;                // LampShotsAsk
const unsigned int kLampMoversEvent = 64;               // LampMoversAsk; 63 is TracerViews.h
const unsigned int kMoverShapeEvent = 65;               // MoverShapeAsk

struct LampsAsk
{
    unsigned size = sizeof(LampsAsk);
    bool     answered = false;                          // comes back: asked while another event is on its way, it is answered later
    bool     many = false;                              // these come back: openbf2.lamps.many of the mod
    bool     bounce = false;                            // openbf2.lamps.bounce
};

// The shots since the last question whose weapon has a flame at the muzzle and no lamp (openbf2.lamps.shots).
struct LampShot
{
    const void* weapon;
    float       place[3], metres;
    const void* carrier;                                // the whole that it belongs to; Mover::whole
};
// A fire that goes on and whose effect has no lamp (openbf2.lamps.fires).
struct LampFire
{
    const void* owner;
    float       place[3], metres;
    const void* carrier;
};
struct LampShotsAsk
{
    unsigned        size = sizeof(LampShotsAsk);
    const LampShot* shots = 0;                          // these come back; good until the next question
    int             many = 0;
    const LampFire* fires = 0;                          // all that burn now, the nearest ones
    int             burning = 0;
};

// What stands about a place and lets no light through. The game goes about it a little at a time: one asks again with every picture until `number` changes.
struct LevelFacesAsk
{
    enum { Ground = 255, Water = 254 };                 // of kinds; the others are the colours of `colours`
    unsigned             size = sizeof(LevelFacesAsk);
    float                middle[3] = { 0.0f, 0.0f, 0.0f }, metres = 0.0f;       // 0: nothing is wanted any more
    unsigned             number = 0;                    // these come back; good until the next question
    float                about[4] = { 0.0f, 0.0f, 0.0f, 0.0f };                 // the middle of what is there now, and its metres
    const float*         corners = 0;                   // nine numbers for each face
    const unsigned char* kinds = 0;                     // one for each
    int                  faces = 0;
    float                colours[64][3];                // what a face of that kind throws back
};

// Soldiers and whatever else moves: what of them stands in the light of a lamp near by. Soldiers are the capsules of their bones that shots are held against, the others the faces of their parts.
struct MoverCapsule { float from[3], radius, to[3], none; };
struct MoverPart
{
    const void* shape;                                  // which faces: MoverShapeAsk
    float       into[12];                               // from the world into its own space: three rows, each with its shift last
    float       middle[3], radius;                      // of a ball about it, in the world
};
struct Mover
{
    const void* whole;                                  // the object
    float       middle[3], radius;
    int         first, capsules, parts;                 // the first one of the capsules, or of the parts
};
struct LampMoversAsk
{
    unsigned            size = sizeof(Mover);
    float               middle[3] = { 0.0f, 0.0f, 0.0f }, metres = 0.0f;
    const Mover*        movers = 0;                     // these come back; good until the next question
    int                 count = 0;
    const MoverCapsule* capsules = 0;
    const MoverPart*    parts = 0;
};
struct MoverShapeAsk
{
    unsigned     size = sizeof(MoverShapeAsk);
    const void*  shape = 0;
    const float* corners = 0;                           // comes back: nine numbers for each face, in its own space; good until the next question. 0: it is not there any more
    int          faces = 0;
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_LAMPVIEWS_H
