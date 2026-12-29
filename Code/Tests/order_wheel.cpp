// [CHOSEN, not recovered] docs/orders.md: the wheel of the orders and the line that understands two letters. Without the engine and without files of the game.
#include "../BF2/Game/Command/CommandLink.h"
#include "../BF2/Game/Orders/OrderWheel.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe::orders;
namespace command = dice::hfe::command;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

void slices()
{
    Wheel wheel;
    wheel.moves(0.0f, -0.8f);
    check(wheel.deed() < 0, "a wheel that is closed chooses nothing");
    wheel.opens(Leader);
    check(wheel.deed() < 0 && wheel.means() < 0, "nothing is chosen before the mouse moves");
    wheel.moves(0.0f, -0.1f);
    check(wheel.deed() < 0, "nor by a trembling hand");
    wheel.moves(0.0f, -0.6f);
    check(wheel.deed() == Attack, "up: attack");
    for (int i = 0; i < kDeeds; ++i)
    {
        const float turned = 6.2831853f * static_cast<float>(i) / kDeeds;
        Wheel one;
        one.opens(Leader);
        one.moves(0.8f * std::sin(turned), -0.8f * std::cos(turned));
        check(one.deed() == i && one.means() < 0, "each slice where it is drawn");
    }
    // A mod can have fewer slices, in an order of its own.
    Wheel four;
    four.has({ Hold, Follow, Regroup, Attack }, { Crate, Vehicle });
    four.opens(Leader, 2);
    four.moves(0.0f, -0.8f);
    check(four.deed() == Hold && four.slice() == 0, "the first slice of a mod is at the top");
    four.moves(0.8f, 0.8f);
    check(four.deed() == Follow, "and each of four has a quarter");
    four.opens(Leader, 2);
    four.rolls(-1);
    check(four.means() == Vehicle && four.ride() == 1, "from the other end: its last one, with the last vehicle");
    four.rolls(-1);
    check(four.means() == Vehicle && four.ride() == 0, "then the vehicle before it");
    four.rolls(-1);
    check(four.means() == Crate, "and what comes before");
    four.has({}, {});
    four.opens(Leader);
    four.moves(0.0f, -0.8f);
    four.rolls(1);
    check(four.deed() < 0 && four.means() < 0, "a wheel with nothing on it chooses nothing");
    wheel.moves(9.0f, 0.0f);
    check(wheel.x() < 1.4f && wheel.deed() < 0 && wheel.means() >= 0, "beyond the rim on the right are the means");
    wheel.moves(-9.0f, 0.0f);
    check(wheel.means() < 0 && wheel.deed() == Follow, "on the left there are none");
    wheel.opens(Leader);
    wheel.rolls(1);
    check(wheel.means() == Artillery, "the wheel of the mouse goes to them");
    wheel.rolls(1);
    wheel.rolls(1);
    check(wheel.means() == Crate, "and through them");
    wheel.rolls(-3);
    check(wheel.means() == Drone, "a notch at a time, there and back");
    wheel.rolls(-1);
    wheel.rolls(-1);
    // With three vehicles to choose from the wheel of the mouse goes through them where it is on that slice, and past them on.
    Wheel three;
    three.opens(Commander, 3);
    for (int i = 0; i < 4; ++i)
        three.rolls(1);
    check(three.means() == Vehicle && three.ride() == 0, "the vehicles on the wheel: three.means() == Vehicle && three.ride() == 0");
    three.rolls(1);
    three.rolls(1);
    check(three.means() == Vehicle && three.ride() == 2, "the vehicles on the wheel: three.means() == Vehicle && three.ride() == 2");
    three.rolls(-1);
    check(three.ride() == 1, "the vehicles on the wheel: three.ride() == 1");
    three.rolls(-1);
    three.rolls(-1);
    check(three.means() == Crate && three.ride() == -1, "the vehicles on the wheel: three.means() == Crate && three.ride() == -1");
    three.rolls(1);
    check(three.means() == Vehicle && three.ride() == 0, "the vehicles on the wheel: three.means() == Vehicle && three.ride() == 0");
    three.rolls(1);
    three.rolls(1);
    three.rolls(1);
    check(three.means() == -1 && three.deed() == -1 && three.ride() == -1, "the vehicles on the wheel: three.means() == -1 && three.deed() == -1 && three.ride() == -1");
    three.rolls(-1);
    check(three.means() == Vehicle && three.ride() == 2, "the vehicles on the wheel: three.means() == Vehicle && three.ride() == 2");
    three.opens(Leader, 0);
    three.rolls(-1);
    check(three.means() == Vehicle && three.ride() == -1, "the vehicles on the wheel: three.means() == Vehicle && three.ride() == -1");
    check(wheel.means() < 0 && wheel.deed() < 0, "and out again");
    wheel.picks(3);
    wheel.picks(5);
    wheel.picks(3);
    check(!wheel.picked(3) && wheel.picked(5) && wheel.picks().size() == 1, "a number on and off");
    wheel.opens(Leader);
    check(wheel.picks().empty(), "the next time it begins anew");
}

Aim at(Aim::Kind kind, int side = 0, int object = -1)
{
    Aim aim;
    aim.kind = kind;
    aim.side = side;
    aim.object = object;
    return aim;
}

void orders()
{
    const std::vector<int> none, two = { 217, 219 };
    std::vector<Act> acts = actsOf(Leader, Attack, at(Aim::Flag, 2), none, none);
    check(acts.size() == 2 && acts[0].kind == Act::Stance && acts[0].who == -1 && acts[0].job == command::StanceFree && acts[1].kind == Act::ToSquad && acts[1].order == OrderAttack,
          "a flag of theirs is taken, by all of the squad");
    acts = actsOf(Leader, Attack, at(Aim::Ground), none, none);
    check(acts.back().order == OrderAttack && acts.back().where == Act::There, "a place is attacked");
    acts = actsOf(Leader, Cover, at(Aim::Flag, 1), two, none);
    check(acts.size() == 2 && acts[0].kind == Act::Bot && acts[0].who == 217 && acts[1].who == 219 && acts[0].job == command::JobHold, "two soldiers alone: the others go on");
    acts = actsOf(Leader, Follow, at(Aim::Nothing), none, none);
    check(acts.size() == 2 && acts[0].job == command::StanceFollow && acts[1].order == OrderMove && acts[1].where == Act::AtHimself, "to follow him needs no place; the players see where he is");
    acts = actsOf(Leader, Mount, at(Aim::Machine, 1, 77), none, none);
    check(acts.size() == 2 && acts[0].kind == Act::Stance && acts[0].who == -1 && acts[0].job == command::StanceMount && acts[0].where == Act::There && acts[1].where == Act::There,
          "into the vehicle that he looks at");
    check(actsOf(Leader, Mount, at(Aim::Machine, 0, 77), two, none)[1].where == Act::There, "also two of them, and one that is nobody's");
    check(actsOf(Leader, Mount, at(Aim::Machine, 2, 77), none, none)[0].where == Act::Nowhere && actsOf(Leader, Mount, at(Aim::Ground), none, none)[0].where == Act::Nowhere,
          "into his own when he looks at nothing that they could take");
    acts = actsOf(Leader, Regroup, at(Aim::Ground), two, none);
    check(acts.size() == 2 && acts[0].kind == Act::Stance && acts[0].job == command::StanceRegroup && acts[0].where == Act::Nowhere, "nor for two of them");
    check(actsOf(Leader, Destroy, at(Aim::Machine, 2, 77), none, none).back().order == OrderDestroy, "a tank of theirs");
    check(actsOf(Leader, Destroy, at(Aim::Post, 1, 78), none, none).back().order == OrderRepair && actsOf(Leader, Destroy, at(Aim::Post, 1, 78), two, none)[0].job == command::JobRepair,
          "an installation of ours is repaired");
    check(actsOf(Leader, Attack, at(Aim::Nothing), none, none).empty() && actsOf(Leader, Attack, at(Aim::Machine, 1), none, none).empty(), "the sky and a friend are not attacked");
    check(actsOf(Member, Attack, at(Aim::Flag, 2), none, none).empty() && actsOf(Member, Artillery, at(Aim::Flag, 2)).empty(), "who leads nobody orders nobody");

    const std::vector<int> squads = { 2, 4 };
    acts = actsOf(Commander, Attack, at(Aim::Flag, 2), none, squads);
    check(acts.size() == 2 && acts[0].kind == Act::FromCommander && acts[0].who == 2 && acts[1].who == 4 && acts[0].order == OrderAttack, "a commander orders squads");
    check(actsOf(Commander, Follow, at(Aim::Ground), none, squads).empty() && actsOf(Commander, Attack, at(Aim::Ground), none, none).empty(), "none follows him, and he has to say which one");
    acts = actsOf(Leader, Artillery, at(Aim::Ground));
    check(acts.size() == 1 && acts[0].kind == Act::Request && acts[0].order == AsksArtillery, "a leader asks for the guns");
    acts = actsOf(Commander, Crate, at(Aim::Ground));
    check(acts.size() == 1 && acts[0].kind == Act::Use && acts[0].job == command::AssetCrate, "a commander has a crate dropped");

    // The game has a mark for 4 to 9 alone, and ends itself for any other order on a place (OrderMarker.cpp).
    bool marked = true;
    for (int chair = Member; chair <= Commander; ++chair)
        for (int deed = 0; deed < kDeeds; ++deed)
            for (int kind = Aim::Nothing; kind <= Aim::Post; ++kind)
                for (int side = 0; side < 3; ++side)
                    for (const Act& act : actsOf(static_cast<Chair>(chair), static_cast<Deed>(deed), at(static_cast<Aim::Kind>(kind), side, 12), none, chair == Commander ? squads : none))
                        marked = marked && ((act.kind != Act::ToSquad && act.kind != Act::FromCommander) || (act.order >= OrderMove && act.order <= OrderMine));
    check(marked, "whatever he looks at, the game has a mark for the order");
}

void line()
{
    const std::vector<Called> squads = { { "Alpha", 1 }, { "Bravo", 2 }, { "Charlie", 3 } };
    const std::vector<Called> places = { { "Main Entrance", 101 }, { "Power Plant", 102 }, { "Reactors", 103 }, { "B\xC3\xA2timent Nord", 104 } };
    const std::vector<Called> deeds = { { "attaquer", 0 }, { "d\xC3\xA9" "fendre", 1 }, { "aller", 2 } };
    const std::vector<Called> means = { { "artillerie", 0 }, { "ravitaillement", 1 } };
    std::vector<Guess> found = guesses("b pow", squads, places, deeds, means, 4);
    check(found.size() == 4 && found[0].squad == 1 && found[0].place == 1 && found[0].deed == 0 && found[1].deed == 1 && found[2].means == 0 && found[3].means == 1,
          "Bravo and Power Plant: to attack it, to defend it, guns, a crate");
    found = guesses("ch def rea", squads, places, deeds, means, 4);
    check(found.size() == 1 && found[0].squad == 2 && found[0].place == 2 && found[0].deed == 1, "with what to do there is one meaning");
    check(guesses("br pp", squads, places, deeds, means, 4)[0].place == 1, "the first letters of a name of two words");
    check(guesses("bat", squads, places, deeds, means, 4)[0].place == 3 && fits("batiment", places[3].name) > 0, "accents need not be typed");
    check(guesses("nord", squads, places, deeds, means, 4)[0].place == 3, "nor its first word");
    check(guesses("power pl", squads, places, deeds, means, 4)[0].place == 1, "nor only one");
    check(guesses("zzz", squads, places, deeds, means, 4).empty() && guesses("  ", squads, places, deeds, means, 4).empty() && guesses("b zzz", squads, places, deeds, means, 4).empty(),
          "nothing for what nobody understands");
    check(fits("a", "Alpha") > fits("a", "Power Alley") && fits("alpha", "Alpha") > fits("alp", "Alpha"), "the beginning first, and the more the better");
}

} // anonymous namespace

int main()
{
    slices();
    orders();
    line();
    std::printf(s_failed ? "order wheel: %d check(s) failed\n" : "order wheel: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
