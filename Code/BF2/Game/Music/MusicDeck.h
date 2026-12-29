// [CHOSEN, not recovered] docs/music.md, "While he waits". The music of a map behind the pages: which piece is heard, from where in it, and how loud. It comes and goes in its
// own time, one goes into the next, and the next time it goes on where it was. It has two hands, for two are heard while they cross. No engine: Code/Tests/music_deck.cpp.
#ifndef GAME_MUSIC_MUSICDECK_H
#define GAME_MUSIC_MUSICDECK_H

#include <cstddef>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace ambience {

struct Music
{
    std::vector<std::string> files;         // one after the other, and then the first again
    float volume = 1.0f;                    // 0 to 1, of what the player has chosen
    float comes = 3.0f, goes = 2.0f;        // seconds in which it comes as he begins to wait, and goes as he comes in
    float crosses = 4.0f;                   // in which one goes into the next; 0: the next begins at its end
    float delay = 0.0f;                     // he has waited so long before it comes
    bool  resumes = true;                   // the next time it goes on where it was; else from the top, of the next one if there are several
    bool  byChance = false;                 // the next one is any other
    bool  there() const { return !files.empty(); }
};

class Deck
{
public:
    struct Hand
    {
        int    piece = -1;                  // of Music::files; -1: nothing
        double at = 0.0;                    // seconds into it
        float  loud = 0.0f;                 // 0 to 1
        bool   starts = false, stops = false;       // now: play it once from `at`; let it go
    };

    void begin(const Music& music);         // of another map, or of none
    // Once for each picture. `on`: he waits. `lengths`: of the pieces, in seconds, 0 where nobody knows. `over`: nothing is played any more of what that hand has.
    // `lot`: 0 to 1, by chance.
    void frame(double step, bool on, const std::vector<double>& lengths, const bool (&over)[2], double lot);
    const Hand& hand(int which) const { return m_hands[which]; }

private:
    int  after(int piece, double lot) const;
    void start(int which, int piece, double at);
    void stop(int which);
    void rest(int piece, double at);        // all of it goes, and that is where it goes on

    Music  m_music;
    Hand   m_hands[2];
    int    m_now = 0;                       // the hand of the piece that stays; while they cross the other one goes
    double m_level = 0.0, m_waited = 0.0;
    double m_crosses = 0.0, m_crossed = 0.0;        // seconds, of those that it takes; 0: they do not
    int    m_last = -1;                     // where it was
    double m_lastAt = 0.0;
    int    m_failed = 0;                    // so many in a row that were over at once
};

} // namespace ambience
} // namespace hfe
} // namespace dice

#endif // GAME_MUSIC_MUSICDECK_H
