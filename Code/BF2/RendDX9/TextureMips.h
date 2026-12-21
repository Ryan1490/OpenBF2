// [CHOSEN, not recovered] docs/texture-mips.md. Makes the smaller levels of a texture whose file holds the
// largest one alone. Without them a surface seen from afar takes one texel in many, and shimmers.
//
// Nothing here touches Direct3D, so the work can be done by any thread.
#ifndef BF2_RENDDX9_TEXTUREMIPS_H
#define BF2_RENDDX9_TEXTUREMIPS_H

#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {

typedef std::vector<unsigned char> MipLevel;

// Whether makeMipLevels knows a format (a D3DFORMAT) and these sides, which must be powers of two.
bool canMakeMipLevels(unsigned int format, unsigned int width, unsigned int height);

// The number of levels down to a shorter side of `smallest`, the first included.
unsigned int mipLevelCount(unsigned int width, unsigned int height, unsigned int smallest);

// Fills `levels` with levels 1 to count - 1 of the image in `data`, in its own format. Every texel is the mean
// of the four above it. The vectors of a normal map are averaged as they are stored: where they differ the
// mean is shorter, which tells the shader how rough the surface is.
void makeMipLevels(unsigned int format, unsigned int width, unsigned int height, unsigned int count,
                   const unsigned char* data, std::vector<MipLevel>& levels);

// The same from one format to another.
void makeMipLevelsAs(unsigned int format, unsigned int outFormat, unsigned int width, unsigned int height,
                     unsigned int count, const unsigned char* data, std::vector<MipLevel>& levels);

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_TEXTUREMIPS_H
