// [CHOSEN, not recovered] docs/lamps.md. What the renderer asks the game about the lamps of a level, by events of category 11 as in EffectLines.h.
#ifndef RENDMISC_LAMPVIEWS_H
#define RENDMISC_LAMPVIEWS_H

namespace dice {
namespace hfe {

const unsigned int kLampsEvent = 60;                    // LampsAsk
const unsigned int kLevelFacesEvent = 61;               // LevelFacesAsk

struct LampsAsk
{
    unsigned size = sizeof(LampsAsk);
    bool     answered = false;                          // comes back: asked while another event is on its way, it is answered later
    bool     many = false;                              // these come back: openbf2.lamps.many of the mod
    bool     bounce = false;                            // openbf2.lamps.bounce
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

} // namespace hfe
} // namespace dice

#endif // RENDMISC_LAMPVIEWS_H
