// [CHOSEN, not recovered] docs/lamps.md, "Soldiers and vehicles". What moves and stands in the light of a lamp, for the renderer (RendMisc/LampViews.h, LampMoversAsk): each soldier as the
// capsules that shots are held against, everything else as the faces of its parts, those that a round strikes.
#ifndef GAME_LAMPS_MOVERSHAPES_H
#define GAME_LAMPS_MOVERSHAPES_H

namespace dice {
namespace hfe {
struct LampMoversAsk;
struct MoverShapeAsk;
namespace lamps {
namespace movershapes {

#if !DEDICATED
void answer(LampMoversAsk& ask);
void answer(MoverShapeAsk& ask);
void forget();                                          // the level ends
#endif

} // namespace movershapes
} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // GAME_LAMPS_MOVERSHAPES_H
