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

// A quad that lies within its clip as a whole is drawn without it for once: to cut it costs more than all the rest. The painter moves it half a unit first.
class Uncut
{
public:
    explicit Uncut(meme::Quad& quad) : m_quad(quad), m_clip(quad.clip)
    {
        if (!m_clip || quad.texture2)                        // a mask lies over the clip
            return;
        const float left = m_clip->x + 0.5f, top = m_clip->y + 0.5f, right = left + m_clip->width, foot = top + m_clip->height;
        for (const meme::QuadCorner& corner : quad.corners)
            if (!(corner.x >= left && corner.x <= right && corner.y >= top && corner.y <= foot))
                return;
        quad.clip = nullptr;
    }
    ~Uncut() { m_quad.clip = m_clip; }

private:
    Uncut(const Uncut&) = delete;
    Uncut& operator=(const Uncut&) = delete;

    meme::Quad&             m_quad;
    const meme::Rect* const m_clip;
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDQUAD_H
