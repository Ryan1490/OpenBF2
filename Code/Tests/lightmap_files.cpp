// Checks the file side of the fast lightmap trace ([CHOSEN, not recovered]): Geom/LightmapGeneration/LightmapMesh.cpp
// and LightmapImage.cpp. Engine-free; every input is made here.
// With arguments <file.staticMesh> <geom> <lod> <size> it prints what it reads, for a look at real content.
#include "../BF2/Geom/LightmapGeneration/LightmapChanges.h"
#include "../BF2/Geom/LightmapGeneration/LightmapImage.h"
#include "../BF2/Geom/LightmapGeneration/LightmapMesh.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace dice::hfe::geom;

namespace {

int g_failures = 0;

void check(bool ok, const char* what, double got = 0.0)
{
    std::printf("%s  %s (%.4f)\n", ok ? "ok    " : "FAILED", what, got);
    if (!ok)
        ++g_failures;
}

struct Out
{
    std::vector<unsigned char> bytes;
    void raw(const void* p, size_t n) { const unsigned char* c = static_cast<const unsigned char*>(p); bytes.insert(bytes.end(), c, c + n); }
    void u32(unsigned int v) { raw(&v, 4); }
    void u16(unsigned int v) { const unsigned short s = static_cast<unsigned short>(v); raw(&s, 2); }
    void f(float v) { raw(&v, 4); }
    void text(const char* s) { u32(static_cast<unsigned int>(std::strlen(s))); raw(s, std::strlen(s)); }
};

// Two 4 x 4 m quads (y = 0 and y = 3) in one geom of two lods; the first fills the lightmap's left half, the second,
// alpha tested, its right half. The second lod has the first quad alone.
std::vector<unsigned char> sampleMesh()
{
    Out o;
    o.u32(0); o.u32(11); o.raw("\0\0\0\0\0\0\0\0\0\0\0\0\0", 13);
    o.u32(1); o.u32(2);
    const unsigned int attributes[5][4] = { { 0, 0, 2, 0 }, { 0, 12, 2, 3 }, { 0, 24, 1, 5 }, { 0, 32, 1, 0x305 }, { 255, 0, 17, 0 } };
    o.u32(5);
    for (int i = 0; i < 5; ++i)
        for (int k = 0; k < 4; ++k)
            o.u16(attributes[i][k]);
    o.u32(4); o.u32(40); o.u32(8);
    for (int q = 0; q < 2; ++q)
        for (int i = 0; i < 4; ++i)
        {
            const float u = static_cast<float>(i == 1 || i == 2), v = static_cast<float>(i >= 2);
            o.f(4 * u); o.f(3.0f * static_cast<float>(q)); o.f(4 * v);
            o.f(0); o.f(1); o.f(0);
            o.f(u); o.f(v);
            o.f(0.5f * u + 0.5f * static_cast<float>(q)); o.f(v);
        }
    const unsigned int quad[6] = { 0, 1, 2, 0, 2, 3 };
    o.u32(12);
    for (int i = 0; i < 12; ++i)
        o.u16(quad[i % 6]);
    o.u32(8);
    for (int l = 0; l < 2; ++l)
    {
        for (int i = 0; i < 6; ++i)
            o.f(0);
        o.u32(1);
        for (int i = 0; i < 16; ++i)
            o.f(i % 5 == 0 ? 1.0f : 0.0f);
    }
    for (int l = 0; l < 2; ++l)
    {
        o.u32(l == 0 ? 2 : 1);
        for (int m = 0; m < (l == 0 ? 2 : 1); ++m)
        {
            o.u32(m == 1 ? 2 : 0);
            o.text("StaticMesh.fx"); o.text("Base");
            o.u32(2); o.text(m == 1 ? "fence_c.dds" : "wall_c.dds"); o.text("detail.dds");
            o.u32(4 * m); o.u32(6 * m); o.u32(6); o.u32(4); o.u32(0); o.u32(0);
            for (int i = 0; i < 6; ++i)
                o.f(0);
        }
    }
    return o.bytes;
}

void meshCases()
{
    const std::vector<unsigned char> file = sampleMesh();
    LightmapMesh mesh;
    std::string error;
    check(readStaticMeshFile(file.data(), file.size(), mesh, error), "a static mesh is read");
    check(mesh.lods.size() == 1 && mesh.lods[0].size() == 2 && mesh.lods[0][0].size() == 2 && mesh.lods[0][1].size() == 1,
          "its geoms, lods and materials");
    if (g_failures)
        return;
    check(mesh.lods[0][0][1].alphaTested && mesh.lods[0][0][1].baseTexture == "fence_c.dds" && !mesh.lods[0][0][0].alphaTested,
          "its alpha-tested material and texture");
    check(mesh.indices[mesh.lods[0][0][1].firstIndex] == 4, "indices are made whole-mesh");
    check(std::fabs(lightmapMeshArea(mesh, 0, 0) - 32.0f) < 0.001f, "the area", lightmapMeshArea(mesh, 0, 0));
    check(!readStaticMeshFile(file.data(), file.size() - 20, mesh, error), "a file cut short is refused");
    readStaticMeshFile(file.data(), file.size(), mesh, error);

    LightmapSampleGrid grid;
    makeSampleGrid(mesh, 0, 0, 16, 8, grid);
    size_t present = 0;
    for (size_t i = 0; i < grid.texels.size(); ++i)
        present += lightmapTexelPresent(grid.texels[i]) ? 1 : 0;
    check(present == 128, "every texel under the quads has a sample", static_cast<double>(present));
    const LightmapTexelSample& left = grid.texels[2 * 16 + 1];
    const LightmapTexelSample& right = grid.texels[2 * 16 + 9];
    check(std::fabs(left.position[0] - 0.75f) < 1e-4f && std::fabs(left.position[2] - 1.25f) < 1e-4f && left.position[1] == 0.0f,
          "a sample lies at its texel's centre", left.position[0]);
    check(std::fabs(right.position[0] - 0.75f) < 1e-4f && std::fabs(right.position[1] - 3.0f) < 1e-4f && right.normal[1] == 1.0f,
          "on its own face", right.position[1]);
    makeSampleGrid(mesh, 0, 1, 16, 8, grid);
    present = 0;
    for (size_t i = 0; i < grid.texels.size(); ++i)
        present += lightmapTexelPresent(grid.texels[i]) ? 1 : 0;
    check(present == 64, "the second lod has the first quad alone", static_cast<double>(present));
    // A strip thinner than a texel, between two centres.
    for (int i = 0; i < 4; ++i)
        mesh.vertices[i].lightmapUv[0] = (4.0f + 0.1f * mesh.vertices[i].uv[0]) / 16.0f;
    makeSampleGrid(mesh, 0, 1, 16, 8, grid);
    check(lightmapTexelPresent(grid.texels[3 * 16 + 4]) || lightmapTexelPresent(grid.texels[3 * 16 + 3]),
          "a face thinner than a texel still gets samples");
    check(!lightmapTexelPresent(grid.texels[3 * 16 + 6]), "and spreads no farther");
    halveSampleGrid(grid);
    check(grid.width == 8 && grid.height == 4 && grid.texels.size() == 32, "a grid halves");
}

// A mesh whose last coordinates are no lightmap unwrap gets one light for the whole of it.
void oneLightCases()
{
    const std::vector<unsigned char> file = sampleMesh();
    LightmapMesh mesh;
    std::string error;
    readStaticMeshFile(file.data(), file.size(), mesh, error);
    check(lightmapUvsApart(mesh, 0, 0) && lightmapUvsApart(mesh, 0, 1), "two quads side by side are an unwrap");
    check(!lightmapUvsApart(mesh, 0, 2) && !lightmapUvsApart(mesh, 1, 0), "a lod the mesh lacks has none");
    LightmapMesh changed = mesh;
    for (int i = 4; i < 8; ++i)
        changed.vertices[i].lightmapUv[0] -= 0.45f;
    check(!lightmapUvsApart(changed, 0, 0) && lightmapUvsApart(changed, 0, 1), "one over the other are not");
    changed = mesh;
    for (int i = 4; i < 8; ++i)
        changed.vertices[i].lightmapUv[0] -= 0.05f;
    check(lightmapUvsApart(changed, 0, 0), "a narrow overlap is still an unwrap");
    changed = mesh;
    for (int i = 4; i < 8; ++i)
        changed.vertices[i].lightmapUv[1] += 1.0f;
    check(!lightmapUvsApart(changed, 0, 0), "coordinates off the picture are not");
    changed = mesh;
    for (int i = 0; i < 8; ++i)
        changed.vertices[i].lightmapUv[0] = 0.5f;
    check(!lightmapUvsApart(changed, 0, 0), "nor are faces without an area on it");
    changed = mesh;
    changed.hasLightmapUvs = false;
    check(!lightmapUvsApart(changed, 0, 0), "nor is a mesh without the coordinates");

    // Samples by surface: the second quad, made three times as long, gets three quarters of them.
    for (int i = 4; i < 8; ++i)
        changed.vertices[i].position[2] *= 3.0f;
    LightmapSampleGrid grid;
    makeSurfaceSamples(changed, 0, 0, 32, grid);
    size_t present = 0, upper = 0, off = 0;
    float middle[2] = { 0.0f, 0.0f };
    for (size_t i = 0; i < grid.texels.size(); ++i)
    {
        const LightmapTexelSample& texel = grid.texels[i];
        present += lightmapTexelPresent(texel) ? 1 : 0;
        const bool second = std::fabs(texel.position[1] - 3.0f) < 1e-5f;
        upper += second ? 1 : 0;
        middle[0] += texel.position[0] / 1024.0f;
        middle[1] += second ? texel.position[2] / 768.0f : 0.0f;
        off += texel.position[0] >= 0.0f && texel.position[0] <= 4.0f && texel.position[2] >= 0.0f
            && texel.position[2] <= (second ? 12.0f : 4.0f) && (second || texel.position[1] < 0.001f) && texel.normal[1] == 1.0f ? 0 : 1;
    }
    check(grid.width == 32 && grid.height == 32 && present == 1024 && !off, "surface samples lie on the faces, with their normals",
          static_cast<double>(off));
    check(upper == 768, "as many on a face as its area asks for", static_cast<double>(upper));
    check(std::fabs(middle[0] - 2.0f) < 0.05f && std::fabs(middle[1] - 6.0f) < 0.15f, "spread evenly over it", middle[1]);
    makeSurfaceSamples(changed, 0, 5, 32, grid);
    check(grid.texels.size() == 1024 && !lightmapTexelPresent(grid.texels[0]), "a lod the mesh lacks has no samples");

    // The light itself: r the lamps', g the sun's, b the sky's, of which a fifth arrives everywhere here.
    std::vector<OneLightSample> samples;
    const float white = 0.2f;
    const OneLightSample lit = { 1.0f, 0.6f, 0.8f, 40, true, false }, turned = { 0.0f, 0.0f, 0.0f, 0, false, false },
                         under = { 0.0f, 0.0f, 0.8f, 0, true, true }, shaded = { 0.0f, 0.6f, 0.8f, 0, true, false },
                         open = { 1.0f, 0.3f, 0.3f, 0, true, false }, inside = { 0.0f, 0.0f, 0.8f, 0, true, false };
    const auto light = [&samples, white]() { return oneLight(samples.data(), samples.size(), white); };
    samples.push_back(lit);
    samples.push_back(turned);
    check(light() == 0xFF14FFCCu, "the lamps' mean, the sky's share; faces turned away dim neither sun nor sky", light() & 0xFFFFFFu);
    samples.push_back(under);
    samples.push_back(under);
    check(light() == 0xFF14FFCCu, "what lies in the ground does not count");
    samples.assign(3, open);
    check(light() == 0xFF00FFFFu, "in the open it is lit as without a lightmap");
    samples.assign(3, inside);
    check(light() == 0xFF000033u, "without sun and sky the part that arrives everywhere is left");
    samples.assign(9, shaded);
    samples.push_back(lit);
    check(((light() >> 8) & 255u) == 255u, "a tenth in the sun leaves it to the shadow maps");
    samples.assign(99, shaded);
    samples.push_back(lit);
    check(std::abs(static_cast<int>((light() >> 8) & 255u) - 51) <= 1, "a hundredth fades it", (light() >> 8) & 255u);
    samples.assign(3, turned);
    check(light() == 0xFF0000FFu, "faces that no sky light looks at tell nothing: the open sky");
    samples.assign(3, under);
    check(light() == 0xFF000033u, "an object wholly in the ground is dark");

    std::vector<unsigned char> dds;
    makeLightmapFile(std::vector<unsigned int>(kOneLightSide * kOneLightSide, 0xFF14FF80u).data(), kOneLightSide, kOneLightSide, dds);
    check(isOneLightFile(dds.data(), dds.size()), "a lightmap of one light is known by its texels");
    dds[128 + 8 * 20] ^= 0x10;
    check(!isOneLightFile(dds.data(), dds.size()), "another is not");
    makeLightmapFile(std::vector<unsigned int>(64 * 64, 0xFF14FF80u).data(), 64, 64, dds);
    check(!isOneLightFile(dds.data(), dds.size()) && !isOneLightFile(dds.data(), 100), "nor is one of another size, or a cut one");
}

void sampleFileCases()
{
    Out o;
    o.raw("SMP2", 4); o.u32(2); o.u32(1);
    const float nan = std::sqrt(-1.0f);
    o.f(1); o.f(2); o.f(3); o.f(0); o.f(1); o.f(0); o.u32(0);
    o.f(nan); o.f(nan); o.f(nan); o.f(0); o.f(0); o.f(0); o.u32(0xFFFFFFFFu);
    o.u32(0);
    LightmapSampleGrid grid;
    check(readSampleFile(o.bytes.data(), o.bytes.size(), grid) && grid.width == 2 && grid.height == 1, "a .samples file is read");
    check(grid.texels[0].position[2] == 3.0f && grid.texels[0].normal[1] == 1.0f && !lightmapTexelPresent(grid.texels[1]),
          "its sample, and its empty texel");
    check(!readSampleFile(o.bytes.data(), 30, grid), "one cut short is refused");
}

void alphaCases()
{
    std::vector<unsigned char> dds(128 + 16 + 8, 0);
    unsigned int header[32] = { 0x20534444u, 124u, 0x21007u, 4u, 8u, 0u, 0u, 1u };
    header[19] = 32; header[20] = 4; header[21] = 0x31545844u;
    std::memcpy(dds.data(), header, 128);
    dds[128] = 0; dds[130] = 1;                                  // first < second: index 3 is transparent
    dds[132] = 0x03;
    TracerAlphaTexture alpha;
    check(readTextureAlpha(dds.data(), 128 + 16, 256, alpha) && alpha.width == 8 && alpha.height == 4, "a DXT1 texture's alpha");
    check(alpha.alpha[0] == 0 && alpha.alpha[1] == 255 && alpha.alpha[4] == 255, "its transparent texel");
    header[4] = 4; header[21] = 0x35545844u;
    std::memcpy(dds.data(), header, 128);
    std::memset(&dds[128], 0, 24);
    dds[128] = 200; dds[129] = 100; dds[130] = 0x08;             // texel 0: the first end, texel 1: the second
    check(readTextureAlpha(dds.data(), 144, 256, alpha) && alpha.alpha[0] == 200 && alpha.alpha[1] == 100, "a DXT5 texture's alpha");
    check(!readTextureAlpha(dds.data(), 100, 256, alpha), "another file is refused");
}

void imageCases()
{
    int worstFlat = 0;
    for (int v = 0; v < 256; ++v)
    {
        unsigned int texels[16], back[16];
        for (int i = 0; i < 16; ++i)
            texels[i] = 0xFF000000u | static_cast<unsigned int>((v / 2) << 16 | v << 8 | (255 - v));
        unsigned char block[8];
        compressDxt1Block(texels, block);
        decodeDxt1Block(block, back);
        for (int k = 0; k < 3; ++k)
            worstFlat = std::max(worstFlat, std::abs(static_cast<int>((texels[0] >> (8 * k)) & 255u) - static_cast<int>((back[5] >> (8 * k)) & 255u)));
    }
    check(worstFlat <= 2, "a flat block keeps its colour within 2", worstFlat);

    // A lightmap-like picture: a shadow edge in green over a slow blue ramp.
    const unsigned int size = 64;
    std::vector<unsigned int> picture(size * size);
    for (unsigned int y = 0; y < size; ++y)
        for (unsigned int x = 0; x < size; ++x)
        {
            const float edge = std::min(1.0f, std::max(0.0f, (static_cast<float>(x) + 0.4f * static_cast<float>(y) - 40.0f) / 5.0f));
            picture[y * size + x] = 0xFF000000u | static_cast<unsigned int>(93.0f * edge) << 8 | (128u + x + y / 2);
        }
    std::vector<unsigned char> file;
    makeLightmapFile(picture.data(), size, size, file);
    check(file.size() == 128 + 2048 + 512 + 128 + 32 + 8 + 8 + 8, "the file has every mip level", static_cast<double>(file.size()));
    check(file[28] == 7 && file[12] == 64 && file[16] == 64 && std::memcmp(&file[84], "DXT1", 4) == 0, "and D3DX's header");
    double squared = 0.0;
    for (unsigned int b = 0; b < 256; ++b)
    {
        unsigned int back[16];
        decodeDxt1Block(&file[128 + 8 * b], back);
        for (unsigned int i = 0; i < 16; ++i)
            for (unsigned int k = 0; k < 3; ++k)
            {
                const unsigned int texel = picture[(b / 16 * 4 + i / 4) * size + b % 16 * 4 + i % 4];
                const double d = static_cast<double>((texel >> (8 * k)) & 255u) - static_cast<double>((back[i] >> (8 * k)) & 255u);
                squared += d * d;
            }
    }
    const double rms = std::sqrt(squared / (3.0 * size * size));
    check(rms < 2.0, "the compression's error is under 2 of 255", rms);
    unsigned int last[16];
    decodeDxt1Block(&file[file.size() - 8], last);
    double mean = 0.0;
    for (size_t i = 0; i < picture.size(); ++i)
        mean += static_cast<double>(picture[i] & 255u) / static_cast<double>(picture.size());
    check(std::fabs(static_cast<double>(last[0] & 255u) - mean) < 3.0, "the last level is the average", static_cast<double>(last[0] & 255u) - mean);
}

int show(char** argv)
{
    std::vector<unsigned char> bytes;
    if (std::FILE* const f = std::fopen(argv[1], "rb"))
    {
        unsigned char buffer[65536];
        for (size_t n; (n = std::fread(buffer, 1, sizeof(buffer), f)) != 0;)
            bytes.insert(bytes.end(), buffer, buffer + n);
        std::fclose(f);
    }
    LightmapMesh mesh;
    std::string error;
    if (!readStaticMeshFile(bytes.data(), bytes.size(), mesh, error))
    {
        std::printf("%s\n", error.c_str());
        return 1;
    }
    const unsigned int geom = std::atoi(argv[2]), lod = std::atoi(argv[3]), size = std::atoi(argv[4]);
    LightmapSampleGrid grid;
    makeSampleGrid(mesh, geom, lod, size, size, grid);
    size_t present = 0;
    for (size_t i = 0; i < grid.texels.size(); ++i)
        present += lightmapTexelPresent(grid.texels[i]) ? 1 : 0;
    std::printf("%u vertices, %u geoms, lightmap uvs %d, area %.1f m2, %.1f %% of the texels sampled\n",
                static_cast<unsigned>(mesh.vertices.size()), static_cast<unsigned>(mesh.lods.size()), mesh.hasLightmapUvs ? 1 : 0,
                static_cast<double>(lightmapMeshArea(mesh, geom, lod)), 100.0 * static_cast<double>(present) / static_cast<double>(grid.texels.size()));
    return 0;
}

} // anonymous namespace

// A house moves beside a wall: what its shadow could reach before and after is traced again, nothing else.
void changesCase()
{
    const LightmapBox house = { { -5, 0, -5 }, { 5, 10, 5 } };
    const float turned[16] = { 0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0, 100, 50, 0, 1 };
    const LightmapBox slab = { { 0, 0, 0 }, { 2, 1, 8 } };
    const LightmapBox placed = lightmapPlacedBox(slab, turned);
    check(placed.low[0] == 92.0f && placed.high[0] == 100.0f && placed.low[1] == 50.0f && placed.high[2] == 2.0f,
          "a turned box is placed", placed.low[0]);

    LightmapScene before, after, read;
    before.setup = "sun 1 2 3";
    const LightmapSceneObject wall = { "wall 1 0 0", { { 20, 0, 0 }, { 21, 3, 9 } } }, old = { "house 0 0 0", house };
    before.objects.push_back(wall);
    before.objects.push_back(wall);
    before.objects.push_back(old);
    const std::string text = writeLightmapScene(before);
    check(readLightmapScene(text, read) && read.setup == before.setup && read.objects.size() == 3
          && read.objects[2].key == old.key && read.objects[2].box.high[1] == 10.0f, "a scene is read back as written",
          static_cast<float>(read.objects.size()));
    check(!readLightmapScene(text.substr(0, text.size() - 4), read) && !readLightmapScene("", read), "a cut file is refused");
    after = before;
    std::vector<size_t> gone, added;
    lightmapSceneChanges(before, after, gone, added);
    check(gone.empty() && added.empty(), "the same scene has no change");
    after.objects[2].key = "house 30 0 0";
    after.objects.erase(after.objects.begin());
    lightmapSceneChanges(before, after, gone, added);
    check(gone.size() == 2 && added.size() == 1 && added[0] == 1, "one of two equal walls went, the house moved",
          static_cast<float>(gone.size()));

    before.objects[2].key = "house_2=00x=-5=0=12 1 0 0";
    after.objects[1].key = "house_2=00x=-5=0=40 1 0 0";
    const LightmapsGone left(before, after);
    check(left.has("House_2=00x=01=-5=0=12.dds") && !left.has("house_2=00x=01=-5=0=40.dds") && !left.has("wall=00=1=0=0.dds")
          && !left.has("LightmapAtlas0.dds"), "the lightmaps of where it stood are the gone ones");

    // The sun stands 45 degrees up in +x: the shadow falls to -x, as far as the house is tall.
    LightmapReach reach;
    const LightmapReach::Sun sun = { { 0.70710678f, 0.70710678f, 0.0f }, 500.0f, 2.0f };
    reach.suns.push_back(sun);
    reach.sky = 10.0f;
    const auto ground = [&](float x, float z) {
        const LightmapBox tile = { { x - 1, 0, z - 1 }, { x + 1, 0, z + 1 } };
        return lightmapBoxReached(tile, house, reach);
    };
    check(ground(0, 0) && ground(12, 0) && ground(0, -15), "under the house and in the sky's reach around it");
    reach.sky = 0.0f;
    check(ground(-14, 0) && !ground(-18, 0) && !ground(8, 0) && !ground(-10, 8), "in its shadow, not past its end, its side or its front");
    const LightmapBox below = { { -105, -100, -1 }, { -95, -90, 1 } };
    check(lightmapBoxReached(below, house, reach), "in a valley, further down the light's way");
    reach.suns[0].distance = 50.0f;
    check(!lightmapBoxReached(below, house, reach), "but not past the light's view distance");
}

int main(int argc, char** argv)
{
    changesCase();
    if (argc == 5)
        return show(argv);
    meshCases();
    oneLightCases();
    sampleFileCases();
    alphaCases();
    imageCases();
    std::printf("%d failed\n", g_failures);
    return g_failures ? 1 : 0;
}
