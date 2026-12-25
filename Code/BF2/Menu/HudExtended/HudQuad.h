// [CHOSEN, not recovered] docs/hud-extended.md. What a quad of OpenBF2's HUD says besides those of 2005, in words of it that the game sets to 0 and nobody reads:
// which piece of its picture it shows, and that its corners have colours of their own.
#ifndef MENU_HUDEXTENDED_HUDQUAD_H
#define MENU_HUDEXTENDED_HUDQUAD_H
#include "../../Core/BuildConfig.h"
#if !DEDICATED

#include "../../External/BFMeme/Quad.h"

#include <cstring>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

const std::uint32_t kPiece = 0x4F424650u, kColours = 0x4F424643u;

// From its left top, 0 to 1. A piece of a piece: of what it shows already.
inline bool pieceOf(const meme::Quad& quad, float (&uv)[4])
{
    if (quad.state20[0] != kPiece)
        return false;
    std::memcpy(uv, &quad.state20[1], sizeof(uv));
    return true;
}
inline void showPiece(meme::Quad& quad, float left, float top, float right, float bottom)
{
    float now[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    pieceOf(quad, now);
    const float wide = now[2] - now[0], high = now[3] - now[1];
    const float next[4] = { now[0] + wide * left, now[1] + high * top, now[0] + wide * right, now[1] + high * bottom };
    quad.state20[0] = kPiece;
    std::memcpy(&quad.state20[1], next, sizeof(next));
}

// The colour of a node multiplies them; it takes the place of those of 2005.
inline void keepColours(meme::Quad& quad) { quad.state20[5] = kColours; }
inline bool keepsColours(const meme::Quad& quad) { return quad.state20[5] == kColours; }

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDQUAD_H
