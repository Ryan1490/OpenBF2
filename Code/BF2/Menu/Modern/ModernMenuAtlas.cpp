// [CHOSEN, not recovered] See ModernMenuAtlas.h.
#include "ModernMenuAtlas.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace modernmenu {
namespace {

std::string cleaned(std::string name)
{
    for (char& c : name)
        c = c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    const std::string::size_type dot = name.rfind('.');
    if (dot != std::string::npos && name.find('/', dot) == std::string::npos)
        name.resize(dot);
    return name;
}

unsigned int number(const std::string& file, std::size_t at)
{
    unsigned int value = 0;
    for (int i = 3; i >= 0; --i)
        value = value << 8 | static_cast<unsigned char>(file[at + i]);
    return value;
}

struct Pixel { unsigned char blue, green, red, alpha; };

Pixel colourOf(unsigned int packed)
{
    const unsigned int red = packed >> 11 & 31, green = packed >> 5 & 63, blue = packed & 31;
    return Pixel{ static_cast<unsigned char>(blue << 3 | blue >> 2), static_cast<unsigned char>(green << 2 | green >> 4),
                  static_cast<unsigned char>(red << 3 | red >> 2), 255 };
}

Pixel mixed(const Pixel& a, const Pixel& b, int ofA, int ofB)
{
    const int all = ofA + ofB;
    return Pixel{ static_cast<unsigned char>((a.blue * ofA + b.blue * ofB) / all), static_cast<unsigned char>((a.green * ofA + b.green * ofB) / all),
                  static_cast<unsigned char>((a.red * ofA + b.red * ofB) / all), 255 };
}

// Four by four pixels. `kind`: the 1, 3 or 5 of DXT.
void unpack(const unsigned char* block, int kind, Pixel (&out)[16])
{
    const unsigned char* const colours = kind == 1 ? block : block + 8;
    const unsigned int first = colours[0] | colours[1] << 8, second = colours[2] | colours[3] << 8;
    Pixel four[4] = { colourOf(first), colourOf(second) };
    if (kind != 1 || first > second)
    {
        four[2] = mixed(four[0], four[1], 2, 1);
        four[3] = mixed(four[0], four[1], 1, 2);
    }
    else
    {
        four[2] = mixed(four[0], four[1], 1, 1);
        four[3] = Pixel{ 0, 0, 0, 0 };
    }
    for (int i = 0; i < 16; ++i)
        out[i] = four[colours[4 + i / 4] >> 2 * (i % 4) & 3];
    if (kind == 3)
        for (int i = 0; i < 16; ++i)
            out[i].alpha = static_cast<unsigned char>((block[i / 2] >> 4 * (i % 2) & 15) * 17);
    if (kind == 5)
    {
        const int a = block[0], b = block[1];
        int eight[8] = { a, b };
        for (int i = 2; i < 8; ++i)
            eight[i] = a > b ? ((8 - i) * a + (i - 1) * b) / 7 : i < 6 ? ((6 - i) * a + (i - 1) * b) / 5 : i == 6 ? 0 : 255;
        unsigned long long bits = 0;
        for (int i = 5; i >= 0; --i)
            bits = bits << 8 | block[2 + i];
        for (int i = 0; i < 16; ++i)
            out[i].alpha = static_cast<unsigned char>(eight[bits >> 3 * i & 7]);
    }
}

} // anonymous namespace

std::string atlasName(const std::string& path) { return cleaned("Menu/HUD/Texture/" + path); }

void readAtlas(const std::string& text, std::map<std::string, AtlasPart>& parts)
{
    for (std::string::size_type at = 0; at < text.size();)
    {
        const std::string::size_type end = (std::min)(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        // "<picture> <large picture>, <its number>, left, top, width, height"
        const std::string::size_type gap = line.find_first_of(" \t"), comma = line.find(',');
        if (line.empty() || line[0] == '#' || gap == std::string::npos || comma == std::string::npos || comma < gap)
            continue;
        const std::string::size_type begins = line.find_first_not_of(" \t", gap);
        AtlasPart part;
        part.file = line.substr(begins, comma - begins);
        std::replace(part.file.begin(), part.file.end(), '\\', '/');
        float values[5] = {};
        const char* rest = line.c_str() + comma;
        int count = 0;
        for (; count < 5 && *rest == ','; ++count)
        {
            char* after = 0;
            values[count] = static_cast<float>(std::strtod(rest + 1, &after));
            if (after == rest + 1)
                break;
            rest = after;
        }
        part.left = values[1];
        part.top = values[2];
        part.width = values[3];
        part.height = values[4];
        if (count == 5 && part.width > 0.0f && part.height > 0.0f)
            parts.insert(std::make_pair(cleaned(line.substr(0, gap)), part));
    }
}

void unpackBlock(const unsigned char* block, int kind, unsigned char (&out)[64])
{
    Pixel dots[16];
    unpack(block, kind, dots);
    for (int i = 0; i < 16; ++i)
    {
        out[4 * i] = dots[i].blue;
        out[4 * i + 1] = dots[i].green;
        out[4 * i + 2] = dots[i].red;
        out[4 * i + 3] = dots[i].alpha;
    }
}

std::string cutOut(const std::string& dds, const AtlasPart& part)
{
    if (dds.size() < 128 || std::memcmp(dds.data(), "DDS ", 4) != 0)
        return std::string();
    const unsigned int high = number(dds, 12), wide = number(dds, 16);
    if (!wide || !high || wide > 16384 || high > 16384)
        return std::string();
    const bool packed = (number(dds, 80) & 4) != 0;
    const int kind = !packed ? 0 : dds.compare(84, 4, "DXT1") == 0 ? 1 : dds.compare(84, 4, "DXT3") == 0 ? 3 : dds.compare(84, 4, "DXT5") == 0 ? 5 : -1;
    if (kind < 0 || (!packed && (number(dds, 88) != 32 || number(dds, 92) != 0x00FF0000u)))
        return std::string();

    const int left = static_cast<int>(part.left * wide + 0.5f), top = static_cast<int>(part.top * high + 0.5f);
    const int across = static_cast<int>(part.width * wide + 0.5f), down = static_cast<int>(part.height * high + 0.5f);
    if (left < 0 || top < 0 || across < 1 || down < 1 || left + across > static_cast<int>(wide) || top + down > static_cast<int>(high))
        return std::string();
    const std::size_t blockSize = kind == 1 ? 8 : 16, blocksWide = (wide + 3) / 4, blocksHigh = (high + 3) / 4;
    if (dds.size() < 128 + (packed ? blocksWide * blocksHigh * blockSize : static_cast<std::size_t>(wide) * high * 4))
        return std::string();

    std::string tga(18 + static_cast<std::size_t>(across) * down * 4, '\0');
    tga[2] = 2;
    tga[12] = static_cast<char>(across);
    tga[13] = static_cast<char>(across >> 8);
    tga[14] = static_cast<char>(down);
    tga[15] = static_cast<char>(down >> 8);
    tga[16] = 32;
    tga[17] = 0x28;                         // eight bits of cover, from the upper left corner
    const unsigned char* const from = reinterpret_cast<const unsigned char*>(dds.data()) + 128;
    if (!packed)
    {
        for (int y = 0; y < down; ++y)
            std::memcpy(&tga[18 + static_cast<std::size_t>(y) * across * 4], from + (static_cast<std::size_t>(top + y) * wide + left) * 4, static_cast<std::size_t>(across) * 4);
        return tga;
    }
    for (int row = top / 4; row <= (top + down - 1) / 4; ++row)
        for (int column = left / 4; column <= (left + across - 1) / 4; ++column)
        {
            Pixel pixels[16];
            unpack(from + (row * blocksWide + column) * blockSize, kind, pixels);
            for (int i = 0; i < 16; ++i)
            {
                const int x = column * 4 + i % 4 - left, y = row * 4 + i / 4 - top;
                if (x >= 0 && x < across && y >= 0 && y < down)
                    std::memcpy(&tga[18 + (static_cast<std::size_t>(y) * across + x) * 4], &pixels[i], 4);
            }
        }
    return tga;
}

} // namespace modernmenu
