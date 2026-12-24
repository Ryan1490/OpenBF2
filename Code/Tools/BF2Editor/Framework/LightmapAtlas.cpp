// Code/Tools/BF2Editor/Framework/LightmapAtlas.cpp - see LightmapAtlas.h. Editor-only code (D3).
#include "Framework/EditorConfig.h"
#include "Framework/LightmapAtlas.h"
#include "Geom/LightmapGeneration/LightmapImage.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>

namespace bf2editor
{

namespace
{

const size_t kHeaderSize = 128;                 // "DDS " and the 124-byte header
const unsigned kMipMapCountFlag = 0x20000;      // DDSD_MIPMAPCOUNT

unsigned readU32(const std::string& data, size_t at)
{
    unsigned value = 0;
    std::memcpy(&value, data.data() + at, 4);
    return value;
}

void writeU32(std::string& data, size_t at, unsigned value)
{
    std::memcpy(&data[at], &value, 4);
}

std::string trimmed(const std::string& text)
{
    const size_t begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos)
        return std::string();
    return text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
}

unsigned blocksAcross(unsigned size)
{
    return size < 4 ? 1u : (size + 3u) / 4u;
}

std::string lowered(std::string text)
{
    for (size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(text[i] >= 'A' && text[i] <= 'Z' ? text[i] - 'A' + 'a' : text[i]);
    return text;
}

} // namespace

bool parseAtlasIndex(const std::string& text, std::vector<AtlasEntry>& entries, std::string& error)
{
    entries.clear();
    std::istringstream in(text);
    std::string line;
    int number = 0;
    while (std::getline(in, line))
    {
        ++number;
        const std::string t = trimmed(line);
        if (t.empty() || t[0] == '#')
            continue;
        const size_t space = t.find_first_of(" \t");
        AtlasEntry entry;
        std::vector<std::string> fields;
        if (space != std::string::npos)
        {
            entry.texture = t.substr(0, space);
            std::string rest = trimmed(t.substr(space));
            size_t start = 0;
            while (start <= rest.size())
            {
                size_t comma = rest.find(',', start);
                if (comma == std::string::npos)
                    comma = rest.size();
                fields.push_back(trimmed(rest.substr(start, comma - start)));
                start = comma + 1;
            }
        }
        if (fields.size() != 6)
        {
            char where[64];
            std::snprintf(where, sizeof(where), "line %d of the atlas index is not an entry", number);
            error = where;
            return false;
        }
        entry.atlasFile = fields[0];
        entry.page = std::atoi(fields[1].c_str());
        for (int k = 0; k < 4; ++k)
            entry.rect[k] = static_cast<float>(std::atof(fields[2 + k].c_str()));
        entries.push_back(entry);
    }
    return true;
}

std::string atlasFileName(const std::string& path)
{
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::vector<std::string> unnamedAtlasPages(const std::vector<AtlasEntry>& entries, const std::vector<std::string>& files)
{
    std::vector<std::string> named;
    for (size_t i = 0; i < entries.size(); ++i)
        named.push_back(lowered(atlasFileName(entries[i].atlasFile)));
    std::sort(named.begin(), named.end());
    std::vector<std::string> unnamed;
    for (size_t i = 0; i < files.size(); ++i)
    {
        const std::string name = lowered(atlasFileName(files[i]));
        if (name.compare(0, 13, "lightmapatlas") == 0 && name.size() > 17 && name.compare(name.size() - 4, 4, ".dds") == 0
            && !std::binary_search(named.begin(), named.end(), name))
            unnamed.push_back(files[i]);
    }
    return unnamed;
}

bool cutAtlasTexture(const std::string& page, const AtlasEntry& entry, std::string& texture, std::string& error)
{
    texture.clear();
    if (page.size() < kHeaderSize || page.compare(0, 4, "DDS ") != 0)
    {
        error = "the atlas page is not a DDS";
        return false;
    }
    const unsigned pageHeight = readU32(page, 12), pageWidth = readU32(page, 16);
    const unsigned pageMips = (readU32(page, 8) & kMipMapCountFlag) ? std::max(1u, readU32(page, 28)) : 1u;
    const std::string fourCC = page.substr(84, 4);
    const unsigned blockBytes = fourCC == "DXT1" ? 8u : (fourCC == "DXT3" || fourCC == "DXT5") ? 16u : 0u;
    if (!blockBytes || !pageWidth || !pageHeight)
    {
        error = "the atlas page is not DXT1, DXT3 or DXT5";
        return false;
    }
    if (entry.rect[2] == 0.0f && entry.rect[3] == 0.0f)         // a lightmap of one light: the block at its place
    {
        const long x = std::lround(entry.rect[0] * pageWidth), y = std::lround(entry.rect[1] * pageHeight);
        const size_t block = kHeaderSize + (static_cast<size_t>(std::max(0l, y)) / 4 * blocksAcross(pageWidth)
                                            + static_cast<size_t>(std::max(0l, x)) / 4) * 8;
        if (blockBytes != 8 || x < 0 || y < 0 || x >= static_cast<long>(pageWidth) || y >= static_cast<long>(pageHeight)
            || block + 8 > page.size())
        {
            error = "the texture " + entry.texture + " does not lie on the page";
            return false;
        }
        const unsigned side = dice::hfe::geom::kOneLightSide;
        std::vector<unsigned char> file;
        dice::hfe::geom::makeLightmapFile(std::vector<unsigned>(static_cast<size_t>(side) * side, 0xFF000000u).data(), side,
                                          side, file);
        texture.assign(file.begin(), file.end());
        for (size_t at = kHeaderSize; at < texture.size(); at += 8)
            texture.replace(at, 8, page, block, 8);
        return true;
    }
    const long x0 = std::lround(entry.rect[0] * pageWidth), y0 = std::lround(entry.rect[1] * pageHeight);
    const long w = std::lround(entry.rect[2] * pageWidth), h = std::lround(entry.rect[3] * pageHeight);
    if (w <= 0 || h <= 0 || x0 < 0 || y0 < 0 || x0 + w > static_cast<long>(pageWidth) || y0 + h > static_cast<long>(pageHeight)
        || x0 % 4 || y0 % 4 || w % 4 || h % 4)
    {
        error = "the texture " + entry.texture + " does not lie on the page's blocks";
        return false;
    }
    // Its own full chain, as far as the page goes.
    unsigned mips = 1;
    while (((static_cast<unsigned>(w) >> mips) || (static_cast<unsigned>(h) >> mips)) && mips < pageMips)
        ++mips;
    // The page's levels, one after the other after the header.
    std::vector<size_t> pageLevel(pageMips);
    size_t at = kHeaderSize;
    for (unsigned m = 0; m < pageMips; ++m)
    {
        pageLevel[m] = at;
        at += static_cast<size_t>(blocksAcross(std::max(1u, pageWidth >> m))) * blocksAcross(std::max(1u, pageHeight >> m))
            * blockBytes;
    }
    if (at > page.size())
    {
        error = "the atlas page is cut short";
        return false;
    }
    texture = page.substr(0, kHeaderSize);
    for (unsigned m = 0; m < mips; ++m)
    {
        const unsigned pageBlocksX = blocksAcross(std::max(1u, pageWidth >> m));
        const unsigned pageBlocksY = blocksAcross(std::max(1u, pageHeight >> m));
        const unsigned blocksX = blocksAcross(std::max(1u, static_cast<unsigned>(w) >> m));
        const unsigned blocksY = blocksAcross(std::max(1u, static_cast<unsigned>(h) >> m));
        const unsigned originX = (static_cast<unsigned>(x0) >> m) / 4u, originY = (static_cast<unsigned>(y0) >> m) / 4u;
        for (unsigned row = 0; row < blocksY; ++row)
        {
            const unsigned y = std::min(originY + row, pageBlocksY - 1);
            for (unsigned column = 0; column < blocksX; ++column)
            {
                const unsigned x = std::min(originX + column, pageBlocksX - 1);
                texture.append(page, pageLevel[m] + (static_cast<size_t>(y) * pageBlocksX + x) * blockBytes, blockBytes);
            }
        }
    }
    writeU32(texture, 12, static_cast<unsigned>(h));
    writeU32(texture, 16, static_cast<unsigned>(w));
    writeU32(texture, 20, blocksAcross(static_cast<unsigned>(w)) * blocksAcross(static_cast<unsigned>(h)) * blockBytes);
    writeU32(texture, 28, mips);
    writeU32(texture, 8, mips > 1 ? (readU32(texture, 8) | kMipMapCountFlag) : (readU32(texture, 8) & ~kMipMapCountFlag));
    const unsigned kComplexMipmap = 0x8u | 0x400000u;                       // DDSCAPS_COMPLEX | DDSCAPS_MIPMAP
    writeU32(texture, 108, mips > 1 ? (readU32(texture, 108) | kComplexMipmap) : (readU32(texture, 108) & ~kComplexMipmap));
    return true;
}

namespace
{

const unsigned kAtlasSide = 2048;               // the retail tool's -maxres
const size_t   kBlock = 8;                      // DXT1

struct AtlasSpace
{
    unsigned x, y, width, height;
};

struct PackedTexture
{
    const AtlasTexture* source;
    unsigned            width, height, mips;
    size_t              page;
    unsigned            x, y;
    const PackedTexture* same;                  // a lightmap of one light: the equal one whose place it shares, or itself
};

struct PackedPage
{
    std::vector<AtlasSpace>    free;            // sides a power of two, each at a multiple of its own sides
    std::vector<const PackedTexture*> textures;
    unsigned                   width, height;   // what the textures reach
};

// The smallest free space that holds the texture, halved down to its size.
bool placeTexture(PackedPage& page, PackedTexture& texture)
{
    size_t best = page.free.size();
    for (size_t i = 0; i < page.free.size(); ++i)
        if (page.free[i].width >= texture.width && page.free[i].height >= texture.height
            && (best == page.free.size()
                || page.free[i].width * page.free[i].height < page.free[best].width * page.free[best].height))
            best = i;
    if (best == page.free.size())
        return false;
    AtlasSpace space = page.free[best];
    page.free.erase(page.free.begin() + static_cast<std::ptrdiff_t>(best));
    while (space.width > texture.width || space.height > texture.height)
    {
        // The longer side first, so what is left over stays as square as it can.
        AtlasSpace other = space;
        if (space.width > texture.width && (space.width >= space.height || space.height == texture.height))
        {
            space.width /= 2;
            other.width = space.width;
            other.x += space.width;
        }
        else
        {
            space.height /= 2;
            other.height = space.height;
            other.y += space.height;
        }
        page.free.push_back(other);
    }
    texture.x = space.x;
    texture.y = space.y;
    page.width = std::max(page.width, space.x + texture.width);
    page.height = std::max(page.height, space.y + texture.height);
    return true;
}

size_t levelBytes(unsigned width, unsigned height, unsigned level)
{
    return static_cast<size_t>(blocksAcross(std::max(1u, width >> level))) * blocksAcross(std::max(1u, height >> level)) * kBlock;
}

// Colour sums of the texels several textures share a block of.
struct TexelSum
{
    unsigned colour[3];
    unsigned count;
};

std::string writePage(const PackedPage& page)
{
    unsigned width = 4, height = 4;
    while (width < page.width)
        width *= 2;
    while (height < page.height)
        height *= 2;
    unsigned mips = 1;                          // down to a side of 2, as the shipped pages go
    while ((std::max(width, height) >> mips) > 1)
        ++mips;
    std::string out(kHeaderSize, '\0');
    out.replace(0, 4, "DDS ");
    writeU32(out, 4, 124);
    writeU32(out, 8, 0x21007);
    writeU32(out, 12, height);
    writeU32(out, 16, width);
    writeU32(out, 28, mips);
    writeU32(out, 76, 32);
    writeU32(out, 80, 4);
    out.replace(84, 4, "DXT1");
    writeU32(out, 108, 0x401008);
    for (unsigned m = 0; m < mips; ++m)
    {
        const size_t level = out.size();
        const unsigned across = blocksAcross(std::max(1u, width >> m)), down = blocksAcross(std::max(1u, height >> m));
        out.append(levelBytes(width, height, m), '\0');
        std::vector<TexelSum> shared;
        for (size_t t = 0; t < page.textures.size(); ++t)
        {
            const PackedTexture& texture = *page.textures[t];
            if (texture.same && texture.same != &texture)
                continue;                       // drawn with the one it shares its place with
            // The level itself, or the last one the texture has.
            const unsigned own = std::min(m, texture.mips - 1);
            size_t at = kHeaderSize;
            for (unsigned k = 0; k < own; ++k)
                at += levelBytes(texture.width, texture.height, k);
            const char* const blocks = texture.source->data.data() + at;
            if (own == m && (texture.width >> m) >= 4 && (texture.height >> m) >= 4)
            {
                const unsigned row = (texture.width >> m) / 4;
                for (unsigned y = 0; y < (texture.height >> m) / 4; ++y)
                    std::memcpy(&out[level + ((static_cast<size_t>(texture.y >> m) / 4 + y) * across + (texture.x >> m) / 4) * kBlock],
                                blocks + static_cast<size_t>(y) * row * kBlock, row * kBlock);
                continue;
            }
            if (shared.empty())
                shared.resize(static_cast<size_t>(across) * down * 16);
            const unsigned ownWidth = std::max(1u, texture.width >> own), ownHeight = std::max(1u, texture.height >> own);
            for (unsigned y = 0; y < ownHeight; ++y)
                for (unsigned x = 0; x < ownWidth; ++x)
                {
                    unsigned texels[16];
                    dice::hfe::geom::decodeDxt1Block(reinterpret_cast<const unsigned char*>(blocks)
                                                         + (static_cast<size_t>(y / 4) * blocksAcross(ownWidth) + x / 4) * kBlock, texels);
                    const unsigned texel = texels[(y % 4) * 4 + x % 4];
                    const unsigned px = (texture.x >> m) + (x >> (m - own)), py = (texture.y >> m) + (y >> (m - own));
                    TexelSum& sum = shared[(static_cast<size_t>(py / 4) * across + px / 4) * 16 + (py % 4) * 4 + px % 4];
                    for (int c = 0; c < 3; ++c)
                        sum.colour[c] += (texel >> (8 * c)) & 255u;
                    ++sum.count;
                }
        }
        for (size_t b = 0; b < shared.size() / 16; ++b)
        {
            TexelSum whole = {};
            for (size_t i = 0; i < 16; ++i)
                for (int c = 0; c < 3 && shared[b * 16 + i].count; ++c)
                {
                    whole.colour[c] += shared[b * 16 + i].colour[c] / shared[b * 16 + i].count;
                    whole.count += c == 0 ? 1 : 0;
                }
            if (!whole.count)
                continue;
            unsigned texels[16];
            for (size_t i = 0; i < 16; ++i)
            {
                // A texel no texture covers takes the others' average, not black.
                const TexelSum& sum = shared[b * 16 + i].count ? shared[b * 16 + i] : whole;
                texels[i] = 0xFF000000u | sum.colour[0] / sum.count | (sum.colour[1] / sum.count) << 8
                          | (sum.colour[2] / sum.count) << 16;
            }
            dice::hfe::geom::compressDxt1Block(texels, reinterpret_cast<unsigned char*>(&out[level + b * kBlock]));
        }
    }
    return out;
}

bool powerOfTwo(unsigned value)
{
    return value && !(value & (value - 1));
}

} // namespace

bool packAtlas(const std::vector<AtlasTexture>& textures, const std::string& folder, std::string& index,
               std::vector<std::string>& pages, std::string& error)
{
    index.clear();
    pages.clear();
    std::vector<PackedTexture> packed(textures.size());
    for (size_t i = 0; i < textures.size(); ++i)
    {
        PackedTexture& texture = packed[i];
        const std::string& data = textures[i].data;
        texture.source = &textures[i];
        if (data.size() < kHeaderSize || data.compare(0, 4, "DDS ") != 0 || data.compare(84, 4, "DXT1") != 0)
        {
            error = textures[i].name + " is not a DXT1 DDS";
            return false;
        }
        texture.height = readU32(data, 12);
        texture.width = readU32(data, 16);
        texture.mips = (readU32(data, 8) & kMipMapCountFlag) ? std::max(1u, readU32(data, 28)) : 1u;
        if (!powerOfTwo(texture.width) || !powerOfTwo(texture.height) || std::min(texture.width, texture.height) < 4
            || std::max(texture.width, texture.height) > kAtlasSide)
        {
            error = textures[i].name + "'s sides are not powers of two from 4 to 2048";
            return false;
        }
        size_t bytes = kHeaderSize;
        for (unsigned m = 0; m < texture.mips && m < 12; ++m)
            bytes += levelBytes(texture.width, texture.height, m);
        if (texture.mips > 12 || data.size() < bytes)
        {
            error = textures[i].name + " is cut short";
            return false;
        }
    }
    // The largest first: what is left of a page then always fits the smaller ones. Of the lightmaps of one light, the first
    // of each colour.
    std::map<std::string, const PackedTexture*> lights;
    std::vector<size_t> order;
    for (size_t i = 0; i < packed.size(); ++i)
    {
        const std::string& data = textures[i].data;
        packed[i].same = 0;
        if (dice::hfe::geom::isOneLightFile(reinterpret_cast<const unsigned char*>(data.data()), data.size()))
            packed[i].same = lights.insert(std::make_pair(data.substr(kHeaderSize, kBlock), &packed[i])).first->second;
        if (!packed[i].same || packed[i].same == &packed[i])
            order.push_back(i);
    }
    std::sort(order.begin(), order.end(), [&packed](size_t a, size_t b) {
        const PackedTexture& p = packed[a];
        const PackedTexture& q = packed[b];
        if (p.width * p.height != q.width * q.height)
            return p.width * p.height > q.width * q.height;
        return p.width != q.width ? p.width > q.width : p.source->name < q.source->name;
    });
    std::vector<PackedPage> sheets;
    for (size_t i = 0; i < order.size(); ++i)
    {
        PackedTexture& texture = packed[order[i]];
        for (texture.page = 0; texture.page < sheets.size(); ++texture.page)
            if (placeTexture(sheets[texture.page], texture))
                break;
        if (texture.page == sheets.size())
        {
            const AtlasSpace whole = { 0, 0, kAtlasSide, kAtlasSide };
            sheets.push_back(PackedPage());
            sheets.back().width = sheets.back().height = 0;
            sheets.back().free.push_back(whole);
            placeTexture(sheets.back(), texture);
        }
        sheets[texture.page].textures.push_back(&texture);
    }
    index = "# " + folder + "LightmapAtlas.tai\r\n# \r\n# \r\n"
            "# <filename>\t\t<atlas filename>, <atlas idx>, <woffset>, <hoffset>, <width>, <height>\r\n# \r\n"
            "# Texture <filename> can be found in texture atlas <atlas filename>, i.e.,\r\n"
            "# <group><idx>.dds with texture coordinates boundary given by:\r\n"
            "#   A = ( <woffset>, <hoffset> )\r\n#   B = ( <woffset> + <width>, <hoffset> + <height> )\r\n# \r\n"
            "# where coordinates (0,0) and (1,1) of the original texture map correspond\r\n"
            "# to coordinates A and B, respectively, in the texture atlas.\r\n\r\n\r\n";
    for (size_t i = 0; i < packed.size(); ++i)
        if (packed[i].same && packed[i].same != &packed[i])
            sheets[packed[i].same->page].textures.push_back(&packed[i]);
    for (size_t p = 0; p < sheets.size(); ++p)
    {
        pages.push_back(writePage(sheets[p]));
        const double width = readU32(pages.back(), 16), height = readU32(pages.back(), 12);
        for (size_t t = 0; t < sheets[p].textures.size(); ++t)
        {
            const PackedTexture& texture = *sheets[p].textures[t];
            const PackedTexture& place = texture.same ? *texture.same : texture;
            const double size = texture.same ? 0.0 : 1.0, middle = texture.same ? 0.5 : 0.0;
            char where[160];
            std::snprintf(where, sizeof(where), "LightmapAtlas%u.dds, %u, %.10g, %.10g, %.10g, %.10g\r\n",
                          static_cast<unsigned>(p), static_cast<unsigned>(p), (place.x + middle * place.width) / width,
                          (place.y + middle * place.height) / height, size * place.width / width, size * place.height / height);
            index += folder + texture.source->name + "\t\t" + folder + where;
        }
    }
    return true;
}

} // namespace bf2editor
