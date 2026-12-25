// [CHOSEN, not recovered] docs/hud-extended.md, "When he is hit". What a blow draws over the HUD: a border, an arc at the side it came from, cracks, sparks, a flash. All of it
// of quads, the same in Direct3D 9 and 11/12.
#ifndef MENU_HUDEXTENDED_HUDOVERLAY_H
#define MENU_HUDEXTENDED_HUDOVERLAY_H
#include "../../Core/BuildConfig.h"
#if !DEDICATED

#include "HudShapes.h"

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

class Overlay : public Shape
{
public:
    Overlay() : Shape("HudExtendedOverlayShape") {}

protected:
    void draw(const meme::Rect& bounds) override;

private:
    void edge();
    void sides();
    void cracks();
    void sparks();
    void flash();
    void fill(const Dot (&at)[4], const Colour (&colour)[4]);
};

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDOVERLAY_H
