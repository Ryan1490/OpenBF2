// [CHOSEN, not recovered] docs/music.md, "While he waits": the music of a map behind the pages, second by second.
#include "../BF2/Game/Music/MusicDeck.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace dice::hfe::ambience;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

bool about(double a, double b, double by = 0.02) { return std::fabs(a - b) <= by; }

// An engine that plays what it is told to, in real time, and stops at the end of a file.
struct Player
{
    Deck                deck;
    std::vector<double> lengths, known;     // how long the files are, and what the deck is told of it
    double              at[2] = { -1.0, -1.0 };     // below 0: nothing
    int                 piece[2] = { -1, -1 }, started = 0, stopped = 0;
    double              from = -1.0, time = 0.0, lot = 0.0;
    bool                works = true;

    Player(const Music& music, const std::vector<double>& all) : lengths(all), known(all) { deck.begin(music); }
    void frame(bool on, double step = 0.01)
    {
        time += step;
        bool over[2];
        for (int i = 0; i < 2; ++i)
        {
            if (at[i] >= 0.0 && (at[i] += step) >= lengths[piece[i]])
                at[i] = -1.0;
            over[i] = deck.hand(i).piece >= 0 && at[i] < 0.0;
        }
        deck.frame(step, on, known, over, lot);
        for (int i = 0; i < 2; ++i)
        {
            const Deck::Hand& hand = deck.hand(i);
            if (hand.stops)
                at[i] = -1.0, ++stopped;
            if (hand.starts)
                at[i] = works ? hand.at : -1.0, piece[i] = hand.piece, from = hand.at, ++started;
        }
    }
    void wait(double seconds, bool on = true) { for (double end = time + seconds - 0.005; time < end;) frame(on); }
    double loud() const { return std::max(deck.hand(0).loud, deck.hand(1).loud); }
    int  heard() const { return (at[0] >= 0.0 ? 1 : 0) + (at[1] >= 0.0 ? 1 : 0); }
    int  now() const { return deck.hand(0).loud >= deck.hand(1).loud ? piece[0] : piece[1]; }
};

Music one(float comes, float goes, float crosses)
{
    Music music;
    music.files = { "a.ogg" };
    music.comes = comes, music.goes = goes, music.crosses = crosses;
    return music;
}

void comesAndGoes()
{
    Player he(one(2.0f, 1.0f, 0.0f), { 100.0 });
    he.wait(1.0, false);
    check(he.started == 0 && he.loud() == 0.0, "nothing before he waits");
    he.frame(true);
    check(he.started == 1 && he.from == 0.0 && he.loud() < 0.01, "it begins from the top, and unheard");
    he.wait(1.0);
    check(about(he.loud(), 0.5, 0.03), "half way it is half as loud");
    he.wait(1.1);
    check(about(he.loud(), 1.0), "and all of it after its seconds");
    he.wait(0.5, false);
    check(about(he.loud(), 0.5, 0.03) && he.stopped == 0, "it goes in its own time");
    he.wait(0.6, false);
    check(he.loud() == 0.0 && he.stopped == 1 && he.heard() == 0, "and is stopped then");
    Music quiet = one(0.0f, 0.0f, 0.0f);
    quiet.volume = 0.4f;
    Player at(quiet, { 100.0 });
    at.frame(true);
    check(about(at.loud(), 0.4), "without seconds it is there at once, as loud as the line says");
    at.frame(false);
    check(at.loud() == 0.0 && at.stopped == 1, "and gone at once");
}

void delays()
{
    Music music = one(0.0f, 0.0f, 0.0f);
    music.delay = 1.5f;
    Player he(music, { 100.0 });
    he.wait(1.4);
    check(he.started == 0, "he waits so long before it comes");
    he.wait(0.2);
    check(he.started == 1, "then it does");
    he.wait(0.1, false);
    he.wait(1.4);
    check(he.started == 1, "and each time anew: who is back at once has none");
}

void resumes()
{
    Player he(one(1.0f, 1.0f, 0.0f), { 100.0 });
    he.wait(10.0);
    he.wait(2.0, false);
    he.wait(60.0, false);
    he.frame(true);
    check(he.started == 2 && about(he.from, 11.0, 0.05), "the next time it goes on where it had gone");
    Music anew = one(1.0f, 1.0f, 0.0f);
    anew.resumes = false;
    Player again(anew, { 100.0 });
    again.wait(10.0), again.wait(2.0, false), again.frame(true);
    check(again.started == 2 && again.from == 0.0, "or from the top, if the map wants it so");
    anew.files = { "a.ogg", "b.ogg" };
    Player other(anew, { 100.0, 100.0 });
    other.wait(10.0), other.wait(2.0, false), other.frame(true);
    check(other.piece[0] == 1 || other.piece[1] == 1, "of several the next one then");
    Player back(one(2.0f, 2.0f, 0.0f), { 100.0 });
    back.wait(4.0), back.wait(1.0, false);
    const double left = back.loud();
    back.frame(true);
    check(back.started == 1 && about(back.loud(), left, 0.03), "who is back before it has gone hears it come again from there");
}

void crosses()
{
    Music music = one(0.0f, 1.0f, 4.0f);
    music.files = { "a.ogg", "b.ogg" };
    Player he(music, { 20.0, 30.0 });
    he.wait(15.9);
    check(he.heard() == 1 && he.now() == 0, "the first one alone until so long before its end");
    he.wait(0.3);
    check(he.heard() == 2 && he.started == 2, "then the second one comes in under it");
    double least = 10.0, most = 0.0;
    for (int i = 0; i < 360; ++i)
    {
        he.frame(true);
        const double a = he.deck.hand(0).loud, b = he.deck.hand(1).loud, power = a * a + b * b;
        least = std::min(least, power), most = std::max(most, power);
    }
    check(least > 0.97 && most < 1.03, "together they are as loud as one");
    he.wait(0.5);
    check(he.heard() == 1 && he.now() == 1 && about(he.loud(), 1.0), "and it is alone");
    he.wait(26.0);
    check(he.now() == 0 && he.heard() == 1, "after the last one the first again");
    Player alone(one(0.0f, 1.0f, 3.0f), { 12.0 });
    alone.wait(10.0);
    check(alone.heard() == 2, "one that is alone goes into itself");
    alone.wait(40.0);
    check(alone.loud() > 0.6, "and never leaves a hole");
    Player brief(one(0.0f, 1.0f, 10.0f), { 6.0 });
    double hole = 1.0;
    brief.wait(0.1);
    for (int i = 0; i < 3000; ++i)
        brief.frame(true), hole = std::min(hole, brief.loud());
    check(hole > 0.6 && brief.started < 10, "a short one crosses in a third of itself");
}

void ends()
{
    Music music = one(0.0f, 1.0f, 0.0f);
    music.files = { "a.ogg", "b.ogg", "c.ogg" };
    Player he(music, { 5.0, 5.0, 5.0 });
    he.wait(5.2);
    check(he.now() == 1 && he.heard() == 1, "without seconds for it the next one begins at the end of the first");
    he.wait(10.2);
    check(he.now() == 0, "and so on");
    music.crosses = 4.0f;
    Player blind(music, { 5.0, 5.0, 5.0 });
    blind.known = { 0.0, 0.0, 0.0 };
    blind.wait(5.5);
    check(blind.now() == 1 && blind.heard() == 1, "where nobody knows how long it is, its end tells");
    Player out(one(0.0f, 2.0f, 0.0f), { 5.0 });
    out.wait(4.5), out.wait(1.0, false);
    check(out.heard() == 0 && out.started == 1, "one that ends while it goes does not begin again");
    out.wait(3.0, false), out.frame(true);
    check(out.started == 2 && out.from == 0.0, "and is there from the top the next time");
}

void chance()
{
    Music music = one(0.0f, 0.0f, 0.0f);
    music.files = { "a.ogg", "b.ogg", "c.ogg" };
    music.byChance = true;
    Player he(music, { 2.0, 2.0, 2.0 });
    int before = -1;
    bool twice = false, all[3] = {};
    for (int i = 0; i < 60; ++i)
    {
        he.lot = std::fmod(i * 0.37, 1.0);
        he.wait(2.0);
        twice = twice || he.now() == before;
        before = he.now();
        all[before] = true;
    }
    check(!twice && all[0] && all[1] && all[2], "by chance: all of them, and none twice in a row");
}

void broken()
{
    Player he(one(0.0f, 0.0f, 2.0f), { 60.0 });
    he.works = false;
    he.wait(30.0);
    check(he.started <= 3, "what cannot be played is not tried for ever");
    Player blind(one(0.0f, 0.0f, 2.0f), { 60.0 });
    blind.works = false;
    blind.known = { 0.0 };
    blind.wait(30.0);
    check(blind.started <= 3, "nor what was refused, of which nobody knows how long it is");
    Player tick(one(0.0f, 0.0f, 0.0f), { 0.5 });
    tick.wait(10.0);
    check(tick.started > 15, "a file of half a second is one all the same");
    Deck empty;
    const bool over[2] = {};
    empty.frame(0.1, true, {}, over, 0.5);
    check(empty.hand(0).piece < 0 && !empty.hand(0).starts, "a map without any has none");
    Player next(one(1.0f, 1.0f, 0.0f), { 60.0 });
    next.wait(5.0);
    next.deck.begin(one(1.0f, 1.0f, 0.0f));
    check(next.deck.hand(0).piece < 0 && next.deck.hand(1).piece < 0, "another map begins without what the last one had");
}

} // anonymous namespace

int main()
{
    comesAndGoes();
    delays();
    resumes();
    crosses();
    ends();
    chance();
    broken();
    std::printf(s_failed ? "%d failed\n" : "music_deck: all of them hold\n", s_failed);
    return s_failed ? 1 : 0;
}
