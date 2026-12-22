// Game/Kits/KitLists: what a player may put into a kit, and what the server makes of a wish. No game files.
#include "../BF2/Game/Kits/KitLists.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace dice::hfe::kits;

static int failures = 0;

static void check(bool right, const char* what)
{
    if (right)
        return;
    std::printf("FAILED: %s\n", what);
    ++failures;
}

static std::string told(const std::vector<Offer>& offers, int slot)
{
    std::string text;
    for (const Offer& offer : offers)
        if (offer.slot == slot)
            text += (text.empty() ? "" : " ") + offer.item + (offer.own ? "*" : "");
    return text;
}

static const Offer* find(const std::vector<Offer>& offers, const std::string& item)
{
    for (const Offer& offer : offers)
        if (offer.item == item)
            return &offer;
    return 0;
}

static std::vector<Kit> twoArmies()
{
    std::vector<Kit> all;
    all.push_back({ "us_assault", 2, 2, { { "scar", 3, 0 }, { "m9", 2, 0 }, { "frag", 4, 0 }, { "scar_gl", 3, 1 } } });
    all.push_back({ "us_medic", 2, 5, { { "m4", 3, 0 }, { "m9", 2, 0 }, { "medikit", 5, 0 }, { "defib", 6, 0 } } });
    all.push_back({ "ch_assault", 1, 2, { { "ak", 3, 0 }, { "qsz", 2, 0 }, { "frag", 4, 0 } } });
    all.push_back({ "ch_medic", 1, 5, { { "qbz", 3, 0 }, { "qsz", 2, 0 }, { "medikit", 5, 0 } } });
    return all;
}

static bool known(const std::string& item) { return item != "gone"; }

int main()
{
    const std::vector<Kit> all = twoArmies();
    const Kit& medic = all[1];
    const auto nobody = [](const std::string&) { return 0; };
    const auto everything = [](const Offer&) { return true; };
    const auto nothing = [](const Offer& offer) { return offer.level == 0 && offer.unlock == 0; };

    // ---- what is offered without a file
    std::vector<Offer> offers = offersOf(all, medic, AsTheMod, 0, known);
    check(told(offers, 3) == "m4*" && told(offers, 5) == "medikit*" && offers.size() == 4, "as the mod: a kit has what the mod gives it");
    offers = offersOf(all, medic, SameArmy, 0, known);
    check(told(offers, 3) == "m4* scar scar_gl" && told(offers, 2) == "m9*" && told(offers, 4) == "frag", "the same army: every class, each thing once, its own first");
    check(find(offers, "scar_gl")->level == 1 && find(offers, "scar_gl")->place == 2 && find(offers, "m4")->level == 0, "an unlock of the mod stays one, with the class that has it");
    offers = offersOf(all, medic, SameClass, 0, known);
    check(told(offers, 3) == "m4* qbz" && told(offers, 2) == "m9* qsz" && told(offers, 4).empty(), "the same class: of both armies");
    offers = offersOf(all, medic, Everything, 0, known);
    check(told(offers, 3) == "m4* scar scar_gl ak qbz", "everything of the level, one's own army first");

    // ---- what the server makes of a wish
    offers = offersOf(all, medic, SameArmy, 0, known);
    std::vector<Choice> taken = accepted(medic, offers, 0.0, { { 3, "SCAR" }, { 5, "medikit" }, { 9, "scar" } }, nobody, everything);
    check(textOf(taken) == "3:scar", "taken: what is offered at its place, written as the mod does; its own things need no exchange");
    check(accepted(medic, offers, 0.0, { { 3, "ak" }, { 0, "scar" }, { 10, "scar" }, { 3, "gone" } }, nobody, everything).empty(),
          "not taken: the other army, no such place, no such thing");
    check(textOf(accepted(medic, offers, 0.0, { { 3, "scar" }, { 3, "scar_gl" } }, nobody, everything)) == "3:scar", "one thing for a place: the first");
    check(textOf(accepted(medic, offers, 0.0, { { 3, "scar_gl" }, { 4, "frag" } }, nobody, nothing)) == "4:frag", "without the unlock the rest is still taken");
    check(accepted(medic, offersOf(all, medic, AsTheMod, 0, known), 0.0, { { 3, "scar" } }, nobody, everything).empty(), "as the mod: nothing is exchanged");

    // ---- the file of a mod
    File file;
    std::vector<std::string> complaints;
    check(readFile("rem the medic\n\nkitBuilder.slot 3 primary\nkitBuilder.allow 3 m4\nKITBUILDER.ALLOW 3 crossbow\r\nkitBuilder.allow 5 medikit\n"
                   "kitBuilder.allow 5 gone\nkitBuilder.unlock crossbow 40\nkitBuilder.limitPerTeam crossbow 2\nkitBuilder.weight m4 3.5\n"
                   "kitBuilder.weight crossbow 9\nkitBuilder.weight medikit 4\nkitBuilder.maxWeight 16\n", file, complaints)
          && complaints.empty() && file.maxWeight == 16.0 && file.kinds[3] == "primary", "a file of the mod is read");
    offers = offersOf(all, medic, SameArmy, &file, known);
    check(told(offers, 3) == "m4* crossbow" && told(offers, 5) == "medikit*" && told(offers, 2) == "m9*" && told(offers, 6) == "defib*" && told(offers, 4).empty(),
          "with a file its list counts and not the rule; a place that it does not name keeps what the mod gives");
    const Offer* bow = find(offers, "crossbow");
    check(bow && bow->unlock == 40 && bow->perTeam == 2 && bow->weight == 9.0 && find(offers, "m4")->weight == 3.5, "unlock, limit and weight");
    check(textOf(accepted(medic, offers, file.maxWeight, { { 3, "crossbow" } }, nobody, everything)) == "3:crossbow", "light enough");
    check(accepted(medic, offers, 12.0, { { 3, "crossbow" } }, nobody, everything).empty(), "too heavy: 9 and 4 are more than 12");
    check(accepted(medic, offers, 5.0, { { 3, "m4" } }, nobody, everything).empty(), "the kit of the mod is never too heavy, and is no exchange");
    check(accepted(medic, offers, file.maxWeight, { { 3, "crossbow" } }, [](const std::string& item) { return item == "crossbow" ? 2 : 0; }, everything).empty(),
          "two of the side have one already");
    check(accepted(medic, offers, file.maxWeight, { { 3, "crossbow" } }, nobody, nothing).empty(), "not unlocked yet");

    // Another place than its own: the file has the last word on where a thing goes.
    File moved;
    check(readFile("kitBuilder.allow 7 scar\n", moved, complaints) && told(offersOf(all, medic, AsTheMod, &moved, known), 7) == "scar", "a thing goes where the file puts it");

    // ---- what is wrong in a file is told, and the rest counts
    File wrong;
    complaints.clear();
    check(readFile("kitBuilder.allow 0 m4\nkitBuilder.allow 3\nkitBuilder.allow 3 m4\nkitBuilder.colour 3 red\nkitBuilder.maxWeight -4\nkitBuilder.limitPerTeam m4 x\n"
                   "beginRem\nkitBuilder.nonsense\nendRem\n", wrong, complaints)
          && complaints.size() == 5 && complaints[0].find("line 1") != std::string::npos && wrong.offers.size() == 1 && wrong.maxWeight == 0.0,
          "five lines are wrong, each is told");
    File empty;
    complaints.clear();
    check(!readFile("rem nothing here\n", empty, complaints) && complaints.empty(), "an empty file is like none");

    // ---- kept in the profile, and on the wire
    // Bots: guns alone, at the places where they have one.
    {
        const auto gun = [](const std::string& item) { return item == "m4" || item == "scar" || item == "ak" || item == "m9" || item == "qsz"; };
        const std::vector<Offer> all3 = offersOf(all, medic, Everything, 0, known);
        const auto throwing = [](int side) { return [side](int sides) { return side < sides ? side : sides - 1; }; };
        check(drawn(all3, gun, throwing(0)).empty() && drawn(all3, gun, throwing(1)).empty(), "a bot keeps his own guns on two sides of the dice");
        check(textOf(drawn(all3, gun, throwing(2))) == "2:qsz 3:scar", "or has another of the same place, whatever else is offered there");
        check(textOf(drawn(all3, gun, throwing(9))) == "2:qsz 3:ak", "the last one is the last that suits him, not a launcher");
        check(drawn(offersOf(all, medic, AsTheMod, 0, known), gun, throwing(9)).empty(), "as the mod: nothing to choose");
        const auto never = [](const std::string&) { return false; };
        check(drawn(all3, never, throwing(9)).empty(), "what does not suit him stays where it is");
        const auto others = [](const std::string& item) { return item == "scar" || item == "ak"; };
        check(drawn(all3, others, throwing(9)).empty(), "a place whose own thing is no gun of his is left alone");
    }

    check(textOf(choicesOf("3:scar 5:medikit")) == "3:scar 5:medikit" && choicesOf("").empty(), "written and read again");
    check(textOf(choicesOf("3:scar nonsense 12:x 4: 0:y 5:medikit 3:m4")) == "3:scar 5:medikit", "what cannot be read is left out");

    std::printf("kit lists: %s\n", failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
