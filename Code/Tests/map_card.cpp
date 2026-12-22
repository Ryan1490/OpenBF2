// What the card of a level tells (Menu/Modern/ModernMenuCards.h).
// cl /std:c++14 /EHsc map_card.cpp ..\BF2\Menu\Modern\ModernMenuCards.cpp ..\BF2\Game\MapPlan.cpp ..\BF2\Game\MapHatching.cpp
//    ..\BF2\Game\MapDescription.cpp ..\BF2\Game\MatchRules.cpp ..\BF2\Game\Weather\Weather.cpp && map_card
#include "../BF2/Menu/Modern/ModernMenuCards.h"

#include <cmath>
#include <cstdio>
#include <map>

using namespace modernmenu;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

// A holds a tank of each side and a helicopter for the second one alone; B is nobody's, with a jeep for either; C is a base.
static const char kObjects[] =
    "ObjectTemplate.create ControlPoint A\nObjectTemplate.setControlPointName CPNAME_X_64_plant\nObjectTemplate.team 1\nObjectTemplate.controlPointId 1\nObjectTemplate.radius 50\n"
    "ObjectTemplate.create ControlPoint B\nObjectTemplate.controlPointId 2\n"
    "ObjectTemplate.create ControlPoint C\nObjectTemplate.team 2\nObjectTemplate.controlPointId 3\nObjectTemplate.unableToChangeTeam 1\n"
    "ObjectTemplate.create ObjectSpawner tank\nObjectTemplate.setObjectTemplate 1 ch_tnk_type98\nObjectTemplate.setObjectTemplate 2 ustnk_m1a2\n"
    "ObjectTemplate.create ObjectSpawner heli\nObjectTemplate.setObjectTemplate 2 us_ahe_ah1z\nObjectTemplate.minSpawnDelay 60\n"
    "ObjectTemplate.create ObjectSpawner jeep\nObjectTemplate.setObjectTemplate 1 ch_jeep_nanjing\nObjectTemplate.setObjectTemplate 2 us_jep_hmmwv\n"
    "ObjectTemplate.create ObjectSpawner jet\nObjectTemplate.setObjectTemplate 2 usair_f18\n"
    "Object.create A\nObject.absolutePosition 0/0/0\nObject.create B\nObject.absolutePosition 400/0/0\nObject.create C\nObject.absolutePosition 0/0/400\n"
    "Object.create tank\nObject.absolutePosition 10/0/0\nObject.setControlPointId 1\nObject.create heli\nObject.absolutePosition 20/0/0\nObject.setControlPointId 1\n"
    "Object.create jeep\nObject.absolutePosition 400/0/10\nObject.setControlPointId 2\nObject.create jet\nObject.absolutePosition 0/0/390\nObject.setControlPointId 3\n";

static CardFiles invented()
{
    CardFiles files;
    files.level = [](const std::string& path) {
        return std::string(path.find("GamePlayObjects") != std::string::npos ? kObjects
                           : path == "Heightdata.con" ? "heightmapcluster.setHeightmapSize 1000\n"
                           : path == "Init.con" ? "gameLogic.setTeamName 1 \"CH\"\ngameLogic.setTeamName 2 \"US\"\n" : "");
    };
    files.game = [](const std::string&) { return std::string("gameLogic.setDefaultNumberOfTickets 1 100\n"); };
    files.tweak = [](const std::string& vehicle) { return "ObjectTemplate.vehicleHud.hudName \"" + vehicle + "\"\n"; };
    files.picture = [](const std::string& path) { return "game:" + path; };
    files.text = [](const std::string&, const std::string& otherwise) { return otherwise; };
    return files;
}

static const CardVehicle* named(const MapCard& card, const char* name)
{
    for (const CardVehicle& one : card.vehicles)
        if (one.name == name)
            return &one;
    return 0;
}

static const CardSpot* spotOf(const MapCard& card, const char* name)
{
    for (const CardSpot& one : card.spots)
        if (card.vehicles[one.vehicle].name == name)
            return &one;
    return 0;
}

int main()
{
    dice::hfe::mapinfo::Plan plan;
    std::vector<dice::hfe::mapinfo::Leg> legs;
    const MapCard card = cardOf("gpm_cq", 64, invented(), dice::hfe::mapinfo::Description(), plan, legs);

    check(card.vehicles.size() == 6 && card.spots.size() == 6, "each vehicle that one of the sides can have");
    const CardVehicle* const tank = named(card, "Ch_tnk_type98"), * const theirs = named(card, "Ustnk_m1a2"), * const heli = named(card, "Us_ahe_ah1z"),
                     * const jet = named(card, "Usair_f18");
    check(tank && !tank->later && tank->team == 1 && theirs && theirs->later && theirs->team == 2, "the tank of who holds the flag, and that of who takes it");
    check(heli && heli->later && heli->team == 2 && heli->soonest == 60.0 && heli->flags.size() == 1 && heli->flags[0] == 0, "the helicopter that comes with the flag, and which flag");
    check(jet && !jet->later && jet->flags.size() == 1 && jet->flags[0] == 2, "what stands at a base");
    if (tank && theirs && heli && jet)
        check(tank < jet && jet < theirs && theirs < heli, "first those that are there at the start");

    const CardSpot* const taken = spotOf(card, "Ch_tnk_type98"), * const waiting = spotOf(card, "Ustnk_m1a2"), * const free = spotOf(card, "Us_ahe_ah1z");
    check(taken && taken->team == 1 && !taken->later && !taken->quiet && waiting && waiting->quiet, "one picture for a place that both sides use");
    check(free && !free->quiet && free->later && free->team == 2 && free->flag == 0, "a place that is empty at the start shows what comes there");
    const CardSpot* const first = spotOf(card, "Ch_jeep_nanjing"), * const second = spotOf(card, "Us_jep_hmmwv");
    check(first && first->team == 0 && first->later && !first->quiet && second && second->quiet, "at a flag of nobody it is for whoever takes it");

    check(card.flags.size() == 3 && card.flags[0].name == "Plant" && std::fabs(card.flags[0].reach[2] - 100.0 / card.metres) < 1e-9
          && std::fabs(card.flags[0].reach[0] + card.flags[0].reach[2] / 2.0 - card.flags[0].x) < 1e-9 && card.flags[0].told.radius == 50.0
          && card.flags[2].base, "the reach of a flag, in sizes of the frame");

    dice::hfe::matchrules::Rules rules;
    rules[dice::hfe::matchrules::Vehicles] = dice::hfe::matchrules::OnFoot;
    check(underRules(card, rules).vehicles.empty() && underRules(card, rules).spots.empty() && underRules(card, rules).flags.size() == 3, "on foot there are none");

    std::printf(s_failed ? "%d FAILED\n" : "map card: all checks passed\n", s_failed);
    return s_failed != 0;
}
