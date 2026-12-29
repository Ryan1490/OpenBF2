// [CHOSEN, not recovered] docs/bot-soldiers.md: the rules of the soldiers that need no engine.
#undef NDEBUG
#include <cassert>
#include <cstdio>

#include "../BF2/AI/AIDLL/AI/Brain/GearRules.h"
#include "../BF2/AI/AIDLL/AI/Brain/HuntRules.h"
#include "../BF2/AI/AIDLL/AI/Brain/StanceRules.h"

using namespace dice::hfe::ai::brain;

int main()
{
    // A thing that lies there: he pulls when he is on it, not four degrees beside it; what he only aimed at does not count.
    assert(onThing(0.15f, 7.0f) > std::cos(0.022f) && onThing(0.15f, 7.0f) < std::cos(0.020f));
    assert(onThing(0.15f, 45.0f) < 0.99999f);
    assert(onThing(9.0f, 2.0f) > 0.9975f);
    assert(!leavesThing(5, 11.0) && leavesThing(6, 3.0) && leavesThing(0, 12.5));

    // ---- one of them goes round to somebody who hides: the others fire at the place as long as that takes
    SuppressFacts hides;
    hides.unseen = 20.0f; hides.away = 40.0f; hides.left = 3.0f; hides.covers = true;
    SuppressGun gun;
    gun.fit = true;
    assert(suppressFor(hides, gun, 1.5f, 4.0f, 0.5f) == 0.0f);              // long gone, for all they know
    hides.flanked = true;
    assert(suppressFor(hides, gun, 1.5f, 4.0f, 0.5f) > 2.0f);
    hides.blocked = true;
    assert(suppressFor(hides, gun, 1.5f, 4.0f, 0.5f) == 0.0f);              // he is in the way himself

    // ---- somebody who does not show himself any more
    HuntRules after;
    HuntFacts man;
    man.away = 26.0f; man.unseen = man.idle = 10.0f; man.mates = 3;
    assert(goesAfter(man, after, 0.5f));
    man.after = 1;
    assert(goesAfter(man, after, 0.5f));                                    // two of four
    man.after = 2;
    assert(!goesAfter(man, after, 0.5f));
    man.after = 0; man.mates = 0;
    assert(!goesAfter(man, after, 0.5f) && goesAfter(man, after, 0.8f));    // nobody would hold the place; the bold do not mind
    man.contested = true;
    assert(goesAfter(man, after, 0.5f));                                    // the flag is not taken as long as he is there
    man.unseen = man.idle = 4.0f;
    assert(goesAfter(man, after, 0.5f));
    man.contested = false; man.mates = 3;
    assert(!goesAfter(man, after, 0.0f) && !goesAfter(man, after, 0.5f));   // he may look out again
    man.unseen = 10.0f; man.idle = 1.0f;
    assert(!goesAfter(man, after, 0.5f));                                   // he has just seen another
    man.idle = 3.5f;
    assert(goesAfter(man, after, 0.5f));                                    // he need not look at nobody for as long as that one hides
    man.idle = 10.0f; man.pressure = 0.5f;
    assert(!goesAfter(man, after, 0.5f));
    man.pressure = 0.0f; man.away = 60.0f;
    assert(!goesAfter(man, after, 0.5f));
    man.away = 5.0f;
    assert(goesAfter(man, after, 0.5f));                                    // behind the wall
    man.away = 2.0f;
    assert(!goesAfter(man, after, 0.5f));
    man.away = 26.0f; man.unseen = 50.0f;
    assert(!goesAfter(man, after, 0.5f));                                   // long gone
    // A grenade first: he has gone behind something a moment ago, far enough for the blast and near enough for the arm.
    assert(lobs(20.0f, 4.0f, 9.0f, 40.0f, 11.0f, 2.5f) && !lobs(20.0f, 1.0f, 9.0f, 40.0f, 11.0f, 2.5f));
    assert(!lobs(20.0f, 16.0f, 9.0f, 40.0f, 11.0f, 2.5f));                  // he has long gone on
    assert(!lobs(10.0f, 4.0f, 9.0f, 40.0f, 11.0f, 2.5f) && lobs(10.0f, 4.0f, 7.0f, 65.0f, 6.0f, 2.5f));
    assert(!lobs(45.0f, 4.0f, 9.0f, 40.0f, 11.0f, 2.5f) && !lobs(20.0f, 4.0f, 9.0f, 40.0f, 11.0f, 0.0f));
    // What he throws at 45 degrees with 20 m/s is 20 m on and at its highest after 1.41 s, and 40 m on at the same height after twice that.
    const dice::hfe::Vec3 hand = {0.0f, 1.5f, 0.0f}, slope = {0.7071f, 0.7071f, 0.0f};
    const dice::hfe::Vec3 top = onArc(hand, slope, 20.0f, -10.0f, 1.4142f), end = onArc(hand, slope, 20.0f, -10.0f, 2.8284f);
    assert(std::fabs(top.x - 20.0f) < 0.1f && std::fabs(top.y - 11.5f) < 0.1f && std::fabs(end.x - 40.0f) < 0.1f && std::fabs(end.y - 1.5f) < 0.1f);
    // It first touches something at 3 m from him; well off the mark; where it should.
    assert(!landsWell(3.0f, 28.0f, 9.0f) && !landsWell(20.0f, 11.0f, 9.0f) && landsWell(29.0f, 2.0f, 9.0f) && !landsWell(9.5f, 2.0f, 9.0f));
    // One of ours comes by there before it goes off: as far as he runs in that time, on his way, not beyond his place.
    const dice::hfe::Vec3 here = {0.0f, 0.0f, 0.0f}, there = {40.0f, 0.0f, 0.0f}, target = {18.0f, 0.0f, 6.0f}, behind = {-14.0f, 0.0f, 0.0f};
    assert(comesBy(here, there, target, 10.0f, 22.0f) && !comesBy(here, there, target, 5.0f, 22.0f));
    assert(!comesBy(here, there, behind, 10.0f, 22.0f) && !comesBy(here, there, there, 10.0f, 22.0f));
    assert(comesBy(here, target, target, 10.0f, 22.0f) && !comesBy(here, here, target, 10.0f, 22.0f));
    // Nobody in sight, and the flag tells that somebody is there: it does not turn, or it turns the wrong way.
    assert(goesWell(1, 1, 1.0f, 0.0f) && goesWell(1, 1, 0.4f, 0.1f) && !goesWell(1, 1, 0.4f, 0.0f) && !goesWell(1, 1, 0.9f, -0.1f));
    assert(goesWell(2, 1, 0.6f, -0.1f) && !goesWell(2, 1, 0.6f, 0.0f) && !goesWell(2, 1, 1.0f, 0.0f) && !goesWell(2, 1, 0.6f, 0.1f));
    assert(goesWell(0, 1, 0.3f, 0.1f) && !goesWell(0, 1, 0.0f, 0.0f));
    // They look for a minute, then they have a minute's rest from it: some flags never turn, whoever stands there.
    assert(!looksNow(4.0f, 5.0f) && looksNow(5.0f, 5.0f) && looksNow(64.0f, 5.0f) && !looksNow(66.0f, 5.0f) && looksNow(126.0f, 5.0f));
    assert(!looksNow(20.0f, 0.0f));
    // Where from: he has to see the place, from its side, not on top of it, and not across the open.
    Spot beside;
    beside.view = beside.hidesCrouched = beside.solid = true; beside.way = 25.0f; beside.threat = 14.0f;
    const float well = spotScore(beside, PurposeFlank);
    beside.view = false;
    assert(well > 0.5f && spotScore(beside, PurposeFlank) == 0.0f);
    beside.view = true; beside.exposedWay = 1.0f;
    assert(spotScore(beside, PurposeFlank) < well * 0.7f);
    beside.exposedWay = 0.0f; beside.threat = 34.0f;
    assert(spotScore(beside, PurposeFlank) < well);
    beside.threat = 14.0f; beside.way = 85.0f;
    assert(spotScore(beside, PurposeFlank) < well);
    beside.way = 25.0f; beside.hidesCrouched = false;
    assert(spotScore(beside, PurposeFlank) > well * 0.6f);                  // he goes there to shoot, not to hide
    beside.hidesCrouched = true; beside.aside = 0.2f;
    assert(spotScore(beside, PurposeFlank) < well * 0.75f);                 // from where they are they do not see him either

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
    StanceFacts parapet;                                                    // his eyes are above it, his gun is not
    parapet.hidesCrouched = parapet.overIt = true;
    parapet.right = 0.7f;
    assert(stanceFor(parapet, 0.5f) == StanceLow);
    parapet.gunOver = false;
    assert(stanceFor(parapet, 0.5f) == StanceRight);
    parapet.right = -1.0f;
    assert(stanceFor(parapet, 0.5f) == StanceLow);                          // better that than nothing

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

    // ---- his back to a wall
    Wall back;
    assert(wallThrough(-0.2f, 0.5f, 0.2f, 0.5f, back));                     // half a metre ahead of him, along x
    assert(std::fabs(back.metres - 0.5f) < 0.001f && std::fabs(back.faces + kPi * 0.5f) < 0.001f);       // it looks back at him
    Wall same;
    assert(wallThrough(0.2f, 0.5f, -0.2f, 0.5f, same) && std::fabs(same.faces - back.faces) < 0.001f);   // whichever point comes first
    assert(!wallThrough(0.3f, 0.3f, 0.31f, 0.3f, same));                    // one point is no wall
    Wall slanted;
    assert(wallThrough(1.0f, 0.0f, 0.0f, 1.0f, slanted) && std::fabs(slanted.metres - 0.7071f) < 0.001f);
    // He looks at it along +z: his left is -x. Along it to that side, and a little away from it.
    const float left = alongWall(back, true), right = alongWall(back, false);
    assert(std::cos(left) < -0.98f && std::sin(left) < 0.0f && std::cos(right) > 0.98f && std::sin(right) < 0.0f);
    std::puts("bot soldiers: ok");
    return 0;
}
