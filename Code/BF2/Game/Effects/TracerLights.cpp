// [CHOSEN, not recovered] See TracerLights.h.
#include "TracerLights.h"

#if !DEDICATED

#include "EffectEngine.h"
#include "EffectRounds.h"
#include "EffectStore.h"

#include "../../Core/WeakPtr.h"
#include "../../Math/Mat4.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../RendMisc/TracerViews.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../Objects/Projectiles/GenericProjectile.h"
#include "../Objects/Weapons/ShownMuzzle.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace dice {
namespace hfe {
namespace effects {
namespace tracerlights {

namespace {

const std::size_t kMost = 256;                          // at a time
const int         kGlances = 32;                        // of them, those that have glanced off: each asks for the level in every picture
const float       kLongest = 60.0f;                     // metres of one line
const int         kSteps = 6;                           // of the game that one may be behind it
const float       kPop = 0.05f;                         // seconds that one glows where it struck
const float       kOwn = 0.06f;                         // seconds of its way that one's own is long at first: he looks along it, and sees nothing else of it

struct Flight
{
    enum State { Flies, Arrives, Ends, Fades, Glances };
    State                   is = Flies;
    const void*             its = 0;                    // the tracer, while the game has it
    WeakPtr<world::IObject> tracer;
    Tracer                  look;
    Mat4                    launch;
    world::shown_muzzle::Way from;                      // from the muzzle onto its path
    Vec3                    raw = {};                   // on that path; `head` is where it is seen
    Vec3                    to[kSteps] = {};            // where the steps of the game have brought it since
    int                     steps = 0;
    bool                    own = false;                // whoever sits at this computer has fired it, and looks along his weapon
    bool                    seen = false;               // `head` is where it is
    Vec3                    head = {}, way = {};        // `way`: one metre of its flight
    Vec3                    muzzle = {};                // where it was seen first: its smoke begins there
    float                   lands = -1.0f;              // its age when it struck
    float                   speed = 0.0f, flown = 0.0f, age = 0.0f, since = 0.0f;      // `since`: seconds in this state
    Vec3                    end = {};                   // of one that arrives
    bool                    struck = false, off = false;                                // `off`: it glances off there, with `velocity`
    Vec3                    velocity = {};
    float                   lasts = 0.0f;               // seconds, of a glance
    int                     bounces = 0;
    unsigned                chance = 1;                 // its own dice: those of the game are for what counts
    const void*             owner = 0;                  // of its light
};
std::vector<Flight>     s_flights;
std::vector<TracerView> s_views;
std::vector<TracerSmoke> s_smokes;
float                   s_sinceAsked = 1.0e6f;          // seconds since a renderer that draws them has asked
unsigned                s_number = 0;

// Those of the bench.
struct Trial { Tracer look; Vec3 from, to; float speed, every, waits; };
std::vector<Trial>      s_trials;

float length(const Vec3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3  over(const Vec3& a, const Vec3& b, float t) { return Vec3{ a.x + b.x * t, a.y + b.y * t, a.z + b.z * t }; }
Vec3  between(const Vec3& a, const Vec3& b) { return Vec3{ b.x - a.x, b.y - a.y, b.z - a.z }; }

const bool s_trace = [] { const char* const word = std::getenv("OPENBF2_EFFECTS_TRACE"); return word && *word == '1'; }();

bool firedHere(const world::IObject& weapon)
{
    const world::IPlayer* const here = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    const world::IObject* const in = here ? here->getVehicle() : 0;
    return in && world::getRootParent(in) == world::getRootParent(&weapon);
}

float random(Flight& of)                                // 0 to 1
{
    of.chance ^= of.chance << 13;
    of.chance ^= of.chance >> 17;
    of.chance ^= of.chance << 5;
    return static_cast<float>(of.chance >> 8) / 16777216.0f;
}

// Where one sees it when the game has it there: a round leaves from between the eyes, or from the camera of a gun, and is seen to come out of the muzzle.
Vec3 seenAt(const Flight& flight, const Vec3& raw)
{
    Mat4 at = flight.launch, shown;
    at.m[12] = raw.x;
    at.m[13] = raw.y;
    at.m[14] = raw.z;
    return world::shown_muzzle::shownAt(flight.from, at, shown) ? Vec3{ shown.m[12], shown.m[13], shown.m[14] } : raw;
}

float speedOf(world::IObject& tracer)
{
    const world::IPhysicsNode* const node = static_cast<const world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(&tracer));
    return node ? length(node->getPositionalSpeed()) : 0.0f;
}

void start(Flight& flight, const world::IObject* tracer)
{
    if (flight.seen)
        return;
    flight.seen = true;
    if (tracer) flight.from = static_cast<const world::GenericProjectile*>(tracer)->seenWay();      // the barrel of a gun with several is known a little later than the shot
    flight.raw = Vec3{ flight.launch.m[12], flight.launch.m[13], flight.launch.m[14] };
    flight.head = flight.muzzle = seenAt(flight, flight.raw);
    flight.way = Vec3{ flight.launch.m[8], flight.launch.m[9], flight.launch.m[10] };
}

void moveTo(Flight& flight, const Vec3& to)
{
    const Vec3  step = between(flight.head, to);
    const float far = length(step);
    if (far > 0.05f)
        flight.way = Vec3{ step.x / far, step.y / far, step.z / far };
    flight.flown += far;
    flight.head = to;
}

Flight* flightOf(const world::IObject& tracer)
{
    for (Flight& one : s_flights)
        if (one.its == &tracer)
            return &one;
    return 0;
}

// What glances off is a light of our own: it falls, strikes once more or twice, and goes out.
void glance(const Flight& from, std::vector<Flight>& more)
{
    Flight one;
    one.is = Flight::Glances;
    one.look = from.look;
    one.seen = true;
    one.head = from.end;
    one.velocity = from.velocity;
    one.speed = length(one.velocity);
    one.way = Vec3{ one.velocity.x / one.speed, one.velocity.y / one.speed, one.velocity.z / one.speed };
    one.chance = from.chance * 2654435761u | 1u;
    one.lasts = from.look.glanceLasts * (0.6f + 0.8f * random(one));
    one.bounces = 2;
    one.owner = reinterpret_cast<const void*>(static_cast<std::size_t>(++s_number) * 2u + 1u);
    more.push_back(one);
}

// Whether it glances off there, and how.
void struck(Flight& flight, const Vec3& at, const Vec3& normal, const Vec3& way)
{
    flight.struck = true;
    flight.end = at;
    const Tracer& look = flight.look;
    const float   speed = length(way), into = dot(way, normal);
    if (!(look.glances > 0.0f) || !(speed > 1.0f) || into >= 0.0f || -into / speed > std::sin(look.glanceAngle * 0.017453293f) || random(flight) >= look.glances)
        return;
    // It loses most of what goes into the surface, and tumbles off to some side.
    Vec3 off = over(way, normal, -1.7f * into);
    const float wide = 0.16f * speed;
    off = Vec3{ off.x + wide * (random(flight) - 0.5f), off.y + wide * (random(flight) - 0.3f), off.z + wide * (random(flight) - 0.5f) };
    const float rises = dot(off, normal), least = 0.06f * speed;
    if (rises < least)
        off = over(off, normal, least - rises);
    const float keeps = look.glanceSpeed * (0.6f + 0.8f * random(flight));
    flight.velocity = Vec3{ off.x * keeps, off.y * keeps, off.z * keeps };
    flight.off = true;
}

void fly(const Trial& trial)
{
    const Vec3  whole = between(trial.from, trial.to);
    const float far = length(whole);
    if (s_flights.size() >= kMost || !(far > 0.1f))
        return;
    Flight one;
    one.is = Flight::Arrives;
    one.look = trial.look;
    one.seen = true;
    one.head = one.muzzle = trial.from;
    one.way = Vec3{ whole.x / far, whole.y / far, whole.z / far };
    one.speed = trial.speed;
    one.chance = (++s_number * 2654435761u) | 1u;
    one.owner = reinterpret_cast<const void*>(static_cast<std::size_t>(s_number) * 2u + 1u);
    Vec3 faces = { 0.0f, 1.0f, 0.0f };
    freeWay(over(trial.to, one.way, -1.0f), over(Vec3{ 0.0f, 0.0f, 0.0f }, one.way, 2.0f), 0, 0, &faces);
    struck(one, trial.to, faces, over(Vec3{ 0.0f, 0.0f, 0.0f }, one.way, trial.speed));
    s_flights.push_back(one);
}

// False: there is nothing more of it to see.
bool move(Flight& flight, float seconds, std::vector<Flight>& more, int& glances)
{
    flight.age += seconds;
    flight.since += seconds;
    if (flight.is == Flight::Flies)
    {
        world::IObject* const tracer = flight.tracer.get();
        start(flight, tracer);
        if (!tracer)
        {
            flight.its = 0;
            flight.is = Flight::Fades;
            flight.since = 0.0f;
            return true;
        }
        // Thirty steps of the game a second, and it flies on evenly between them, a step behind: nobody but this moves what has no mesh to show.
        flight.speed = (std::max)(speedOf(*tracer), 1.0f);
        const Mat4& is = tracer->getAbsoluteTransformation();
        const Vec3  now = { is.m[12], is.m[13], is.m[14] };
        if (length(between(flight.steps ? flight.to[flight.steps - 1] : flight.raw, now)) > 0.3f)
        {
            if (flight.steps == kSteps)
            {
                for (int i = 1; i < kSteps; ++i) flight.to[i - 1] = flight.to[i];
                --flight.steps;
            }
            flight.to[flight.steps++] = now;
        }
        float waits = 0.0f;
        for (int i = 0; i < flight.steps; ++i) waits += length(between(i ? flight.to[i - 1] : flight.raw, flight.to[i]));
        float go = flight.speed * seconds * (waits > 1.7f * flight.speed / 30.0f ? 1.4f : 1.0f);
        while (flight.steps && go > 0.0f)
        {
            const Vec3  way = between(flight.raw, flight.to[0]);
            const float left = length(way);
            if (go < left)
            {
                flight.raw = over(flight.raw, way, go / left);
                break;
            }
            go -= left;
            flight.raw = flight.to[0];
            for (int i = 1; i < flight.steps; ++i) flight.to[i - 1] = flight.to[i];
            --flight.steps;
        }
        moveTo(flight, seenAt(flight, flight.raw));
        return true;
    }
    if (flight.is == Flight::Arrives)
    {
        const float left = length(between(flight.head, flight.end)), step = flight.speed * seconds;
        if (step < left)
        {
            moveTo(flight, over(flight.head, between(flight.head, flight.end), step / left));
            return true;
        }
        moveTo(flight, flight.end);
        flight.since = flight.speed > 1.0f ? (step - left) / flight.speed : 0.0f;
        flight.is = flight.struck ? Flight::Ends : Flight::Fades;
        flight.lands = flight.age;
        if (flight.off && glances < kGlances)
        {
            ++glances;
            glance(flight, more);
        }
        return true;
    }
    if (flight.is == Flight::Fades)
    {
        if (flight.lands < 0.0f) flight.lands = flight.age;
        if (flight.since < 0.12f) moveTo(flight, over(flight.head, flight.way, flight.speed * seconds));
        return flight.since < (std::max)(0.12f, flight.look.smoke);
    }
    if (flight.is == Flight::Ends)
        return flight.since < (std::max)((std::max)(flight.look.length, kPop), flight.lands >= 0.0f ? flight.look.smoke : 0.0f);

    // Glances
    if (flight.age >= flight.lasts)
        return false;
    const float slows = std::exp(-0.9f * seconds);
    flight.velocity.x *= slows;
    flight.velocity.y = flight.velocity.y * slows - 9.81f * seconds;
    flight.velocity.z *= slows;
    const Vec3  step = { flight.velocity.x * seconds, flight.velocity.y * seconds, flight.velocity.z * seconds };
    Vec3        faces = { 0.0f, 1.0f, 0.0f };
    const float free = freeWay(flight.head, step, 0, 0, &faces);
    if (free < 1.0f)
    {
        moveTo(flight, over(over(flight.head, step, free), faces, 0.03f));
        if (flight.bounces-- <= 0 || flight.speed < 6.0f)
        {
            flight.is = Flight::Ends;
            flight.since = 0.0f;
            return true;
        }
        const float into = dot(flight.velocity, faces);
        flight.velocity = over(flight.velocity, faces, -2.0f * into);
        const float keeps = 0.35f + 0.25f * random(flight);
        flight.velocity = Vec3{ flight.velocity.x * keeps, flight.velocity.y * keeps, flight.velocity.z * keeps };
        flight.flown = 0.0f;                            // its line begins there anew
    }
    else
        moveTo(flight, over(flight.head, step, 1.0f));
    flight.speed = length(flight.velocity);
    return true;
}

// Its smoke has hung there since it came past.
void smoke(const Flight& flight)
{
    const Tracer& look = flight.look;
    if (!(look.smoke > 0.0f) || flight.is == Flight::Glances || !(flight.flown > 1.0f))
        return;
    const float since = flight.lands >= 0.0f ? flight.age - flight.lands : 0.0f, took = flight.lands >= 0.0f ? flight.lands : flight.age;
    float       old = since + took, share = 1.0f;
    if (since >= look.smoke)
        return;
    if (old > look.smoke) { share = (look.smoke - since) / (std::max)(took, 0.0001f); old = look.smoke; }      // what is older is gone
    const Vec3  back = over(flight.head, between(flight.head, flight.muzzle), share);
    TracerSmoke one = { { flight.head.x, flight.head.y, flight.head.z }, { back.x, back.y, back.z }, { since / look.smoke, old / look.smoke }, look.smokeCovers, 0.004f * look.width, 0.5f * look.smokeWide };
    s_smokes.push_back(one);
}

// False: it is dark now.
bool show(const Flight& flight, TracerView& view)
{
    const Tracer& look = flight.look;
    float bright = look.bright, old = 0.0f, line = flight.speed * look.length;
    // Whoever fires has the line right before his eyes: that of a rifle is a hair, and nearly dark at its near end; that of the gun of a tank is a beam.
    const float heavy = (std::min)((std::max)((look.width - 6.0f) / 8.0f, 0.0f), 1.0f), ownWay = kOwn * (0.4f + 0.6f * heavy);
    const float mine = flight.own ? (std::max)(1.0f - flight.age / (2.0f * ownWay), 0.0f) : 0.0f;
    line = (std::max)(line, flight.speed * ownWay * (std::min)(2.0f * mine, 1.0f));
    if (flight.is == Flight::Glances)
    {
        old = flight.age / flight.lasts;
        bright *= 0.8f * (1.0f - old * old);
    }
    else
    {
        if (flight.flown < look.visibleFrom)
            return false;
        bright *= (std::min)(0.35f + (flight.flown - look.visibleFrom) / 14.0f, 1.0f);
        if (look.burns > 0.0f)
        {
            old = (std::max)((flight.age - 0.7f * look.burns) / (0.3f * look.burns), 0.0f);
            bright *= 1.0f - (std::min)(old, 1.0f);
        }
    }
    if (flight.since > 0.12f && flight.is == Flight::Fades)
        return false;
    if (flight.is == Flight::Fades)
        bright *= (std::max)(1.0f - flight.since / 0.12f, 0.0f);
    if (flight.is == Flight::Ends)                      // its end comes after it
    {
        line = (std::max)(line - flight.speed * flight.since, 0.0f);
        const float pop = (std::max)(1.0f - flight.since / kPop, 0.0f);
        bright *= line > 0.0f ? 1.0f + 0.7f * pop : 1.7f * pop * pop;
    }
    // It burns, and it turns as it flies: two waves that never meet at the same place.
    const float own = static_cast<float>(flight.chance % 628u) * 0.01f, t = flight.age;
    bright *= 1.0f - look.flicker * (0.5f + 0.3f * std::sin(173.0f * t + own) + 0.2f * std::sin(411.0f * t + 2.3f * own));
    if (!(bright > 0.01f))
        return false;
    line = (std::min)((std::min)(line, flight.flown), kLongest);
    const Vec3 tail = over(flight.head, flight.way, -line);
    const float head[3] = { flight.head.x, flight.head.y, flight.head.z }, last[3] = { tail.x, tail.y, tail.z };
    const float reddens[3] = { 1.0f, 1.0f - 0.35f * (std::min)(old, 1.0f), 1.0f - 0.65f * (std::min)(old, 1.0f) };
    for (int i = 0; i < 3; ++i)
    {
        view.head[i] = head[i];
        view.tail[i] = last[i];
        view.colour[i] = look.colour[i] * reddens[i] * bright;
    }
    view.core = 0.005f * look.width;
    view.halo = view.core * look.halo;
    view.haloBright = look.haloBright;
    view.left = 0.12f + 0.38f * mine * heavy;
    view.widest = flight.own ? (std::min)((std::max)(0.055f * view.core, 0.0011f), 0.0045f) : (std::min)((std::max)(0.15f * view.core, 0.004f), 0.014f);
    view.glow = look.glow * (flight.own ? 0.6f : 1.0f);              // he looks along it
    view.glowSize = look.glowSize;
    view.lights = look.light;
    view.lightBright = look.lightBright;
    view.owner = flight.owner;
    return true;
}

} // anonymous namespace

bool drawn() { return s_sinceAsked < 1.0f; }

void begins(world::IObject& tracer, world::IObject& weapon, const Tracer& look)
{
    if (s_flights.size() >= kMost)
        return;
    ends(tracer);                                       // the game flies it again
    Flight one;
    one.its = &tracer;
    one.tracer = tracer.getWeakPtr();
    one.look = look;
    one.launch = tracer.getAbsoluteTransformation();
    one.speed = speedOf(tracer);
    one.chance = (++s_number * 2654435761u) | 1u;
    one.owner = reinterpret_cast<const void*>(static_cast<std::size_t>(s_number) * 2u + 1u);
    one.own = firedHere(weapon);
    if (s_trace)
    {
        one.from = static_cast<const world::GenericProjectile&>(tracer).seenWay();
        const Vec3 from = seenAt(one, Vec3{ one.launch.m[12], one.launch.m[13], one.launch.m[14] });
        std::fprintf(stderr, "tracer: %s, %s, %.0f m/s, begins %.3f/%.3f/%.3f from %.2f/%.2f/%.2f\n", tracer.getTemplate()->getName().c_str(), one.own ? "own" : "of somebody", one.speed,
                     from.x - one.launch.m[12], from.y - one.launch.m[13], from.z - one.launch.m[14], one.launch.m[12], one.launch.m[13], one.launch.m[14]);
    }
    s_flights.push_back(one);
}

void strikes(const world::IObject& tracer, const Vec3& at, const Vec3& normal, const Vec3& way)
{
    if (Flight* const flight = flightOf(tracer))
        struck(*flight, at, normal, way);
}

void ends(const world::IObject& tracer)
{
    Flight* const flight = flightOf(tracer);
    if (!flight)
        return;
    start(*flight, &tracer);
    if (!flight->struck)
    {
        const Vec3& at = tracer.getAbsolutePosition();
        flight->end = seenAt(*flight, at);
    }
    flight->its = 0;
    flight->tracer = WeakPtr<world::IObject>();
    flight->since = 0.0f;
    const Vec3 left = between(flight->head, flight->end);
    flight->is = Flight::Arrives;
    if (dot(left, flight->way) < 0.0f)                  // it is seen beyond that already
        flight->head = flight->end;
}

void frame(float seconds)
{
    s_sinceAsked += seconds;
    s_views.clear();
    s_smokes.clear();
    for (Trial& trial : s_trials)
        if (trial.waits >= 0.0f && (trial.waits -= seconds) < 0.0f)
        {
            fly(trial);
            trial.waits = trial.every > 0.0f ? trial.every : -1.0f;
        }
    if (s_flights.empty())
        return;
    static std::vector<Flight> more;
    more.clear();
    int glances = 0;
    for (const Flight& one : s_flights) glances += one.is == Flight::Glances ? 1 : 0;
    const float step = (std::min)((std::max)(seconds, 0.0f), 0.1f);
    for (std::size_t i = 0; i < s_flights.size(); )
    {
        if (!move(s_flights[i], step, more, glances))
        {
            s_flights[i] = s_flights.back();
            s_flights.pop_back();
            continue;
        }
        smoke(s_flights[i]);
        TracerView view = TracerView();
        if (show(s_flights[i], view))
            s_views.push_back(view);
        ++i;
    }
    for (const Flight& one : more)
        if (s_flights.size() < kMost)
            s_flights.push_back(one);
}

void answer(TracersAsk& ask)
{
    if (ask.size != sizeof(TracerView))
        return;
    if (ask.draws)
        s_sinceAsked = 0.0f;
    ask.views = s_views.empty() ? 0 : &s_views[0];
    ask.count = static_cast<int>(s_views.size());
    ask.smokes = s_smokes.empty() ? 0 : &s_smokes[0];
    ask.threads = static_cast<int>(s_smokes.size());
}

std::string play(const std::string& named, const Vec3& from, const Vec3& to, float speed, float every)
{
    Tracer look;
    if (!shinesOf(named, look))
        return named + " has no line tracer.color, or openbf2.effects.lines is 0";
    const Trial one = { look, from, to, speed > 1.0f ? speed : 800.0f, every, 0.0f };
    s_trials.push_back(one);
    return drawn() ? std::string() : std::string("this renderer draws none of them");
}

void stop() { s_trials.clear(); }

void gone()
{
    s_trials.clear();
    s_flights.clear();
    s_views.clear();
    s_smokes.clear();
}

} // namespace tracerlights
} // namespace effects
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
