// [CHOSEN, not recovered] Menu/Modern/ModernMenuAtlas: one picture of the HUD out of the large ones that a mod has put them on.
#include "../BF2/Menu/Modern/ModernMenuAtlas.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace modernmenu;

namespace {

int s_failed = 0;

void check(bool good, const char* what)
{
    if (good)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

void put32(std::string& file, std::size_t at, unsigned int value)
{
    for (int i = 0; i < 4; ++i)
        file[at + i] = static_cast<char>(value >> (8 * i));
}

// A DDS header for `wide` by `high`; `four` is DXT1, DXT5 or nothing for 32 bits.
std::string header(unsigned int wide, unsigned int high, const char* four)
{
    std::string file(128, '\0');
    std::memcpy(&file[0], "DDS ", 4);
    put32(file, 4, 124);
    put32(file, 12, high);
    put32(file, 16, wide);
    put32(file, 76, 32);
    put32(file, 80, four ? 4u : 0x41u);
    if (four)
        std::memcpy(&file[84], four, 4);
    else
    {
        put32(file, 88, 32);
        put32(file, 92, 0x00FF0000u);
        put32(file, 96, 0x0000FF00u);
        put32(file, 100, 0x000000FFu);
        put32(file, 104, 0xFF000000u);
    }
    return file;
}

struct Pixel { int r, g, b, a; };

// Of a TGA with 32 bits, from the upper left corner.
bool pixelOf(const std::string& tga, int x, int y, Pixel& pixel)
{
    const unsigned char* const bytes = reinterpret_cast<const unsigned char*>(tga.data());
    if (tga.size() < 18 || bytes[2] != 2 || bytes[16] != 32 || !(bytes[17] & 0x20))
        return false;
    const int wide = bytes[12] | bytes[13] << 8, high = bytes[14] | bytes[15] << 8;
    if (x >= wide || y >= high || tga.size() < 18u + 4u * wide * high)
        return false;
    const unsigned char* const at = bytes + 18 + 4 * (y * wide + x);
    pixel = Pixel{ at[2], at[1], at[0], at[3] };
    return true;
}

int wideOf(const std::string& tga) { return tga.size() < 18 ? 0 : static_cast<unsigned char>(tga[12]) | static_cast<unsigned char>(tga[13]) << 8; }
int highOf(const std::string& tga) { return tga.size() < 18 ? 0 : static_cast<unsigned char>(tga[14]) | static_cast<unsigned char>(tga[15]) << 8; }

void lists()
{
    std::map<std::string, AtlasPart> parts;
    readAtlas("# a remark\r\nMenu/HUD/Texture/Ingame/Weapons/Icons/Hud/Selection/bf4_scarh.dds\t\tMenu\\Atlas\\WeaponsIcons1.dds, 1, 0.542969, 0.640625, 0.25, 0.0625\r\n"
              "menu/HUD/Texture/Ingame/x.tga\t\tMenu/Atlas/A0.dds, 0, 0, 0.5, 1, 0.5\r\nnonsense\r\nmenu/bad.tga\t\tMenu/Atlas/A0.dds, 0, 0, 0.5, 0, 0.5\r\n", parts);
    check(parts.size() == 2, "a line for each picture, and nothing for what is none");
    const auto one = parts.find("menu/hud/texture/ingame/weapons/icons/hud/selection/bf4_scarh");
    check(one != parts.end() && one->second.file == "Menu/Atlas/WeaponsIcons1.dds" && one->second.width == 0.25f && one->second.top == 0.640625f,
          "by its name without the ending, small letters and forward slashes");
    readAtlas("menu/HUD/Texture/Ingame/x.tga\t\tMenu/Atlas/B0.dds, 0, 0, 0, 1, 1\n", parts);
    check(parts["menu/hud/texture/ingame/x"].file == "Menu/Atlas/A0.dds", "the first list that has a picture keeps it");
    check(atlasName("Ingame\\Weapons\\Icons\\Hud\\Selection\\bf4_scarh.dds") == "menu/hud/texture/ingame/weapons/icons/hud/selection/bf4_scarh", "as the scripts name it");
}

void plain()
{
    std::string file = header(8, 4, 0);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 8; ++x)
        {
            const char pixel[4] = { static_cast<char>(x), static_cast<char>(y), 50, static_cast<char>(200) };      // blue, green, red, alpha
            file.append(pixel, 4);
        }
    AtlasPart part;
    part.left = 0.25f;
    part.top = 0.25f;
    part.width = 0.375f;
    part.height = 0.5f;
    const std::string tga = cutOut(file, part);
    Pixel pixel;
    check(wideOf(tga) == 3 && highOf(tga) == 2, "32 bits: as large as it is on the sheet");
    check(pixelOf(tga, 0, 0, pixel) && pixel.b == 2 && pixel.g == 1 && pixel.r == 50 && pixel.a == 200, "its first pixel");
    check(pixelOf(tga, 2, 1, pixel) && pixel.b == 4 && pixel.g == 2, "and its last");
}

void compressed()
{
    // Two blocks beside each other: red, then green with half of the cover.
    std::string file = header(8, 4, "DXT5");
    const unsigned char red[16] = { 255, 0, 0, 0, 0, 0, 0, 0, 0x00, 0xF8, 0x00, 0x00, 0, 0, 0, 0 };
    const unsigned char green[16] = { 128, 0, 0, 0, 0, 0, 0, 0, 0xE0, 0x07, 0x00, 0x00, 0, 0, 0, 0 };
    file.append(reinterpret_cast<const char*>(red), 16);
    file.append(reinterpret_cast<const char*>(green), 16);
    AtlasPart part;
    part.left = 0.25f;                      // from the middle of the first block to that of the second
    part.width = 0.5f;
    part.height = 1.0f;
    const std::string tga = cutOut(file, part);
    Pixel pixel;
    check(wideOf(tga) == 4 && highOf(tga) == 4, "compressed: any pixel may be its edge");
    check(pixelOf(tga, 1, 0, pixel) && pixel.r > 250 && pixel.g < 5 && pixel.a == 255, "red is red");
    check(pixelOf(tga, 2, 3, pixel) && pixel.g > 250 && pixel.r < 5 && pixel.a == 128, "and green keeps its cover");

    // DXT1 with its fourth colour: nothing there.
    std::string old = header(4, 4, "DXT1");
    const unsigned char hole[8] = { 0x00, 0x00, 0x00, 0xF8, 0xFF, 0xFF, 0xFF, 0xFF };
    old.append(reinterpret_cast<const char*>(hole), 8);
    AtlasPart all;
    all.width = all.height = 1.0f;
    check(pixelOf(cutOut(old, all), 0, 0, pixel) && pixel.a == 0, "DXT1 can leave a hole");
}

void broken()
{
    AtlasPart part;
    part.width = part.height = 1.0f;
    check(cutOut("", part).empty() && cutOut(std::string(200, 'x'), part).empty(), "what is no picture gives none");
    check(cutOut(header(1024, 1024, "DXT5"), part).empty(), "a file that ends too early gives none");
    check(cutOut(header(0x40000000u, 0x40000000u, 0), part).empty(), "nor does one that says it is endless");
    std::string file = header(4, 4, 0) + std::string(64, '\1');
    AtlasPart outside;
    outside.left = 0.9f;
    outside.width = 0.5f;
    outside.height = 1.0f;
    check(cutOut(file, outside).empty(), "a part that leaves the sheet gives none");
}

} // anonymous namespace

int main()
{
    lists();
    plain();
    compressed();
    broken();
    std::printf(s_failed ? "menu atlas: %d check(s) failed\n" : "menu atlas: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
