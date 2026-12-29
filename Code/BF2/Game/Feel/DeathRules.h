// [CHOSEN, not recovered] docs/death-camera.md. What a mod writes about the view of a soldier who falls, lies there, is helped up or dies, and how that view goes on in time: through his own
// eyes as long as somebody can still help him, and out of his body once nobody can. Numbers alone, without the engine: Code/Tests/death_rules.cpp.
#ifndef GAME_FEEL_DEATHRULES_H
#define GAME_FEEL_DEATHRULES_H

#include "FeelWords.h"
#include "../MapViews.h"

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace feel {

typedef mapviews::Point Point;
typedef mapviews::Eye   Eye;                // what a line meets; not the soldiers, and not what he died in

// ObjectTemplate.deathCamera.*: a soldier or a vehicle.
struct Fall
{
    bool  active = true;
    float kick = 12.0f;                     // degrees that the strongest hit throws his head
    float fall = 0.8f;                      // 0 to 1: how much of the turning of his head is seen while he falls
    float blast = 0.5f;                     // likewise when an explosion throws him
    float look = 80.0f;                     // degrees to each side that he can look while he lies there
    float fade = 70.0f;                     // per cent of the light that is gone when nobody can help him any more
    float head = 0.4f;                      // seconds of black after a shot into the head
    float revive = 0.6f;                    // seconds to get up
    float rise = 1.8f;                      // seconds of the way out of his body
    float distance = 0.0f;                  // where that ends: metres above him, or so many times the size of a vehicle; 0: kAbove, kAway

    static const std::vector<std::string>& lines();
    bool        says(const std::string& line, const Words& words, std::string& complaint);
    std::string script() const;
};

const float kAbove = 7.0f, kAway = 2.0f;    // Fall::distance where nothing is said

struct Turn { float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f; };                  // a quaternion
struct Stand { Point at = { 0.0f, 0.0f, 0.0f }; Turn turn; };                   // where an eye is, and how it is held

Stand standOf(const float m[16]);           // rows: right, up, ahead, place
void  matrixOf(const Stand& stand, float m[16]);

struct Held { float yaw = 0.0f, pitch = 0.0f, roll = 0.0f; };                   // degrees; roll: its right side is up. No jump where he looks straight up or down
Held heldOf(const Turn& turn);
Turn turnOf(const Held& held);

enum class Cause { Shot, Head, Blast, Water, Other };
enum class Manner { Whole, Soft, Still };   // what the player wants: all of it; neither the shock nor the leaning; nothing that moves by itself

// One picture of the game, as the engine has it.
struct Moment
{
    bool  alive = false, down = false;
    Stand eyes;                             // the camera of the game
    bool  known = false;                    // `head` is something
    Stand head;                             // of his body
    Point body = { 0.0f, 0.0f, 0.0f };      // the middle of it, or of the vehicle that he is in
    float radius = 0.0f;                    // of that vehicle; 0 on foot
    Cause cause = Cause::Other;
    float from[2] = { 0.0f, 1.0f };         // where it came from, to his right and ahead of him
    float strength = 0.5f;                  // 0 to 1
    float left = 0.0f;                      // seconds in which he can still be helped
    float mouse[2] = { 0.0f, 0.0f };        // degrees since the last picture, to the right and upwards
    bool  looks = false;                    // the game has read the mouse since then: it does so thirty times a second
    bool  skips = false;                    // he does not want to see the rest of it
    bool  flies = false;                    // the camera of the dead is his now
};

struct Veil { float dark = 0.0f, grey = 0.0f, black = 0.0f; };                  // 0 to 1: from the edge inwards; without colours; all of it

class LastView
{
public:
    // False: the picture is that of the game, and `view` is left alone.
    bool step(const Moment& now, const Fall& fall, Manner manner, const Eye& eye, float seconds, Stand& view);
    Veil veil() const { return m_veil; }
    bool leaves() const { return !m_skipped && (m_state == Holds || m_state == Leaves); }       // he is dead, on the way out of his body, and wants to see it
    bool has() const { return m_state != Lives && m_state != Gone; }            // the picture is ours
    void clear() { *this = LastView(); }

private:
    enum State { Lives, Lies, Rises, Holds, Leaves, Stays, Gone };

    void begins(const Moment& now);
    void turns(Turn by, float share);
    void lies(const Moment& now, const Fall& fall, Manner manner, const Eye& eye, float seconds);
    void dies(const Moment& now, const Fall& fall, Manner manner, const Eye& eye);
    void goes(const Moment& now, const Fall& fall, Manner manner, const Eye& eye, float seconds);
    Point way(float part) const;

    State m_state = Lives;
    Stand m_view;                           // the last one
    bool  m_lived = false;
    float m_radius = 0.0f;                  // of what he sat in while he lived
    Point m_body = { 0.0f, 0.0f, 0.0f };
    Cause m_cause = Cause::Other;
    float m_from[2] = { 0.0f, 1.0f }, m_strength = 0.0f;
    float m_at = 0.0f;                      // seconds in this state
    Veil  m_veil;
    // while he falls and lies there
    Turn  m_eyes, m_head;                   // of his view when that began, and of his body in the last picture
    Held  m_held;                           // without the shock, his breath and where he looks
    Held  m_goes;                           // how far his body has taken him with it; roll: further than half a turn as well
    float m_high = 0.0f, m_speed = 0.0f, m_fastest = 0.0f;
    float m_landed = -1.0f, m_thud = 0.0f;  // seconds since, -1: not yet; how hard
    float m_rests = 0.0f;                   // 0 to 1
    float m_looks[2] = { 0.0f, 0.0f }, m_aims[2] = { 0.0f, 0.0f };     // where he looks, and where the mouse has got to
    float m_since = 0.0f, m_gap = 1.0f / 30.0f, m_due = 0.0f;           // seconds since it was read, between two readings, until he is there
    float m_total = 0.0f;                   // seconds that he had when he fell
    Stand m_lay;                            // from where he gets up
    // on the way out
    Point m_start = { 0.0f, 0.0f, 0.0f }, m_over = { 0.0f, 0.0f, 0.0f }, m_end = { 0.0f, 0.0f, 0.0f };
    float m_black = 0.0f;                   // seconds of it before the way begins
    bool  m_blind = false, m_skipped = false;           // black at once; he does not wait for the end
};

} // namespace feel
} // namespace hfe
} // namespace dice

#endif // GAME_FEEL_DEATHRULES_H
