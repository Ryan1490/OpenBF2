// [CHOSEN, not recovered] A film of what is drawn, for those who test what moves: docs/film-tap.md. It needs no window and no desktop, unlike a recorder of the screen.
// Off unless the environment has OPENBF2_FILM, the file in which a script asks for one.
#ifndef RENDDX9_FILMTAP_H
#define RENDDX9_FILMTAP_H

#ifdef BF2_IMAGE_RENDDX9

namespace dice {
namespace hfe {
namespace dx9rend {

struct RendDX9Base;

namespace filmtap {

void frame(RendDX9Base* base);          // the picture is done and not shown yet

} // namespace filmtap
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
#endif
