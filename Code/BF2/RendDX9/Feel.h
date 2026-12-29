// [CHOSEN, not recovered] docs/stun.md, docs/suppression.md. See RendMisc/FeelLook.h.
#ifndef BF2_RENDDX9_FEEL_H
#define BF2_RENDDX9_FEEL_H

namespace dice {
namespace hfe {
namespace dx9rend {
namespace feels {

void ask();
void drawFeel();
void throwWeapon(float clip[16]);       // the matrix that something seen in first person is drawn with

} // namespace feels
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
