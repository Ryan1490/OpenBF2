// [CHOSEN, not recovered] docs/accessories.md, "Other colours". The game's side of the picture of a weapon with the colours that he has put on it
// (ModernMenuWeaponArt.h): its files are read beside the game, it is drawn beside the game, and the page has it a moment later. No page waits for it.
#ifndef MENU_MODERN_MODERNMENUPAINTING_H
#define MENU_MODERN_MODERNMENUPAINTING_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace modern {
namespace painting {

// "game:@paint/..." once it is there. Empty until then, and where nothing that he has put on `weapon` has other colours. `seen`: the one of the mod
// that looks as it does now, with a sight that is on it. For every picture of the page.
// `own`: it is drawn as well with the colours that it has by itself on this level (texturemanager.customTextureSuffix), which the picture of the mod does not know.
// `like`: the picture of the mod, whose place it takes: the muzzle is on that side as well.
std::string picture(const std::string& weapon, const std::string& seen, const std::vector<std::string>& accessories, bool own = false, const std::string& like = std::string());
bool read(const std::string& name, std::string& data);          // what follows "@paint/"
void frame();                                                   // once for each picture

} // namespace painting
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // MENU_MODERN_MODERNMENUPAINTING_H
