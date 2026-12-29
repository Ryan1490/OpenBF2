// [CHOSEN, not recovered] docs/accessories.md, "Other colours". A weapon seen from its right side with the colours that he has put on it, drawn by the
// processor from the files of its mesh and of its textures: a mod has one picture of a weapon, in the colours that it comes with. No engine.
// Code/Tests/weapon_art.cpp
#ifndef MENU_MODERN_WEAPONART_H
#define MENU_MODERN_WEAPONART_H

#include <string>
#include <vector>

namespace modernmenu {

struct ArtMesh                              // what he sees himself of the weapon in his hands, from near
{
    struct Corner { float place[3], normal[3], uv[2]; };        // right, up, ahead
    struct Piece
    {
        std::string               texture;  // its colours, as the mesh names them
        bool                      holes = false;                // nothing is there where these are more than half clear
        std::vector<unsigned int> corners;  // three for each triangle
    };
    std::vector<Corner> corners;
    std::vector<Piece>  pieces;             // without what is seen through, as the glass of a sight
};
bool readMesh(const std::string& file, ArtMesh& mesh);          // the bytes of a .bundledMesh

struct ArtPaint
{
    int wide = 0, high = 0;
    std::vector<unsigned char> dots;        // blue, green, red, alpha
};
bool readPaint(const std::string& dds, int most, ArtPaint& paint);      // the first of its mips that is no larger than that

// As a TGA with 32 bits, the muzzle to the right, as large as it gets there. `paints`: of each piece; without one it is grey. `left`: from its other side, the muzzle to the left.
std::string drawSide(const ArtMesh& mesh, const std::vector<const ArtPaint*>& paints, int wide, int high, bool left = false);

// The picture that a mod has of a weapon: a .dds, or a .tga with 24 or 32 bits.
bool readPicture(const std::string& file, ArtPaint& paint);
// Whether the weapon has its muzzle on the right there: its outline is clearly that of the mesh from the right side. All pictures of the original game have it on the left, so that is
// what it is when nobody can tell.
bool looksRight(const ArtMesh& mesh, const ArtPaint& picture);

} // namespace modernmenu

#endif // MENU_MODERN_WEAPONART_H
