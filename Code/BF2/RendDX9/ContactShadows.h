// [CHOSEN, not recovered] docs/contact-shadows.md. The soft shade where things touch the ground or a wall, found in the depth of the scene.
// The shader is Andreas Lauvhjell's, of OpenBF2CE (Code/Shaders/openbf2_contactshadows.fx).
#ifndef BF2_RENDDX9_CONTACTSHADOWS_H
#define BF2_RENDDX9_CONTACTSHADOWS_H

namespace dice {
namespace hfe {
namespace dx9rend {
namespace scenedepth { struct Frame; }
namespace contactshadows {

// openbf2.contactShadows.* (SceneDepthConsole.cpp)
struct Settings
{
    bool  enabled;              // off by default
    float strength;             // 0 to 1
};
Settings& settings();

void draw(const scenedepth::Frame& frame);
void releaseDeviceObjects();

} // namespace contactshadows
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
