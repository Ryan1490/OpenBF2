// [CHOSEN, not recovered] Retail fixes: Weapons say what bots use them for.
#undef NDEBUG
#include "../BF2/AI/AIInterface/BFKnowledge/WeaponUse.h"
#include "../BF2/AI/AIDLL/AI/AIBot/GadgetRules.h"
#include <cassert>
#include <cstdio>

int main()
{
    using namespace dice::hfe::ai;
    // Smoke to get forward: they are held up by fire from some way off, with ground still to cross.
    assert(gadget::smokesForward(true, 40.0f, 60.0f) && !gadget::smokesForward(false, 40.0f, 60.0f));
    assert(!gadget::smokesForward(true, 10.0f, 60.0f) && !gadget::smokesForward(true, 40.0f, 15.0f) && !gadget::smokesForward(true, 40.0f, 140.0f));
    assert(weaponRoleFromName("Grenade") == WRGrenade && weaponRoleFromName("antitank") == WRAntiTank);
    assert(weaponRoleFromName("Gren") == WRUndeclared && weaponRoleFromName("Grenades") == WRUndeclared);
    assert(weaponRoleFromName("") == WRUndeclared && weaponRoleFromName("Mine") == WRUndeclared);
    assert(weaponRoleFromName("mineat") == WRMineAT && weaponRoleFromName("MineAP") == WRMineAP);
    for (int r = WRDefault; r < WRCount; ++r)
        assert(weaponRoleFromName(weaponRoleName(static_cast<WeaponRole>(r))) == r);
    WeaponUse use;
    for (int guessed = 0; guessed < 5; ++guessed)
        assert(use.engineType(guessed) == guessed);                 // nothing declared, nothing changes
    use.role = WRDefault;
    assert(use.engineType(4) == 0);                                 // sticky, but no C4
    use.role = WRSmoke;
    assert(use.engineType(0) == 5);
    // What only our AI uses is no gun, no medikit and no charge to the rest: that takes 0 to 4.
    const WeaponRole ours[] = {WRMineAT, WRMineAP, WRBinoculars, WRGrapple, WRZipline};
    for (int i = 0; i < 5; ++i)
    {
        use.role = ours[i];
        assert(use.engineType(4) > 4);
    }
    assert(weaponRoleFromName("grenadelauncher") == WRLauncher && weaponRoleFromName("Grenade") != WRLauncher);
    const WeaponRole guns[] = {WRFlash, WRTearGas, WRSupport, WRGrenade, WRLauncher};
    for (int i = 0; i < 4; ++i)
    {
        use.role = guns[i];
        assert(use.engineType(0) == 0 && isLobbed(guns[i]) == (i != 2));
    }

    using namespace gadget;
    // Four bots of a squad see the same man behind a wall: one throws.
    ThrowBook book;
    assert(!book.refuses(100, 1, 1, 3, 0, 0, 25, 10, 15));
    book.claim(100, 1, 1, 3, 0, 0);
    assert(!book.refuses(100.5, 1, 1, 3, 0, 0, 25, 10, 15));        // his own claim is no hindrance
    assert(book.refuses(100.5, 2, 1, 3, 80, 0, 25, 10, 15));        // same squad
    assert(book.refuses(100.5, 3, 1, 4, 5, 0, 25, 10, 15));         // another squad, same place
    assert(!book.refuses(100.5, 4, 1, 4, 80, 0, 25, 10, 15) && !book.refuses(100.5, 5, 2, 3, 0, 0, 25, 10, 15));
    assert(book.recent(100.5, 1, 1, 35) == 0 && book.recent(100.5, 2, 1, 35) == 1);
    const Throw first = book.threw(101, 1, 1, 3, 500, 500);
    assert(first.x == 0 && first.z == 0);                           // where he meant it to go
    assert(book.refuses(110, 2, 1, 3, 80, 0, 25, 10, 15) && !book.refuses(111.5, 2, 1, 3, 80, 0, 25, 10, 15));
    assert(book.refuses(115, 3, 1, 4, 5, 0, 25, 10, 15) && !book.refuses(116.5, 3, 1, 4, 5, 0, 25, 10, 15));
    assert(book.refuses(125, 1, 1, 3, 80, 0, 25, 10, 15) && !book.refuses(126.5, 1, 1, 3, 80, 0, 25, 10, 15));
    assert(!book.refuses(101.5, 1, 1, 3, 0, 0, 0, 0, 0));           // all delays off
    assert(book.recent(130, 9, 1, 35) == 1 && book.recent(137, 9, 1, 35) == 0 && book.recent(130, 9, 2, 35) == 0);
    assert(!book.refuses(2, 1, 1, 3, 0, 0, 25, 10, 15));            // the next map

    // It cannot get the grenade off: it gives up, and another one may try.
    ThrowBook stuck;
    for (double t = 0; t <= 8; t += 1)
    {
        assert(!stuck.refuses(50 + t, 1, 1, 3, 0, 0, 25, 10, 15));
        stuck.claim(50 + t, 1, 1, 3, 0, 0);
    }
    assert(stuck.refuses(58.5, 1, 1, 3, 0, 0, 25, 10, 15) && stuck.refuses(87, 1, 1, 3, 0, 0, 25, 10, 15));
    assert(!stuck.refuses(59, 2, 1, 3, 0, 0, 25, 10, 15) && !stuck.refuses(89, 1, 1, 3, 0, 0, 25, 10, 15));
    // It changed its mind: the claim ends by itself.
    stuck.claim(90, 1, 1, 3, 0, 0);
    assert(stuck.refuses(93, 2, 1, 3, 0, 0, 25, 10, 15) && !stuck.refuses(95, 2, 1, 3, 0, 0, 25, 10, 15));

    ShooterBook shooters;
    shooters.aims(10, 1, 1, 77);
    shooters.aims(11, 2, 1, 77);
    shooters.aims(11, 3, 2, 77);
    assert(shooters.others(12, 9, 1, 77) == 2 && shooters.others(12, 1, 1, 77) == 1 && shooters.others(12, 9, 1, 78) == 0);
    assert(shooters.others(15.5, 9, 1, 77) == 1 && shooters.others(1, 9, 1, 77) == 0);

    assert(facesFront(frontCosine(0, 1, 0, 0, 0, 50)) && facesFront(frontCosine(0, 1, 0, 0, 40, 50)));
    assert(!facesFront(frontCosine(0, 1, 0, 0, 50, 0)) && seesSide(frontCosine(0, 1, 0, 0, 50, 0)));
    assert(seesSide(frontCosine(0, 1, 0, 0, 0, -50)) && !seesSide(frontCosine(0, 1, 0, 0, 40, 50)));
    float x, z;
    towards(0, 0, 100, 0, 6, x, z);
    assert(x == 6 && z == 0);
    towards(0, 0, 8, 0, 6, x, z);
    assert(x == 4);
    // A soldier without rockets counts as nearly out of ammunition; a vehicle and everybody else as before.
    assert(ammoLeft(0.0f, true) == kEmptyLeft && ammoLeft(0.0f, false) == 0.0f);
    assert(ammoLeft(0.4f, true) == 0.4f && ammoLeft(1.0f, true) == 1.0f && ammoLeft(-1.0f, true) == -1.0f);
    // The supplies do not help: the bot leaves him after 20 s and comes back after a minute.
    SupplyBook supplies;
    for (double t = 0; t <= 20; t += 0.5)
        assert(!supplies.useless(10 + t, 1, 7, true));
    assert(supplies.useless(30.5, 1, 7, true) && supplies.useless(80, 1, 7, false));
    assert(!supplies.useless(80, 1, 8, false) && !supplies.useless(80, 2, 7, true));
    assert(!supplies.useless(91, 1, 7, true));
    assert(!supplies.useless(3, 1, 7, true));                        // the next map
    // On the way there the time does not count.
    for (double t = 0; t <= 60; t += 1)
        assert(!supplies.useless(200 + t, 3, 7, false));
    std::puts("gadget_rules OK");
}
