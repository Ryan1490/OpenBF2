// [CHOSEN, not recovered] The lightmap files of the fast lightmap trace: a DXT1 compressor and the DDS around it,
// in the form DICE's lightmaps and the shipped writers have (a full mip chain, D3DX's header). Engine-free and
// safe to run on several threads, where the shipped samplers convert one lightmap at a time through D3DX.

#ifndef BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPIMAGE_H
#define BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPIMAGE_H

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

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_GEOM_LIGHTMAPGENERATION_LIGHTMAPIMAGE_H
