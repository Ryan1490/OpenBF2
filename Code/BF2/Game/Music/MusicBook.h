// [CHOSEN, not recovered] docs/music.md. Which music a mod wants where: Menu/Music.con. Plain text and numbers, without the engine: Code/Tests/music_book.cpp.
#ifndef GAME_MUSIC_MUSICBOOK_H
#define GAME_MUSIC_MUSICBOOK_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace music {

enum Moment { InMenu, OnLeaving, OnLoading, OnSpawn, MomentCount };
const char* momentName(int moment);             // "menu", "leave", "load", "spawn"

struct Piece
{
    int                      moment = InMenu;
    std::string              army, level;       // of whom, and where; empty: of everybody, everywhere. In small letters
    std::vector<std::string> files;             // one of them is played; none: silence, also where the game has something of its own
    float                    volume = 1.0f;     // 0 to 1, of what the player has chosen
};

// Music.play <moment>[.<army>][@<level>] <file, or several with commas> [<volume>]
// Music.none <moment>[.<army>][@<level>]
// The last line for the same moment, army and level counts. `wrong` gets each line that makes no sense, with its number.
std::vector<Piece> readBook(const std::string& text, std::vector<std::string>* wrong = 0);

// The one that fits best: army and level, the level, the army, everybody. 0: the mod says nothing, and it is as in the game.
const Piece* pieceFor(const std::vector<Piece>& book, int moment, const std::string& army, const std::string& level);

// One of its files, another one than `last` if there are several. `lot`: any number, which decides.
std::string fileOf(const Piece& piece, unsigned int lot, const std::string& last);

} // namespace music
} // namespace hfe
} // namespace dice

#endif // GAME_MUSIC_MUSICBOOK_H
