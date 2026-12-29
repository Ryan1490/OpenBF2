// [CHOSEN, not recovered] docs/music.md, "While he waits". What is heard behind the pages while somebody is dead and chooses where he comes in: sounds that go on all the time, and
// some that come from afar now and then. A mod says it for all of its levels in OpenBF2/GameLogic.con, a level for itself in its Init.con. No engine: Code/Tests/ambience_book.cpp.
#ifndef GAME_MUSIC_AMBIENCEBOOK_H
#define GAME_MUSIC_AMBIENCEBOOK_H

#include "MusicDeck.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace ambience {

const std::size_t kMostLoops = 4, kMostFar = 8, kMostPieces = 8;

struct Sound
{
    std::string files;                      // one, or several with commas: another one of them each time
    float       volume = 1.0f;              // 0 to 1
    float       least = 6.0f, most = 18.0f; // of one from afar: so many seconds until the next one
};

struct Ambience
{
    std::vector<Sound> loops, far_;
    float              comes = 1.5f, goes = 0.8f;       // seconds in which they come and go; the music has its own
    Music              music;
    float              battle = -1.0f;      // 0 to 1: how much is left of what is heard of the battle then without one; below 0: nobody has said it
    bool  there() const { return !loops.empty() || !far_.empty(); }
    // `sounds`, `pieces`: he wants to hear them. What nobody has said is nothing beside sounds, and all of it under music alone.
    float battleLeft(bool sounds, bool pieces) const;
};

class Book
{
public:
    void begins();                          // another level: nobody has said anything
    void levelSpeaks();                     // from now on its own scripts run: the first thing that they say takes the place of all that the mod has said
    // "loop" <files> [<volume>], "far" <files> [<volume> [<least> [<most>]]], "fade" <comes> <goes>, "battle" <percent>, "none",
    // "music" <files> [<volume>], "musicFade" <comes> <goes> [<crosses>], "musicDelay" <seconds>, "musicResume" 0|1, "musicOrder" list|random.
    // Returns what is wrong with it; empty: nothing. How it is played (fade, delay, resume, order) stays as the mod has it when a level says what is played.
    std::string say(const std::vector<std::string>& words);
    const Ambience& now() const { return m_now; }
    static const std::vector<std::string>& lines();         // the names of all that can be said

private:
    Ambience m_now;
    bool     m_ofLevel = false, m_said = false;             // its scripts run; and have said something
};

// When the next one from afar comes, seconds from now. `lot`: 0 to 1, by chance.
double pause(const Sound& sound, double lot);

} // namespace ambience
} // namespace hfe
} // namespace dice

#endif // GAME_MUSIC_AMBIENCEBOOK_H
