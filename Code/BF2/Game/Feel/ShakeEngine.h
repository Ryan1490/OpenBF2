// [CHOSEN, not recovered] docs/camera-shake.md. What shakes the view of the player of this computer, and where it is put on the picture. It never gets into Camera::getTransformation: some
// weapons of vehicles, the ear and the bots read that one, so that no shot and no server ever sees any of it.
#ifndef GAME_FEEL_SHAKEENGINE_H
#define GAME_FEEL_SHAKEENGINE_H

#include "../../Core/BuildConfig.h"
#include "../../Math/Mat4.h"
#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world { class IObject; class IPlayer; }

namespace feel {

// Server: whether the number that the original sends to who sits in a vehicle that was hit is left out for him, because his own game does it by the component of what burst.
bool spares(world::IPlayer& occupant, world::IObject* source);

#if !DEDICATED
bool counts();                                                  // the mod has openbf2.feel.shake on, and the server is one of ours that has it, too

// Something burst. false: its template has no component, or nothing of this counts here, and the original goes on. hit: it burst on what he sits in.
bool blast(const Vec3& at, world::IObject* source, world::IObject* struck, world::IObject* controlled, bool hit);
void fired(world::IObject& weapon, const Vec3& muzzle);
void vehicleComes(world::IObject* object);
void vehicleGoes(world::IObject* object);

void shake(Mat4& view, world::IPlayer& player, double seconds); // by BF2Render, once a picture and as the last one that moves the view
void turned(Mat4& camera);                                      // as the picture that is seen now: for what is laid over something in the world

int  amount();                                                  // of the player, 0 to 100
void setAmount(int percent);
void attempt(float power, float distance, float time);          // openbf2.feel.try
void levelEnds();
#endif

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_SHAKEENGINE_H
