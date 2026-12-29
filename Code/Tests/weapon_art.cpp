// [CHOSEN, not recovered] Menu/Modern/ModernMenuWeaponArt: a weapon from its side out of the files of its mesh and of its textures. With the name of a mesh and of textures
// it draws those instead: weapon_art <mesh> <to.tga> [<part of the name of a texture>=<file> ...]
#include "../BF2/Menu/Modern/ModernMenuWeaponArt.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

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

template<typename T> void put(std::string& file, T value) { file.append(reinterpret_cast<const char*>(&value), sizeof value); }
void word(std::string& file, const std::string& text)
{
    put(file, static_cast<unsigned int>(text.size()));
    file += text;
}

struct Square { float right, up, ahead, high, along; const char* texture; unsigned int kind; };       // seen from the right side

// One geometry with one level, as version 11 has it: 32 bytes for a vertex, and each square a material of its own.
std::string meshOf(const std::vector<Square>& squares)
{
    std::string file;
    for (const unsigned int one : { 0u, 11u, 0u, 0u, 0u })
        put(file, one);
    file += '\0';
    put(file, 1u);
    put(file, 1u);
    const unsigned char elements[4][8] = { { 0, 0, 0, 0, 2, 0, 0, 0 }, { 0, 0, 12, 0, 2, 0, 3, 0 }, { 0, 0, 24, 0, 1, 0, 5, 0 }, { 255, 0, 0, 0, 17, 0, 0, 0 } };
    put(file, 4u);
    file.append(reinterpret_cast<const char*>(elements), sizeof elements);
    put(file, 4u);
    put(file, 32u);
    put(file, static_cast<unsigned int>(4 * squares.size()));
    for (const Square& one : squares)
        for (int i = 0; i < 4; ++i)
            for (const float number : { one.right, one.up + (i / 2) * one.high, one.ahead + (i % 2) * one.along, 1.0f, 0.0f, 0.0f, static_cast<float>(i % 2), static_cast<float>(i / 2) })
                put(file, number);
    put(file, static_cast<unsigned int>(6 * squares.size()));
    for (std::size_t k = 0; k < squares.size(); ++k)
        for (const unsigned short one : { 0, 1, 2, 2, 1, 3 })
            put(file, one);
    put(file, 8u);
    for (int i = 0; i < 6; ++i)
        put(file, 0.0f);
    put(file, 1u);
    put(file, static_cast<unsigned int>(squares.size()));
    for (std::size_t k = 0; k < squares.size(); ++k)
    {
        put(file, squares[k].kind);
        word(file, "BundledMesh.fx");
        word(file, "ColormapGloss");
        put(file, 1u);
        word(file, squares[k].texture);
        for (const unsigned int one : { static_cast<unsigned int>(4 * k), static_cast<unsigned int>(6 * k), 6u, 4u, 0u, 0u })
            put(file, one);
    }
    return file;
}

ArtPaint plain(unsigned char blue, unsigned char green, unsigned char red, unsigned char alpha = 0)
{
    ArtPaint paint;
    paint.wide = paint.high = 1;
    paint.dots = { blue, green, red, alpha };
    return paint;
}

struct Dot { int blue, green, red, alpha; };
Dot dotOf(const std::string& tga, int x, int y)
{
    const unsigned char* const bytes = reinterpret_cast<const unsigned char*>(tga.data());
    const int wide = bytes[12] | bytes[13] << 8;
    const unsigned char* const at = bytes + 18 + 4 * (y * wide + x);
    return Dot{ at[0], at[1], at[2], at[3] };
}

std::string fileOf(const char* path)
{
    std::string data;
    if (std::FILE* const file = std::fopen(path, "rb"))
    {
        char part[65536];
        for (std::size_t got; (got = std::fread(part, 1, sizeof part, file)) > 0;)
            data.append(part, got);
        std::fclose(file);
    }
    return data;
}

int draws(int count, char** words)
{
    ArtMesh mesh;
    const auto from = std::chrono::steady_clock::now();
    if (!readMesh(fileOf(words[1]), mesh))
        return std::printf("%s cannot be read\n", words[1]), 1;
    std::vector<ArtPaint> paints(mesh.pieces.size());
    std::vector<const ArtPaint*> of;
    for (std::size_t i = 0; i < mesh.pieces.size(); ++i)
    {
        bool there = false;
        for (int k = 3; k < count && !there; ++k)
        {
            const std::string word = words[k], part = word.substr(0, word.find('='));
            if (mesh.pieces[i].texture.find(part) != std::string::npos)
                there = readPaint(fileOf(word.substr(part.size() + 1).c_str()), 1024, paints[i]);
        }
        of.push_back(there ? &paints[i] : 0);
        std::printf("%s, %d triangles%s%s\n", mesh.pieces[i].texture.c_str(), static_cast<int>(mesh.pieces[i].corners.size() / 3), mesh.pieces[i].holes ? ", with holes" : "", there ? "" : ", grey");
    }
    const std::string tga = drawSide(mesh, of, 512, 192);
    std::printf("%.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    if (std::FILE* const file = std::fopen(words[2], "wb"))
    {
        std::fwrite(tga.data(), 1, tga.size(), file);
        std::fclose(file);
    }
    return tga.empty();
}

} // anonymous namespace

int main(int count, char** words)
{
    if (count > 2)
        return draws(count, words);

    // A long body, a muzzle ahead of it and a handle below; behind the body another one that nobody sees from here; and a glass.
    const std::string file = meshOf({ { 0.02f, 0.0f, -0.4f, 0.1f, 0.6f, "body_c.dds", 0 }, { 0.0f, 0.04f, 0.2f, 0.02f, 0.3f, "muzzle_c.dds", 0 }, { 0.0f, -0.12f, -0.2f, 0.12f, 0.06f, "handle_c.dds", 0 },
                                      { -0.03f, 0.0f, -0.4f, 0.1f, 0.6f, "behind_c.dds", 0 }, { 0.05f, 0.0f, -0.4f, 0.1f, 0.6f, "glass_c.dds", 1 } });
    ArtMesh mesh;
    check(readMesh(file, mesh) && mesh.pieces.size() == 4 && mesh.pieces[1].texture == "muzzle_c.dds" && mesh.pieces[0].corners.size() == 6 && mesh.corners.size() == 16, "the mesh is read, and its glass left out");
    const ArtPaint red = plain(0, 0, 200), green = plain(0, 200, 0), blue = plain(200, 0, 0), white = plain(255, 255, 255);
    const std::string tga = drawSide(mesh, { &red, &green, &blue, &white }, 512, 192);
    check(tga.size() == 18 + 512 * 192 * 4, "a picture of the size that was asked for");
    // 0.9 m from its tail to its muzzle: 0.97 * 512 dots. Its middle is 0.05 ahead and 0.01 below the axis.
    const auto x = [](double ahead) { return static_cast<int>(256 + (ahead - 0.05) * 0.97 * 512 / 0.9); };
    const auto y = [](double up) { return static_cast<int>(96 - (up + 0.01) * 0.97 * 512 / 0.9); };
    const Dot body = dotOf(tga, x(-0.3), y(0.05)), muzzle = dotOf(tga, x(0.4), y(0.05)), handle = dotOf(tga, x(-0.17), y(-0.08)), air = dotOf(tga, x(0.4), y(-0.08));
    check(body.red > 100 && body.green < 90 && body.alpha == 255, "the body, in front of what is behind it");
    check(muzzle.green > 100 && muzzle.red < 90, "the muzzle is on the right");
    check(handle.blue > 100 && handle.red < 90, "the handle is below");
    check(air.alpha == 0, "nothing where there is nothing");

    // As the picture of the mod has it: from the other side, with the muzzle on the left.
    const std::string other = drawSide(mesh, { &red, &green, &blue, &white }, 512, 192, true);
    check(dotOf(other, 511 - x(0.4), y(0.05)).green > 100 && dotOf(other, 511 - x(-0.17), y(-0.08)).blue > 100 && dotOf(other, x(0.4), y(0.05)).red > 100,
          "from the left its muzzle is on the left, and one sees what was behind");
    ArtPaint shown;
    check(readPicture(tga, shown) && shown.wide == 512 && shown.high == 192 && looksRight(mesh, shown), "a picture with the muzzle on the right");
    check(readPicture(other, shown) && !looksRight(mesh, shown), "one with the muzzle on the left");
    std::string low = other;                    // the lowest line first, as most files have it
    low[17] = 0x08;
    for (int row = 0; row < 192; ++row)
        low.replace(18 + row * 2048, 2048, other, 18 + (191 - row) * 2048, 2048);
    check(readPicture(low, shown) && !looksRight(mesh, shown) && shown.dots[4 * (96 * 512 + 100) + 3] == static_cast<unsigned char>(other[18 + 4 * (96 * 512 + 100) + 3]), "whichever line comes first");
    std::string full = tga;                     // it has a ground: nobody knows
    for (std::size_t i = 21; i < full.size(); i += 4)
        full[i] = '\xFF';
    check(readPicture(full, shown) && !looksRight(mesh, shown) && !readPicture(tga.substr(0, 4000), shown) && !readPicture(std::string(), shown), "no outline, half a file, none");

    ArtMesh holed;
    check(readMesh(meshOf({ { 0.0f, 0.0f, 0.0f, 0.1f, 0.2f, "net_c.dds", 2 }, { -0.02f, 0.0f, 0.0f, 0.1f, 0.2f, "wall_c.dds", 0 } }), holed) && holed.pieces[0].holes, "a net is known as one");
    const ArtPaint net = plain(0, 0, 200, 0);
    const Dot through = dotOf(drawSide(holed, { &net, &green }, 256, 96), 128, 48);
    check(through.green > 100 && through.red < 90, "one sees through its holes");

    // Nothing that is cut off, or not a mesh, is taken for one.
    bool safe = true;
    for (std::size_t size = 0; size < file.size(); size += 7)
        safe = !readMesh(file.substr(0, size), mesh) && safe;
    check(safe && !readMesh(std::string(4096, '\xFF'), mesh) && !readMesh(std::string(), mesh), "half a file is none");
    std::string wild = file;
    for (std::size_t at = 0; at + 4 < wild.size(); at += 13)
    {
        const std::string before = wild;
        wild.replace(at, 4, "\xFF\xFF\xFF\x7F");
        if (readMesh(wild, mesh))
            drawSide(mesh, std::vector<const ArtPaint*>(), 64, 24);
        wild = before;
    }

    // DXT1 with 8 by 8 dots and two smaller ones: red, green and blue.
    std::string dds(128, '\0');
    const auto put32 = [&dds](std::size_t at, unsigned int value) { std::memcpy(&dds[at], &value, 4); };
    std::memcpy(&dds[0], "DDS ", 4);
    put32(12, 8), put32(16, 8), put32(28, 3), put32(80, 4);
    std::memcpy(&dds[84], "DXT1", 4);
    const auto block = [&dds](unsigned short colour) { put(dds, colour), put(dds, colour), put(dds, 0u); };
    for (int i = 0; i < 4; ++i)
        block(0xF800);
    block(0x07E0);
    block(0x001F);
    ArtPaint paint;
    check(readPaint(dds, 8, paint) && paint.wide == 8 && paint.dots[2] == 255 && paint.dots[1] == 0, "the large one");
    check(readPaint(dds, 4, paint) && paint.wide == 4 && paint.high == 4 && paint.dots[1] == 255 && paint.dots[2] == 0, "the middle one is large enough");
    check(readPaint(dds, 1, paint) && paint.wide == 2 && paint.dots[0] == 255, "the smallest that there is");
    check(!readPaint(dds.substr(0, 140), 8, paint) && !readPaint("DDS ", 8, paint), "half a texture is none");

    std::printf(s_failed ? "%d checks failed\n" : "weapon_art: all is well\n", s_failed);
    return s_failed ? 1 : 0;
}
