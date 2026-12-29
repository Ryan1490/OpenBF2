// [CHOSEN, not recovered] docs/smoke-volume.md. Smoke that fills the room it is in, drawn before the sprites of the world. Where the depth of the scene cannot be read, sprites stand for it.
#ifndef BF2_RENDDX9_SMOKEVOLUMES_H
#define BF2_RENDDX9_SMOKEVOLUMES_H

#include "../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace dx9rend {
namespace smokevolumes {

// What the game has now, asked for once a picture.
void update();
// Draws all of it into the picture that is being drawn, finer with effects on High; as thick either way. False: this renderer cannot, or the shader is missing.
bool draw(bool fine);
// What of the light of a place comes through it to the eye, 0 to 1.
float through(const Vec3& place);
void releaseDeviceObjects();

} // namespace smokevolumes
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_SMOKEVOLUMES_H
