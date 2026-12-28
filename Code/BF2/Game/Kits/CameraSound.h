// [CHOSEN, not recovered] docs/cameras.md, "What is heard". Whoever looks through the camera of a mate hears what is there, as the small microphone
// of that camera has it, and not what is around his own body.
#ifndef GAME_KITS_CAMERASOUND_H
#define GAME_KITS_CAMERASOUND_H

namespace dice {
namespace hfe {
struct Mat4;
class  ISoundEngine;
namespace world { class IObject; }

namespace camerasound {

const Mat4*     ear();                      // where he hears from; 0: with his own ears
world::IObject* aboard();                   // the vehicle that the camera is on, whose own hull is in the way of nothing; 0: none
float           dull();                     // how much of a sound such a microphone loses as if something stood before it, 0 to 1
void            level(ISoundEngine& engine);        // by BfSound, for every frame, before what is heard is placed

// He is dead and chooses where he comes in: the battle goes on where his camera is left, and is only heard from afar then. Told with every picture.
void waits(bool on);
int  waitVolume();                              // openbf2.audio.waitVolume, 0 to 100: how much of it is left
void setWaitVolume(int percent);
// openbf2.audio.cameraVolume, 0 to 100: beside the picture there is a slider for it.
int  volume();
void setVolume(int percent);

} // namespace camerasound
} // namespace hfe
} // namespace dice

#endif // GAME_KITS_CAMERASOUND_H
