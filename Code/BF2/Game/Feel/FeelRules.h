// [CHOSEN, not recovered] docs/stun.md, docs/suppression.md. What a mod writes about a bomb that stuns, a soldier who lies there or is hit, and rounds that pass close, and how all of that
// goes on in time. Numbers alone, without the engine: Code/Tests/feel_rules.cpp.
#ifndef GAME_FEEL_FEELRULES_H
#define GAME_FEEL_FEELRULES_H

#include "ShakeRules.h"

namespace dice {
namespace hfe {
namespace feel {

const std::size_t kLayers = 3;              // of sounds, one over the other

// The names of Sound templates behind a line "sound", one a line; "none": silence, in place of the sound of the engine.
struct Layers
{
    std::vector<std::string> names;
    bool silent = false;

    bool says(const Words& words, std::string& complaint);
    std::string script(const char* object) const;
};

bool isFile(const std::string& name);       // the name of a sound file, and not of a Sound template

// ObjectTemplate.explosionStun.*: a round or a vehicle that stuns who is close when it bursts.
struct Stun
{
    bool   active = true;
    float  whole = 0.0f, gone = 30.0f;      // metres
    float  time = 4.0f;                     // seconds, in the middle of it
    float  trail = 0.4f;                    // seconds that what moves leaves behind it
    float  blur = 60.0f;                    // per cent
    float  sway = 2.0f;                     // degrees
    bool   sprint = false;                  // whether he can run meanwhile
    Layers sounds;
    float  muffle = 80.0f;                  // per cent of the other sounds that is lost
    float  soundSpeed = 55.0f;              // per cent

    static const std::vector<std::string>& lines();
    bool        says(const std::string& line, const Words& words, std::string& complaint);
    std::string script() const;
};

// ObjectTemplate.downState.*: a soldier who lies there and waits for a medic.
struct Down
{
    bool   active = true;
    Layers sounds;
    float  muffle = 100.0f;                 // per cent: how much of the highs of the others is gone
    float  away[2] = { 15.0f, 100.0f };      // per cent: how weak they are when he falls, and when his time is over

    static const std::vector<std::string>& lines();
    bool        says(const std::string& line, const Words& words, std::string& complaint);
    std::string script() const;
};

// What is left of the others for who lies there. It comes over him within a second; it leaves him quickly when he is helped up. When he dies it stays for
// three seconds, until the page of the spawn has its own quiet, and goes away slowly behind that.
class Faint
{
public:
    void  step(const Down* down, float gone, bool alive, float seconds);     // down: he lies there; gone: 0 to 1, of his time
    float shut() const { return m_is * m_shut; }        // 0 to 1: of the highs
    float away() const { return m_is * m_away; }        // 0 to 1: of the loudness, 24 dB at the most
    bool  is() const { return m_is > 0.0f; }
    void  clear() { m_is = 0.0f; }

private:
    float m_is = 0.0f, m_shut = 0.0f, m_away = 0.0f, m_dead = 0.0f;      // m_dead: seconds since
};

// ObjectTemplate.hitReaction.*: a soldier who is hit.
struct Flinch
{
    bool  active = true;
    float view = 5.0f;                      // degrees at the most, for one hit
    float weapon = 11.0f;                   // per cent of the screen
    float comes = 0.08f, goes = 0.3f;       // seconds
    float fullDamage = 30.0f;               // per cent of his life: all of it from there on

    static const std::vector<std::string>& lines();
    bool        says(const std::string& line, const Words& words, std::string& complaint);
    std::string script() const;
};

// ObjectTemplate.suppression.*: a round. The first three are those of BF2CE (AndreasLauvhjell/OpenBF2CE, GPL-3.0): what is written for one goes for the other.
struct Presses
{
    bool  active = true;
    float nearMiss = 0.0f;                  // of the meter, for one that passes close
    float explosion = 0.0f;                 // in the middle of its blast; less and less up to its radius
    float explosionHold = 3.0f;             // seconds before that goes down again
    float nearMissRadius = 2.0f;            // metres; all of it up to the half
    float impact = 0.0f;                    // for one that strikes something close to him, also behind his cover
    float maxLevel = 100.0f;                // per cent of the meter that this round never goes beyond

    static const std::vector<std::string>& lines();
    bool        says(const std::string& line, const Words& words, std::string& complaint);
    std::string script() const;
};

// ObjectTemplate.suppressionMeter.*: a soldier or his kit. The same.
struct Meter
{
    bool   active = true;
    float  size = 100.0f, lockTime = 1.0f, reductionPerSecond = 20.0f;
    Layers sounds;

    static const std::vector<std::string>& lines();
    bool        says(const std::string& line, const Words& words, std::string& complaint);
    std::string script() const;
};

// ---- stunned

const float kLongestStun = 8.0f;            // seconds in a row, whatever still falls
const float kHardened    = 5.0f;            // seconds after that in which the next one counts half

float stunShare(float distance, const Stun& stun, bool covered);        // 0 to 1: how much of its time; covered: a wall stands in between

// What is left of him at a moment, each 0 to 1.
struct Senses
{
    float deaf = 0.0f;                      // the other sounds are gone altogether: the first moment
    float dull = 0.0f;                      // they are muffled and slow
    float rings = 0.0f;                     // how loud the ringing is
    float dazed = 0.0f;                     // trail, blur, sway
    float flash = 0.0f;
};

class Stunned
{
public:
    // share: stunShare. False: too little to notice.
    bool   add(const Stun& stun, float share);
    void   step(float seconds);
    void   clear();
    bool   is() const { return m_left > 0.0f; }
    float  left() const { return m_left; }
    bool   runs() const { return !is() || m_runs; }
    Senses senses() const;
    const Stun& by() const { return m_by; }     // the strongest one of them
    float  strength() const { return m_strength; }

private:
    Stun   m_by;
    float  m_at = 0.0f, m_whole = 0.0f, m_left = 0.0f, m_strength = 0.0f;
    float  m_row = 0.0f, m_hard = 0.0f;         // seconds he has been stunned without a break; that he is hardened for
    float  m_flash = 1000.0f, m_flashOf = 0.0f; // seconds since the last flash, and how bright
    bool   m_runs = true;
};

float keeps(float trail, float seconds);        // how much of the last picture stays in this one, whatever the frame rate

// ---- hit

struct Jolt { Angles view; float across = 0.0f, up = 0.0f, roll = 0.0f; };     // the weapon: per cent of the screen, degrees

class Flinches
{
public:
    // lost: per cent of his life. from: where it came from, to his right and ahead.
    void add(const Flinch& flinch, float lost, const float from[2]);
    void step(float seconds);
    void clear() { m_all.clear(); m_now = Jolt(); }
    bool still() const { return m_all.empty(); }
    const Jolt& now() const { return m_now; }

private:
    struct One { float share, view, weapon, comes, goes, from[2], turn, at; };
    std::vector<One> m_all;
    Jolt     m_now;
    unsigned m_seed = 19420606u;
};

// ---- pressed

float nearMissPart(float distance, float radius);       // 0 to 1
// The closest that a body gets to a step of a round. False: at another step, or never.
bool  passes(const float start[3], const float end[3], const float body[3], float& distance);

// A level that is held and then goes down evenly. The server fills it, and the player who has it goes on by himself.
struct Level
{
    double value = 0.0, held = 0.0;             // until then
    float  size = 100.0f, reductionPerSecond = 20.0f;

    double at(double time) const;
    // Never beyond `most` per cent of it by this gain; one that is there already stays.
    void   add(float amount, float most, double hold, double time);
};

// One pull of the trigger counts once for each of those it passes, and one with many pellets as four of them.
const float kPellets = 4.0f;
class Claims
{
public:
    // amount: what one of its rounds is worth to him; part: how much of that this one has not given him yet. pull: of the simulation, when it was fired.
    float claim(int shooter, int victim, int pull, float part, float amount, double time);
    void  clear() { m_all.clear(); }

private:
    struct One { int shooter, victim, pull; float largest, given; double time; };
    std::vector<One> m_all;
};

float botWeight(const Presses& presses);        // in place of brain::weightOf: 1 is a rifle, and what a mod writes for one is 2

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_FEELRULES_H
