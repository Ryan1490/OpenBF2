// [CHOSEN, not recovered] docs/maps.md. The minimap of a level: Info/ingameMap.dds of its folder, which the game makes itself or
// the author puts there, before the one in its client.zip.
#ifndef MENU_MINIMAPTEXTURE_H
#define MENU_MINIMAPTEXTURE_H

#include "../IO/File/FileManager.h"
#include <string>

namespace dice {
namespace hfe {
namespace hud {

inline std::string minimapTextureOf(const std::string& level)
{
    const std::string folder = "Levels/" + level;
    const bool own = io::fileManager && io::fileManager->fileExists(folder + "/Info/ingameMap.dds");
    return folder + (own ? "/Info/ingameMap.tga" : "/Hud/Minimap/ingameMap.tga");      // the loader looks for the .dds itself
}

} // namespace hud
} // namespace hfe
} // namespace dice

#endif // MENU_MINIMAPTEXTURE_H
