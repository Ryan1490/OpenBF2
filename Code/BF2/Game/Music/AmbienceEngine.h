// [CHOSEN, not recovered] docs/music.md, "While he waits". Plays what a mod or a level wants to be heard behind the pages while the player of this computer is dead and chooses where
// he comes in (AmbienceBook.h). The lines are read by a dedicated server as well, which plays nothing.
#ifndef GAME_MUSIC_AMBIENCEENGINE_H
#define GAME_MUSIC_AMBIENCEENGINE_H

#include "AmbienceBook.h"

namespace dice {
namespace hfe {
namespace ambience {

void levelBegins();                         // before the scripts of the mod for a level: OpenBF2/GameLogic.con
void levelSpeaks();                         // before those of the level itself: its Init.con
void levelScriptsRan();                     // from then on nobody has a say in it any more

#if !DEDICATED
bool  hasMusic();                           // this level has music of its own for it: that of Menu/Music.con is silent then
float battle();                             // 0 to 1: so much of what he has chosen to be left of the battle then is left beside all this
void  frame(bool waits);                    // once for each picture: he is dead, and one of the pages is there
int   volume();                             // openbf2.audio.deployVolume, 0 to 100
void  setVolume(int percent);
#endif

} // namespace ambience
} // namespace hfe
} // namespace dice

#endif // GAME_MUSIC_AMBIENCEENGINE_H
