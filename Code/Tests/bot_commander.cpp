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
    go.kind = MissionTake;                                  // a mere place
    go.men = 1;
    go.there = 0.0;
    CHECK(says(judge(go), OutcomeDone, "there"));
}

static void strikes()
{
    StrikeRules rules;
    StrikeFacts facts;
    CHECK(strikeWorth(facts, rules) == 0.0f);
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
    facts.friendly = 59.0f;
    CHECK(strikeWorth(facts, rules) == 0.0f);               // never on ours, whoever asks
    CHECK(flat(ahead(at(0, 0), at(5, 0), 12.0f), at(30, 0)) < 0.01f && flat(ahead(at(0, 0), at(5, 0), 2.0f), at(10, 0)) < 0.01f);
    CHECK(beside(at(10, 5), at(0, 0), at(20, 0)) == 5.0f && beside(at(-3, 4), at(0, 0), at(20, 0)) == 5.0f && beside(at(3, 4), at(0, 0), at(0, 0)) == 5.0f);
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
    CHECK(!isAway(29.0) && isAway(31.0));
}

static bool order(const char* line, command::Order& one) { return command::read(std::string(line), one); }

static void orders()
{
    using namespace command;
    static const char* const good[] = {"bot 217 take 120.5/153.2/-26.7", "bot 217 repair 4012", "bot 217 none", "bot 3 follow", "squad 4 hold 1.0/2.0/3.0",
                                       "stance all regroup", "stance 217 hold", "role 217 4", "role 217 free", "role all 0", "advice 12 yes", "advice 12 no",
                                       "first satellite", "keep 217 yes", "keep all no", "asset artillery 1.0/2.0/3.0", "asset scan",
                                      "asset tomahawk 1.0/2.0/3.0", "asset tomahawk 1.0/2.0/3.0 1,0,2", "asset scan 2", "asset drone 1.0/2.0/3.0 0",
                                      "asset jammer s3", "asset jammer s3 1,0,2"};
    for (std::size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
    {
        Order one, again;
        CHECK(order(good[i], one));
        CHECK(order(write(one).c_str(), again) && write(again) == write(one) && write(one) == good[i]);
    }
    static const char* const bad[] = {"", "bot", "bot 217", "bot 217 take", "bot -4 take 1/2/3", "bot x take 1/2/3", "bot 217 take 1/2", "bot 217 take 1/2/3/4",
                                      "bot 217 take nan/2/3", "bot 217 take 1e9/2/3", "bot 217 fly 1/2/3", "bot 217 take 70000", "stance 217 dance", "role 217 7",
                                      "role 217 -1", "advice x yes", "advice 3 maybe", "first moon", "asset artillery", "asset Bomb! 1/2/3", "asset bomb", "asset bomb 1", "asset bomb 1/2/3 ,", "asset bomb 1/2/3 1,x", "asset bomb 1/2/3 9", "asset bomb 1/2/3 1,1,1,1,1",
                                     "asset aname_that_is_far_too_long 1/2/3", "keep 1 perhaps", "lines 1 2 3", "asset jammer s0", "asset jammer s12 1", "asset jammer x3",
                                      "squad all take 1/2/3"};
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
    zone.other = true;
    zone.left = -1;
    zone.effect = "";
    zone.squad = 0;
    full.zones.push_back(zone);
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
    CHECK(back.measured && back.jam.map && !back.jam.lock && back.jam.camera && back.zones.size() == 2);
    CHECK(!back.zones[0].other && back.zones[0].x == -120 && back.zones[0].left == 22 && back.zones[0].effect == "both" && back.zones[0].squad == 3);
    CHECK(back.zones[1].other && back.zones[1].left == -1 && back.zones[1].effect.empty());
    CHECK(!read(std::string("hello"), back) && back.speaks);                // no state: nothing changes
    CHECK(read(text + "weather rain 4\nsquad x\nasset moon 1 2 3\nbot 5\n", back) && write(back) == text);     // from a newer server, or garbled
    CHECK(read(std::string("v 2\n"), back) && back.speaks && back.posts.empty() && !back.jam.map && back.zones.empty() && !back.measured);
}

int main()
{
    ranks();
    round();
    plans();
    endings();
    strikes();
    flights();
    post();
    orders();
    states();
    std::printf("bot_commander: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
