// [CHOSEN, not recovered] docs/kits.md. Mods put the pictures of the HUD together on large ones, with a list of what is where
// (Menu/Atlas/*.tai), and leave the single files out. Our pages want one of them by itself. No engine. Code/Tests/menu_atlas.cpp
#ifndef MENU_MODERN_ATLAS_H
#define MENU_MODERN_ATLAS_H

#include <map>
#include <string>

namespace modernmenu {

struct AtlasPart
{
    std::string file;                       // the large picture, "Menu/Atlas/WeaponsIcons1.dds"
    float       left = 0.0f, top = 0.0f, width = 0.0f, height = 0.0f;       // parts of it
};

// The name under which a picture is in the lists: as the scripts have it, from Menu/HUD/Texture on, small letters, without its ending.
std::string atlasName(const std::string& path);

// One list. A picture that another one had before keeps its place there.
void readAtlas(const std::string& text, std::map<std::string, AtlasPart>& parts);

// That part of the bytes of a DDS (DXT1, DXT3, DXT5 or 32 bits), as a TGA. Empty when it cannot be had.
std::string cutOut(const std::string& dds, const AtlasPart& part);

// Four by four dots of a packed picture, line by line, each blue, green, red and alpha. `kind`: the 1, 3 or 5 of DXT.
void unpackBlock(const unsigned char* block, int kind, unsigned char (&out)[64]);

} // namespace modernmenu

#endif // MENU_MODERN_ATLAS_H
