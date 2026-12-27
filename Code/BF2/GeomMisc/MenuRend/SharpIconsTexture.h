// [CHOSEN, not recovered] SharpIcons.h, for a picture of the renderer.
#ifndef GEOMMISC_MENUREND_SHARPICONSTEXTURE_H
#define GEOMMISC_MENUREND_SHARPICONSTEXTURE_H

namespace dice {
namespace hfe {
namespace dx9rend { struct EngineTexture; }
namespace geom {
namespace sharpicons {

// Of the part of `from` that is this picture. 0: it is not to be read, or too large to need it. The caller lets it go with textureReleaseRef.
dx9rend::EngineTexture* sharpened(dx9rend::EngineTexture* from, int left, int top, int width, int height);

} // namespace sharpicons
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOMMISC_MENUREND_SHARPICONSTEXTURE_H
