#pragma once
// [CHOSEN, not recovered] docs/bot-commander.md: how the commander of a side decides; nothing here needs the engine.
// Tested by Code/Tests/bot_commander.cpp.

#include <cstring>
#include <cmath>
#include <string>
#include <vector>

#include "BrainContracts.h"

namespace dice {
namespace hfe {
namespace ai {
namespace brain {

// ---- whose word counts

enum Rank                                   // the higher one wins
{
    RankBrain,                              // the commander of the AI
    RankCommander,                          // a player at the post
    RankLeader,                             // the player who leads the squad
    RankStance                              // what that leader has told one of his bots
};

inline const char* rankName(int rank)
{
    static const char* const names[] = {"the commander", "a player who commands", "their leader", "his leader"};
    return rank >= RankBrain && rank <= RankStance ? names[rank] : "?";
}

// Whether a new order takes the place of the one that runs. `over`: that one has ended.
inline bool outranks(int next, int runs, bool over) { return over || next >= runs; }

// ---- the round

struct StakeFacts
{
    int lives = 0, theirLives = 0;          // tickets
    int flags = 0, theirFlags = 0;          // that can be taken
    float left = 0.0f;                      // seconds of the round, 0 without a limit
    float style = 0.5f;                     // 0 careful .. 1 daring
};

// How badly they have to attack, 0..1: with fewer flags they lose tickets all the time, and those behind have to turn it
// round before the time is over.
inline float needToAttack(const StakeFacts& in)
{
    const float all = static_cast<float>(in.flags + in.theirFlags);
    const float ground = all > 0.0f ? (in.theirFlags - in.flags) / all : 0.0f;              // -1 all ours .. 1 all theirs
    const float most = static_cast<float>(in.lives > in.theirLives ? in.lives : in.theirLives);
    const float behind = most > 0.0f ? (in.theirLives - in.lives) / most : 0.0f;             // the same for the tickets
    const float late = in.left > 0.0f && in.left < 300.0f ? 1.0f - in.left / 300.0f : 0.0f;
    return clamp01(0.5f + 0.35f * ground + 0.3f * behind * (1.0f + late) + 0.5f * (in.style - 0.5f));
}

// ---- what there is to do, and who does it

struct JobFacts
{
    MissionKind kind = MissionNone;
    int goal = -1;                          // the objective, or the number of the installation
    Vec3 at = {0.0f, 0.0f, 0.0f};
    float value = 0.0f;                     // 0..1
    int wanted = 1;                         // squads
    int most = 1;                           // more of them than that are in each other's way
};

struct SquadFacts
{
    int key = 0;
    Vec3 at = {0.0f, 0.0f, 0.0f};
    int men = 0;                            // alive
    float speed = 4.0f;                     // metres a second: more with a seat for everyone
    bool charge = false, wrench = false;    // somebody has one
    bool busy = false;                      // it fights, gathers or takes a flag: only for something much better
    MissionKind kind = MissionNone;         // what it is on
    int goal = -1;
};

struct Barred { int squad; MissionKind kind; int goal; double until; };     // it has tried that, in vain

// A flag to take. `known`: enemies seen there lately; `on`: squads of ours that go there; `lost`: times we were beaten back.
inline float takeValue(bool theirs, int known, int lost, float need)
{
    const float easy = (theirs ? 0.62f : 0.72f) - 0.05f * (known > 4 ? 4 : known) - 0.06f * (lost > 3 ? 3 : lost);
    return clamp01(easy * (0.6f + 0.8f * need));
}
inline int takersFor(int known, bool theirs) { return known >= 4 ? 3 : known >= 2 || theirs ? 2 : 1; }

// A flag of ours: `known` enemies near it, `taken` 0..1 of it gone already. A squad holds it against a few; against six and more
// it loses it within a minute (three times in four, measured), and is of more use on another one.
inline float holdValue(int known, float taken, float need)
{
    const float danger = clamp01(0.3f * known + 1.2f * taken);
    const float hope = known <= 4 ? 1.0f : known >= 8 ? 0.35f : 1.0f - 0.1625f * (known - 4);
    return clamp01((0.18f + 0.5f * danger) * hope * (1.35f - 0.9f * need));
}

inline float worthOf(const JobFacts& job, const SquadFacts& squad, int already)
{
    if (squad.men < 1 || already >= job.most)
        return 0.0f;
    const float seconds = flat(job.at, squad.at) / (squad.speed > 1.0f ? squad.speed : 1.0f);
    float worth = job.value / (1.0f + seconds / 120.0f);
    if (already >= job.wanted)
        worth *= 0.45f;                     // enough of them
    if (job.kind == MissionHold && seconds > 25.0f)
        worth *= 25.0f / seconds;           // it is lost before they are there: to take it back is another job
    if (job.kind == MissionDestroy && !squad.charge)
        worth *= 0.15f;
    if (job.kind == MissionRepair && !squad.wrench)
        worth *= 0.35f;
    if (job.kind == MissionTake && job.wanted > 1 && squad.men < 2)
        worth *= 0.7f;
    if (squad.kind == job.kind && squad.goal == job.goal)
        worth *= squad.busy ? 3.0f : 1.7f;  // who is on it stays on it
    return worth;
}

// For each squad the number of its job, -1 for none: always the pair that is worth most. Nothing below `least`.
inline std::vector<int> assign(const std::vector<JobFacts>& jobs, const std::vector<SquadFacts>& squads,
                               const std::vector<Barred>& barred, double time, float least = 0.02f)
{
    std::vector<int> chosen(squads.size(), -1), given(jobs.size(), 0);
    for (std::size_t round = 0; round < squads.size(); ++round)
    {
        float best = least;
        int who = -1, what = -1;
        for (std::size_t s = 0; s < squads.size(); ++s)
        {
            if (chosen[s] >= 0)
                continue;
            for (std::size_t j = 0; j < jobs.size(); ++j)
            {
                float worth = worthOf(jobs[j], squads[s], given[j]);
                for (std::size_t b = 0; b < barred.size() && worth > 0.0f; ++b)
                    if (barred[b].squad == squads[s].key && barred[b].kind == jobs[j].kind && barred[b].goal == jobs[j].goal
                        && time < barred[b].until)
                        worth *= 0.1f;
                if (worth > best)
                {
                    best = worth;
                    who = static_cast<int>(s);
                    what = static_cast<int>(j);
                }
            }
        }
        if (who < 0)
            break;
        chosen[who] = what;
        ++given[what];
    }
    return chosen;
}

// ---- what becomes of a mission

enum Outcome { OutcomeGoing, OutcomeEngaged, OutcomeDone, OutcomeAbandoned };

struct MissionFacts
{
    MissionKind kind = MissionNone;
    int rank = RankBrain;
    bool flag = false, ours = false, changed = false;       // it is about a flag; it is ours; it has changed hands since
    bool gone = false, whole = false;       // the object is destroyed; it is as good as new
    bool lost = false;                      // nobody has seen it for a while, or somebody else has it
    double clears = 45.0, stays = 30.0;     // of the orders of a leader (docs/squads.md): Orders.clearHolds, Orders.goStays
    int men = 0;                            // of those who have it, alive
    double without = 0.0;                   // seconds nobody of them has been
    float metres = 0.0f, radius = 10.0f;
    bool contact = false;
    double since = 0.0;                     // seconds it has been going on
    double still = 0.0;                     // seconds without getting nearer, out of contact
    double there = -1.0;                    // seconds since they arrived, < 0: not yet
    double quiet = 0.0;                     // seconds without an enemy near
    bool noWay = false, noTool = false;
    bool along = false;                     // it is where his leader is, who moves, and may stand where nobody can walk to
    double longest = 420.0, holds = 90.0;   // seconds an own order may take; one is held when nothing happens
};

struct Ending { Outcome outcome; const char* why; };      // `why`: one word, as the pages know it


inline Ending judge(const MissionFacts& in)
{
    const Ending going = {in.contact ? OutcomeEngaged : OutcomeGoing, ""};
    const bool ordered = in.rank > RankBrain;               // a player's: it ends when it is done, or cannot be
    if (in.kind == MissionTake && in.flag && in.ours)
        return Ending{OutcomeDone, "taken"};
    if ((in.kind == MissionDestroy || in.kind == MissionHunt) && in.gone)
        return Ending{OutcomeDone, "destroyed"};
    if (in.kind == MissionBoard && in.gone)
        return Ending{OutcomeAbandoned, "destroyed"};
    if ((in.kind == MissionHunt || in.kind == MissionBoard) && in.lost)
        return Ending{OutcomeAbandoned, in.kind == MissionHunt ? "lost" : "taken"};
    if (in.kind == MissionBoard && in.men < 1 && in.without > 3.0)
        return Ending{OutcomeAbandoned, "fell"};           // and comes back far from it
    if (in.kind == MissionRepair && in.whole)
        return Ending{OutcomeDone, "repaired"};
    if (in.kind == MissionHold && in.flag && !in.ours && (in.changed || !ordered))
        return Ending{OutcomeAbandoned, "lost"};
    if (in.men < 1 && in.without > (ordered ? 60.0 : 25.0))
        return Ending{OutcomeAbandoned, "nobody"};
    const bool spot = !in.flag && (in.kind == MissionTake || in.kind == MissionHold || in.kind == MissionWatch || in.kind == MissionRush);
    if (in.noWay && !in.along && !(spot && in.there >= 0.0))        // they stand beside it: near enough
        return Ending{OutcomeAbandoned, "place"};
    if (in.noTool)
        return Ending{OutcomeAbandoned, "tool"};
    if (in.kind == MissionFollow)
        return going;                       // until it is called off
    const bool reached = in.there >= 0.0;
    if (in.kind == MissionTransport && reached)
        return Ending{OutcomeDone, "there"};
    if ((in.kind == MissionHold || in.kind == MissionWatch) && reached && in.quiet > in.holds && in.there > in.holds)
        return Ending{OutcomeDone, "quiet"};
    if (in.kind == MissionTake && !in.flag && in.there > in.clears && (in.quiet > in.clears || in.there > 4.0 * in.clears))         // whatever happens there, not for ever
        return Ending{OutcomeDone, "there"};
    if (in.kind == MissionRush && in.there > in.stays)
        return Ending{OutcomeDone, "there"};
    if (!reached && in.still > (ordered ? 150.0 : 75.0))
        return Ending{OutcomeAbandoned, "stuck"};
    if (!ordered && in.since > in.longest)
        return Ending{OutcomeAbandoned, "time"};
    return going;
}

// A place from which one covers another, 0: none.
struct WatchFacts
{
    float nearest = 20.0f, farthest = 60.0f;        // Orders.coverNear, Orders.coverFar
    float away = 0.0f;                      // metres from what is covered
    float up = 0.0f;                        // above it
    float walk = 0.0f;                      // metres to go there
    float mate = 100.0f;                    // metres to the next one of them
    bool sees = false;                      // it is in sight from there
    bool crosses = false;                   // the way there leads through it
};

inline float watchWorth(const WatchFacts& in)
{
    if (!in.sees || in.away < in.nearest || in.away > in.farthest)
        return 0.0f;
    const float wide = in.farthest - in.nearest, right = 1.0f - std::fabs(in.away - in.nearest - 0.45f * wide) / (1.5f * wide + 0.01f), up = in.up < -4.0f ? -4.0f : in.up > 8.0f ? 8.0f : in.up;
    return clamp01((0.55f * right + 0.035f * up) / (1.0f + in.walk / 90.0f)) * (in.mate < 7.0f ? 0.45f : 1.0f) * (in.crosses ? 0.35f : 1.0f);
}

// So many metres before it, on the side of whoever comes; he who is closer already stays where he is.
// Unless that is nearer than `least`: then he goes out of it again, the way that he stands.
inline Vec3 standOff(const Vec3& from, const Vec3& to, float metres, float least = 0.0f)
{
    const float away = flat(from, to);
    if (away <= metres && away >= least)
        return from;
    if (away < 0.5f)
        return Vec3{to.x + metres, from.y, to.z};
    Vec3 at = to;
    at.x += (from.x - to.x) / away * metres;
    at.z += (from.z - to.z) / away * metres;
    return at;
}

// ---- an order for a squad that a player leads: he says yes or no, or lets it lie

enum Reply { ReplyWaits, ReplyTaken, ReplyDeclined, ReplyNone };

struct OfferFacts
{
    bool lies = false;                      // on his map still: both a yes and a no take it off
    bool taken = false;                     // he has said yes: it is his own order now
    double since = 0.0, longest = 45.0;     // seconds; how long it waits for him, 0: for good
};

inline Reply replyOf(const OfferFacts& in)
{
    if (in.taken)
        return ReplyTaken;
    if (!in.lies)
        return ReplyDeclined;
    return in.longest > 0.0 && in.since > in.longest ? ReplyNone : ReplyWaits;
}

// Seconds until he hears of the next one.
inline double offerRest(Reply reply) { return reply == ReplyTaken ? 10.0 : reply == ReplyDeclined ? 45.0 : 60.0; }

// Whether using one of them keeps another from whoever it is promised to: it is the same, or it goes up in the same group (ObjectTemplate.asset.group), of which one alone flies.
inline bool takesFrom(int used, const std::string& usedGroup, int promised, const std::string& promisedGroup)
{
    return used == promised || (!usedGroup.empty() && usedGroup == promisedGroup);
}

// A player who leads a squad asks for something that is not ready: it is his as soon as it is, when that is soon.
inline bool promises(bool player, const char* why, float left, float longest)
{
    return player && left > 0.0f && left <= longest && std::strcmp(why, "cooldown") == 0;
}

// Whether a bot gets into what stands there without having been told to. Not who has been told by his leader to keep a place, nor who is to stay with him, unless
// that one sits in it.
inline bool getsInto(bool toldByLeader, MissionKind kind, bool along, bool withHim)
{
    return !toldByLeader || (kind != MissionHold && (!along || withHim));
}

// ---- artillery

struct StrikeFacts
{
    int men = 0, vehicles = 0;              // enemies known within the blast
    float age = 0.0f;                       // seconds, of what is known there on the whole
    int held = 0;                           // of the men: at a flag, where they will still be when the shells come down
    float friendly = 1000.0f;               // metres from the middle to the nearest of ours, now or by then
    bool asked = false;                     // by a squad
    float spread = 0.0f;                    // metres from the middle to the farthest of them
    bool spared = false;                    // where they come in from the beginning of the round on (Objective::home)
};

// How wide it fires, where the guns can be told: on those it has seen, and a little more, for they move until then; never as far as its own side. Metres.
inline float strikeWidth(const StrikeFacts& in)
{
    const float wide = 1.2f * in.spread + (in.held ? 12.0f : 25.0f), most = in.friendly - 40.0f;
    return (std::max)(15.0f, (std::min)((std::min)(wide, 90.0f), most));
}

struct StrikeRules
{
    float safe = 60.0f;                     // metres
    float least = 1.8f;                     // worth from which it is fired
    float stale = 20.0f;                    // seconds after which they are somewhere else
};

// 0 when it must not be fired.
inline float strikeWorth(const StrikeFacts& in, const StrikeRules& rules)
{
    if (in.friendly < rules.safe || in.men + in.vehicles < 1 || in.spared)
        return 0.0f;
    const float fresh = clamp01(1.0f - in.age / rules.stale);
    const int passing = in.men > in.held ? in.men - in.held : 0;
    return (in.held * 0.9f + passing * 0.3f + in.vehicles * 0.6f) * fresh * (in.asked ? 1.5f : 1.0f);
}

// docs/command-assets.md. Which of the vehicles that can fall serves a squad best: one that takes all of them along, and something with a gun where armour of the enemy is about.
struct FallFacts
{
    int men = 1;                            // of the squad
    int armour = 0;                         // vehicles of the enemy known near there
};
inline float fallWorth(const std::string& kind, int remain, const FallFacts& facts)
{
    struct Known { const char* kind; float seats, against, always; };                   // against: what it is worth more where armour is about
    static const Known all[] = { { "tank", 2.0f, 1.7f, 0.1f }, { "apc", 6.0f, 0.7f, 0.2f }, { "jeep", 4.0f, -0.2f, 0.1f }, { "antiair", 2.0f, 0.0f, -0.3f },
        { "attackHelicopter", 2.0f, 0.9f, -0.6f }, { "helicopter", 6.0f, -0.1f, -0.6f }, { "jet", 1.0f, 0.4f, -1.2f }, { "boat", 4.0f, 0.0f, -2.0f }, { "artillery", 1.0f, 0.0f, -1.0f } };
    float seats = 3.0f, against = 0.0f, always = 0.0f;
    for (const Known& one : all)
        if (kind == one.kind)
        {
            seats = one.seats;
            against = one.against;
            always = one.always;
        }
    const float men = static_cast<float>((std::max)(1, facts.men));
    const float few = remain > 0 && remain <= 1 && !facts.armour && against > 0.5f ? 0.8f : 0.0f;       // the last tank of the round is for when it is needed
    return (std::min)(men, seats) / men + always + (facts.armour ? against : 0.0f) - few;
}

// docs/command-assets.md. One trailer, one craft in the air at a time: to look, or to blind them. Of the fight of one squad.
struct FlightFacts
{
    bool  takes = false, engaged = false;   // it goes to take or to destroy what is theirs; it is there and fights
    float metres = 0.0f;                    // to go
    int   known = 0;                        // enemies known there
};

// The less one knows there the more there is to see.
inline float lookWorth(const FlightFacts& in) { return (in.takes ? 0.7f : 0.3f) + (in.engaged ? 0.3f : 0.0f) - 0.08f * in.known; }

// Along what way a drone looks that can fly along one (Game/Command/Route.h): from a squad to where it goes, as long as that is well ahead of it, and there it stays; or to
// and fro between two places that ours are both on their way to. Fewer than two places: it stays where it is, for who fights there needs it there.
struct WayFacts
{
    Vec3  squad = {0.0f, 0.0f, 0.0f}, place = {0.0f, 0.0f, 0.0f};
    float metres = 0.0f;                    // to go
    bool  engaged = false;
    bool  other = false;                    // there is another place worth a look
    Vec3  second = {0.0f, 0.0f, 0.0f};
    float reach = 660.0f;                   // metres that it can fly
};
inline std::vector<Vec3> lookWay(const WayFacts& in, bool& back)
{
    std::vector<Vec3> all;
    back = false;
    if (in.engaged)
        return all;
    const float apart = flat(in.place, in.second);
    back = in.other && apart > 120.0f && 2.0f * apart <= 0.8f * in.reach;
    if (!back && !(in.metres > 120.0f && flat(in.squad, in.place) > 80.0f && flat(in.squad, in.place) < 0.6f * in.reach))
        return all;
    all.push_back(back ? in.place : in.squad);
    all.push_back(back ? in.second : in.place);
    return all;
}

// Their maps go dark where one knows them to be, just before ours come: not for one man, nor long before.
inline float blindWorth(const FlightFacts& in)
{
    if (in.known < 2 || in.metres > 170.0f)
        return 0.0f;
    return (in.takes ? 0.45f : 0.25f) + (in.engaged ? 0.2f : 0.0f) + 0.07f * (in.known < 5 ? in.known : 5);
}

// Men out of the sky, for a squad of whom some wait to come back: worth the more of them there are, and the farther everything is where they could come back else.
struct LandingFacts
{
    int   waiting = 0;                      // of his men, who are not there
    float away = 0.0f;                      // metres from the nearest of those places to what the squad is on
    bool  takes = false;                    // it goes for something that is not ours
};
inline float landingWorth(const LandingFacts& in)
{
    if (in.waiting < 2 || in.away < 180.0f)
        return 0.0f;
    return 0.22f * (in.waiting < 4 ? in.waiting : 4) * (0.5f + 0.5f * clamp01((in.away - 180.0f) / 420.0f)) * (in.takes ? 1.0f : 0.85f);
}
const float kLandingWorth = 0.3f;

// Where he will be when the shells come down, if he goes on like that; nobody runs straight on for longer than `most`.
inline Vec3 ahead(const Vec3& at, const Vec3& speed, float seconds, float most = 6.0f)
{
    const float time = seconds < most ? seconds : most;
    const Vec3 there = {at.x + speed.x * time, at.y, at.z + speed.z * time};
    return there;
}

// The metres of a man to the line from `a` to `b`, seen from above.
inline float beside(const Vec3& at, const Vec3& a, const Vec3& b)
{
    const float x = b.x - a.x, z = b.z - a.z, length = x * x + z * z;
    const float along = length > 0.0f ? clamp01(((at.x - a.x) * x + (at.z - a.z) * z) / length) : 0.0f;
    const Vec3 near = {a.x + x * along, at.y, a.z + z * along};
    return flat(at, near);
}

// ---- the post

struct PostFacts
{
    bool wanted = true;                     // Command.seat
    bool taken = false, byPlayer = false, electing = false;
    double free = 0.0;                      // seconds nobody has had it
    double wait = 20.0;
    int men = 0;                            // of the side, players included
    int least = 6;                          // with fewer nobody can be spared
};
enum PostWord { PostKeep, PostTake, PostLeave };

inline PostWord postWord(const PostFacts& in)
{
    if (in.taken && in.byPlayer)
        return PostKeep;
    if (in.taken)
        return in.wanted && in.men >= in.least - 1 ? PostKeep : PostLeave;
    return in.wanted && !in.electing && in.men >= in.least && in.free > in.wait ? PostTake : PostKeep;
}

// ---- beside a player at the post

enum Assist { AssistNone, AssistProposes, AssistCompletes, AssistDecides };

struct AssistFacts
{
    bool byPlayer = false;                  // a player has the post
    int assist = AssistCompletes;
    float quiet = 0.0f;                     // seconds since he did anything
    float takes = 60.0f;                    // from then on everything is done for him
};
enum Say { SayNothing, SayProposes, SayFills, SayAll };

inline Say sayOf(const AssistFacts& in)
{
    if (!in.byPlayer || in.assist >= AssistDecides)
        return SayAll;
    if (in.assist <= AssistNone)
        return SayNothing;
    if (in.assist == AssistProposes)
        return SayProposes;
    return in.quiet > in.takes ? SayAll : SayFills;
}

// What is ready stays his for a while: `from`, since when it is.
inline bool isHis(Say say, bool ready, double from, double time, double leaves) { return say == SayFills && ready && time - from < leaves; }

// ---- a leader who is a player: his bots are on their own when he has been away for that long

inline bool isAway(double without, double most = 30.0) { return without > most; }

} // namespace brain
} // namespace ai
} // namespace hfe
} // namespace dice
