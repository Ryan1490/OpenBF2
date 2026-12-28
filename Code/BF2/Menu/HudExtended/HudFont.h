// [CHOSEN, not recovered] docs/hud-extended.md. A font file of the mod, .ttf or .otf, for the words of the HUD. Its letters are drawn from their outlines for the
// screen in use, dot for dot, where the fonts of 2005 are pictures made for 600 lines.
#ifndef MENU_HUDEXTENDED_HUDFONT_H
#define MENU_HUDEXTENDED_HUDFONT_H
#include "../../Core/BuildConfig.h"
#if !DEDICATED

#include "../Font.h"

#include <string>

namespace dice {
namespace hfe {
namespace geom { class IMemeTexture; }
namespace hud {
namespace extended {

// "Fonts/MyFont.ttf:14" is that file, 14 units of the HUD high; such a name goes wherever the name of a .dif goes. Null: no such name, or no such file.
bool        isOutlineFont(const std::string& name);
menu::Font* loadOutlineFont(const std::string& name);

// The picture of the letters that were drawn last, and where it is white: a line or a panel that is drawn out of it does not end the row of what goes to the card
// at once. Null: there are no such letters yet.
geom::IMemeTexture* lettersWithWhite(float& u, float& v);

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
#endif // MENU_HUDEXTENDED_HUDFONT_H
