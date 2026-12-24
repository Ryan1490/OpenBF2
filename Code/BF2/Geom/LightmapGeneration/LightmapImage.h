// [CHOSEN, not recovered] The lightmap files of the fast lightmap trace: a DXT1 compressor and the DDS around it,
// in the form DICE's lightmaps and the shipped writers have (a full mip chain, D3DX's header). Engine-free and
// safe to run on several threads, where the shipped samplers convert one lightmap at a time through D3DX.

#ifndef BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPIMAGE_H
#define BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPIMAGE_H

#include <cstddef>
#include <vector>

namespace dice {
namespace hfe {
namespace geom {

// The sixteen texels of a block, 0xAARRGGBB, into its eight DXT1 bytes; alpha is not kept.
void compressDxt1Block(const unsigned int* texels, unsigned char* out);

// The texels a DXT1 block decodes to, alpha 0xFF.
void decodeDxt1Block(const unsigned char* block, unsigned int* texels);

// A DDS of `texels` (0xAARRGGBB, rows `width` apart) as DXT1 with every mip level, each the average of the level
// above. Both sizes are powers of two.
void makeLightmapFile(const unsigned int* texels, unsigned int width, unsigned int height,
                      std::vector<unsigned char>& file);

// The same uncompressed and without mip levels: the form of the ring patches' lightmaps.
void makePlainLightmapFile(const unsigned int* texels, unsigned int width, unsigned int height,
                           std::vector<unsigned char>& file);

// Gives every empty (zero) texel inside the border the average of its non-empty neighbours, into `out`; `texels`
// takes the result too. The shipped mesh sampler runs it three times (MeshLightSampling.cpp, lightmapDilate).
void dilateLightmap(unsigned int* texels, unsigned int* out, unsigned int width, unsigned int height);

// The lightmap of a mesh without an unwrap (LightmapMesh.h, lightmapUvsApart): one light for the whole object, every
// texel of a picture of this side. Loose, any coordinates read it; the atlas gives it a place without a size
// (LightmapAtlas.cpp), so they do there too. Thirty-two texels: the engine's shaders also read the level of eight texels
// around a place, which then lies inside it and in blocks of its own.
const unsigned int kOneLightSide = 32;

// A sample of such an object, lit.
struct OneLightSample
{
    float         sun;                          // what of the sun arrives
    float         sky;                          // what of the sky's lights arrives
    float         openSky;                      // what would, with nothing around it
    unsigned char lamps;
    bool          facesSun;                     // could be lit by it: the others say nothing about shade
    bool          inGround;                     // under the terrain, where nobody sees it
};

// Its light, 0xFFrrggbb. Red is the lamps' mean. Green is the sun's whole strength as soon as a twentieth of what faces it
// is lit, and fades below: the shadow maps draw the shade on the object, and the lightmap only says whether the sun gets
// there at all. Blue is the sky that arrives over the sky the same faces would get in the open, above `white`, the part
// that arrives everywhere (LightmapGeneration's skyWhite). Out in the open the object is thus lit as the engine lights it
// without a lightmap, all sun and sky, and in a shaft or a hold as dark as the lightmaps around it.
unsigned int oneLight(const OneLightSample* samples, size_t count, float white);

// Whether a DDS file is such a lightmap: DXT1 of that size, its first level one block repeated.
bool isOneLightFile(const unsigned char* data, size_t size);

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPIMAGE_H
