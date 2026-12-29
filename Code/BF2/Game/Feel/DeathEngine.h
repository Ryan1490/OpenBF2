// [CHOSEN, not recovered] docs/death-camera.md. The view of the player of this computer when he falls, while he lies there, when he is helped up and when he dies. It is put on the picture alone, as the
// shaking is (ShakeEngine.h): the camera of the game stays where it was, and with it what a server sends him and what the bots see.
#ifndef GAME_FEEL_DEATHENGINE_H
#define GAME_FEEL_DEATHENGINE_H

#include "../../Core/BuildConfig.h"
#include "../../Math/Mat4.h"
#include "../../Math/Vec3.h"

#if !DEDICATED

namespace dice {
namespace hfe {
struct FeelLook;
namespace world { class IPlayer; }

namespace feel {

// By BF2Render, once a picture, before the page of the spawn and the shaking. It changes nothing unless the mod has openbf2.feel.death on, the server is one of ours and his body has DeathCameraComp.
void deathView(Mat4& camera, world::IPlayer& player, double seconds);
bool deathHas();                            // the picture is from there
bool deathStands(Mat4& camera);             // likewise, for what is laid over something in the world
bool deathWaits();                          // he has died and still sees it: the page of the spawn comes afterwards
void deathVeil(FeelLook& look);             // what it does to the light

void deathLooks(float right, float down);   // his mouse while he lies there, as the game reads it for a soldier
void deathSkips();                          // he has pressed the key to fire

void deathBurst(const Vec3& at, float radius);          // something burst there
void deathStruck(world::IPlayer& player, float angle);  // as Player::getHitFromDirection has it

int  deathManner();                         // openbf2.view.death: 2 all of it, 1 neither the shock nor the leaning, 0 nothing that moves by itself
void setDeathManner(int manner);

void deathEnds();                           // of the level

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // GAME_FEEL_DEATHENGINE_H
