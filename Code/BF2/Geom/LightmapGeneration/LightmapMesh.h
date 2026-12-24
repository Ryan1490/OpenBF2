// [CHOSEN, not recovered] The mesh side of the fast lightmap trace (FastLightmapTrace.cpp): a .staticMesh file's
// triangles, the coverage of an alpha texture, and the sample grid of a lightmap - read from a .samples file as the
// shipped sampler does (MeshLightSampling.cpp), or made from the mesh's lightmap coordinates where that file is
// missing, which is every mesh of the retail game's own archives. Engine-free: bytes in, plain arrays out.

#ifndef BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPMESH_H
#define BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPMESH_H

#include "DirectionTracer.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace geom {

struct LightmapMeshVertex
{
    float position[3];
    float normal[3];
    float uv[2];                                // the base map's coordinates
    float lightmapUv[2];                        // the last of the mesh's sets: the fourth or the fifth
};

struct LightmapMeshMaterial
{
    bool         alphaTested;                   // alpha mode 2
    std::string  baseTexture;                   // the first map, whose alpha is tested
    unsigned int firstIndex;                    // into LightmapMesh::indices, which hold whole-mesh vertex numbers
    unsigned int indexCount;
};

struct LightmapMesh
{
    LightmapMesh() : hasLightmapUvs(false) {}

    std::vector<LightmapMeshVertex>                               vertices;
    std::vector<unsigned int>                                     indices;
    std::vector<std::vector<std::vector<LightmapMeshMaterial> > > lods;     // [geom][lod]
    bool                                                          hasLightmapUvs;
};

// Reads a .staticMesh file. False with `error` when it is not one this reader knows.
bool readStaticMeshFile(const unsigned char* data, size_t size, LightmapMesh& mesh, std::string& error);

// The alpha of a DDS texture (DXT1, DXT3, DXT5 or 32-bit), from its first mip level no larger than `maxSize`
// texels. False for other files.
bool readTextureAlpha(const unsigned char* data, size_t size, unsigned int maxSize, TracerAlphaTexture& out);

// One texel of a lightmap. A texel without a sample has a zero position, as in the .samples files.
struct LightmapTexelSample
{
    float position[3];                          // object space
    float normal[3];
};

struct LightmapSampleGrid
{
    LightmapSampleGrid() : width(0), height(0) {}

    unsigned int                     width;
    unsigned int                     height;
    std::vector<LightmapTexelSample> texels;
};

inline bool lightmapTexelPresent(const LightmapTexelSample& texel)
{
    return texel.position[0] != 0.0f || texel.position[1] != 0.0f || texel.position[2] != 0.0f;
}

// Reads a .samples / .samp_<geom><lod> file (SMP1, SMP2 or the layout without a magic).
bool readSampleFile(const unsigned char* data, size_t size, LightmapSampleGrid& grid);

// Samples one lod of `mesh` on a width x height lightmap: each texel whose centre lies in a triangle's lightmap
// coordinates takes the surface there; a texel a triangle only touches takes the triangle's nearest point, so a
// face thinner than a texel still gets one.
void makeSampleGrid(const LightmapMesh& mesh, unsigned int geom, unsigned int lod, unsigned int width,
                    unsigned int height, LightmapSampleGrid& grid);

// True when a lod's lightmap coordinates are an unwrap: they lie on the picture, have an area on it and hardly overlap.
// The engine takes a mesh's last set for the lightmap's, whatever it is; on a mesh made without an unwrap that is a
// detail or dirt map's, tiled, and a lightmap traced on it shows as stripes. Of the 835 meshes DICE's and the mods' own
// levels light, 812 overlap on 5 % of the picture or less and three more, buildings, on up to 11 %; meshes without an
// unwrap start at 31 %.
bool lightmapUvsApart(const LightmapMesh& mesh, unsigned int geom, unsigned int lod);

// side x side samples spread evenly over a lod's surface, wherever its lightmap coordinates are. The same mesh always
// gets the same ones.
void makeSurfaceSamples(const LightmapMesh& mesh, unsigned int geom, unsigned int lod, unsigned int side,
                        LightmapSampleGrid& grid);

// Every second texel in both directions, as the shipped sampler shrinks a grid.
void halveSampleGrid(LightmapSampleGrid& grid);

// A lod's surface in square metres.
float lightmapMeshArea(const LightmapMesh& mesh, unsigned int geom, unsigned int lod);

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPMESH_H
