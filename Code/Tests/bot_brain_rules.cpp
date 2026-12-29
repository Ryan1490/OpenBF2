// Rules and contracts of the bots' brain (docs/bot-brain.md): nothing of the engine runs here.
// cl /nologo /EHsc /std:c++14 /MD /W4 Code/Tests/bot_brain_rules.cpp

#include <cstdio>
#include <cstring>

#include "../BF2/AI/AIDLL/AI/Brain/CrossingRules.h"
#include "../BF2/AI/AIDLL/AI/Brain/BrainContracts.h"
#include "../BF2/AI/AIDLL/AI/Brain/CrewRules.h"
#include "../BF2/AI/AIDLL/AI/Brain/TacticRules.h"
#include "../BF2/AI/AIDLL/AI/Brain/WaySearch.h"

using namespace dice::hfe;
using namespace dice::hfe::ai::brain;

static int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static bool close(float a, float b, float by = 0.01f) { return std::fabs(a - b) <= by; }
static Vec3 at(float x, float z) { const Vec3 v = {x, 0.0f, z}; return v; }

static void scores()
{
    CHECK(close(curve(5.0f, 0.0f, 10.0f), 0.5f));
    CHECK(close(curve(5.0f, 10.0f, 0.0f), 0.5f) && curve(-3.0f, 0.0f, 10.0f) == 0.0f && curve(30.0f, 0.0f, 10.0f) == 1.0f);
    CHECK(curve(5.0f, 0.0f, 10.0f, 2.0f) < 0.3f);
    CHECK(curve(1.0f, 2.0f, 2.0f) == 0.0f && curve(2.0f, 2.0f, 2.0f) == 1.0f);
    const float all[] = {0.8f, 0.8f, 0.8f, 0.8f};
    CHECK(together(all) > 0.8f * 0.8f * 0.8f * 0.8f && together(all) < 0.8f);
    const float none[] = {0.9f, 0.0f, 1.0f};
    CHECK(together(none) == 0.0f);
}

static void arbiter()
{
    std::vector<Option> options;
    CHECK(pick(options, -1, 0.1f, 0.2f) == -1);
    const Option watch = {1, LevelRest, 0.9f}, hold = {2, LevelTask, 0.5f}, revive = {3, LevelOpportunity, 1.0f};
    const Option hide = {4, LevelSurvive, 0.15f};
    options.push_back(watch);
    options.push_back(hold);
    options.push_back(revive);
    options.push_back(hide);
    CHECK(options[pick(options, -1, 0.1f, 0.2f)].action == 2);          // the task beats the opportunity
    CHECK(options[pick(options, 4, 0.1f, 0.2f)].action == 4);           // what runs is kept a little longer
    options[3].score = 0.3f;
    CHECK(options[pick(options, 2, 0.1f, 0.2f)].action == 4);           // survival beats the task
    options[3].score = options[1].score = 0.0f;
    CHECK(options[pick(options, -1, 0.1f, 0.2f)].action == 3);
    const Option other = {5, LevelOpportunity, 0.95f};
    options.push_back(other);
    CHECK(options[pick(options, 5, 0.1f, 0.2f)].action == 5);           // no swinging between close scores
}

static void pressure()
{
    Pressure p;
    CHECK(p.at(10.0, 2.0f) == 0.0f);
    p.add(0.8f, 10.0, 2.0f);
    CHECK(close(p.at(12.0, 2.0f), 0.4f) && close(p.at(14.0, 2.0f), 0.2f));
    p.add(0.9f, 10.0, 2.0f);
    CHECK(p.value == 1.0f);
    CHECK(shotPressure(0.5f, false) > shotPressure(6.0f, false) && shotPressure(12.0f, false) == 0.0f);
    CHECK(shotPressure(0.0f, true) > shotPressure(0.5f, false));
}

static void shells()
{
    CHECK(diveTime(60.0f, 8.0f, 30.0f, 5.0f) == 0.0f);
    CHECK(diveTime(5.0f, 8.0f, 30.0f, 5.0f) > diveTime(25.0f, 8.0f, 30.0f, 5.0f));
    CHECK(diveTime(25.0f, 8.0f, 30.0f, 5.0f) > 2.0f && diveTime(0.0f, 8.0f, 30.0f, 5.0f) <= 5.01f);
    CHECK(diveTime(35.0f, 20.0f, 30.0f, 5.0f) > 0.0f);                  // a big shell reaches further
    CHECK(throwsDown(8.0f, 6.0f, false) && !throwsDown(20.0f, 8.0f, false) && throwsDown(20.0f, 8.0f, true));
    CHECK(throwsDown(22.0f, 20.0f, false));

    // Artillery: the shells of one salvo count together, whatever they are scattered by, and another salvo is another place.
    {
        Barrage salvo;
        const Vec3 one = {100.0f, 0.0f, 100.0f}, two = {140.0f, 0.0f, 100.0f}, far = {400.0f, 0.0f, 100.0f};
        CHECK(!salvo.takes(one, 10.0));
        salvo.add(one, 10.0, 15.0f);
        CHECK(!salvo.lasts(11.0));                                                              // one shell of that size may be a tank's
        Barrage big;
        big.add(one, 10.0, 40.0f);
        CHECK(big.lasts(11.0));                                                                 // nothing else is that big
        CHECK(salvo.takes(two, 13.0) && !salvo.takes(far, 13.0) && !salvo.takes(two, 30.0));
        salvo.add(two, 13.0, 15.0f);
        CHECK(std::fabs(salvo.middle.x - 120.0f) < 0.1f && salvo.shells == 2);
        // While it lasts nobody goes in: not to a place there, and not through it.
        CHECK(salvo.lasts(20.0) && !salvo.lasts(23.0));
        const Vec3 middle = {0.0f, 0.0f, 0.0f}, outside = {110.0f, 0.0f, 0.0f}, beyond = {-200.0f, 0.0f, 0.0f}, away = {200.0f, 0.0f, 0.0f}, inside = {20.0f, 0.0f, 0.0f};
        CHECK(entersBarrage(outside, inside, middle, 75.0f) && entersBarrage(outside, beyond, middle, 75.0f) && !entersBarrage(outside, away, middle, 75.0f));
        CHECK(!entersBarrage(inside, away, middle, 75.0f));                                     // he is in it: out, whichever way
        const Vec3 farOff = {260.0f, 0.0f, 0.0f};
        CHECK(!entersBarrage(farOff, inside, middle, 75.0f));                                   // there is time until he gets there
        // The first one close by knocks him down; then he runs, and nothing makes him lie down again: that is what killed them.
        CHECK(barrageFlat(8.0f, true) > 0.0f && barrageFlat(8.0f, true) <= 0.5f && barrageFlat(30.0f, true) == 0.0f && barrageFlat(8.0f, false) == 0.0f);
        // Its middle moves with each shell. Whoever runs goes on until he is well out, and whoever has got out is not in it again for a step.
        CHECK(barrageReach(true, 1000.0, 75.0f) > 82.0f && barrageReach(false, 1000.0, 75.0f) == 75.0f && barrageReach(false, 2.0, 75.0f) < 65.0f && barrageReach(false, 30.0, 75.0f) == 75.0f);
        // To turn round costs him more than a few steps, wherever he goes: 389 of 782 times he ran back within a second.
        {
            Spot ahead, behind;
            ahead.hidesCrouched = behind.hidesCrouched = ahead.solid = behind.solid = true;
            ahead.threat = behind.threat = 60.0f;
            ahead.way = 14.0f;
            behind.way = 4.0f;
            behind.turn = 1.0f;
            CHECK(spotScore(ahead, PurposeRefuge) > spotScore(behind, PurposeRefuge));
            ahead.way = 32.0f;
            CHECK(spotScore(ahead, PurposeRefuge) < spotScore(behind, PurposeRefuge));              // but not at any price
            ahead.way = behind.way = 20.0f;
            ahead.wanted = behind.wanted = ahead.advance = behind.advance = 30.0f;
            CHECK(spotScore(ahead, PurposeBound) > 1.2f * spotScore(behind, PurposeBound));
        }
        // Somebody right behind him while he runs: he looks over one shoulder, not over both in turn.
        float side = 0.0f, least = 10.0f, furthest = -10.0f;
        for (int i = 0; i < 60; ++i)
        {
            const float looks = turnedTo(0.0f, i & 1 ? 3.1f : -3.1f, 1.0f, side);
            least = std::min(least, looks);
            furthest = std::max(furthest, looks);
        }
        CHECK(furthest - least < 0.01f && std::fabs(std::fabs(least) - 1.0f) < 0.01f);
        side = 1.0f;
        CHECK(turnedTo(0.0f, -0.5f, 1.0f, side) == -0.5f && side == -1.0f && turnedTo(0.0f, 2.0f, 1.0f, side) == 1.0f);
        // His eyes follow a turn of his way within a quarter of a second, and make nothing of a way that flickers.
        float eased = 0.0f, flicker = 0.0f, wild = 0.0f;
        for (int i = 0; i < 8; ++i)
            eased = eases(eased, 1.0f, 1.0f / 30.0f);
        for (int i = 0; i < 60; ++i)
        {
            const float before = flicker;
            flicker = eases(flicker, i & 1 ? 0.2f : -0.2f, 1.0f / 30.0f);
            wild = std::max(wild, std::fabs(flicker - before));
        }
        CHECK(eased > 0.85f && wild < 0.11f && std::fabs(wrapped(eases(3.1f, -3.1f, 1.0f) + 3.1f)) < 0.01f);
        // A glance to the side: no jerk, nothing past it and back, and soon there; also across the seam at 180 degrees.
        for (int way = 0; way < 2; ++way)
        {
            Turn head;
            const float from = way ? 3.0f : 0.0f, to = way ? wrapped(3.0f + 0.7f) : 0.7f;
            head.follow(0.0, from, from, 0.2f, 4.5f);
            float before = from, jerk = 0.0f, past = 0.0f, there = 0.0f;
            for (int i = 1; i <= 30; ++i)
            {
                const float yaw = head.follow(i / 30.0, before, to, 0.2f, 4.5f);
                jerk = std::max(jerk, std::fabs(wrapped(yaw - before)));
                past = std::max(past, wrapped(yaw - to));
                if (there == 0.0f && std::fabs(wrapped(yaw - to)) < 0.07f)
                    there = i / 30.0f;
                before = yaw;
            }
            CHECK(jerk < 0.15f && past < 0.01f && there > 0.2f && there < 0.6f);
        }
        // Something else has turned him meanwhile: on from where he looks.
        Turn head;
        head.follow(0.0, 0.0f, 0.0f, 0.2f, 4.5f);
        CHECK(std::fabs(head.follow(1.0 / 30.0, 1.5f, 1.5f, 0.2f, 4.5f) - 1.5f) < 0.01f);
        // At a cover: a glance when it is quiet; time to get behind it and look when they shoot at him; longer when he sees one.
        CHECK(pauseAt(0.6f, 0.5f, false, false, false) < 1.3 && pauseAt(0.6f, 0.5f, false, false, true) > 2.2 && pauseAt(0.6f, 0.5f, false, false, true) < 3.2);
        CHECK(pauseAt(0.6f, 0.5f, false, true, true) > pauseAt(0.6f, 0.5f, false, false, true) && pauseAt(0.6f, 0.9f, false, false, true) > pauseAt(0.6f, 0.1f, false, false, true));
        // Where nobody walks on: down more than some stairs go.
        CHECK(isDrop(1.2f, 4.0f) && isDrop(2.4f, 2.57f) && !isDrop(2.4f, 1.9f) && !isDrop(1.2f, 1.0f) && !isDrop(2.4f, -1.0f));
        // A cliff is one for everybody; the steepest stairs of a wall are none.
        CHECK(isCliff(1.2f, 4.0f) && isCliff(2.4f, 6.0f) && !isCliff(1.2f, 1.7f) && !isCliff(2.4f, 3.2f) && !isCliff(2.4f, 0.0f));
        // A launcher and a tank: a shot at once when it looks elsewhere, is far, or he has something before him; not face to face in the open.
        CHECK(strikesNow(false, 30.0f, false) && strikesNow(true, 90.0f, false) && strikesNow(true, 30.0f, true) && !strikesNow(true, 30.0f, false));
        // Behind his cover he comes out for it after a moment: sooner when it does not aim at him, and when he is bold.
        CHECK(outForTank(true, 0.5f) > outForTank(false, 0.5f) + 0.5 && outForTank(true, 0.9f) < outForTank(true, 0.1f) && outForTank(true, 0.0f) < 4.0);
        // Where one goes with a launcher: in reach, with a view, from its side or its back rather than before its gun, and with something to kneel behind.
        Spot ambush;
        ambush.view = ambush.solid = ambush.hidesCrouched = true;
        ambush.way = 15.0f;
        ambush.threat = ambush.gun = 50.0f;
        ambush.reach = 115.0f;
        ambush.aside = 1.0f;
        const float behind = spotScore(ambush, PurposeAmbush);
        ambush.aside = 0.0f;
        CHECK(behind > 1.5f * spotScore(ambush, PurposeAmbush) && spotScore(ambush, PurposeAmbush) > 0.0f);
        ambush.aside = 1.0f;
        ambush.hidesCrouched = false;
        CHECK(behind > 1.2f * spotScore(ambush, PurposeAmbush));
        ambush.hidesCrouched = true;
        ambush.gun = 112.0f;
        CHECK(spotScore(ambush, PurposeAmbush) == 0.0f);                // too far for it
        ambush.gun = 50.0f;
        ambush.view = false;
        CHECK(spotScore(ambush, PurposeAmbush) == 0.0f);
        // How far round its gun he is: 0 before it, 1 behind it.
        CHECK(roundGun(1.0f, 0.0f, 50.0f, 0.0f) < 0.01f && roundGun(1.0f, 0.0f, -50.0f, 0.0f) > 0.99f && std::fabs(roundGun(1.0f, 0.0f, 0.0f, 50.0f) - 0.7f) < 0.05f);
        // With a charge for a vehicle: he sets out when its gun is elsewhere, and once he runs he goes through with it.
        CHECK(plantsNow(false, false, 40.0f, 0.2f, 45.0f) && !plantsNow(false, true, 40.0f, 0.2f, 45.0f) && plantsNow(false, true, 10.0f, 0.2f, 45.0f));
        CHECK(plantsNow(true, true, 25.0f, 0.7f, 45.0f) && !plantsNow(true, true, 40.0f, 0.2f, 45.0f) && plantsNow(true, false, 60.0f, 0.7f, 45.0f) && !plantsNow(true, false, 90.0f, 0.2f, 45.0f));
        CHECK(!plantsNow(true, false, 20.0f, 0.95f, 45.0f));
        // Who lays a mine lets himself be kept from it by somebody near or by fire, not by one he sees a hundred metres off; least when it is in his hand.
        CHECK(!keptFrom(false, 110.0f, 90.0f, 0.1f) && keptFrom(false, 30.0f, 200.0f, 0.0f) && keptFrom(false, -1.0f, 25.0f, 0.0f) && keptFrom(false, -1.0f, 1000.0f, 0.6f));
        CHECK(!keptFrom(true, 30.0f, 30.0f, 0.4f) && keptFrom(true, 12.0f, 12.0f, 0.0f));
        // Two with a launcher for each tank they know of, a quarter of the side at most; none without one.
        CHECK(huntersWanted(0, 12, 2.0f) == 0 && huntersWanted(1, 12, 2.0f) == 2 && huntersWanted(3, 12, 2.0f) == 3 && huntersWanted(6, 32, 2.0f) == 8 && huntersWanted(2, 12, 0.0f) == 0);
        // Stunned, he gropes about: to both sides of where he looked, never round and round. The body follows the look.
        float faces = 1.0f, most = 0.0f;
        Swings blind;
        bool spun = false;
        for (int i = 0; i < 600; ++i)
        {
            const float to = gropes(1.0f, 7, i / 60.0);
            faces += std::max(-0.12f, std::min(to - faces, 0.12f));
            most = std::max(most, std::fabs(faces - 1.0f));
            spun = spun || blind.add(i / 60.0, faces) == Swings::Spun;
        }
        CHECK(most <= 0.71f && !spun);
        // What the statistics call a turn round himself, and a gun that shakes.
        Swings round, shaky, calm;
        int spins = 0, shakes = 0, none = 0;
        for (int i = 0; i < 120; ++i)
        {
            spins += round.add(i / 60.0, std::remainder(i * 0.08f, 2.0f * kPi)) == Swings::Spun;
            shakes += shaky.add(i / 60.0, i & 2 ? 0.02f : 0.0f) == Swings::Shook;
            none += calm.add(i / 60.0, 0.4f * std::sin(i / 60.0f * 2.0f)) != Swings::None;
        }
        CHECK(spins == 1 && shakes >= 1 && none == 0);
        // Pinned where only lying hides him, he crawls the last metres to cover; he does not get up for a moment without fire.
        PostureInput pinned;
        pinned.moving = pinned.hiddenProne = true;
        pinned.threat = 60.0f;
        pinned.pressure = 0.6f;
        pinned.toGo = 9.0f;
        CHECK(posture(pinned, PostureRules()) == Prone);
        pinned.toGo = 30.0f;
        CHECK(posture(pinned, PostureRules()) == Standing);             // that far he runs
        pinned.toGo = 9.0f;
        pinned.pressure = 0.2f;
        CHECK(posture(pinned, PostureRules()) == Standing);
        pinned.lies = true;
        CHECK(posture(pinned, PostureRules()) == Prone);
        pinned.armour = true;
        CHECK(posture(pinned, PostureRules()) == Standing);
        pinned.armour = false;
        pinned.hiddenCrouched = true;
        CHECK(posture(pinned, PostureRules()) == Crouching);
        // Along something low under heavy fire: on his belly for a few metres, bent when it is less.
        pinned.lies = false;
        pinned.toGo = 6.0f;
        pinned.pressure = 0.8f;
        CHECK(posture(pinned, PostureRules()) == Prone);
        pinned.pressure = 0.5f;
        CHECK(posture(pinned, PostureRules()) == Crouching);
        pinned.pressure = 0.8f;
        pinned.hiddenStanding = true;
        CHECK(posture(pinned, PostureRules()) == Standing);             // a wall: he runs
        // Down under heavy fire, up again once it has let up for good; and nobody goes down a few steps before the cover he runs to.
        CHECK(ducksFrom(0.4f, false) > ducksFrom(0.4f, true) + 0.15f && ducksOnWay(-1.0f) && ducksOnWay(15.0f) && !ducksOnWay(5.0f));
        // A tank on his way: he turns back for one that aims at him, or is upon him; one far off that looks elsewhere he keeps an eye on.
        CHECK(mindsTank(true, 120.0f, true) && mindsTank(false, 30.0f, true) && !mindsTank(false, 90.0f, true) && mindsTank(false, 90.0f, false));
        // Cover ahead that is not far he makes for, also under its gun; under fire only the last steps.
        CHECK(runsOn(20.0f, 0.5f) && runsOn(30.0f, 0.0f) && !runsOn(30.0f, 0.5f) && !runsOn(45.0f, 0.0f));
        // A new order while he is on his way: he goes on for a moment, unless he is shot at or has as good as arrived.
        CHECK(goesOnFirst(1.0, 12.0f, 0.0f) && !goesOnFirst(4.0, 12.0f, 0.0f) && !goesOnFirst(1.0, 12.0f, 0.5f) && !goesOnFirst(1.0, 1.0f, 0.0f));
        // A roof near by before a long run in the open.
        CHECK(takesRoof(8.0f, 50.0f) && !takesRoof(12.0f, 14.0f));
    }
}

static void postures()
{
    const PostureRules rules;
    PostureInput in;
    CHECK(posture(in, rules) == Standing);
    in.still = 5.0f;
    CHECK(posture(in, rules) == Crouching);
    in.moving = true;
    in.toGo = 60.0f;
    CHECK(posture(in, rules) == Standing);
    in.threat = 60.0f;                                                  // in the open under threat: upright, he runs
    in.toGo = 8.0f;
    in.pressure = 0.9f;
    CHECK(posture(in, rules) == Standing);
    in.hiddenCrouched = true;                                           // the last metres behind a low wall: bent
    CHECK(posture(in, rules) == Crouching);
    in.toGo = 30.0f;                                                    // a long way behind it: he runs all the same
    CHECK(posture(in, rules) == Standing);
    in.moving = false;
    in.threat = 80.0f;
    in.hiding = true;
    in.hiddenProne = true;
    in.pressure = 0.3f;
    CHECK(posture(in, rules) == Crouching);
    in.pressure = 0.95f;
    CHECK(posture(in, rules) == Prone);
    in.armour = true;                                                   // nobody lies down before a tank
    CHECK(posture(in, rules) == Crouching);
    in.armour = in.hiding = in.hiddenCrouched = in.hiddenProne = false;
    in.pressure = 0.5f;
    CHECK(posture(in, rules) == Prone);                                 // nothing to hide behind, far away
    in.armour = true;
    CHECK(posture(in, rules) == Crouching);
    in.armour = false;
    in.threat = 20.0f;
    CHECK(posture(in, rules) == Crouching);

    CHECK(firingPosture(12.0f, false, false, false, 3.0f, rules) == Standing);
    CHECK(firingPosture(12.0f, true, false, false, 3.0f, rules) == Crouching);
    CHECK(firingPosture(50.0f, false, false, false, 3.0f, rules) == Crouching);
    CHECK(firingPosture(50.0f, false, true, false, 3.0f, rules) == Prone);          // a machine gun lies down sooner
    CHECK(firingPosture(90.0f, false, false, false, 3.0f, rules) == Prone);
    CHECK(firingPosture(90.0f, false, false, true, 3.0f, rules) == Crouching);      // not before a tank
    CHECK(firingPosture(90.0f, false, false, false, 0.2f, rules) == Crouching);     // not while he still runs
}

static void pace()
{
    const PaceRules rules;
    CHECK(hurries(20.0f, 1.0f, false, false, rules) && !hurries(4.0f, 1.0f, false, false, rules));
    CHECK(hurries(4.0f, 1.0f, true, false, rules) && !hurries(2.0f, 1.0f, true, true, rules));
    CHECK(hurries(20.0f, 0.5f, true, false, rules) && !hurries(20.0f, 0.5f, false, false, rules));      // no hopping
    CHECK(!hurries(20.0f, 0.2f, true, false, rules) && hurries(20.0f, 0.2f, true, true, rules));        // his last breath
    CHECK(!hurries(20.0f, 0.0f, true, true, rules));
}

static void eyes()
{
    CHECK(close(wrapped(3.5f * kPi), -0.5f * kPi) && close(wrapped(-3.5f * kPi), 0.5f * kPi));
    CHECK(close(turnedTo(0.0f, 2.0f, 0.7f), 0.7f) && close(turnedTo(0.0f, -2.0f, 0.7f), -0.7f));
    CHECK(close(turnedTo(1.0f, 1.2f, 0.7f), 1.2f) && close(turnedTo(3.0f, -3.0f, 0.7f), 2.0f * kPi - 3.0f));
    int aside = 0, left = 0;
    for (int i = 0; i < 4000; ++i)
    {
        const float angle = glance(7, i * 0.1, 3.5f, 0.7f, 0.7f);
        CHECK(std::fabs(angle) <= 0.71f);
        aside += angle != 0.0f ? 1 : 0;
        left += angle < 0.0f ? 1 : 0;
        CHECK(std::fabs(sweep(7, i * 0.1, 2.0f, 0.9f)) <= 0.9f);
    }
    CHECK(aside > 4000 * 0.15f && aside < 4000 * 0.25f);                // one fifth of the time, to both sides
    CHECK(left > aside * 0.25f && left < aside * 0.75f);
    CHECK(glance(7, 0.0, 3.5f, 0.0f, 0.7f) == 0.0f);
}

static void cover()
{
    const float all[] = {1.0f, 1.0f, 1.0f}, first[] = {1.0f, 0.0f, 0.0f}, last[] = {0.0f, 0.0f, 1.0f};
    CHECK(coverFrom(all, 3) == 1.0f && coverFrom(all, 0) == 1.0f);
    CHECK(coverFrom(first, 3) > 0.5f && coverFrom(last, 3) < 0.2f);     // the most pressing counts most
    Spot spot;
    spot.way = 8.0f; spot.advance = 12.0f; spot.wanted = 15.0f; spot.view = spot.solid = true;
    Spot hidden = spot, partly = spot, open = spot;
    hidden.hidesCrouched = hidden.hidesProne = true;
    partly.cover = coverFrom(first, 3);
    open.cover = 0.0f;
    CHECK(spotScore(hidden, PurposeBound) > spotScore(partly, PurposeBound));
    CHECK(spotScore(partly, PurposeBound) > 1.5f * spotScore(open, PurposeBound) && spotScore(open, PurposeBound) > 0.0f);
    CHECK(spotScore(partly, PurposeRefuge) > 0.0f && spotScore(open, PurposeRefuge) == 0.0f);
}

static void spots()
{
    Spot good;
    good.way = 14.0f;
    good.advance = 12.0f;
    good.wanted = 15.0f;
    good.hidesCrouched = good.hidesProne = good.view = good.solid = true;
    Spot open = good;
    open.hidesCrouched = open.hidesProne = open.solid = false;
    CHECK(spotScore(good, PurposeBound) > 2.0f * spotScore(open, PurposeBound));
    Spot back = good;
    back.advance = -5.0f;
    CHECK(spotScore(back, PurposeBound) == 0.0f && spotScore(back, PurposeRefuge) > 0.3f);
    Spot far = good;
    far.way = 60.0f;                                                    // a long way round
    CHECK(spotScore(far, PurposeBound) < spotScore(good, PurposeBound));
    CHECK(spotScore(open, PurposeRefuge) == 0.0f);
    Spot behind = good;
    behind.turn = 1.0f;                     // he would have to turn round for it
    CHECK(spotScore(behind, PurposeBound) < spotScore(good, PurposeBound));
    CHECK(spotScore(behind, PurposeRefuge) < spotScore(good, PurposeRefuge) && spotScore(behind, PurposeRefuge) > 0.0f);
    Spot taken = good;
    taken.mate = 1.0f;
    CHECK(spotScore(taken, PurposeHold) == 0.0f);
    Spot blind = good;
    blind.view = false;
    CHECK(spotScore(blind, PurposeHold) < spotScore(good, PurposeHold));
    Spot high = good;
    high.height = 6.0f;
    CHECK(spotScore(high, PurposeHold) > spotScore(good, PurposeHold));
    Spot seen = good;
    seen.exposedWay = 1.0f;
    CHECK(spotScore(seen, PurposeBound) < spotScore(good, PurposeBound));
}

static void squad()
{
    const BoundRules rules;
    CHECK(elementOf(0, 4) == 0 && elementOf(1, 4) == 1 && elementOf(1, 1) == 0);
    CHECK(!boundOver(3, 1, 5.0, rules) && boundOver(3, 2, 5.0, rules) && !boundOver(3, 3, 1.0, rules));
    CHECK(boundOver(3, 0, 20.0, rules) && boundOver(0, 0, 0.0, rules));
    CHECK(close(sectorAngle(0, 6, 1.0f, false), 1.0f) && sectorAngle(1, 6, 1.0f, false) > 1.0f
          && sectorAngle(2, 6, 1.0f, false) < 1.0f);
    CHECK(std::fabs(sectorAngle(3, 4, 0.0f, true)) > 2.9f);             // one of them watches the rear

    std::vector<Vec3> route;
    route.push_back(at(0.0f, 0.0f));
    route.push_back(at(10.0f, 0.0f));
    route.push_back(at(10.0f, 20.0f));
    CHECK(close(routeLength(route), 30.0f));
    CHECK(close(routeAt(route, 15.0f).x, 10.0f) && close(routeAt(route, 15.0f).z, 5.0f));
    CHECK(close(routeAt(route, 99.0f).z, 20.0f) && close(routeAt(route, -3.0f).x, 0.0f));
    CHECK(close(routeProgress(route, at(12.0f, 6.0f)), 16.0f) && close(routeProgress(route, at(4.0f, -3.0f)), 4.0f));
}

static void weaponSays()
{
    const PostureRules rules;
    CHECK(firingPosture(15.0f, false, false, false, 3.0f, rules) == Standing);
    CHECK(firingPosture(15.0f, false, false, false, 3.0f, firedFrom(rules, Standing)) == Standing);
    CHECK(firingPosture(15.0f, false, false, false, 3.0f, firedFrom(rules, Crouching)) == Crouching);
    CHECK(firingPosture(80.0f, false, false, false, 3.0f, rules) == Prone);
    CHECK(firingPosture(80.0f, false, false, false, 3.0f, firedFrom(rules, Crouching)) == Crouching);
    CHECK(firingPosture(55.0f, false, false, false, 3.0f, rules) == Crouching);
    CHECK(firingPosture(55.0f, false, false, false, 3.0f, firedFrom(rules, Prone)) == Prone);
    CHECK(close(bestRange(5.0f, 105.0f, 60.0f), 65.0f) && bestRange(0.0f, 100.0f, 0.35f) == 0.0f && close(bestRange(0.0f, 50.0f, 300.0f), 50.0f));
    // Whom he can shoot goes before whom he has lost from sight, whatever that one is worth: a tank behind a house is no target.
    CHECK(goesBefore(true, 0.7f, false, 42.0f) && !goesBefore(false, 42.0f, true, 0.7f));
    CHECK(goesBefore(true, 2.0f, true, 1.0f) && !goesBefore(true, 1.0f, true, 2.0f) && goesBefore(false, 2.0f, false, 1.0f));
    // Further than the files of the mod say: from a rest, with a weapon that hits with its round and is made for it.
    CHECK(close(reaches(100.0f, true, true, 1.5f, 70.0f), 150.0f) && reaches(100.0f, false, true, 1.5f, 70.0f) == 100.0f);
    CHECK(reaches(100.0f, true, false, 1.5f, 70.0f) == 100.0f && reaches(55.0f, true, true, 1.5f, 70.0f) == 55.0f);
    CHECK(reaches(100.0f, true, true, 1.0f, 70.0f) == 100.0f && reaches(100.0f, true, true, 0.2f, 70.0f) == 100.0f);
    CHECK(roundsAt(9, 80.0f, 100.0f, false) == 9 && roundsAt(9, 130.0f, 100.0f, false) == 2 && roundsAt(1, 130.0f, 100.0f, false) == 1);
    CHECK(roundsAt(9, 130.0f, 100.0f, true) == 4);
    // At a gun that stands there: a while from when he sat down, or last saw somebody; not when he is being shot to pieces.
    CHECK(staysAtGun(3.0, -1.0, 12.0f, 0.0f) && !staysAtGun(13.0, -1.0, 12.0f, 0.0f) && staysAtGun(60.0, 4.0, 12.0f, 0.0f));
    CHECK(!staysAtGun(60.0, 30.0, 12.0f, 0.0f) && !staysAtGun(3.0, -1.0, 12.0f, 0.9f) && !staysAtGun(0.0, 0.0, 0.0f, 0.0f));
    CHECK(close(stopsWithin(90.0f, 20.0f), 24.0f) && stopsWithin(90.0f, 0.0f) == 90.0f && stopsWithin(90.0f, 200.0f) == 90.0f);
    CHECK(rangeSuits(30.0f, 0.0f) == 1.0f && rangeSuits(40.0f, 50.0f) == 1.0f && rangeSuits(100.0f, 50.0f) == 0.0f && rangeSuits(5.0f, 100.0f) < 0.05f);
    Spot spot;
    spot.hidesCrouched = spot.view = spot.solid = true;
    spot.way = 5.0f;
    const float good = spotScore(spot, PurposeHold);
    spot.suits = 0.0f;
    CHECK(spotScore(spot, PurposeHold) < good && spotScore(spot, PurposeHold) > good * 0.6f);
}

static void leader()
{
    TacticFacts facts;
    facts.members = 5;
    facts.left = 200.0f;
    CHECK(tacticFor(facts) == TacticStraight);                          // nobody there
    facts.defended = true;
    CHECK(tacticFor(facts) == TacticSupport);
    facts.members = 3;
    CHECK(tacticFor(facts) == TacticGather);
    facts.members = 1;
    CHECK(tacticFor(facts) == TacticStraight);
    facts.members = 5;
    facts.left = 30.0f;
    CHECK(tacticFor(facts) == TacticStraight);                          // already there

    CHECK(close(apartBy(3.0f, -3.0f), 0.2832f) && close(apartBy(0.5f, 0.5f), 0.0f) && close(apartBy(0.0f, 3.1416f), 3.1416f));
    DoorFacts door;
    door.straight = door.metres = 200.0f;
    const float straight = doorCost(door);
    CHECK(straight == 0.0f);
    door.seen = true;
    const float seen = doorCost(door);
    door.seen = false;
    door.metres = 230.0f;
    CHECK(doorCost(door) < seen);                                       // a little further, and out of their sight
    door.repelled = 0.3f;
    CHECK(doorCost(door) > seen);                                       // where the last ones died
    door.repelled = 4.0f;
    door.metres = 360.0f;
    CHECK(doorCost(door) >= 1e6f);                                      // too far round

    StartFacts start;
    StartRules rules;
    start.members = 5;
    CHECK(!starts(start, rules));
    start.there = 2;
    start.waited = 5.0f;
    CHECK(!starts(start, rules));
    start.there = 4;
    CHECK(starts(start, rules));
    start.armour = 8.0f;
    CHECK(!starts(start, rules));                                       // the tank is not there yet
    start.armour = 0.0f;
    CHECK(starts(start, rules));
    start.there = 2;
    start.waited = 13.0f;
    CHECK(starts(start, rules));                                        // the others do not come
    start.waited = 3.0f;
    start.pressed = true;
    CHECK(starts(start, rules));                                        // nobody waits under fire

    Orders orders;
    CHECK(!orders.top(10.0));
    orders.push(OrderGather, 10.0, 30.0);
    orders.push(OrderSecure, 12.0, 6.0);
    CHECK(orders.top(13.0) && orders.top(13.0)->kind == OrderSecure);
    CHECK(orders.top(19.0) && orders.top(19.0)->kind == OrderGather);   // back to what came before
    orders.push(OrderGather, 20.0, 5.0);
    CHECK(orders.top(24.0) && !orders.top(26.0) && !orders.has(OrderGather));

    // Something to fetch.
    SupplyNeed need;
    CHECK(!worthSupply(need, true, true, 0.0f));                        // he has enough
    need.ammo = 0.2f;
    CHECK(worthSupply(need, true, false, 50.0f) && !worthSupply(need, true, false, 100.0f) && !worthSupply(need, false, true, 5.0f));
    need.ammo = 0.0f;
    CHECK(worthSupply(need, true, false, 100.0f));                      // nothing left at all
    need.ammo = 1.0f;
    need.health = 0.1f;
    CHECK(worthSupply(need, false, true, 60.0f) && !worthSupply(need, true, false, 5.0f));

    // Out of what has taken too much: the original's shares without a line, its own line before the driver's, 0 for never.
    CHECK(close(getsOutBelow(-1.0f, -1.0f, true, 0.3f, 0.02f), 0.09f) && close(getsOutBelow(-1.0f, -1.0f, false, 0.3f, 0.02f), 0.3f));
    CHECK(close(getsOutBelow(-1.0f, 0.2f, false, 0.3f, 0.02f), 0.22f) && close(getsOutBelow(0.3f, 0.2f, false, 0.3f, 0.0f), 0.3f));
    CHECK(getsOutBelow(0.0f, 0.0f, true, 0.3f, 0.02f) == 0.0f && getsOutBelow(0.01f, 0.01f, true, 0.3f, -0.02f) > 0.0f);
    CHECK(close(getsInAbove(-1.0f, -1.0f, 0.3f), 0.4f) && close(getsInAbove(-1.0f, 0.15f, 0.3f), 0.4f) && close(getsInAbove(0.6f, 0.2f, 0.3f), 0.69f));
    CHECK(getsInAbove(1.0f, 1.0f, 0.3f) < 1.0f);                        // never one that nobody may get into
    for (int i = 1; i <= 20; ++i)                                       // whoever has just got in does not get out again for that
        for (int nerve = -1; nerve <= 1; ++nerve)
            CHECK(getsOutBelow(i * 0.05f, -1.0f, false, 0.3f, nerve * kNerves) + 0.04f < getsInAbove(i * 0.05f, -1.0f, 0.3f));

    // What stands in a passage.
    ClearFacts block;
    block.wreck = false;
    CHECK(clearsBy(block) == ClearMoves);
    block.wreck = true;
    block.mass = 1800.0f;
    block.own = 25000.0f;
    CHECK(clearsBy(block) == ClearPushes);
    block.vain = 5.0f;
    CHECK(clearsBy(block) == ClearYields);
    block.cannon = true;
    CHECK(clearsBy(block) == ClearShoots);
    block.friends = true;
    CHECK(clearsBy(block) == ClearWaits);
    block.vain = 0.0f;
    block.friends = false;
    block.mass = 25000.0f;
    CHECK(clearsBy(block) == ClearShoots);                              // tank against tank
    ClearFacts parked;                                                  // whole, and none of ours may get in: never shot at
    parked.wreck = parked.ours = false;
    parked.mass = 1800.0f;
    parked.own = 5000.0f;
    parked.cannon = true;
    CHECK(clearsBy(parked) == ClearPushes);
    parked.vain = 10.0f;
    CHECK(clearsBy(parked) == ClearYields);
    CHECK(savesBy(-1.0f, 0.0f, 100.0f, 0.0f) > 800.0f && savesBy(150.0f, 0.0f, 120.0f, 0.0f) == 30.0f);
}

static void rides()
{
    const RideRules rules;
    RideMind mind;
    RideFacts in;
    enterPhase(mind, RideGather, 0.0, "");
    in.time = 5.0;
    CHECK(!advance(in, rules, mind) && mind.phase == RideGather);
    in.time = 19.0;
    in.coming = true;
    CHECK(!advance(in, rules, mind));
    in.time = 21.0;
    in.coming = false;
    CHECK(!advance(in, rules, mind));                                   // he has been running until a moment ago
    in.time = 23.0;
    CHECK(advance(in, rules, mind) && mind.phase == RideOver);          // nobody has got to its wheel
    CHECK(!advance(in, rules, mind));

    // He waits for one who is under way, and no longer than that.
    enterPhase(mind, RideGather, 0.0, "");
    in.time = 1.0;
    in.driver = in.coming = true;
    in.awaited = 1;
    in.due = 20.0;
    CHECK(advance(in, rules, mind) && mind.phase == RideLoad);
    in.time = 5.5;
    CHECK(!advance(in, rules, mind));
    in.time = 10.0;
    in.coming = false;
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);
    in.coming = true;
    enterPhase(mind, RideLoad, 0.0, "");
    in.time = 12.5;
    CHECK(!advance(in, rules, mind));                                   // he should be there any moment
    in.time = 20.5;
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);
    enterPhase(mind, RideLoad, 0.0, "");
    in.due = 100.0;
    in.time = 25.0;
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);          // not for ever
    enterPhase(mind, RideLoad, 0.0, "");
    in.time = 1.0;
    in.pressed = true;
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);          // nor under fire
    in.pressed = false;
    in.awaited = 0;
    in.hopes = true;
    enterPhase(mind, RideLoad, 0.0, "");
    in.time = 9.0;
    CHECK(!advance(in, rules, mind));                                   // he is alone: a little longer
    in.time = 10.5;
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);
    in.hopes = false;
    in.time = 1.0;
    enterPhase(mind, RideLoad, 0.0, "");
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);          // nor for nobody
    enterPhase(mind, RideLoad, 0.0, "");
    in.waits = in.pressed = in.told = true;
    in.time = 500.0;
    CHECK(!advance(in, rules, mind) && mind.phase == RideLoad);         // whom his leader has sent into it stays there, until he hears where it goes
    in.waits = in.pressed = in.told = false;
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);

    // It stops, whoever is told to gets off, and what has no armour is left there.
    in.time = 30.0;
    in.there = true;
    CHECK(!advance(in, rules, mind));                                   // nobody knows yet where it goes
    in.hasStop = true;
    CHECK(advance(in, rules, mind) && mind.phase == RideUnload);
    in.leaving = 2;
    in.time = 34.0;
    CHECK(!advance(in, rules, mind));
    in.leaving = 0;
    CHECK(advance(in, rules, mind) && mind.phase == RideOver);
    enterPhase(mind, RideUnload, 30.0, "");
    in.leaving = 1;
    in.time = 39.0;
    CHECK(advance(in, rules, mind) && mind.phase == RideOver);          // one who does not get off holds nobody up
    enterPhase(mind, RideUnload, 30.0, "");
    in.leaving = 0;
    in.stays = true;
    CHECK(advance(in, rules, mind) && mind.phase == RidePost);
    CHECK(!advance(in, rules, mind));
    in.onward = true;
    CHECK(advance(in, rules, mind) && mind.phase == RideLoad);          // and takes along whoever is there

    // A car whose gunner covers those who take the flag: nobody at the wheel, and he does not take it before it goes on.
    enterPhase(mind, RideUnload, 30.0, "");
    in.stays = in.driver = in.onward = false;
    in.guard = true;
    in.leaving = 2;
    in.time = 32.0;
    CHECK(!advance(in, rules, mind));
    in.leaving = 0;
    CHECK(advance(in, rules, mind) && mind.phase == RidePost);
    in.time = 80.0;
    CHECK(!advance(in, rules, mind));
    in.onward = true;
    CHECK(advance(in, rules, mind) && mind.phase == RideGather);
    in.guard = in.onward = false;
    enterPhase(mind, RidePost, 80.0, "");
    in.time = 84.0;
    CHECK(advance(in, rules, mind) && mind.phase == RideGather);        // he is dead, or gone

    // Nobody left to cover: he gets off, and does not take the wheel.
    enterPhase(mind, RidePost, 80.0, "");
    in.guard = in.idle = true;
    in.time = 80.4;
    CHECK(advance(in, rules, mind) && mind.phase == RideUnload);
    in.guard = in.idle = false;
    in.leaving = 0;
    CHECK(advance(in, rules, mind) && mind.phase == RideOver);

    // The driver was to move over to the gun and is still at the wheel: he does not stand there for good.
    enterPhase(mind, RidePost, 80.0, "");
    in.driver = true;
    in.time = 82.0;
    CHECK(!advance(in, rules, mind));
    in.time = 84.0;
    CHECK(advance(in, rules, mind) && mind.phase == RideUnload);

    // Under fire it waits for one who is a few steps from it, for a moment.
    enterPhase(mind, RideLoad, 90.0, "");
    in.driver = in.pressed = in.close = in.coming = true;
    in.awaited = 1;
    in.due = 92.0;
    in.time = 91.0;
    CHECK(!advance(in, rules, mind));
    in.time = 94.5;
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);
    enterPhase(mind, RideLoad, 90.0, "");
    in.close = false;
    in.time = 90.4;
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);
    in.pressed = in.coming = false;
    in.awaited = 0;

    // To what stops the way up, and on again once that is gone.
    enterPhase(mind, RideRoll, 60.0, "");
    in = RideFacts();
    in.driver = in.hasStop = in.there = in.clears = true;
    in.time = 70.0;
    CHECK(advance(in, rules, mind) && mind.phase == RideClear);
    in.time = 80.0;
    CHECK(!advance(in, rules, mind));
    in.clears = false;
    CHECK(advance(in, rules, mind) && mind.phase == RideLoad);

    // A human who wants a lift: it waits where he is; and it goes when it is told to, whoever is still on his way.
    enterPhase(mind, RideRoll, 60.0, "");
    in.lifts = true;
    CHECK(advance(in, rules, mind) && mind.phase == RideLoad);
    in.awaited = 1;
    in.coming = true;
    in.due = 100.0;
    in.time = 82.0;
    CHECK(!advance(in, rules, mind));
    in.told = true;
    CHECK(advance(in, rules, mind) && mind.phase == RideRoll);

    // The driver is dead: a few seconds for somebody else to take the wheel.
    enterPhase(mind, RideRoll, 40.0, "");
    in.driver = false;
    in.time = 41.0;
    CHECK(!advance(in, rules, mind));
    in.time = 44.0;
    CHECK(advance(in, rules, mind) && mind.phase == RideGather);
}

static void ridesWorth()
{
    CHECK(rideGain(400.0f, 10.0f, 480.0f, 60.0f) > 25.0f);
    CHECK(rideGain(100.0f, 10.0f, 120.0f, 60.0f) < 0.0f);               // a hundred metres are walked
    CHECK(rideGain(400.0f, 200.0f, 480.0f, 60.0f) < 0.0f);              // and nobody walks half the way back for it
    std::vector<SeatOffer> seats(4);
    seats[0].wheel = true;
    seats[2].gun = 10.0f;
    seats[3].gun = 60.0f;
    const std::vector<int> order = seatOrder(seats);
    CHECK(order[0] == 0 && order[1] == 3 && order[2] == 2 && order[3] == 1);
    seats[3].arc = 1.4f;                                                // a firing port
    CHECK(keepsSeat(seats[0]) && !keepsSeat(seats[1]) && keepsSeat(seats[2]) && !keepsSeat(seats[3]));
    seats[3].arc = 6.28f;                                               // a turret that says so
    CHECK(keepsSeat(seats[3]));
    seats[0].arc = 1.4f;
    CHECK(keepsSeat(seats[0]));
}

static void spawning()
{
    SpawnFacts front, base;
    front.away = 80.0f;
    base.away = 400.0f;
    base.seats = 5;
    CHECK(spawnCost(front) < spawnCost(base));
    base.mates = 3;
    front.hot = true;
    CHECK(spawnCost(base) < spawnCost(front));                          // with the others, and they have a car
    base.seats = 0;
    CHECK(spawnCost(front) < spawnCost(base));                          // four hundred metres on foot are too far even so
    SpawnFacts many = base;
    many.mates = 6;
    CHECK(spawnCost(many) == spawnCost(base));
}

static void ridesStop()
{
    CHECK(close(stopAlong(200.0f, 60.0f, 0.0f, 80.0f, [](float) { return true; }), 140.0f));
    CHECK(close(stopAlong(200.0f, 60.0f, 0.0f, 80.0f, [](float on) { return on < 130.0f || on > 150.0f; }), 128.0f));  // before it
    CHECK(close(stopAlong(200.0f, 60.0f, 138.0f, 80.0f, [](float on) { return on > 150.0f; }), 152.0f));               // or past it
    CHECK(stopAlong(200.0f, 60.0f, 0.0f, 80.0f, [](float) { return false; }) < 0.0f);
    CHECK(close(stopAlong(40.0f, 60.0f, 6.0f, 80.0f, [](float) { return true; }), 6.0f));       // it is nearer than that already
    float aside = 0.0f;
    CHECK(besideWay(9.0f, 9.0f, 1.2f, 1.2f, 4.4f, 0.0f, 5.0f, aside) && close(aside, 5.0f));   // open ground
    CHECK(!besideWay(0.5f, 0.5f, 1.2f, 1.2f, 4.4f, 0.0f, 5.0f, aside));                        // an arch
    CHECK(besideWay(9.0f, 0.0f, 1.2f, 1.2f, 4.4f, 0.0f, 5.0f, aside) && close(aside, -5.0f));  // a wall on the right
    CHECK(besideWay(2.8f, 2.8f, 1.2f, 1.2f, 4.4f, 0.0f, 5.0f, aside) && close(aside, 2.8f));   // a street of eight metres
    CHECK(!besideWay(2.0f, 2.0f, 1.2f, 1.2f, 4.4f, 0.0f, 5.0f, aside));                        // one of six and a half
    CHECK(!besideWay(2.7f, 2.7f, 1.2f, 1.2f, 4.4f, 12.0f, 5.0f, aside));                       // the arch of GreatWall: 7.8 m
    CHECK(besideWay(6.0f, 6.0f, 1.2f, 1.2f, 4.4f, 12.0f, 5.0f, aside));
    CHECK(close(stopAlong(200.0f, 60.0f, 0.0f, 40.0f, [](float on) { return on < 90.0f; }), -1.0f));     // too far back

    Purposeful mind;
    CHECK(turnsTo(mind, 3, false, 0.0, 10.0) && mind.kept == 3);
    CHECK(!turnsTo(mind, 4, true, 1.0, 10.0) && !turnsTo(mind, 4, true, 10.0, 10.0) && mind.kept == 3);
    CHECK(!turnsTo(mind, 3, true, 10.5, 10.0) && !turnsTo(mind, 4, true, 12.0, 10.0));       // told otherwise in between: anew
    CHECK(!turnsTo(mind, 5, true, 20.0, 10.0) && !turnsTo(mind, 5, true, 29.0, 10.0) && turnsTo(mind, 5, true, 30.5, 10.0));
    CHECK(turnsTo(mind, 4, false, 31.0, 10.0) && mind.kept == 4);                            // it is ours by now
    CHECK(turnsTo(mind, -1, true, 32.0, 10.0) && turnsTo(mind, 2, true, 33.0, 10.0));
}

static Objective flagAt(int id, float x, bool ours)
{
    Objective one;
    one.id = id;
    one.action = ObjectiveTake;
    one.state = ObjectiveOpen;
    one.place = at(x, 0.0f);
    one.ours[0] = ours;
    one.ours[1] = !ours;
    return one;
}

static void homes()
{
    std::vector<Objective> all;
    for (int i = 0; i < 4; ++i)
        all.push_back(flagAt(i, 200.0f * i, true));
    findHomes(all, {2, 1, 1, 0});                                       // Dalian_plant of AIX: one begins with a carrier whose flag can be taken, the other with all of the land
    CHECK(all[0].home == 2 && all[1].home == 0 && all[2].home == 0 && all[3].home == 0);
    all[1].state = ObjectiveLocked;                                     // a base that nobody can take is one, whatever else the side has
    findHomes(all, {2, 1, 1, 0});
    CHECK(all[0].home == 2 && all[1].home == 1 && all[2].home == 0);
    findHomes(all, {2, 1, 2, 0});
    CHECK(all[0].home == 0 && all[1].home == 1 && all[2].home == 0);
    all[0].action = ObjectiveReach;                                     // a mere place is nobody's
    findHomes(all, {2, 1});
    CHECK(all[0].home == 0 && all[1].home == 1 && all[3].home == 0);
}

static void objectives()
{
    std::vector<Objective> all;
    all.push_back(flagAt(0, 10.0f, true));
    all.push_back(flagAt(1, 200.0f, false));
    all.push_back(flagAt(2, 150.0f, false));
    std::vector<float> none(3, 0.0f), taken(3, 0.0f);
    CHECK(nearestFor(all, 1, at(0.0f, 0.0f), none) == 2);               // what is not ours first, however near ours is
    CHECK(nearestFor(all, 2, at(0.0f, 0.0f), none) == 0);
    taken[2] = 60.0f;
    CHECK(nearestFor(all, 1, at(0.0f, 0.0f), taken) == 1);              // others go for that one
    all[1].state = ObjectiveLocked;
    CHECK(nearestFor(all, 1, at(0.0f, 0.0f), taken) == 2);
    all[2].role[0] = RoleDefend;                                        // a side that only defends keeps what it has
    CHECK(nearestFor(all, 1, at(0.0f, 0.0f), none) == 0 && !isFor(all[2], 1) && isFor(all[2], 2));
    all[0].role[0] = RoleAttack;                                        // one that only attacks does not stay
    CHECK(nearestFor(all, 1, at(0.0f, 0.0f), none) == -1);
    CHECK(!isOurs(all[0], 0) && !isFor(all[0], 0));
    all[0].state = ObjectiveArmed;
    CHECK(isOpen(all[0]));
    all[0].state = ObjectiveOver;
    CHECK(!isOpen(all[0]) && !isFor(all[0], 2));
}

static void levels()
{
    const Difficulty* const all = standardDifficulties();
    for (int i = 1; i < kDifficulties; ++i)
        CHECK(all[i].reaction < all[i - 1].reaction && all[i].accuracy > all[i - 1].accuracy
              && all[i].judgement > all[i - 1].judgement && all[i].coordination > all[i - 1].coordination);
    CHECK(close(difficultyAt(all, 0.5f).accuracy, (all[0].accuracy + all[1].accuracy) * 0.5f));
    CHECK(close(difficultyAt(all, 9.0f).accuracy, 1.0f) && close(difficultyAt(all, -1.0f).accuracy, all[0].accuracy));
    // setBotSkill keeps its meaning: the level it gives shoots as it did.
    CHECK(close(skillOfAccuracy(difficultyAt(all, placeOfAccuracy(all, accuracyOfSkill(0.5f))).accuracy), 0.5f));
    CHECK(close(accuracyOfSkill(0.0f), 0.5f) && close(skillOfAccuracy(1.0f), 1.0f));
    CHECK(placeOfAccuracy(all, 1.0f) == 4.0f && placeOfAccuracy(all, 0.0f) == 0.0f);
}

static void noticing()
{
    CHECK(noticeChance(10.0f, 300.0f) == 1.0f && noticeChance(500.0f, 300.0f) == 0.0f);
    CHECK(noticeChance(200.0f, 300.0f) > noticeChance(300.0f, 300.0f));
    CHECK(noticeChance(150.0f, 110.0f) < noticeChance(150.0f, 320.0f));         // lying hides better than standing
    CHECK(noticeChance(50.0f, 0.0f) == 0.0f);
    CHECK(chance(3, 7, 11) == chance(3, 7, 11) && chance(3, 7, 11) != chance(3, 7, 12));
    float sum = 0.0f;
    for (unsigned int i = 0; i < 4000; ++i)
    {
        const float c = chance(i % 13, i % 7, i);
        if (c < 0.0f || c >= 1.0f)
            CHECK(false);
        sum += c;
    }
    CHECK(sum / 4000.0f > 0.47f && sum / 4000.0f < 0.53f);
}

static void openGround()
{
    Spot near;                              // a short hop in sight against a long walk in sight, same cover
    near.way = 10.0f; near.advance = 9.0f; near.wanted = 17.0f; near.hidesCrouched = true; near.view = true;
    near.solid = true; near.exposedWay = 0.8f;
    Spot far = near;
    far.way = 30.0f; far.advance = 17.0f;
    CHECK(spotScore(near, PurposeBound) > 2.0f * spotScore(far, PurposeBound));
    far.exposedWay = 0.0f;                  // the long way behind the wall is fine
    CHECK(spotScore(far, PurposeBound) > spotScore(near, PurposeBound) * 0.8f);
}

static void weapons()
{
    WeaponProfile rifle;
    rifle.maxRange = 150.0f; rifle.bestRange = 60.0f; rifle.soldier = 0.7f; rifle.magazine = 30; rifle.fireRate = 10.0f;
    CHECK(usagesOf(rifle) == UseRifle);
    WeaponProfile gun = rifle;
    gun.magazine = 100;
    CHECK(usagesOf(gun) == (UseRifle | UseSuppress));
    WeaponProfile sniper = rifle;
    sniper.scope = true; sniper.fireRate = 0.7f; sniper.maxRange = 300.0f; sniper.magazine = 5;
    CHECK(usagesOf(sniper) == UsePrecise);
    WeaponProfile shotgun = rifle;
    shotgun.maxRange = 30.0f;
    CHECK(usagesOf(shotgun) & UseClose);
    WeaponProfile rocket;
    rocket.maxRange = 200.0f; rocket.minRange = 8.0f; rocket.heavy = 0.9f; rocket.light = 1.0f; rocket.soldier = 0.5f; rocket.blast = 4.0f;
    CHECK((usagesOf(rocket) & UseArmour) && (usagesOf(rocket) & UseBlast) && !(usagesOf(rocket) & UseRifle));
    CHECK(weaponFits(rocket, TargetHeavy, 80.0f) > weaponFits(rifle, TargetHeavy, 80.0f));
    CHECK(weaponFits(rocket, TargetSoldier, 4.0f) == 0.0f);
    WeaponProfile smoke;
    smoke.smoke = smoke.thrown = true;
    CHECK(usagesOf(smoke) == UseSmoke);
    WeaponProfile igla;
    igla.maxRange = 600.0f; igla.guidance = 1; igla.air = 1.0f; igla.blast = 4.0f;
    CHECK((usagesOf(igla) & UseAir) && !(usagesOf(igla) & UseArmour));
    CHECK(weaponFits(rifle, TargetSoldier, 60.0f) > weaponFits(rifle, TargetSoldier, 140.0f));
    CHECK(weaponFits(shotgun, TargetSoldier, 60.0f) == 0.0f);
}

static void vehicles()
{
    VehicleSkill retreat;
    retreat.name = "Retreat";
    retreat.media = MediumTracks | MediumWheels;
    retreat.maxHealth = 0.4f;
    VehicleState tank;
    tank.medium = MediumTracks;
    CHECK(!skillApplies(retreat, tank));
    tank.health = 0.3f;
    CHECK(skillApplies(retreat, tank));
    tank.medium = MediumWater;
    CHECK(!skillApplies(retreat, tank));
    const Fuel fuel;
    CHECK(!fuel.used && fuel.metres > 1e6f);
}

static void driving()
{
    DriverMind mind;
    DriverFacts facts;
    facts.time = 100.0;
    CHECK(driverMove(facts, mind) == DriverStands);             // nowhere to go
    facts.sent = true;
    CHECK(driverMove(facts, mind) == DriverGoesOn);
    facts.duels = true;
    CHECK(driverMove(facts, mind) == DriverGoesOn);             // a man: on the way
    facts.man = false;
    CHECK(driverMove(facts, mind) == DriverStands);             // a vehicle he sees
    facts.time += 1.0;
    facts.man = true;
    CHECK(driverMove(facts, mind) == DriverStands);             // a man comes between: he does not set off for that
    facts.man = false;
    facts.time += 4.0;
    facts.duels = false;
    CHECK(driverMove(facts, mind) == DriverGoesOn);             // and lost
    facts.time += 1.0;
    facts.duels = true;
    CHECK(driverMove(facts, mind) == DriverGoesOn);             // another duel: not at once
    facts.time += 5.0;
    CHECK(driverMove(facts, mind) == DriverStands);
    facts.time += 11.0;
    CHECK(driverMove(facts, mind) == DriverStands);
    facts.time += 2.0;
    CHECK(driverMove(facts, mind) == DriverGoesOn);             // it lasts too long
    facts.time += 3.0;
    CHECK(driverMove(facts, mind) == DriverGoesOn);
    facts.time += 4.0;
    CHECK(driverMove(facts, mind) == DriverStands);
    facts.time = 1.0;                                           // another game
    CHECK(driverMove(facts, mind) == DriverStands && mind.stood == 1.0);
    facts.vain = true;                                          // it sees what its gun does not reach
    CHECK(driverMove(facts, mind) == DriverGoesOn);
    facts.vain = false;
    facts.time += 1.0;
    CHECK(driverMove(facts, mind) == DriverGoesOn);             // and does not stop for the same one at once
    facts.time += 6.0;
    CHECK(driverMove(facts, mind) == DriverStands);
    facts.must = true;                                          // it falls back, or comes from where it was caught
    CHECK(driverMove(facts, mind) == DriverGoesOn);
    facts.sent = false;
    CHECK(driverMove(facts, mind) == DriverStands);
}

static void workingFree()
{
    float throttle = 0.0f, turn = 0.0f;
    freeKeys(1, 1.0, true, throttle, turn);
    CHECK(throttle < 0.0f && turn == 0.0f);                     // back the way it came
    freeKeys(1, 1.0, false, throttle, turn);
    CHECK(throttle > 0.0f);                                     // it was going backwards
    float left = 0.0f, right = 0.0f;
    freeKeys(2, 0.5, true, throttle, left);
    freeKeys(2, kFrees - 0.5, true, throttle, right);
    CHECK(throttle < 0.0f && left * right < 0.0f);              // to one side, then to the other
    float first = 0.0f, then = 0.0f;
    freeKeys(3, 0.5, true, first, turn);
    freeKeys(3, 1.7, true, then, turn);
    CHECK(first * then < 0.0f);                                 // to and fro
    freeKeys(3, kFrees + 0.1, true, throttle, turn);
    CHECK(throttle == 0.0f && turn == 0.0f);                    // over

    std::vector<Vec3> trail;
    for (int i = 0; i < 20; ++i)
    {
        const Vec3 at = {4.0f * i, 0.0f, 0.0f};
        trail.push_back(at);
    }
    const Vec3 caught = {78.0f, 0.0f, 0.0f};
    CHECK(backAlong(trail, caught, 20.0f) == 14);               // 56: the first that is so far away
    CHECK(backAlong(trail, caught, 500.0f) == 0);               // as far as it knows
    CHECK(backAlong(std::vector<Vec3>(), caught, 20.0f) == -1);
}

static void boarding()
{
    CHECK(mayBoard(60.0f, 0.0f, -1.0f, 1000.0f, false));
    CHECK(!mayBoard(60.0f, 0.5f, -1.0f, 1000.0f, false) && mayBoard(60.0f, 0.5f, -1.0f, 1000.0f, true));
    CHECK(!mayBoard(60.0f, 0.0f, 30.0f, 1000.0f, false) && mayBoard(60.0f, 0.0f, 30.0f, 1000.0f, true));
    CHECK(!mayBoard(60.0f, 0.0f, -1.0f, 40.0f, false) && mayBoard(60.0f, 0.0f, -1.0f, 40.0f, true));
    CHECK(!mayBoard(60.0f, 0.0f, 10.0f, 1000.0f, true) && mayBoard(8.0f, 0.0f, 10.0f, 5.0f, false));
    CHECK(!mayBoard(8.0f, 0.7f, -1.0f, 1000.0f, true));
}

// Boxes on a plain, and a platform of 3 m with a ramp: what a man of 25 cm radius can pass.
class Yard : public IGround
{
public:
    struct Box { float x0, z0, x1, z1; };
    std::vector<Box> boxes, kerbs;          // a kerb is low enough to jump over
    Box platform = {1000.0f, 1000.0f, 1000.0f, 1000.0f}, ramp = platform;      // the ramp rises along x
    int asked = 0;

    virtual bool stands(Vec3& at, float from, float& cost)
    {
        ++asked;
        cost = 1.0f;
        const float high = in(platform, at, 0.0f) ? 3.0f
                           : in(ramp, at, 0.0f) ? 3.0f * (at.x - ramp.x0) / (ramp.x1 - ramp.x0) : 0.0f;
        // Under the platform there is room to walk.
        at.y = high > 0.0f && std::fabs(from - high) < 0.6f ? high : in(ramp, at, 0.0f) ? high : 0.0f;
        return std::fabs(at.y - from) < 0.6f;
    }
    virtual bool passes(const Vec3& from, const Vec3& to, float& cost)
    {
        ++asked;
        if (crosses(kerbs, from, to))
            cost = 6.0f;
        return !crosses(boxes, from, to);
    }
    bool open(const Vec3& from, const Vec3& to)
    {
        float cost = 1.0f;
        return passes(from, to, cost) && cost <= 1.0f;
    }
    void wall(float x0, float z0, float x1, float z1)
    {
        const Box box = {x0, z0, x1, z1};
        boxes.push_back(box);
    }

private:
    static bool crosses(const std::vector<Box>& all, const Vec3& from, const Vec3& to)
    {
        for (std::size_t i = 0; i < all.size(); ++i)
            for (int k = 0; k <= 20; ++k)
            {
                const Vec3 on = {from.x + (to.x - from.x) * k * 0.05f, 0.0f, from.z + (to.z - from.z) * k * 0.05f};
                if (in(all[i], on, 0.25f))
                    return true;
            }
        return false;
    }
    static bool in(const Box& box, const Vec3& at, float more)
    {
        return at.x > box.x0 - more && at.x < box.x1 + more && at.z > box.z0 - more && at.z < box.z1 + more;
    }
};

static float lengthOf(const Vec3& from, const std::vector<Vec3>& way)
{
    float metres = 0.0f;
    for (std::size_t i = 0; i < way.size(); ++i)
        metres += flat(i ? way[i - 1] : from, way[i]);
    return metres;
}

static bool isOpen(Yard& yard, const Vec3& from, const std::vector<Vec3>& way)
{
    for (std::size_t i = 0; i < way.size(); ++i)
        if (!yard.open(i ? way[i - 1] : from, way[i]))
            return false;
    return !way.empty();
}

static std::vector<Vec3> one(const Vec3& to) { return std::vector<Vec3>(1, to); }

static SearchState searchAll(WaySearch& search, Yard& yard, int tests = 1000000)
{
    SearchState state = SearchRuns;
    for (int i = 0; i < 100000 && state == SearchRuns; ++i)
        state = search.run(yard, tests);
    return state;
}

// What held two of them is known to all.
static void traps()
{
    Traps known(0.4f);
    const Vec3 hole = {10.0f, 0.0f, 10.0f}, beside = {10.5f, 0.2f, 10.0f}, upstairs = {10.0f, 4.0f, 10.0f};
    const Vec3 west = {5.0f, 0.0f, 10.2f}, east = {15.0f, 0.0f, 10.2f}, wide = {15.0f, 0.0f, 18.0f};
    CHECK(!known.note(hole, 1) && !known.lies(west, east));     // one man may be clumsy
    CHECK(!known.note(hole, 1) && !known.lies(west, east));     // twice as well
    CHECK(!known.note(upstairs, 2) && !known.lies(west, east));
    CHECK(known.note(beside, 3) && known.lies(west, east));
    CHECK(!known.note(hole, 4));                                // no news
    CHECK(known.lies(west, east) && !known.lies(west, wide) && !known.lies(upstairs, upstairs));
    const Vec3 short_ = {9.0f, 0.0f, 10.0f};
    CHECK(!known.lies(west, short_));                           // it ends before
    CHECK(known.lies(hole, hole) && known.count() == 1);
    for (int i = 0; i < 1000; ++i)                              // and it does not grow for ever
    {
        const Vec3 at = {100.0f + i * 2.0f, 0.0f, 0.0f};
        known.note(at, 1);
    }
    CHECK(known.size() <= 200 && known.lies(west, east));
}

// What held him a moment ago he keeps off; but he always gets away from it.
static void bars()
{
    Bars mine(0.4f, 30.0);
    const Vec3 edge = at(10.0f, 10.0f), west = at(8.0f, 10.1f), east = at(12.0f, 10.1f), before = at(9.7f, 10.0f);
    CHECK(!mine.shuts(west, east, 0.0) && mine.count(edge, 1.0f, 0.0) == 0);
    mine.add(edge, 0.0);
    CHECK(mine.shuts(west, east, 1.0) && mine.shuts(before, east, 1.0));
    CHECK(!mine.shuts(before, west, 1.0) && !mine.shuts(before, at(9.7f, 14.0f), 1.0));     // back, and along it
    CHECK(!mine.shuts(west, at(9.0f, 10.0f), 1.0));             // it ends before
    Vec3 above = west, below = east;
    above.y = below.y = 3.0f;
    CHECK(!mine.shuts(above, below, 1.0));                      // another floor
    mine.add(at(10.3f, 10.2f), 20.0);
    CHECK(mine.count(edge, 1.0f, 21.0) == 2 && mine.count(edge, 1.0f, 31.0) == 1);
    CHECK(mine.shuts(west, east, 49.0) && !mine.shuts(west, east, 51.0));      // he forgets
    for (int i = 0; i < 1000; ++i)
        mine.add(at(100.0f + i, 0.0f), 60.0);
    CHECK(mine.size() <= 24);
    mine.clear();
    CHECK(!mine.size());

    Traps ours(0.4f);                                           // the same for what the team knows
    ours.note(edge, 1);
    ours.note(edge, 2);
    CHECK(ours.lies(before, east) && !ours.lies(before, west) && ours.lies(edge, edge));
}

// Where he has walked, and whether he still gets anywhere.
static void trail()
{
    Trail way;
    double time = 0.0;
    const double tick = 1.0 / 30.0;
    CHECK(way.back(at(0.0f, 0.0f), 3.0f).empty());
    for (float x = 0.0f; x <= 20.0f; x += 0.13f, time += tick)
    {
        way.walk(at(x, 0.0f), time);
        CHECK(way.circling() < 0.8f);
    }
    const Vec3 here = at(20.0f, 0.0f);
    const std::vector<Vec3> back = way.back(here, 3.0f);
    CHECK(back.size() >= 3 && back.size() <= 6 && flat(back[0], here) >= 3.0f && flat(back[0], here) < 4.5f);
    CHECK(flat(back[1], here) > flat(back[0], here));           // the latest first
    // To and fro over the same wall, as fast as he likes.
    double since = time;
    while (way.circling() < 2.5f && time - since < 60.0)
    {
        way.walk(at(20.0f + 1.1f * static_cast<float>(std::sin((time - since) * 4.0)), 0.0f), time);
        time += tick;
    }
    CHECK(time - since > 2.2 && time - since < 3.2 && flat(way.middle(), here) < 0.4f);
    way.rest();                                                 // he has got there
    CHECK(way.circling() <= 0.0f);
    way.walk(here, time);
    way.walk(here, time + 20.0);                                // in between he did something else
    CHECK(way.circling() < 0.3f);
    CHECK(flat(way.middle(), here) < 0.8f);
    // Once he has gone back, what lies ahead is no way back any more.
    for (float x = 20.0f; x >= back[0].x; x -= 0.13f, time += tick)
        way.walk(at(x, 0.0f), time + 20.0);
    CHECK(!way.back(back[0], 3.0f).empty() && way.back(back[0], 3.0f)[0].x < back[0].x - 2.9f);
    // Elsewhere of a sudden: he drove there, or he is another man.
    way.walk(at(200.0f, 0.0f), time + 60.0);
    CHECK(way.back(at(200.0f, 0.0f), 3.0f).empty());
    for (int i = 0; i < 5000; ++i)
        way.walk(at(200.0f + i * 0.5f, 0.0f), time + 60.0 + i * 0.1);
    CHECK(way.size() <= 32);
    // Up the stairs and down again he can go back; down from a tower he cannot.
    Trail tower;
    time = 0.0;
    for (float x = 0.0f; x <= 12.0f; x += 0.13f, time += tick)
        tower.walk({x, 0.7f * x, 0.0f}, time);
    CHECK(tower.back({12.0f, 8.4f, 0.0f}, 3.0f).size() > 2);
    for (float x = 12.0f; x <= 24.0f; x += 0.13f, time += tick)
        tower.walk({x, 16.8f - 0.7f * x, 0.0f}, time);
    CHECK(tower.back({24.0f, 0.0f, 0.0f}, 3.0f).size() > 2);
    for (float y = 0.0f; y >= -20.0f; y -= 0.33f, time += tick)
        tower.walk({24.1f, y, 0.0f}, time);
    CHECK(tower.back({24.1f, -20.0f, 0.0f}, 3.0f).empty() && tower.back({24.1f, -20.0f, 0.0f}, 0.0f).size() < 2);
}

static void detours()
{
    const Vec3 from = at(0.1f, 0.2f), to = at(9.3f, 0.4f);
    WaySearch search;
    {
        Yard plain;
        search.begin(from, one(to), 14.0f, 400, 0.0f);
        CHECK(searchAll(search, plain) == SearchFound && isOpen(plain, from, search.way()));
        CHECK(flat(search.way().back(), to) < 0.01f && lengthOf(from, search.way()) < 10.2f);
        CHECK(plain.asked < 900);               // straight there, not the whole field
    }
    {
        Yard lorry;                             // across the way: round its end
        lorry.wall(4.0f, -4.0f, 6.5f, 2.0f);
        search.begin(from, one(to), 14.0f, 600, 0.0f);
        CHECK(searchAll(search, lorry) == SearchFound && isOpen(lorry, from, search.way()));
        CHECK(lengthOf(from, search.way()) < 12.5f);
        const std::vector<Vec3> whole = search.way();
        search.begin(from, one(to), 14.0f, 600, 0.0f);       // a little at a time gives the same way
        CHECK(search.run(lorry, 25) == SearchRuns);
        CHECK(searchAll(search, lorry, 25) == SearchFound && search.way().size() == whole.size());
    }
    {
        Yard house;                             // he is in a room, the door is behind him
        house.wall(3.0f, -3.0f, 3.4f, 3.0f);
        house.wall(-3.0f, 3.0f, 3.4f, 3.4f);
        house.wall(-3.0f, -3.4f, 3.4f, -3.0f);
        house.wall(-3.4f, -3.4f, -3.0f, 1.0f);
        house.wall(-3.4f, 2.1f, -3.0f, 3.4f);   // a gap of 1.1 m
        search.begin(from, one(to), 14.0f, 1500, 0.0f);
        CHECK(searchAll(search, house) == SearchFound && isOpen(house, from, search.way()));
        house.wall(-3.4f, 1.0f, -3.0f, 2.1f);   // shut
        search.begin(from, one(to), 14.0f, 1500, 0.0f);
        const SearchState state = searchAll(search, house);
        CHECK(state == SearchNearer || state == SearchFailed);
        CHECK(state == SearchFailed || (isOpen(house, from, search.way()) && search.way().back().x < 2.8f));
    }
    {
        Yard full;                              // what he wants lies inside something: as near as can be
        full.wall(8.0f, -1.5f, 12.0f, 2.0f);
        search.begin(from, one(to), 14.0f, 600, 0.0f);
        CHECK(searchAll(search, full) == SearchNearer && isOpen(full, from, search.way()));
        CHECK(flat(search.way().back(), to) < 2.6f);
        search.begin(from, one(to), 14.0f, 600, 2.2f);       // near enough will do
        CHECK(searchAll(search, full) == SearchFound && flat(search.way().back(), to) <= 2.2f);
    }
    {
        Yard kerb;                              // a low wall: round it when that is short, over it when it is not
        const Yard::Box small = {4.0f, -1.0f, 4.4f, 1.5f}, large = {4.0f, -12.0f, 4.4f, 12.0f};
        kerb.kerbs.push_back(small);
        search.begin(from, one(to), 14.0f, 900, 0.0f);
        CHECK(searchAll(search, kerb) == SearchFound && isOpen(kerb, from, search.way()));
        kerb.kerbs[0] = large;
        search.begin(from, one(to), 14.0f, 900, 0.0f);
        CHECK(searchAll(search, kerb) == SearchFound && !isOpen(kerb, from, search.way()));
        CHECK(lengthOf(from, search.way()) < 11.0f);
        int jumps = 0;                          // only at the wall, and from close by
        for (std::size_t i = 0; i < search.way().size(); ++i)
        {
            const Vec3& a = i ? search.way()[i - 1] : from;
            if (!kerb.open(a, search.way()[i]))
            {
                ++jumps;
                CHECK(flat(a, search.way()[i]) < 2.0f);
            }
        }
        CHECK(jumps >= 1 && jumps <= 3);
    }
    {
        Yard full;                              // two places will do, and the nearer one cannot be reached
        full.wall(8.0f, -1.5f, 12.0f, 2.0f);
        std::vector<Vec3> any = one(to);
        any.push_back(at(13.0f, 0.4f));
        search.begin(from, any, 18.0f, 900, 0.0f);
        CHECK(searchAll(search, full) == SearchFound && isOpen(full, from, search.way()));
        CHECK(search.reached() == 1 && flat(search.way().back(), any[1]) < 0.01f);
        search.begin(from, one(to), 14.0f, 900, 0.0f);
        CHECK(search.reached() == -1);
    }
    {
        Yard shut;                              // pressed into a corner: nowhere to go
        shut.wall(0.5f, -2.0f, 1.0f, 2.0f);
        shut.wall(-1.0f, -2.0f, -0.4f, 2.0f);
        shut.wall(-1.0f, 0.7f, 1.0f, 1.0f);
        shut.wall(-1.0f, -0.8f, 1.0f, -0.3f);
        search.begin(from, one(to), 14.0f, 600, 0.0f);
        CHECK(searchAll(search, shut) == SearchFailed && search.way().empty());
    }
    {
        Yard deck;                              // up the ramp, not up the wall of the platform
        const Yard::Box top = {8.0f, -3.0f, 12.0f, 3.0f}, ramp = {2.0f, 4.0f, 8.0f, 6.0f};
        deck.platform = top;
        deck.ramp = ramp;
        const Yard::Box landing = {8.0f, -3.0f, 12.0f, 6.0f};
        deck.platform = landing;
        Vec3 up = at(10.0f, 0.0f);
        up.y = 3.0f;
        search.begin(from, one(up), 18.0f, 2500, 0.0f);
        CHECK(searchAll(search, deck) == SearchFound);
        bool climbed = false;
        for (std::size_t i = 0; i < search.way().size(); ++i)
            climbed = climbed || (search.way()[i].y > 0.5f && search.way()[i].y < 2.5f && search.way()[i].z > 3.9f);
        CHECK(climbed && close(search.way().back().y, 3.0f));
    }
    search = WaySearch();
    Yard none;
    CHECK(search.run(none, 10) == SearchIdle && search.way().empty());
}

// Where he has not been before he gets on, whatever he did until then.
static void freshGround()
{
    Trail way;
    double time = 0.0;
    const double tick = 1.0 / 30.0;
    const auto toAndFro = [&](double seconds) {
        for (const double until = time + seconds; time < until; time += tick)
            way.walk(at(0.9f * static_cast<float>(std::sin(time * 4.0)), 0.0f), time);
    };
    toAndFro(3.5);
    CHECK(way.circling() > 3.0f);
    for (float z = 0.0f; z < 1.5f; z += 0.1f, time += tick)         // out of it at last
        way.walk(at(0.0f, z), time);
    CHECK(way.circling() < 0.1f);
    for (const double until = time + 1.5; time < until; time += tick)
        way.walk(at(0.0f, 1.5f), time);                             // held again, just beside it
    CHECK(way.circling() > 3.0f);
}

void shores()
{
    const std::vector<Vec3> route = {at(0.0f, 0.0f), at(60.0f, 0.0f), at(60.0f, 60.0f)};
    const auto river = [](const Vec3& point) { return point.x < 20.0f || point.z > 5.0f; };         // 45 m of it
    CHECK(close(ashore(route, 10.0f, 150.0f, river), 10.0f));                   // he stands on dry ground
    const float there = ashore(route, 30.0f, 150.0f, river);
    CHECK(there > 65.0f && there <= 67.0f);                                     // the far bank, not the near one
    CHECK(ashore(route, 30.0f, 20.0f, river) < 0.0f);                           // too far
    CHECK(close(ashore(route, 119.5f, 150.0f, river), 119.5f) && close(ashore(route, 500.0f, 150.0f, river), 120.0f));
    CHECK(ashore(route, 0.0f, 500.0f, [](const Vec3&) { return false; }) < 0.0f);       // the open sea
    CHECK(ashore(std::vector<Vec3>(), 0.0f, 50.0f, river) < 0.0f);
}

void rests()
{
    Rest rest;
    Vec3 at = {1.0f, 2.0f, 3.0f};
    CHECK(rest.stirs(at, 10.0, true, 0.15f));                                   // he has just come
    for (int i = 1; i <= 20; ++i)
        CHECK(!rest.stirs(at, 10.0 + 0.1 * i, true, 0.15f));
    CHECK(close(rest.seconds(), 2.0f) && close(rest.pushed(), 2.0f));
    at.x += 0.1f;
    CHECK(!rest.stirs(at, 12.1, false, 0.15f));                                 // less than a hand's breadth, without a key
    CHECK(close(rest.seconds(), 2.1f) && close(rest.pushed(), 2.0f));
    at.x += 0.1f;
    CHECK(rest.stirs(at, 12.2, true, 0.15f) && close(rest.seconds(), 0.0f) && close(rest.pushed(), 0.0f));
    CHECK(!rest.stirs(at, 12.3, true, 0.15f));
    at.y -= 0.4f;
    CHECK(rest.stirs(at, 12.4, true, 0.15f));                                   // he falls
    CHECK(rest.stirs(at, 14.0, true, 0.15f));                                   // he drove, swam, or lay wounded meanwhile
    CHECK(rest.stirs(at, 0.0, true, 0.15f));                                    // the next round
}

// How high a polygon of the mesh lies at a place.
static void floors()
{
    const Vec3 flat[4] = {{0.0f, 5.0f, 0.0f}, {4.0f, 5.0f, 0.0f}, {4.0f, 5.0f, 4.0f}, {0.0f, 5.0f, 4.0f}};
    const Vec3 ramp[4] = {{0.0f, 0.0f, 0.0f}, {4.0f, 2.0f, 0.0f}, {4.0f, 2.0f, 4.0f}, {0.0f, 0.0f, 4.0f}};
    const Vec3 line[4] = {{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f}, {2.0f, 1.0f, 2.0f}};
    const Vec3 riser[4] = {{0.0f, 3.0f, 0.0f}, {0.01f, 3.2f, 0.0f}, {0.01f, 3.2f, 2.0f}, {0.0f, 3.0f, 2.0f}};
    const Vec3 upright[3] = {{0.0f, 3.0f, 0.0f}, {0.0f, 3.2f, 0.0f}, {0.0f, 3.2f, 2.0f}};
    std::vector<const Vec3*> of[5];
    for (int i = 0; i < 4; ++i)
    {
        of[0].push_back(flat + i);
        of[1].push_back(ramp + i);
        of[2].push_back(line + i);
        of[3].push_back(riser + i);
        if (i < 3)
            of[4].push_back(upright + i);
    }
    const Vec3 in = {3.0f, 80.0f, 1.0f}, beyond = {5.0f, 0.0f, 1.0f}, beside = {-0.15f, 0.0f, 1.0f};
    float height = 0.0f;
    CHECK(floorAt(of[0], in, height) && close(height, 5.0f));
    CHECK(floorAt(of[1], in, height) && close(height, 1.5f));                   // under the place asked about
    CHECK(floorAt(of[1], beyond, height) && close(height, 2.0f));               // it ends there
    CHECK(floorAt(of[2], in, height) && close(height, 0.5f));                   // its first corners lie in one line
    CHECK(floorAt(of[3], beside, height) && close(height, 3.0f));               // its plane is a floor further down there
    CHECK(floorAt(of[4], beside, height) && close(height, 3.1f));
    of[0].clear();
    CHECK(!floorAt(of[0], in, height));
    const Vec3 feet = {10.0f, 20.0f, 10.0f};
    const Vec3 below = {10.2f, 16.7f, 10.0f}, above = {10.0f, 23.3f, 11.0f}, upstairs = {10.0f, 22.5f, 14.0f}, knoll = {10.0f, 21.2f, 10.4f};
    CHECK(isOtherFloor(feet, below) && isOtherFloor(feet, above));
    CHECK(!isOtherFloor(feet, upstairs));                                       // the stairs lead there
    CHECK(!isOtherFloor(feet, knoll));                                          // the mesh is not that close to the ground
}

// Two men in a doorway: each keeps to his right, so they get past each other.
static void givingWay()
{
    const Vec3 here = {0.0f, 5.0f, 0.0f}, ahead = {0.1f, 5.5f, 0.5f}, behind = {0.0f, 5.0f, -0.5f};
    const Vec3 beside = {0.5f, 5.0f, 0.0f}, upstairs = {0.0f, 8.3f, 0.5f}, far = {0.0f, 5.0f, 1.0f};
    const Vec2 on = {0.0f, 1.0f}, back = {0.0f, -1.0f}, east = {1.0f, 0.0f};
    CHECK(runsInto(here, on, ahead));
    CHECK(!runsInto(here, on, behind));
    CHECK(!runsInto(here, on, beside));
    CHECK(!runsInto(here, on, upstairs));
    CHECK(!runsInto(here, on, far));
    const Vec2 his = bearsAside(on, false), other = bearsAside(back, false), third = bearsAside(east, false);
    CHECK(his.x > 0.8f && his.y > 0.4f);                            // his right, and still on
    CHECK(other.x < -0.8f && other.y < -0.4f);                      // and the other man's: the other side of the door
    CHECK(third.x > 0.4f && third.y < -0.8f);
    CHECK(std::fabs(his.x * his.x + his.y * his.y - 1.0f) < 0.01f);
    const Vec2 left = bearsAside(on, true);
    CHECK(left.x < -0.8f && left.y > 0.4f);
}

// On narrow stairs men see each other in time, and both keep to the same hand (docs/navmesh.md).
static void meetings()
{
    const Vec3 me = {0.0f, 5.0f, 0.0f};
    const Vec2 on = {0.0f, 1.0f}, back = {0.0f, -1.0f}, comes = {0.0f, -3.5f}, stands = {0.0f, 0.0f}, runs = {0.0f, 3.5f};
    const Vec3 before = {0.0f, 5.0f, 2.0f}, left = {-0.3f, 5.0f, 2.0f}, right = {0.3f, 5.0f, 2.0f}, clear = {0.7f, 5.0f, 2.0f};
    CHECK(passes(me, on, 3.5f, before, comes).side == 1 && passes(before, back, 3.5f, me, runs).side == 1);
    CHECK(close(passes(me, on, 3.5f, before, comes).metres, 0.6f));
    CHECK(passes(me, on, 3.5f, left, comes).side == 1 && close(passes(me, on, 3.5f, left, comes).metres, 0.3f));
    CHECK(passes(me, on, 3.5f, right, comes).side == -1 && passes(right, back, 3.5f, me, runs).side == -1);
    CHECK(passes(me, on, 3.5f, clear, comes).side == 0);                        // he is past him already
    CHECK(passes(me, on, 3.5f, before, runs).side == 0);                        // he runs before him
    CHECK(passes(me, on, 0.0f, before, stands).side == 1);                      // he wants past who stands there
    const Vec3 behind = {0.0f, 5.0f, -0.5f}, far = {0.0f, 5.0f, 6.0f}, upstairs = {0.0f, 8.3f, 0.5f}, above = {0.0f, 6.8f, 2.0f};
    CHECK(passes(me, on, 3.5f, behind, runs).side == 0 && passes(me, on, 3.5f, far, comes).side == 0);
    CHECK(passes(me, on, 3.5f, upstairs, comes).side == 0 && passes(me, on, 3.5f, above, comes).side == 1);
}

// Trapped, he tries one way after the other: the one he wants first, then further and further to either side.
static void struggling()
{
    const Vec2 on = {0.0f, 1.0f};
    std::vector<Vec2> ways;
    for (int i = 0; i < 8; ++i)
        ways.push_back(struggleWay(on, i));
    CHECK(std::fabs(ways[0].x) < 0.01f && ways[0].y > 0.99f);
    CHECK(ways[1].x * ways[2].x < 0.0f);                            // one side, then the other
    for (int i = 0; i < 8; ++i)
    {
        CHECK(std::fabs(ways[i].x * ways[i].x + ways[i].y * ways[i].y - 1.0f) < 0.01f);
        CHECK(i == 0 || ways[i].y <= ways[i - 1].y + 0.01f);        // the opposite way last
        for (int j = 0; j < i; ++j)
            CHECK(ways[i].x * ways[j].x + ways[i].y * ways[j].y < 0.8f);
    }
    CHECK(std::fabs(struggleWay(on, 8).y - ways[0].y) < 0.01f);     // and over again
}

// Off a leg of his way: down the bank, off the roof, or pushed aside.
static void straying()
{
    Vec3 from = at(0.0f, 0.0f), to = at(4.0f, 0.0f), here = at(2.0f, 0.5f);
    to.y = from.y + 2.0f;
    CHECK(!strays(here, from, to) && !strays(to, from, to));
    here.y = from.y - 1.0f;
    CHECK(strays(here, from, to));
    here.y = to.y + 1.5f;
    CHECK(strays(here, from, to));
    here = at(2.0f, 1.8f);
    CHECK(strays(here, from, to));
    to.y = from.y - 5.0f;                   // a leap down
    here = at(1.0f, 0.0f);
    here.y = from.y - 4.0f;
    CHECK(!strays(here, from, to));
}

// Over the water: what of a way on foot is swum, whether a boat is worth it, and what a squad does before it.
static void crossings()
{
    const auto near = [](float a, float b, float off) { return std::fabs(a - b) <= off; };
    std::vector<Vec3> way;
    way.push_back(Vec3{0.0f, 5.0f, 0.0f});
    way.push_back(Vec3{100.0f, 1.0f, 0.0f});        // the shore
    way.push_back(Vec3{400.0f, 1.0f, 0.0f});        // the foot of a ladder
    way.push_back(Vec3{400.0f, 20.0f, 4.0f});
    way.push_back(Vec3{460.0f, 20.0f, 4.0f});       // the deck
    const auto sea = [](const Vec3& at) { return at.x > 100.0f && at.y < 1.5f; };
    const Swim swim = swimOf(way, sea);
    CHECK(near(swim.longest, 300.0f, 8.0f) && near(swim.metres, 300.0f, 8.0f));
    CHECK(near(swim.from, 100.0f, 4.0f) && near(swim.last, 400.0f, 6.0f));
    // Two arms of the sea: the longer one counts, and the last place where he comes out.
    way.clear();
    way.push_back(Vec3{0.0f, 1.0f, 0.0f});
    way.push_back(Vec3{500.0f, 1.0f, 0.0f});
    const auto arms = [](const Vec3& at) { return (at.x > 50.0f && at.x < 90.0f) || (at.x > 200.0f && at.x < 320.0f); };
    const Swim two = swimOf(way, arms);
    CHECK(near(two.longest, 120.0f, 6.0f) && near(two.metres, 160.0f, 8.0f) && near(two.from, 200.0f, 4.0f) && near(two.last, 320.0f, 5.0f));
    const Swim dry = swimOf(way, [](const Vec3&) { return false; });
    CHECK(dry.longest == 0.0f && dry.metres == 0.0f && dry.last < 0.0f);
    CHECK(swimOf(std::vector<Vec3>(), sea).last < 0.0f);

    SailFacts sail;                                 // a flag on a ship 600 m off the docks, a boat 80 m away
    sail.swum = 600.0f;
    sail.walked = 150.0f;
    sail.toBoat = 80.0f;
    sail.sailed = 650.0f;
    sail.after = 60.0f;
    CHECK(sailGain(sail) > 200.0f);
    sail.toBoat = 1500.0f;                          // the boat lies at the other end of the map
    CHECK(sailGain(sail) < sailGain(SailFacts{600.0f, 150.0f, 80.0f, 650.0f, 60.0f}));
    CHECK(sailGain(SailFacts{25.0f, 60.0f, 120.0f, 200.0f, 60.0f}) < 0.0f);     // a creek is swum

    // In the water: a boat beside him rather than the seat he has in one far away, but not for a few metres.
    CHECK(takesNearer(25.0f, 368.0f) && takesNearer(3.0f, 60.0f));
    CHECK(!takesNearer(25.0f, 40.0f) && !takesNearer(50.0f, 90.0f));
    // A boat has put him off: he goes ashore, and not back in; elsewhere, or a minute later, any boat will do.
    CHECK(justLanded(10.0, 20.0f) && !justLanded(10.0, 80.0f) && !justLanded(70.0, 5.0f));

    FordFacts ford;
    ford.longest = 40.0f;
    CHECK(fordBy(ford) == FordSwims);
    ford.longest = 200.0f;
    CHECK(fordBy(ford) == FordWaits);
    ford.waited = 61.0;                             // no boat has come: that far he swims
    CHECK(fordBy(ford) == FordSwims);
    ford.longest = 600.0f;
    CHECK(fordBy(ford) == FordGivesUp);
    ford.waited = 5.0;
    CHECK(fordBy(ford) == FordWaits);
    ford.afloat = true;                             // he is in the water already: on, to the nearest place where he comes out
    CHECK(fordBy(ford) == FordSwims);
    ford = FordFacts();
    ford.longest = 100.0f;
    ford.boats = false;                             // nothing ever lay near here: what is there to wait for
    CHECK(fordBy(ford) == FordSwims);
    ford.longest = 600.0f;
    CHECK(fordBy(ford) == FordWaits);               // he thinks about it before he says that it cannot be done
    ford.waited = 21.0;
    CHECK(fordBy(ford) == FordGivesUp);
}

// A sniper with somebody at his door: the pistol (4 against 5, as the mods have it), and the rifle again when the other is gone.
static void handyWeapons()
{
    const float pistol = 4.0f, rifle = 5.0f;
    CHECK(handy(6.0f, false, false) * pistol > handy(6.0f, true, true) * rifle);
    CHECK(handy(14.0f, false, false) * pistol > handy(14.0f, true, true) * rifle);
    CHECK(handy(30.0f, false, true) * pistol < handy(30.0f, true, false) * rifle);
    CHECK(handy(19.5f, false, true) * pistol > handy(19.5f, true, false) * rifle);      // with it in his hand he goes on with it
    CHECK(handy(19.5f, true, true) * rifle > handy(19.5f, false, false) * pistol);
    CHECK(handy(6.0f, false, true) * rifle > handy(6.0f, false, false) * pistol);       // nobody puts an assault rifle away for a pistol
    CHECK(handy(200.0f, false, false) == 1.0f && handy(200.0f, true, false) == 1.0f);
    CHECK(isPrecise(true, 90.0f, 30) && isPrecise(false, 180.0f, 5) && !isPrecise(false, 110.0f, 5) && !isPrecise(false, 150.0f, 100));
}

int main()
{
    handyWeapons();
    scores();
    arbiter();
    pressure();
    shells();
    postures();
    pace();
    eyes();
    spots();
    cover();
    squad();
    openGround();
    homes();
    objectives();
    weaponSays();
    rides();
    leader();
    ridesWorth();
    ridesStop();
    spawning();
    levels();
    noticing();
    weapons();
    vehicles();
    driving();
    workingFree();
    boarding();
    detours();
    traps();
    bars();
    trail();
    freshGround();
    straying();
    shores();
    rests();
    floors();
    givingWay();
    meetings();
    struggling();
    crossings();
    std::printf("bot_brain_rules: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
