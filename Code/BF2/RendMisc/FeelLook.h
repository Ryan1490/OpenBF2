// [CHOSEN, not recovered] docs/stun.md, docs/suppression.md. What a bomb, a hit and rounds that pass close do to the whole picture and to the weapon in it. The renderer asks for it in each
// picture of the game (category 11, as RendMisc/VisionLook.h).
#ifndef RENDMISC_FEELLOOK_H
#define RENDMISC_FEELLOOK_H

namespace dice {
namespace hfe {

const unsigned int kFeelEvent = 48;

struct FeelLook
{
    float seconds = 0.0f;               // since the last picture
    float trail = 0.0f;                 // seconds that what moves leaves behind it
    float blur = 0.0f;                  // 0 to 1, more towards the edge
    float twice = 0.0f;                 // of the height of the screen: how far the two eyes are apart
    float grey = 0.0f;                  // 0 to 1
    float flash = 0.0f;                 // 0 to 1
    float tunnel = 0.0f;                // 0 to 1: how pressed he is; only the middle stays sharp
    float dark = 0.0f, black = 0.0f;    // 0 to 1: from the edge inwards, and all of it (docs/death-camera.md)
    float across = 0.0f, up = 0.0f;     // of the weapon: parts of the screen, to the right and upwards
    float roll = 0.0f;                  // degrees, over to the left
    bool  awaited = false;              // the mod has it: the shaders are made now, and not when the first bomb falls

    bool covers() const { return trail > 0.0f || blur > 0.0f || twice > 0.0f || grey > 0.0f || flash > 0.0f || tunnel > 0.0f || dark > 0.0f || black > 0.0f; }
    bool moves() const { return across != 0.0f || up != 0.0f || roll != 0.0f; }
};

} // namespace hfe
} // namespace dice

#endif // RENDMISC_FEELLOOK_H
