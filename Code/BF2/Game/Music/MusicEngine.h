// [CHOSEN, not recovered] docs/music.md. Plays what a mod wants (MusicBook.h) with the one music of the game: at its menu, while a level is loaded, on the way
// back to the menu, and while somebody waits to come in. All of it is with the player of this computer; nothing goes over the network.
#ifndef GAME_MUSIC_MUSICENGINE_H
#define GAME_MUSIC_MUSICENGINE_H

#include "MusicBook.h"

namespace dice {
namespace hfe {
namespace music {

// MusicPlayer asks before it plays what Mod.desc or the level has. true: the mod has said something in its Menu/Music.con, and that is done.
bool plays(Moment moment, const std::string& level);

// With each picture of a client: whether the game is being left, and whether somebody waits on our page of the spawn, of which army and where.
void frame(bool leaves, bool waits, const std::string& army, const std::string& level);

float ofPages();                                // 0 to 1: how loud he wants the music of our pages, times that of the line; 0: never
void stopped(float seconds);                    // MusicPlayer lets what is played fade out: afterwards the volume is the player's again
std::string state();                            // for the console: what is played, and why

} // namespace music
} // namespace hfe
} // namespace dice

#endif // GAME_MUSIC_MUSICENGINE_H
