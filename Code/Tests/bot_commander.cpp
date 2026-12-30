// The commander of the bots and the orders of a player (docs/bot-commander.md): rules and wire text, without the engine.
// cl /nologo /EHsc /std:c++14 /MD /W4 Code/Tests/bot_commander.cpp

#include <cstdio>
#include <cstring>

#include "../BF2/AI/AIDLL/AI/Brain/CommandRules.h"
#include "../BF2/Game/Command/CommandLink.h"

using namespace dice::hfe;
using namespace dice::hfe::ai::brain;

static int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static Vec3 at(float x, float z) { const Vec3 v = {x, 0.0f, z}; return v; }
static bool says(const Ending& ending, Outcome outcome, const char* why) { return ending.outcome == outcome && !std::strcmp(ending.why, why); }

static void ranks()
{
    CHECK(outranks(RankCommander, RankBrain, false) && outranks(RankLeader, RankCommander, false) && outranks(RankStance, RankLeader, false));
    CHECK(!outranks(RankBrain, RankCommander, false) && !outranks(RankCommander, RankLeader, false));
    CHECK(outranks(RankBrain, RankStance, true) && outranks(RankLeader, RankLeader, false));        // over; a new one of the same
}

static void round()
{
    StakeFacts even;
    even.lives = even.theirLives = 200;
    even.flags = even.theirFlags = 3;
    const float middle = needToAttack(even);
    CHECK(middle > 0.45f && middle < 0.55f);
    StakeFacts fewer = even, ahead_ = even, late = even, daring = even, none;
    fewer.flags = 1;
    fewer.theirFlags = 5;
    CHECK(needToAttack(fewer) > middle + 0.1f);
    ahead_.lives = 300;
    CHECK(needToAttack(ahead_) < middle);
    late.lives = 150;
    late.left = 60.0f;
    StakeFacts early = late;
    early.left = 1500.0f;
    CHECK(needToAttack(late) > needToAttack(early) && needToAttack(early) > middle);
    daring.style = 1.0f;
    CHECK(needToAttack(daring) > middle);
    CHECK(needToAttack(none) >= 0.0f && needToAttack(none) <= 1.0f);
}

static JobFacts job(MissionKind kind, int goal, float x, float value, int wanted = 1, int most = 2)
{
    JobFacts one;
    one.kind = kind;
    one.goal = goal;
    one.at = at(x, 0.0f);
    one.value = value;
    one.wanted = wanted;
    one.most = most;
    return one;
}
static SquadFacts squad(int key, float x, int men = 5)
{
    SquadFacts one;
    one.key = key;
    one.at = at(x, 0.0f);
    one.men = men;
    return one;
}

static void plans()
{
    CHECK(takeValue(false, 0, 0, 0.5f) > takeValue(true, 0, 0, 0.5f) && takeValue(true, 0, 0, 0.5f) > takeValue(true, 4, 2, 0.5f));
    CHECK(takeValue(true, 0, 0, 1.0f) > takeValue(true, 0, 0, 0.0f));
    CHECK(holdValue(3, 0.0f, 0.5f) > takeValue(true, 0, 0, 0.5f) - 0.1f && holdValue(0, 0.0f, 0.5f) < 0.3f);
    CHECK(holdValue(8, 0.0f, 0.5f) < 0.5f * holdValue(3, 0.0f, 0.5f) && holdValue(3, 0.0f, 0.2f) > holdValue(3, 0.0f, 0.8f));
    CHECK(takersFor(0, false) == 1 && takersFor(0, true) == 2 && takersFor(6, true) == 3);

    std::vector<JobFacts> jobs;
    std::vector<SquadFacts> squads;
    std::vector<Barred> barred;
    CHECK(assign(jobs, squads, barred, 0.0).empty());
    squads.push_back(squad(1001, 0.0f));
    squads.push_back(squad(1002, 500.0f));
    CHECK(assign(jobs, squads, barred, 0.0)[0] == -1);
    jobs.push_back(job(MissionTake, 0, 450.0f, 0.6f, 1, 1));
    jobs.push_back(job(MissionTake, 1, 50.0f, 0.6f, 1, 1));
    std::vector<int> chosen = assign(jobs, squads, barred, 0.0);
    CHECK(chosen[0] == 1 && chosen[1] == 0);                // each the one close to it
    squads[0].kind = MissionTake;
    squads[0].goal = 0;
    squads[0].busy = true;
    squads[1].at = at(60.0f, 0.0f);
    chosen = assign(jobs, squads, barred, 0.0);
    CHECK(chosen[0] == 0 && chosen[1] == 1);                // who fights for it is not called away
    squads[0] = squad(1001, 0.0f);
    const Barred no = {1001, MissionTake, 1, 100.0};
    barred.push_back(no);
    squads[1].at = at(500.0f, 0.0f);
    squads.pop_back();
    CHECK(assign(jobs, squads, barred, 50.0)[0] == 0 && assign(jobs, squads, barred, 150.0)[0] == 1);

    // Nobody alive, nobody sent; a squad without a charge does not go for an installation when there is a flag.
    std::vector<SquadFacts> dead(1, squad(1003, 0.0f, 0));
    CHECK(assign(jobs, dead, barred, 0.0)[0] == -1);
    jobs.clear();
    jobs.push_back(job(MissionDestroy, 10001, 100.0f, 0.5f));
    jobs.push_back(job(MissionTake, 1, 300.0f, 0.4f));
    std::vector<SquadFacts> two(2, squad(1004, 0.0f));
    two[1].key = 1005;
    two[1].charge = true;
    chosen = assign(jobs, two, barred, 0.0);
    CHECK(chosen[0] == 1 && chosen[1] == 0);
    CHECK(worthOf(jobs[1], two[0], 0) > worthOf(jobs[1], two[0], 1) && worthOf(jobs[1], two[0], 2) == 0.0f);
}

static void endings()
{
    MissionFacts take;
    take.kind = MissionTake;
    take.flag = true;
    take.men = 4;
    CHECK(says(judge(take), OutcomeGoing, ""));
    take.contact = true;
    CHECK(judge(take).outcome == OutcomeEngaged);
    take.ours = true;
    CHECK(says(judge(take), OutcomeDone, "taken"));
    take.ours = take.contact = false;
    take.still = 80.0;
    CHECK(says(judge(take), OutcomeAbandoned, "stuck"));
    take.rank = RankCommander;                              // a player's order has longer
    CHECK(judge(take).outcome == OutcomeGoing);
    take.since = 1000.0;
    take.still = 0.0;
    CHECK(judge(take).outcome == OutcomeGoing);
    take.rank = RankBrain;
    CHECK(says(judge(take), OutcomeAbandoned, "time"));
    MissionFacts dead;
    dead.kind = MissionTake;
    dead.flag = true;
    dead.without = 30.0;
    CHECK(says(judge(dead), OutcomeAbandoned, "nobody"));
    dead.rank = RankLeader;
    CHECK(judge(dead).outcome == OutcomeGoing);
    MissionFacts hold;
    hold.kind = MissionHold;
    hold.flag = hold.ours = true;
    hold.men = 3;
    hold.there = 100.0;
    hold.quiet = 20.0;
    CHECK(judge(hold).outcome == OutcomeGoing);
    hold.quiet = 100.0;
    CHECK(says(judge(hold), OutcomeDone, "quiet"));
    hold.ours = false;
    CHECK(says(judge(hold), OutcomeAbandoned, "lost"));
    MissionFacts fix;
    fix.kind = MissionRepair;
    fix.men = 2;
    fix.noTool = true;
    CHECK(says(judge(fix), OutcomeAbandoned, "tool"));
    fix.whole = true;
    CHECK(says(judge(fix), OutcomeDone, "repaired"));
    MissionFacts blow;
    blow.kind = MissionDestroy;
    blow.gone = true;
    CHECK(says(judge(blow), OutcomeDone, "destroyed"));     // also when it cost them their lives
    MissionFacts follow;
    follow.kind = MissionFollow;
    follow.men = 1;
    follow.since = 5000.0;
    follow.still = 5000.0;
    CHECK(judge(follow).outcome == OutcomeGoing);
    follow.noWay = true;
    CHECK(says(judge(follow), OutcomeAbandoned, "place"));
    MissionFacts go;
    go.kind = MissionTake;                                  // a mere place: they clear it, and hold it for a while
    go.men = 1;
    go.there = 0.0;
    CHECK(judge(go).outcome == OutcomeGoing);
    go.there = 44.0;
    go.quiet = 200.0;
    CHECK(judge(go).outcome == OutcomeGoing);
    go.there = 46.0;
    CHECK(says(judge(go), OutcomeDone, "there"));
    go.quiet = 10.0;                                        // somebody was there ten seconds ago
    CHECK(judge(go).outcome == OutcomeGoing);
    go.there = 181.0;                                       // but not for ever: four times that
    CHECK(says(judge(go), OutcomeDone, "there"));
}

// What only a player says to his bots: docs/squads.md, "Orders".
static void leaders()
{
    MissionFacts rush;
    rush.kind = MissionRush;
    rush.rank = RankLeader;
    rush.men = 3;
    rush.contact = true;
    CHECK(judge(rush).outcome == OutcomeEngaged);           // they are shot at, and go on
    rush.there = 20.0;
    CHECK(judge(rush).outcome == OutcomeEngaged);
    rush.there = 31.0;
    CHECK(says(judge(rush), OutcomeDone, "there"));         // whoever is around: they are free again
    rush.stays = 90.0;                                      // as the mod wants it
    CHECK(judge(rush).outcome == OutcomeEngaged);
    MissionFacts watch;
    watch.kind = MissionWatch;
    watch.rank = RankLeader;
    watch.men = 3;
    watch.there = 100.0;
    watch.quiet = 20.0;
    CHECK(judge(watch).outcome == OutcomeGoing);
    watch.quiet = watch.there = watch.holds + 1.0;
    CHECK(says(judge(watch), OutcomeDone, "quiet"));
    MissionFacts roof;
    roof.kind = MissionTake;
    roof.rank = RankLeader;
    roof.men = 3;
    roof.noWay = true;
    CHECK(says(judge(roof), OutcomeAbandoned, "place"));
    roof.there = 5.0;
    CHECK(judge(roof).outcome == OutcomeGoing);             // on top of a tank that nobody climbs: they are at its foot
    roof.flag = true;
    CHECK(says(judge(roof), OutcomeAbandoned, "place"));
    MissionFacts board;
    board.kind = MissionBoard;
    board.rank = RankStance;
    board.men = 1;
    CHECK(judge(board).outcome == OutcomeGoing);
    board.there = 500.0;
    CHECK(judge(board).outcome == OutcomeGoing);            // he sits in it, and waits for what is next
    board.there = -1.0;
    board.lost = true;
    CHECK(says(judge(board), OutcomeAbandoned, "taken"));   // somebody else has it
    board.gone = true;
    CHECK(says(judge(board), OutcomeAbandoned, "destroyed"));
    board.gone = board.lost = false;
    board.men = 0;
    board.without = 2.0;
    CHECK(judge(board).outcome == OutcomeGoing);
    board.without = 4.0;
    CHECK(says(judge(board), OutcomeAbandoned, "fell"));    // he does not run back to it from his base
    MissionFacts hunt;
    hunt.kind = MissionHunt;
    hunt.rank = RankLeader;
    hunt.men = 3;
    hunt.there = 500.0;
    CHECK(judge(hunt).outcome == OutcomeGoing);
    hunt.gone = true;
    CHECK(says(judge(hunt), OutcomeDone, "destroyed"));
    hunt.gone = false;
    hunt.lost = true;
    CHECK(says(judge(hunt), OutcomeAbandoned, "lost"));     // nobody has seen it for a minute
}

// Where one stands who is to cover a place: not in it, and with it in sight.
static void posts()
{
    WatchFacts in;
    in.away = 40.0f;
    in.sees = true;
    in.walk = 20.0f;
    const float good = watchWorth(in);
    CHECK(good > 0.3f);
    in.sees = false;
    CHECK(watchWorth(in) == 0.0f);
    in.sees = true;
    in.away = 12.0f;
    CHECK(watchWorth(in) == 0.0f);
    in.away = 70.0f;
    CHECK(watchWorth(in) == 0.0f);
    in.farthest = 100.0f;
    CHECK(watchWorth(in) > 0.0f);
    in.farthest = 60.0f;
    in.away = 40.0f;
    in.up = 5.0f;
    CHECK(watchWorth(in) > good);                            // from above
    in.up = 0.0f;
    in.walk = 150.0f;
    CHECK(watchWorth(in) < good);
    in.walk = 20.0f;
    in.mate = 3.0f;
    CHECK(watchWorth(in) < 0.6f * good);                     // not beside one another
    in.mate = 100.0f;
    in.crosses = true;
    CHECK(watchWorth(in) < 0.5f * good);                     // nor on the far side, through the place itself
    // Before what they are to destroy they stop: so far from it that they are not run over.
    const Vec3 tank = {100.0f, 5.0f, 0.0f}, from = {0.0f, 0.0f, 0.0f}, close = {90.0f, 0.0f, 0.0f};
    CHECK(std::fabs(standOff(from, tank, 40.0f).x - 60.0f) < 0.01f);
    CHECK(std::fabs(standOff(close, tank, 40.0f).x - 90.0f) < 0.01f);
    CHECK(std::fabs(standOff(close, tank, 40.0f, 20.0f).x - 60.0f) < 0.01f);        // out of the very place, on his side of it
    CHECK(std::fabs(flat(standOff(tank, tank, 40.0f, 20.0f), tank) - 40.0f) < 0.01f);
}

// A squad that a player leads: the order lies with him until he has said yes or no.
static void offers()
{
    OfferFacts in;
    in.lies = true;
    in.since = 10.0;
    CHECK(replyOf(in) == ReplyWaits);
    in.taken = true;
    CHECK(replyOf(in) == ReplyTaken);
    in.taken = false;
    in.since = 50.0;
    CHECK(replyOf(in) == ReplyNone);
    in.taken = true;                                        // late, but a yes
    CHECK(replyOf(in) == ReplyTaken);
    in.taken = false;
    in.longest = 0.0;                                       // that of a player at the post waits for good
    in.since = 5000.0;
    CHECK(replyOf(in) == ReplyWaits);
    in.lies = false;                                        // who says no takes it off his map
    CHECK(replyOf(in) == ReplyDeclined);
    in.taken = true;                                        // and with a yes it becomes his own, and is gone from there as well
    CHECK(replyOf(in) == ReplyTaken);
    // After a no he is left alone for longer than after what he has done.
    CHECK(offerRest(ReplyTaken) < offerRest(ReplyDeclined) && offerRest(ReplyDeclined) < offerRest(ReplyNone));

    // What a player asks for and is not ready yet comes when it is, if that is soon.
    CHECK(promises(true, "cooldown", 40.0f, 90.0f) && !promises(true, "cooldown", 91.0f, 90.0f));
    CHECK(!promises(false, "cooldown", 40.0f, 90.0f) && !promises(true, "destroyed", 40.0f, 90.0f));
    CHECK(!promises(true, "cooldown", 0.0f, 90.0f) && !promises(true, "cooldown", 40.0f, 0.0f));
    // What goes up with the same trailer keeps it from him as well: the jammer took it while a leader waited for the drone.
    CHECK(takesFrom(1, "uav", 1, "uav") && takesFrom(6, "uav", 1, "uav") && takesFrom(2, "", 2, ""));
    CHECK(!takesFrom(0, "", 1, "uav") && !takesFrom(2, "", 3, "") && !takesFrom(6, "ship", 1, "uav"));
}

static void strikes()
{
    StrikeRules rules;
    StrikeFacts facts;
    CHECK(strikeWorth(facts, rules) == 0.0f);
    {
        MissionFacts back;                      // "regroup": to where he is, also when he stands on a roof
        back.kind = MissionTransport;
        back.rank = RankStance;
        back.men = 1;
        back.metres = 90.0f;
        back.since = back.still = 17.0;
        back.noWay = true;
        CHECK(judge(back).outcome == OutcomeAbandoned);
        back.along = true;
        CHECK(judge(back).outcome == OutcomeGoing);
        back.there = 0.0;
        CHECK(judge(back).outcome == OutcomeDone);
        CHECK(getsInto(false, MissionHold, false, false) && getsInto(true, MissionTake, false, false));                                // sent somewhere: by whatever takes him there
        CHECK(!getsInto(true, MissionHold, false, false) && !getsInto(true, MissionFollow, true, false) && getsInto(true, MissionFollow, true, true));
        CHECK(!getsInto(true, MissionTransport, true, false) && getsInto(true, MissionTransport, false, false));
    }
    {
        WayFacts way;                           // the way that a drone flies along
        bool back = true;
        way.squad = at(0.0f, 0.0f);
        way.place = at(200.0f, 0.0f);
        way.metres = 210.0f;
        std::vector<Vec3> places = lookWay(way, back);
        CHECK(places.size() == 2 && !back && places[0].x == 0.0f && places[1].x == 200.0f);         // ahead of the squad, and it stays over the goal
        way.metres = 90.0f;
        CHECK(lookWay(way, back).empty());      // nearly there: over the goal at once
        way.metres = 210.0f;
        way.engaged = true;
        CHECK(lookWay(way, back).empty());
        way.engaged = false;
        way.other = true;
        way.second = at(200.0f, 240.0f);
        places = lookWay(way, back);
        CHECK(places.size() == 2 && back && places[0].x == 200.0f && places[1].z == 240.0f);        // to and fro between the two
        way.second = at(200.0f, 280.0f);
        places = lookWay(way, back);
        CHECK(places.size() == 2 && !back && places[0].x == 0.0f);          // too far apart to be back in time: the one squad then
        way.second = at(200.0f, 60.0f);
        CHECK(lookWay(way, back).size() == 2 && !back);                     // one circle has them both
        way.other = false;
        way.squad = at(-300.0f, 0.0f);
        CHECK(lookWay(way, back).empty());      // it would be half over before it is there
    }
    {
        StrikeFacts seen;                       // as wide as they are apart, and never as far as its own side
        CHECK(strikeWidth(seen) == 25.0f);
        seen.spread = 40.0f;
        CHECK(std::fabs(strikeWidth(seen) - 73.0f) < 0.01f);
        seen.held = 3;
        CHECK(std::fabs(strikeWidth(seen) - 60.0f) < 0.01f);
        seen.friendly = 75.0f;
        CHECK(std::fabs(strikeWidth(seen) - 35.0f) < 0.01f);
        seen.friendly = 41.0f;
        CHECK(strikeWidth(seen) == 15.0f);
        seen.friendly = 1000.0f;
        seen.spread = 500.0f;
        CHECK(strikeWidth(seen) == 90.0f);
    }
    facts.men = 4;
    CHECK(strikeWorth(facts, rules) < rules.least);         // passing by: gone when the shells come down
    facts.held = 4;
    CHECK(strikeWorth(facts, rules) >= rules.least);
    const float fresh = strikeWorth(facts, rules);
    facts.age = 10.0f;
    CHECK(strikeWorth(facts, rules) < fresh);
    facts.age = 30.0f;
    CHECK(strikeWorth(facts, rules) == 0.0f);               // they are somewhere else by now
    facts.age = 0.0f;
    facts.asked = true;
    CHECK(strikeWorth(facts, rules) > fresh);
    facts.spared = true;
    CHECK(strikeWorth(facts, rules) == 0.0f);               // nor where they come in
    facts.spared = false;
    CHECK(strikeWorth(facts, rules) > fresh);
    facts.friendly = 59.0f;
    CHECK(strikeWorth(facts, rules) == 0.0f);               // never on ours, whoever asks
    CHECK(flat(ahead(at(0, 0), at(5, 0), 12.0f), at(30, 0)) < 0.01f && flat(ahead(at(0, 0), at(5, 0), 2.0f), at(10, 0)) < 0.01f);
    CHECK(beside(at(10, 5), at(0, 0), at(20, 0)) == 5.0f && beside(at(-3, 4), at(0, 0), at(20, 0)) == 5.0f && beside(at(3, 4), at(0, 0), at(0, 0)) == 5.0f);
}

static void rides()
{
    FallFacts six, alone;
    six.men = 6;
    CHECK(fallWorth("apc", -1, six) > fallWorth("jeep", -1, six) && fallWorth("jeep", -1, six) > fallWorth("tank", -1, six));        // all of them along
    six.armour = 2;
    CHECK(fallWorth("tank", 1, six) > fallWorth("jeep", -1, six) && fallWorth("tank", 1, six) > fallWorth("apc", -1, six));          // against tanks
    CHECK(fallWorth("jeep", -1, alone) > fallWorth("tank", 1, alone));          // the last tank stays for when it is needed
    CHECK(fallWorth("tank", 3, alone) > fallWorth("tank", 1, alone) && fallWorth("tank", 0, alone) == fallWorth("tank", -1, alone));
    CHECK(fallWorth("boat", -1, alone) < fallWorth("", -1, alone) && fallWorth("jet", -1, alone) < fallWorth("jeep", -1, alone));
}

static void flights()
{
    FlightFacts facts;
    facts.takes = true;
    facts.metres = 120.0f;
    CHECK(lookWorth(facts) > 0.35f && blindWorth(facts) == 0.0f);            // nothing is known there: he looks
    facts.known = 1;
    CHECK(lookWorth(facts) > blindWorth(facts));
    facts.known = 4;
    CHECK(blindWorth(facts) > lookWorth(facts) && blindWorth(facts) > 0.35f);           // he knows enough: they shall know nothing
    facts.metres = 300.0f;
    CHECK(blindWorth(facts) == 0.0f);                       // it would be over before ours are there
    facts.metres = 20.0f;
    const float before = blindWorth(facts);
    facts.engaged = true;
    CHECK(blindWorth(facts) > before);
    facts.known = 40;
    CHECK(blindWorth(facts) <= 1.0f);
}

static void landings()
{
    LandingFacts facts;
    facts.waiting = 4;
    facts.away = 500.0f;
    facts.takes = true;
    const float four = landingWorth(facts);
    CHECK(four > kLandingWorth && four <= 1.0f);
    facts.waiting = 1;
    CHECK(landingWorth(facts) == 0.0f);                     // for one man nobody flies
    facts.waiting = 3;
    CHECK(landingWorth(facts) > kLandingWorth && landingWorth(facts) < four);
    facts.takes = false;
    CHECK(landingWorth(facts) < four);
    facts.away = 100.0f;
    CHECK(landingWorth(facts) == 0.0f);                     // they walk
    facts.takes = true;
    facts.waiting = 2;
    facts.away = 250.0f;
    CHECK(landingWorth(facts) < kLandingWorth);             // two men, and not far: for another time
    facts.waiting = 20;
    facts.away = 5000.0f;
    CHECK(landingWorth(facts) <= 1.0f);
}

static void post()
{
    PostFacts facts;
    facts.men = 16;
    CHECK(postWord(facts) == PostKeep);
    facts.free = 30.0;
    CHECK(postWord(facts) == PostTake);
    facts.electing = true;
    CHECK(postWord(facts) == PostKeep);                     // a player has applied
    facts.electing = false;
    facts.men = 4;
    CHECK(postWord(facts) == PostKeep);
    facts.taken = true;
    CHECK(postWord(facts) == PostLeave);                    // too few left
    facts.byPlayer = true;
    CHECK(postWord(facts) == PostKeep);                     // never from a player
    facts.byPlayer = false;
    facts.men = 16;
    CHECK(postWord(facts) == PostKeep);
    facts.wanted = false;
    CHECK(postWord(facts) == PostLeave);

    AssistFacts assist;
    CHECK(sayOf(assist) == SayAll);
    assist.byPlayer = true;
    CHECK(sayOf(assist) == SayFills);
    assist.quiet = 61.0f;
    CHECK(sayOf(assist) == SayAll);
    assist.assist = AssistProposes;
    CHECK(sayOf(assist) == SayProposes);
    assist.assist = AssistNone;
    CHECK(sayOf(assist) == SayNothing);
    assist.assist = AssistDecides;
    assist.quiet = 0.0f;
    CHECK(sayOf(assist) == SayAll);
    // What is ready stays with the player at the post for a while, and only in the mode that fills in.
    CHECK(isHis(SayFills, true, 100.0, 120.0, 45.0));
    CHECK(!isHis(SayFills, true, 100.0, 145.0, 45.0));
    CHECK(!isHis(SayFills, false, 100.0, 120.0, 45.0));
    CHECK(!isHis(SayAll, true, 100.0, 101.0, 45.0));
    CHECK(!isHis(SayFills, true, 100.0, 100.0, 0.0));
    command::Order looks;
    CHECK(command::read(std::string("ask jammercontrolobject 10/20/30"), looks) && looks.kind == command::OrderAsk && looks.asset < 0
          && looks.own == "jammercontrolobject" && looks.hasPlace && command::write(looks) == "ask jammercontrolobject 10.0/20.0/30.0");
    CHECK(command::read(std::string("ask drone 10/20/30"), looks) && looks.asset == command::AssetDrone && looks.own.empty()
          && command::write(looks) == "ask drone 10.0/20.0/30.0");
    CHECK(!command::read(std::string("ask drone"), looks) && !command::read(std::string("ask dr/one 10/20/30"), looks));
    CHECK(std::string(command::orderName(command::OrderAsk)) == "ask" && std::string(command::orderName(command::OrderHere)) == "here");
    CHECK(command::read(std::string("here"), looks) && looks.kind == command::OrderHere && command::write(looks) == "here");
    CHECK(!isAway(29.0) && isAway(31.0));
}

static bool order(const char* line, command::Order& one) { return command::read(std::string(line), one); }

static void orders()
{
    using namespace command;
    static const char* const good[] = {"bot 217 take 120.5/153.2/-26.7", "bot 217 repair 4012", "bot 217 none", "bot 3 follow", "squad 4 hold 1.0/2.0/3.0",
                                       "stance all regroup", "stance 217 hold", "stance all mount", "stance 217 mount 10.0/20.0/-30.0", "role 217 4", "role 217 free", "role all 0", "advice 12 yes", "advice 12 no",
                                       "first satellite", "keep 217 yes", "keep all no", "asset artillery 1.0/2.0/3.0", "asset scan",
                                      "asset tomahawk 1.0/2.0/3.0", "asset tomahawk 1.0/2.0/3.0 1,0,2", "asset scan 2", "asset drone 1.0/2.0/3.0 0",
                                      "asset jammer s3", "asset jammer s3 1,0,2", "asset jammercontrolobject 1.0/2.0/3.0", "asset paradropcontrolobject 1.0/2.0/3.0 s3 1,0", "asset paradrop 1.0/2.0/3.0 s3", "asset paradrop 1.0/2.0/3.0 s3 1,0",
                                      "asset drone 1.0/2.0/3.0 h270 1,-1,12,2", "asset drone 1.0/2.0/3.0 h0", "asset artillery 1.0/2.0/3.0 -1,40,3", "asset paradrop 1.0/2.0/3.0 s3 h90 2",
                                      "asset vehicle 1.0/2.0/3.0 v=ustnk_M1A2", "asset vehicle 1.0/2.0/3.0 v=ch.jep-2 0", "wish ustnk_m1a2", "wish -",
                                      "set artillery -1,40,3", "set jammercontrolobject 1,0,2", "set drone -",
                                      "asset drone 100.0/2.0/-50.0 w100/-50/300/-20 0,1", "asset jammer 1.0/2.0/3.0 w1/3/-40/500/0/0", "asset drone 1.0/2.0/3.0 h90 w1/3/9/9 1,2,-1"};
    for (std::size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
    {
        Order one, again;
        CHECK(order(good[i], one));
        CHECK(order(write(one).c_str(), again) && write(again) == write(one) && write(one) == good[i]);
    }
    static const char* const bad[] = {"", "bot", "bot 217", "bot 217 take", "bot -4 take 1/2/3", "bot x take 1/2/3", "bot 217 take 1/2", "bot 217 take 1/2/3/4",
                                      "bot 217 take nan/2/3", "bot 217 take 1e9/2/3", "bot 217 fly 1/2/3", "bot 217 take 70000", "bot 217 cover 1/2/3", "squad 4 board 1/2/3", "stance 217 dance", "stance 217 hold 1/2/3", "stance all mount here", "role 217 7",
                                      "role 217 -1", "advice x yes", "advice 3 maybe", "first moon", "asset artillery", "asset Bomb! 1/2/3", "asset bomb", "asset bomb 1", "asset bomb 1/2/3 ,", "asset bomb 1/2/3 1,x", "asset bomb 1/2/3 1000", "asset bomb 1/2/3 1,1,1,1,1,1,1", "asset bomb 1/2/3 -2", "asset bomb 1/2/3 h360", "asset bomb h20 1/2/3", "asset bomb 1/2/3 hx", "asset bomb 1/2/3 h20 h30",
                                     "asset aname_that_is_far_too_long_even_for_a_template 1/2/3", "keep 1 perhaps", "lines 1 2 3", "asset jammer s0", "asset jammer s12 1", "asset jammer x3", "asset paradrop 1/2/3 s0", "asset paradrop s3 s4", "asset paradrop s3 1/2/3",
                                      "asset vehicle v=ustnk_m1a2", "asset vehicle 1/2/3 v=", "asset vehicle 1/2/3 v=a/b", "asset drone 1/2/3 v=ustnk_m1a2", "wish a/b", "wish",
                                      "set artillery", "set Bomb! 1", "set artillery 1,x", "set artillery 1,2,3,4,5,6,7", "set artillery -2",
                                      "squad all take 1/2/3", "asset drone 1/2/3 w1/3", "asset drone 1/2/3 w", "asset drone 1/2/3 w1/3/x/4 0", "asset drone 1/2/3 w1/2/3 0,1",
                                      "asset drone 1/2/3 w0/0/1/0/2/0/3/0/4/0/5/0/6/0/7/0/8/0/9/0/10/0/11/0/12/0", "asset drone w1/2/3/4"};
    for (std::size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
    {
        Order one;
        CHECK(!order(bad[i], one) && one.kind == OrderNothing);
    }
    Allowance mine;
    int let = 0;
    for (int i = 0; i < 100; ++i)
        let += mine.spend(10.0) ? 1 : 0;
    CHECK(let == 8);                                        // eight in a row
    CHECK(mine.spend(10.3) && !mine.spend(10.3));           // then four a second
    CHECK(mine.spend(1.0));                                 // the clock may start anew
}

static void states()
{
    using namespace command;
    State full;
    full.botCommands = true;
    full.assist = 3;
    PostState post;
    post.post = PostSatellite;
    post.health = 22;
    post.standing = post.total = 1;
    post.cut = 1;
    post.flag = 104;
    post.back = 9;
    full.posts.push_back(post);
    TimerState timer;
    OwnState own;
    own.asset = 5;
    own.left = 12;
    own.whole = 90;
    own.charges = 2;
    own.why = "cooldown";
    full.owns.push_back(own);
    DropState drop;                         // docs/command-assets.md, "Vehicles"
    drop.place = 2;
    drop.left = 134;
    drop.whole = 180;
    drop.remain = 1;
    drop.why = "cooldown";
    full.drops.push_back(drop);
    WishState wish;
    wish.squad = 3;
    wish.vehicle = "ustnk_m1a2";
    full.wishes.push_back(wish);
    SetState set;                           // docs/squads.md, "What he asks for"
    set.squad = 3;
    set.what = "artillery";
    set.notches = { -1, 40, 3 };
    full.sets.push_back(set);
    PersonalState personal;                 // docs/squads.md: a player is told alone, as a bot is
    personal.player = 7;
    personal.job = JobHold;
    personal.x = -120;
    personal.z = 45;
    full.personal.push_back(personal);
    own.asset = 6;
    own.left = own.whole = 0;
    own.charges = -1;
    own.why = "";
    full.owns.push_back(own);
    timer.asset = AssetDrone;
    timer.left = 12;
    timer.whole = 35;
    full.timers.push_back(timer);
    SquadState one;
    one.squad = 4;
    one.job = JobRepair;
    one.progress = ProgressEngaged;
    one.target = "our satellite";
    one.metres = 90;
    one.seconds = 30;
    full.squads.push_back(one);
    BotState bot;
    bot.player = 217;
    bot.stance = StanceFollow;
    bot.role = 4;
    full.bots.push_back(bot);
    AdviceState advice;
    advice.number = 12;
    advice.squad = 4;
    advice.job = JobTake;
    advice.target = "Main_Entrance";
    advice.why = "free";
    advice.left = 40;
    full.advice.push_back(advice);
    RepairState repair;
    repair.player = 217;
    repair.metres = 95;
    repair.seconds = 24;
    full.repairs.push_back(repair);
    DownState down;
    down.player = 7;
    down.seconds = 12;
    full.downs.push_back(down);
    full.measured = true;
    full.jam.map = full.jam.camera = true;
    ZoneState zone;
    zone.id = 7;
    zone.x = -120;
    zone.z = 340;
    zone.radius = 100;
    zone.left = 22;
    zone.effect = "both";
    zone.squad = 3;
    full.zones.push_back(zone);
    zone.effect = "look";
    zone.mode = "cone";
    zone.heading = 270;
    full.zones.push_back(zone);
    zone.mode.clear();
    zone.heading = 0;
    zone.end = "back";
    CHECK(route::read("w10/20/-30/40/50/60", zone.way));
    full.zones.push_back(zone);
    zone.way.clear();
    zone.end.clear();
    zone.other = true;
    zone.left = -1;
    zone.effect = "";
    zone.squad = 0;
    full.zones.push_back(zone);
    LandingState land;
    land.group = 201;
    land.squad = 4;
    land.x = -310;
    land.z = 95;
    land.radius = 25;
    land.places = 6;
    land.left = 44;
    full.landings.push_back(land);
    ShipState ship;
    ship.id = 3;
    ship.asset = 7;
    ship.x = -1200;
    ship.z = 800;
    ship.high = 250;
    ship.wide = 600;
    ship.angle = 730;
    ship.speed = 70;
    ship.left = 51;
    ship.guns = ship.aims = true;
    ship.aimX = -1180;
    ship.aimZ = 790;
    full.ships.push_back(ship);
    ship = ShipState();
    ship.id = 4;
    ship.wide = 500;
    full.ships.push_back(ship);
    Refusal refusal;
    refusal.what = "squad";
    refusal.why = "rank";
    full.refusals.push_back(refusal);
    const std::string text = write(full);
    State back;
    CHECK(!back.speaks && read(text, back) && back.speaks && write(back) == text);
    CHECK(back.posts.size() == 1 && back.posts[0].health == 22 && back.squads[0].target == "our_satellite" && back.squads[0].why == "-");
    CHECK(back.bots[0].player == 217 && back.advice[0].left == 40 && back.refusals[0].why == "rank" && back.assist == 3 && back.botCommands);
    CHECK(back.owns.size() == 2 && back.owns[0].asset == 5 && back.owns[0].charges == 2 && back.owns[0].why == "cooldown" && back.owns[1].charges == -1 && back.owns[1].why.empty());
    CHECK(back.drops.size() == 1 && back.drops[0].place == 2 && back.drops[0].left == 134 && back.drops[0].remain == 1 && back.drops[0].why == "cooldown" && back.wishes.size() == 1
          && back.wishes[0].squad == 3 && back.wishes[0].vehicle == "ustnk_m1a2");
    CHECK(back.sets.size() == 1 && back.sets[0].squad == 3 && back.sets[0].what == "artillery" && back.sets[0].notches == set.notches);
    CHECK(back.personal.size() == 1 && back.personal[0].player == 7 && back.personal[0].job == JobHold && back.personal[0].x == -120 && back.personal[0].z == 45);
    CHECK(back.measured && back.jam.map && !back.jam.lock && back.jam.camera && back.zones.size() == 4);
    CHECK(back.zones[1].mode == "cone" && back.zones[1].heading == 270 && back.zones[0].mode.empty() && back.zones[2].mode.empty() && back.zones[3].mode.empty());
    CHECK(back.zones[2].way.size() == 3 && back.zones[2].end == "back" && back.zones[2].way[1].x == -30.0f && back.zones[1].way.empty() && back.zones[3].way.empty() && back.zones[3].end.empty());
    {
        float x = 1.0f, z = 2.0f, metres = 3.0f;
        CHECK(!droneCircle(back.zones, x, z, metres) && x == 1.0f && z == 2.0f && metres == 3.0f);         // none of them is the drone of the game
        std::vector<ZoneState> over(1);
        over[0].id = kDroneZone;
        over[0].x = 100;
        over[0].z = -50;
        over[0].radius = 200;
        over[0].effect = "look";
        CHECK(droneCircle(over, x, z, metres) && x == 100.0f && z == -50.0f && metres == 200.0f);
        over[0].mode = "cone";
        over[0].heading = 90;
        CHECK(droneCircle(over, x, z, metres) && std::fabs(metres - 122.08f) < 0.1f && std::fabs(x - 222.08f) < 0.1f && std::fabs(z + 50.0f) < 0.01f);
        // The three corners of the cone lie on it: the drone itself, and the two ends of the arc.
        const float left = (90.0f - kConeHalf) * 3.14159265f / 180.0f;
        CHECK(std::fabs(std::sqrt((x - 100.0f) * (x - 100.0f) + (z + 50.0f) * (z + 50.0f)) - metres) < 0.01f);
        const float ex = 100.0f + 200.0f * std::sin(left) - x, ez = -50.0f + 200.0f * std::cos(left) - z;
        CHECK(std::fabs(std::sqrt(ex * ex + ez * ez) - metres) < 0.05f);
        State flies, arrives;                   // and what the server says of it comes through whole
        flies.speaks = true;
        flies.zones = over;
        CHECK(read(write(flies), arrives) && arrives.zones.size() == 1 && droneCircle(arrives.zones, x, z, metres) && arrives.zones[0].mode == "cone" && arrives.zones[0].heading == 90);
        over[0].other = true;
        CHECK(!droneCircle(over, x, z, metres));
    }
    CHECK(!back.zones[0].other && back.zones[0].x == -120 && back.zones[0].left == 22 && back.zones[0].effect == "both" && back.zones[0].squad == 3);
    CHECK(back.zones[3].other && back.zones[3].left == -1 && back.zones[3].effect.empty() && !back.zones[2].other);
    CHECK(back.landings.size() == 1 && back.landings[0].group == 201 && back.landings[0].squad == 4 && back.landings[0].x == -310 && back.landings[0].places == 6 && back.landings[0].left == 44);
    CHECK(back.ships.size() == 2 && back.ships[0].asset == 7 && back.ships[0].aims && back.ships[0].x == -1200 && back.ships[0].z == 800 && back.ships[0].angle == 730 && back.ships[0].guns && back.ships[0].aimZ == 790
          && back.ships[1].asset == 0 && !back.ships[1].aims && !back.ships[1].guns);
    CHECK(read(text + "land 0 1 2 3 4 5 6\nland 201 1 2 3 4 0 6\nland 201 1 2\nship 5 7 12 1 2 3 4 5 1 1 7/8\nship 5 7 1/2 1 0 3 4 5 1 1 7/8\nship 5 7 1/2 1 9 3 4 5 1 1 7\n", back) && write(back) == text);
    CHECK(!read(std::string("hello"), back) && back.speaks);                // no state: nothing changes
    CHECK(read(text + "weather rain 4\nsquad x\nasset moon 1 2 3\nbot 5\n", back) && write(back) == text);     // from a newer server, or garbled
    CHECK(read(std::string("v 2\n"), back) && back.speaks && back.posts.empty() && !back.jam.map && back.zones.empty() && back.landings.empty() && back.ships.empty() && !back.measured);
}

int main()
{
    ranks();
    round();
    plans();
    endings();
    leaders();
    posts();
    offers();
    strikes();
    rides();
    flights();
    landings();
    post();
    orders();
    states();
    std::printf("bot_commander: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
