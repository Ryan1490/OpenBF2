// [CHOSEN, not recovered] docs/bot-soldiers.md: the rules of the soldiers that need no engine.
#undef NDEBUG
#include <cassert>
#include <cstdio>

#include "../BF2/AI/AIDLL/AI/Brain/GearRules.h"
#include "../BF2/AI/AIDLL/AI/Brain/StanceRules.h"

using namespace dice::hfe::ai::brain;

int main()
{
    // ---- mines
    const MineRules road = mineRules(true, 6.0f), passage = mineRules(false, 6.0f);
    MineSpot spot;
    spot.before = 40.0f;
    spot.width = 6.0f;
    spot.walk = 20.0f;
    const float gate = mineSpotScore(spot, road);
    spot.width = 20.0f;
    assert(gate > 0.6f && mineSpotScore(spot, road) < gate * 0.6f);         // a gate, not a field
    spot.width = 6.0f;
    spot.other = 4.0f;
    assert(mineSpotScore(spot, road) == 0.0f);                              // one lies there
    spot.other = 100.0f;
    spot.before = 5.0f;
    assert(mineSpotScore(spot, road) == 0.0f && mineSpotScore(spot, passage) == 0.0f);
    spot.before = 15.0f;
    assert(mineSpotScore(spot, passage) > 0.3f && mineSpotScore(spot, road) == 0.0f);
    spot.seen = true;
    assert(mineSpotScore(spot, passage) == 0.0f);

    // ---- a charge that waits
    AmbushFacts facts;
    assert(!setsOff(facts, 6.0f));
    facts.enemy = 3.0f;
    facts.enemies = 1;
    facts.own = 20.0f;
    assert(!setsOff(facts, 6.0f));                                          // a moment for the others
    facts.waited = 1.0f;
    assert(setsOff(facts, 6.0f));
    facts.friendly = 7.0f;
    assert(!setsOff(facts, 6.0f));                                          // one of his own
    facts.friendly = 30.0f;
    facts.own = 10.0f;
    assert(!setsOff(facts, 6.0f));                                          // he would go with them
    facts.hidden = true;
    assert(setsOff(facts, 6.0f));
    facts.waited = 0.0f;
    facts.enemies = 2;
    assert(setsOff(facts, 6.0f));

    // ---- keys
    KeyPress key;
    assert(!key.at(10.0, false, 0.2, 1.0) && key.at(10.0, true, 0.2, 1.0) && key.at(10.1, true, 0.2, 1.0));
    assert(!key.at(10.25, true, 0.2, 1.0) && !key.at(11.0, true, 0.2, 1.0) && key.at(11.3, true, 0.2, 1.0) && key.count == 2);
    assert(!key.at(11.35, false, 0.2, 1.0));

    // ---- fire at where one was
    SuppressFacts seen;
    seen.unseen = 1.0f;
    seen.away = 40.0f;
    seen.left = 6.0f;
    SuppressGun rifle, belt;
    rifle.fit = belt.fit = belt.belt = true;
    const float some = suppressFor(seen, rifle, 1.5f, 4.0f, 0.5f), more = suppressFor(seen, belt, 1.5f, 4.0f, 0.5f);
    assert(some > 0.5f && more > some);
    seen.covers = true;
    assert(suppressFor(seen, rifle, 1.5f, 4.0f, 0.5f) > some);
    seen.covers = false;
    seen.blocked = true;
    assert(suppressFor(seen, belt, 1.5f, 4.0f, 0.5f) == 0.0f);              // a friend in the way
    seen.blocked = false;
    seen.clear = false;
    assert(suppressFor(seen, belt, 1.5f, 4.0f, 0.5f) == 0.0f);
    seen.clear = true;
    seen.left = 1.0f;
    assert(suppressFor(seen, rifle, 1.5f, 4.0f, 0.5f) == 0.0f && suppressFor(seen, belt, 1.5f, 4.0f, 0.5f) > 0.0f);
    seen.left = 6.0f;
    seen.unseen = 5.0f;
    assert(suppressFor(seen, rifle, 1.5f, 4.0f, 0.5f) == 0.0f && suppressFor(seen, belt, 1.5f, 4.0f, 0.5f) > 0.0f);
    seen.unseen = 1.0f;
    seen.sure = false;
    assert(suppressFor(seen, rifle, 1.5f, 4.0f, 0.5f) == 0.0f);
    assert(suppressFor(seen, SuppressGun(), 1.5f, 4.0f, 0.5f) == 0.0f);

    // ---- what a round weighs
    assert(roundWeight(2.0f, 0.0f, 0.0f, 30, 100.0f) == 1.0f && roundWeight(1.5f, 0.0f, 0.0f, 15, 30.0f) < 1.0f);
    assert(roundWeight(4.0f, 1.0f, 0.0f, 100, 200.0f) == 2.0f && roundWeight(2.0f, 0.0f, 0.0f, 100, 110.0f) > 1.0f);
    assert(roundWeight(2.5f, 0.0f, 0.0f, 10, 250.0f) > 1.5f && roundWeight(5.0f, 5.0f, 3.0f, 1, 300.0f) > 2.0f);

    // ---- a flash
    assert(blindFor(20.0f, 17.5f, 3.0f, 15.0f) == 0.0f && blindFor(0.0f, 17.5f, 3.0f, 15.0f) == 15.0f);
    assert(blindFor(17.0f, 17.5f, 3.0f, 15.0f) > 3.0f && blindFor(17.0f, 17.5f, 3.0f, 15.0f) < 4.0f);

    // ---- how he uses his cover
    StanceFacts wall;
    assert(stanceFor(wall, 0.5f) == StanceNone);
    wall.hidesProne = true;
    assert(stanceFor(wall, 0.5f) == StanceFlat);
    wall.hidesCrouched = wall.overIt = true;
    assert(stanceFor(wall, 0.5f) == StanceLow);
    wall.right = 0.45f;
    wall.chest = 0.2f;
    assert(stanceFor(wall, 0.5f) == StanceRight);                           // the edge is right there, and the wall is low
    wall.hidesStanding = true;
    wall.right = -1.0f;
    assert(stanceFor(wall, 0.5f) == StanceNone);                            // too high, and no edge near
    wall.left = 1.25f;
    assert(stanceFor(wall, 0.5f) == StanceLeft);
    wall.right = 1.25f;
    assert(stanceFor(wall, 0.0f) == StanceLeft && stanceFor(wall, 1.0f) == StanceRight);        // not always the same

    PeekFacts peek;
    const float calmOut = looksOut(peek, 0.5f), calmIn = staysIn(peek, 0.5f);
    assert(calmOut > calmIn);                                               // on watch he watches
    peek.contact = true;
    peek.unseen = 1.0f;
    assert(looksOut(peek, 0.5f) < 2.0f && staysIn(peek, 0.5f) < 3.0f);
    const float fresh = staysIn(peek, 0.5f);
    peek.pressure = 0.8f;
    assert(staysIn(peek, 0.5f) > fresh);
    peek.pressure = 0.0f;
    peek.unseen = 11.0f;
    assert(staysIn(peek, 0.5f) > fresh);

    assert(poseOf(StanceLeft, true, true, false, 1.0f).lean < -0.9f && poseOf(StanceRight, true, false, false, 1.0f).lean > 0.9f);
    assert(poseOf(StanceRight, false, false, false, 1.0f).gun > 0.5f && poseOf(StanceLow, false, false, false, 1.0f).gun < 0.0f);
    assert(poseOf(StanceRight, false, false, true, 1.0f).gun == 0.0f && poseOf(StanceLow, true, true, false, 1.0f).gun == 0.0f);
    assert(poseOf(StanceRight, false, false, false, 1.5f).hips == 1.0f && poseOf(StanceLeft, false, false, false, -0.6f).hips == -0.5f);
    assert(poseOf(StanceRight, true, false, false, 1.5f).hips == 0.0f && poseOf(StanceNone, false, false, false, 1.5f).hips == 0.0f);
    std::puts("bot soldiers: ok");
    return 0;
}
