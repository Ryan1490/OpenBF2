// Rules and contracts of the bots' brain (docs/bot-brain.md): nothing of the engine runs here.
// cl /nologo /EHsc /std:c++14 /MD /W4 Code/Tests/bot_brain_rules.cpp

#include <cstdio>
#include <cstring>

#include "../BF2/AI/AIDLL/AI/Brain/BrainContracts.h"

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

static void boarding()
{
    CHECK(mayBoard(60.0f, 0.0f, -1.0f, 1000.0f, false));
    CHECK(!mayBoard(60.0f, 0.5f, -1.0f, 1000.0f, false) && mayBoard(60.0f, 0.5f, -1.0f, 1000.0f, true));
    CHECK(!mayBoard(60.0f, 0.0f, 30.0f, 1000.0f, false) && mayBoard(60.0f, 0.0f, 30.0f, 1000.0f, true));
    CHECK(!mayBoard(60.0f, 0.0f, -1.0f, 40.0f, false) && mayBoard(60.0f, 0.0f, -1.0f, 40.0f, true));
    CHECK(!mayBoard(60.0f, 0.0f, 10.0f, 1000.0f, true) && mayBoard(8.0f, 0.0f, 10.0f, 5.0f, false));
    CHECK(!mayBoard(8.0f, 0.7f, -1.0f, 1000.0f, true));
}

int main()
{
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
    levels();
    noticing();
    weapons();
    vehicles();
    boarding();
    std::printf("bot_brain_rules: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
