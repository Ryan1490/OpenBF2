// [CHOSEN, not recovered] docs/death-camera.md: what a mod writes of the view of who falls and dies, and how that view goes on (Game/Feel/DeathRules).
#include "../BF2/Game/Feel/DeathRules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

using namespace dice::hfe::feel;
namespace mapviews = dice::hfe::mapviews;

static int s_checks = 0, s_failed = 0;
static void check(bool right, const char* what)
{
    ++s_checks;
    if (!right)
    {
        ++s_failed;
        std::printf("death rules: %s\n", what);
    }
}
static bool near(float a, float b, float within = 0.01f) { return std::fabs(a - b) < within; }
static float apart(const Point& a, const Point& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

static bool say(Fall& values, const char* text, std::string* why = 0)
{
    std::istringstream in(text);
    std::string        line, complaint;
    Words              words;
    in >> line;
    for (std::string one; in >> one;)
        words.push_back(one);
    const bool good = values.says(line, words, complaint);
    if (why)
        *why = complaint;
    return good && complaint.empty();
}

// Flat ground at 0, a wall in the plane x = `wall` and a ceiling at y = `roof`.
struct World { float wall = 1000.0f, roof = 1000.0f; };
static Eye eyeOf(World world)
{
    return [world](const Point& from, const Point& way, float reach) {
        mapviews::Met met = { mapviews::Sky, reach };
        const auto plane = [&](float place, float at, float speed, mapviews::What what) {
            const float far = std::fabs(speed) > 1.0e-6f ? (place - at) / speed : -1.0f;
            if (far >= 0.0f && far < met.distance)
                met = mapviews::Met{ what, far };
        };
        plane(0.0f, from.y, way.y, mapviews::Ground);
        plane(world.wall, from.x, way.x, mapviews::Object);
        plane(world.roof, from.y, way.y, mapviews::Object);
        return met;
    };
}

static Stand stand(float x, float y, float z, float yaw, float pitch, float roll = 0.0f)
{
    Stand now;
    now.at = Point{ x, y, z };
    Held held;
    held.yaw = yaw; held.pitch = pitch; held.roll = roll;
    now.turn = turnOf(held);
    return now;
}

// A body that falls onto its back in 0.6 seconds and lies still then; his face goes up to `up` degrees.
static Stand headAt(float t, float x, float up = 85.0f)
{
    const float part = (std::min)(1.0f, t / 0.6f), fallen = part * part;
    return stand(x, 1.7f - 1.55f * fallen, -0.8f * fallen, 0.0f, up * fallen, 25.0f * fallen);
}

struct Played { std::vector<Stand> views; std::vector<Veil> veils; float most = 0.0f; };

static Moment falls(float t, float x, float left)
{
    Moment now;
    now.alive = now.down = now.known = true;
    now.eyes = stand(x, 1.7f, 0.0f, 0.0f, 0.0f);
    now.head = headAt(t, x);
    now.body = Point{ x, 0.2f, -0.4f };
    now.cause = Cause::Shot;
    now.strength = 1.0f;
    now.left = left - t;
    now.looks = true;
    return now;
}

// Lives for a moment, then lies there for `seconds`.
static Played plays(LastView& view, const Fall& fall, Manner manner, const World& world, float step, float seconds, float x = 0.0f, float mouse = 0.0f)
{
    Played played;
    const Eye eye = eyeOf(world);
    Stand seen;
    Moment lives;
    lives.alive = true;
    lives.eyes = stand(x, 1.7f, 0.0f, 0.0f, 0.0f);
    check(!view.step(lives, fall, manner, eye, step, seen), "who lives sees what the game shows");
    Stand last = lives.eyes;
    for (float t = 0.0f; t < seconds; t += step)
    {
        Moment now = falls(t, x, 12.0f);
        now.mouse[0] = mouse * step;
        check(view.step(now, fall, manner, eye, step, seen), "who lies there sees our view");
        const Held a = heldOf(last.turn), b = heldOf(seen.turn);
        played.most = (std::max)(played.most, (std::fabs(std::remainder(b.yaw - a.yaw, 360.0f)) + std::fabs(b.pitch - a.pitch) + std::fabs(b.roll - a.roll)) / step);
        played.views.push_back(seen);
        played.veils.push_back(view.veil());
        last = seen;
    }
    return played;
}

static void theLines()
{
    Fall fall;
    std::string why;
    check(say(fall, "kick 20") && near(fall.kick, 20.0f), "kick is read");
    check(say(fall, "fall 0.3") && say(fall, "blast 1") && say(fall, "look 0") && say(fall, "fade 100") && say(fall, "head 0") && say(fall, "revive 1") && say(fall, "rise 3") && say(fall, "distance 12") && say(fall, "active 0"),
          "all the lines are read");
    check(!fall.active && near(fall.fall, 0.3f) && near(fall.blast, 1.0f) && near(fall.distance, 12.0f), "and kept");
    check(!say(fall, "fall 2", &why) && !why.empty() && near(fall.fall, 0.3f), "a number that is too large changes nothing and is told");
    check(!say(fall, "kick much") && !say(fall, "kick") && !say(fall, "nothing 1"), "no number, none at all, no such line");
    Fall again;
    std::istringstream lines(fall.script());
    int read = 0;
    for (std::string line; std::getline(lines, line);)
    {
        const std::string start = "ObjectTemplate.deathCamera.";
        check(line.compare(0, start.size(), start) == 0, "a line of the script has its name");
        read += say(again, line.substr(start.size()).c_str());
    }
    check(read == static_cast<int>(Fall::lines().size()) && again.script() == fall.script(), "what is written is read back the same");
}

static void theTurns()
{
    for (float yaw = -170.0f; yaw < 180.0f; yaw += 35.0f)
        for (float pitch = -85.0f; pitch < 90.0f; pitch += 17.0f)
            for (float roll = -150.0f; roll < 180.0f; roll += 50.0f)
            {
                const Held held = heldOf(stand(0, 0, 0, yaw, pitch, roll).turn);
                if (!near(std::remainder(held.yaw - yaw, 360.0f), 0.0f, 0.1f) || !near(held.pitch, pitch, 0.1f) || !near(std::remainder(held.roll - roll, 360.0f), 0.0f, 0.1f))
                    return check(false, "a turn is taken apart and put together again");
            }
    check(true, "turns");
    float m[16];
    matrixOf(stand(1, 2, 3, 90.0f, 0.0f), m);
    check(near(m[8], 1.0f) && near(m[10], 0.0f) && near(m[5], 1.0f) && near(m[2], -1.0f) && near(m[12], 1.0f) && near(m[14], 3.0f), "the rows are right, up, ahead and the place");
    const Stand back = standOf(m);
    check(near(heldOf(back.turn).yaw, 90.0f) && near(back.at.y, 2.0f), "and are read back");
}

static void whoFalls()
{
    const Fall fall;
    LastView   view;
    const Played played = plays(view, fall, Manner::Whole, World(), 1.0f / 60.0f, 4.0f);
    const Held first = heldOf(played.views[3].turn), last = heldOf(played.views.back().turn);
    check(first.pitch > 3.0f, "a hit from ahead throws his head back");
    check(played.views.back().at.y > 0.14f && played.views.back().at.y < 0.35f, "he lies on the ground and not in it");
    check(last.pitch > 0.0f && last.pitch < 45.0f, "and sees more than the sky");
    float lean = 0.0f;
    for (const Stand& one : played.views)
        lean = (std::max)(lean, std::fabs(heldOf(one.turn).roll));
    check(lean <= 75.0f, "his view never turns over");
    check(played.most < 700.0f, "nor does it jump");

    LastView   slow;
    const Played other = plays(slow, fall, Manner::Whole, World(), 1.0f / 144.0f, 4.0f);
    check(apart(other.views.back().at, played.views.back().at) < 0.03f && near(heldOf(other.views.back().turn).pitch, last.pitch, 1.5f), "the same at 60 as at 144 pictures a second");

    LastView   still;
    const Played none = plays(still, fall, Manner::Still, World(), 1.0f / 60.0f, 4.0f);
    float turned = 0.0f;
    for (const Stand& one : none.views)
        turned = (std::max)(turned, std::fabs(heldOf(one.turn).roll) + std::fabs(heldOf(one.turn).yaw));
    check(turned < 0.5f, "who wants no movement has none");

    LastView face;                          // onto his face: he does not look into the ground
    Stand    seen;
    Moment   lives;
    lives.alive = true;
    lives.eyes = stand(0, 1.7f, 0, 0, 0);
    face.step(lives, fall, Manner::Whole, eyeOf(World()), 0.02f, seen);
    for (float t = 0.0f; t < 4.0f; t += 0.02f)
    {
        Moment now = falls(t, 0.0f, 12.0f);
        now.head = headAt(t, 0.0f, -88.0f);
        face.step(now, fall, Manner::Whole, eyeOf(World()), 0.02f, seen);
    }
    check(heldOf(seen.turn).pitch > 0.0f, "nor does one who has fallen onto his face look into the ground");
}

static void whoLooks()
{
    const Fall fall;
    LastView   view, other;
    const Played right = plays(view, fall, Manner::Whole, World(), 1.0f / 60.0f, 6.0f, 0.0f, 60.0f), none = plays(other, fall, Manner::Whole, World(), 1.0f / 60.0f, 6.0f);
    const float turned = std::remainder(heldOf(right.views.back().turn).yaw - heldOf(none.views.back().turn).yaw, 360.0f);
    check(near(turned, fall.look, 1.5f), "he looks as far to the side as the mod says and no further");
    Fall fixed;
    fixed.look = 0.0f;
    LastView   stiff;
    const Played held = plays(stiff, fixed, Manner::Whole, World(), 1.0f / 60.0f, 6.0f, 0.0f, 60.0f);
    check(near(std::remainder(heldOf(held.views.back().turn).yaw - heldOf(none.views.back().turn).yaw, 360.0f), 0.0f, 0.5f), "look 0: not at all");
}

// The game reads the mouse thirty times a second, and he is shown more pictures than that: each of them turns by as much as the one before.
static void theMouseIsSmooth()
{
    for (const float step : { 1.0f / 60.0f, 1.0f / 90.0f, 1.0f / 144.0f, 1.0f / 240.0f })
    {
        const Fall fall;
        LastView   view;
        const Eye  eye = eyeOf(World());
        Stand      seen;
        Moment     now;
        now.alive = true;
        now.eyes = stand(0.0f, 1.7f, 0.0f, 0.0f, 0.0f);
        view.step(now, fall, Manner::Whole, eye, step, seen);
        float least = 1000.0f, most = 0.0f, last = 0.0f, due = 0.0f, whole = 0.0f, before = 0.0f;
        for (float t = 0.0f; t < 5.0f; t += step)
        {
            now = falls(t, 0.0f, 12.0f);
            now.looks = t >= due;
            if (now.looks)
            {
                due += 1.0f / 30.0f;
                now.mouse[0] = t > 3.0f && t < 4.0f ? 60.0f / 30.0f : 0.0f;     // 60 degrees a second, for one second
                whole += now.mouse[0];
            }
            view.step(now, fall, Manner::Whole, eye, step, seen);
            const float yaw = heldOf(seen.turn).yaw, turned = std::remainder(yaw - last, 360.0f) / step;
            if (t > 3.2f && t < 3.9f)
            {
                least = (std::min)(least, turned);
                most = (std::max)(most, turned);
            }
            last = yaw;
            if (t < 3.0f)
                before = yaw;
        }
        check(least > 45.0f && most < 75.0f, "the view goes with the mouse evenly, however many pictures there are");
        check(near(std::remainder(last - before, 360.0f), whole, 1.5f), "and as far as the mouse went");
    }
}

static void theLight()
{
    const Fall fall;
    LastView   view;
    const Played played = plays(view, fall, Manner::Whole, World(), 1.0f / 60.0f, 11.9f);
    check(played.veils[60].dark < 0.05f && near(played.veils.back().dark, 0.7f, 0.03f), "it gets dark with the time that he has left");
    bool less = false;
    for (std::size_t i = 1; i < played.veils.size(); ++i)
        less = less || played.veils[i].dark < played.veils[i - 1].dark - 0.0001f;
    check(!less, "and never lighter meanwhile");
    check(played.veils.front().black == 0.0f, "a shot into the body leaves him his eyes");

    LastView head;
    Stand    seen;
    Moment   lives;
    lives.alive = true;
    head.step(lives, fall, Manner::Whole, eyeOf(World()), 0.02f, seen);
    float black = 0.0f;
    for (float t = 0.0f; t < 2.0f; t += 0.02f)
    {
        Moment now = falls(t, 0.0f, 12.0f);
        now.cause = Cause::Head;
        head.step(now, fall, Manner::Whole, eyeOf(World()), 0.02f, seen);
        check(t > 0.38f || head.veil().black == 1.0f, "a shot into the head: black at once");
        black += head.veil().black * 0.02f;
    }
    check(black > 0.4f && black < 1.2f && head.veil().black == 0.0f, "and not for ever");
}

// He dies after lying there for a second, and is followed for `seconds`.
static Played leaves(LastView& view, const World& world, float x, float step, float seconds, Manner manner = Manner::Whole, float distance = 0.0f)
{
    Fall fall;
    fall.distance = distance;
    plays(view, fall, manner, world, step, 1.5f, x);
    Played played;
    Stand  seen;
    for (float t = 0.0f; t < seconds; t += step)
    {
        Moment now;
        now.body = Point{ x, 0.2f, -0.4f };
        now.eyes = stand(x, 30.0f, 0.0f, 0.0f, 0.0f);
        check(view.step(now, fall, manner, eyeOf(world), step, seen), "who has died sees our view");
        played.views.push_back(seen);
        played.veils.push_back(view.veil());
    }
    return played;
}

static void whoDies()
{
    LastView view;
    const Played played = leaves(view, World(), 0.0f, 1.0f / 60.0f, 3.0f);
    const Stand& last = played.views.back();
    check(near(last.at.y, 7.0f, 1.2f) && heldOf(last.turn).pitch < -55.0f, "his view ends above him");
    check(!view.leaves() && view.has(), "and stays there");
    float black = 0.0f, step = 0.0f;
    for (std::size_t i = 0; i < played.views.size(); ++i)
    {
        black = (std::max)(black, played.veils[i].black);
        if (i && played.veils[i - 1].black < 0.9f)
            step = (std::max)(step, apart(played.views[i].at, played.views[i - 1].at));
    }
    check(black == 1.0f && played.veils.back().black == 0.0f && played.veils.back().dark == 0.0f, "one short black in between, and light then");
    check(step < 0.35f, "no jump that can be seen");

    LastView other;
    const Played wall = leaves(other, World{ 1.0f, 1000.0f }, 0.8f, 1.0f / 60.0f, 3.0f);
    float beyond = -1000.0f;
    for (const Stand& one : wall.views)
        beyond = (std::max)(beyond, one.at.x);
    check(beyond < 1.0f, "never through a wall");

    LastView low;
    const Played room = leaves(low, World{ 1000.0f, 2.4f }, 0.0f, 1.0f / 60.0f, 3.0f);
    float high = 0.0f;
    for (const Stand& one : room.views)
        high = (std::max)(high, one.at.y);
    check(high < 2.4f, "never through a ceiling");
    check(apart(room.views.back().at, Point{ 0.0f, 0.2f, -0.4f }) > 2.0f, "but back from him, there");

    LastView far;
    check(leaves(far, World(), 0.0f, 1.0f / 60.0f, 3.0f, Manner::Whole, 15.0f).views.back().at.y > 11.0f, "as far as the mod says");

    LastView still;
    const Played none = leaves(still, World(), 0.0f, 1.0f / 60.0f, 3.0f, Manner::Still);
    check(apart(none.views[30].at, none.views.back().at) < 0.01f, "who wants no movement is there at once");
}

static void whoSkips()
{
    const Fall fall;
    LastView   view;
    plays(view, fall, Manner::Whole, World(), 0.02f, 1.0f);
    Stand  seen;
    Moment dead;
    dead.body = Point{ 0.0f, 0.2f, 0.0f };
    view.step(dead, fall, Manner::Whole, eyeOf(World()), 0.02f, seen);
    check(view.leaves(), "the page waits while he leaves his body");
    dead.skips = true;
    view.step(dead, fall, Manner::Whole, eyeOf(World()), 0.02f, seen);
    check(!view.leaves(), "and not when he has seen enough");
    dead.flies = true;
    check(!view.step(dead, fall, Manner::Whole, eyeOf(World()), 0.02f, seen) && !view.has() && view.veil().black == 0.0f, "the camera of the dead is his, without black");
    dead.flies = false;
    check(!view.step(dead, fall, Manner::Whole, eyeOf(World()), 0.02f, seen), "and we do not take it back");
}

static void whoGetsUp()
{
    const Fall fall;
    LastView   view;
    const Played lay = plays(view, fall, Manner::Whole, World(), 0.02f, 6.0f);
    Moment up;
    up.alive = true;
    up.eyes = stand(0.3f, 1.7f, -0.4f, 40.0f, 0.0f);
    Stand last = lay.views.back(), seen;
    float t = 0.0f, most = 0.0f;
    while (view.step(up, fall, Manner::Whole, eyeOf(World()), 0.02f, seen) && t < 5.0f)
    {
        most = (std::max)(most, apart(seen.at, last.at));
        last = seen;
        t += 0.02f;
    }
    check(near(t, 0.6f, 0.06f) && most < 0.15f && apart(last.at, up.eyes.at) < 0.1f, "he gets up in the time that the mod says, without a jump");
    check(view.veil().dark < 0.01f && !view.has(), "and it is light again");

    plays(view, fall, Manner::Whole, World(), 0.02f, 2.0f);
    view.step(up, fall, Manner::Whole, eyeOf(World()), 0.02f, seen);
    const Stand rising = seen;
    Moment again = falls(0.0f, 0.0f, 12.0f);
    again.eyes = up.eyes;
    check(view.step(again, fall, Manner::Whole, eyeOf(World()), 0.02f, seen) && apart(seen.at, rising.at) < 0.3f, "hit again on the way up: from where he was");
}

static void whoSits()
{
    const Fall fall;
    LastView   view;
    Moment     sits;
    sits.alive = true;
    sits.eyes = stand(0.0f, 2.0f, 0.0f, 0.0f, 0.0f);
    sits.body = Point{ 0.0f, 1.0f, 0.0f };
    sits.radius = 4.0f;
    Stand seen;
    view.step(sits, fall, Manner::Whole, eyeOf(World()), 0.02f, seen);
    Moment dead;
    dead.cause = Cause::Blast;
    dead.body = sits.body;
    std::vector<Stand> views;
    for (float t = 0.0f; t < 4.0f; t += 0.02f)
    {
        view.step(dead, fall, Manner::Whole, eyeOf(World()), 0.02f, seen);
        views.push_back(seen);
    }
    check(apart(views[5].at, sits.eyes.at) < 0.3f, "for a moment he is still in his seat");
    check(near(apart(views.back().at, sits.body), 16.0f, 1.5f), "then twice the size of the vehicle away from it");
    check(heldOf(views.back().turn).pitch < -15.0f && heldOf(views.back().turn).pitch > -50.0f, "and looks down at it");

    LastView late;                          // he came while he was dead
    check(!late.step(dead, fall, Manner::Whole, eyeOf(World()), 0.02f, seen), "who has never lived here has nothing to leave");
}

// An explosion turns him over once and more: the view goes with it, and never springs to the other side.
static void whoTurnsOver()
{
    struct Way { float x, y, z; };
    for (const Way& way : { Way{ -1.0f, 0.0f, 0.0f }, Way{ 1.0f, 0.0f, 0.0f }, Way{ 0.0f, 0.0f, 1.0f }, Way{ -0.8f, 0.36f, 0.48f }, Way{ 0.6f, 0.64f, -0.48f } })
        for (const Cause cause : { Cause::Blast, Cause::Shot })
            for (const float step : { 0.004f, 0.016f, 0.05f })
            {
                LastView  view;
                const Eye eye = eyeOf(World());
                Stand     seen, last;
                Moment    now;
                now.alive = true;
                now.eyes = last = stand(0.0f, 1.7f, 0.0f, 20.0f, 0.0f);
                view.step(now, Fall(), Manner::Whole, eye, step, seen);
                now.down = now.known = true;
                now.cause = cause;
                now.strength = 1.0f;
                float most = 0.0f, high = 0.0f, lean = 0.0f;
                for (float t = 0.0f; t < 4.0f; t += step)
                {
                    const float part = (std::min)(1.0f, t / 1.2f), half = 0.5f * 400.0f * part / 57.29578f;
                    now.head.turn.x = way.x * std::sin(half);
                    now.head.turn.y = way.y * std::sin(half);
                    now.head.turn.z = way.z * std::sin(half);
                    now.head.turn.w = std::cos(half);
                    now.head.at = Point{ 0.0f, (std::max)(0.15f, 1.7f + 6.0f * t - 7.4f * t * t), 0.0f };
                    now.left = 12.0f - t;
                    view.step(now, Fall(), Manner::Whole, eye, step, seen);
                    const Turn& a = last.turn;
                    const Turn& c = seen.turn;
                    const float same = (std::min)(1.0f, std::fabs(a.x * c.x + a.y * c.y + a.z * c.z + a.w * c.w));
                    if (t > step)
                        most = (std::max)(most, 2.0f * std::acos(same) * 57.29578f / step);
                    const Held held = heldOf(seen.turn);
                    high = (std::max)(high, std::fabs(held.pitch));
                    lean = (std::max)(lean, std::fabs(held.roll));
                    last = seen;
                }
                check(most < 750.0f, "no spring when he turns over");
                check(high < 86.0f && lean < 80.0f, "nor does the view turn over with him");
                const Held rest = heldOf(seen.turn);
                check(rest.pitch > 5.0f && rest.pitch < 40.0f && std::fabs(rest.roll) < 40.0f, "and he lies as any other afterwards");
            }
}

int main()
{
    whoTurnsOver();
    theLines();
    theTurns();
    whoFalls();
    whoLooks();
    theMouseIsSmooth();
    theLight();
    whoDies();
    whoSkips();
    whoGetsUp();
    whoSits();
    std::printf("death rules: %d checks, %d failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
