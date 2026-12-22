// Flags, combat area and vehicles out of a level's scripts (Game/MapPlan.h).
// cl /std:c++14 /EHsc map_plan.cpp ..\BF2\Game\MapPlan.cpp ..\BF2\Game\MapHatching.cpp ..\BF2\Game\MapDescription.cpp && map_plan
// With arguments, GamePlayObjects.con Heightdata.con Init.con: tells what it finds in them.
#include "../BF2/Game/MapHatching.h"
#include "../BF2/Game/MapPlan.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>

using namespace dice::hfe::mapinfo;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

static std::string whole(const char* path)
{
    std::ifstream file(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

static std::map<std::string, int> kindsAt(const Plan& plan, int team)
{
    std::map<std::string, int> kinds;
    for (const Placed& one : plan.placed)
        if (one.team == team && !kindOf(one.vehicle).empty())
            ++kinds[kindOf(one.vehicle)];
    return kinds;
}

static unsigned char at(const std::string& picture, int pixels, double x, double y, int part)     // 0 blue, 1 green, 2 red, 3 cover
{
    return static_cast<unsigned char>(picture[18 + (static_cast<std::size_t>(y * pixels) * pixels + static_cast<std::size_t>(x * pixels)) * 4 + part]);
}

static const char kObjects[] =
    "rem [ControlPointTemplate: CP_a]\r\n"
    "ObjectTemplate.create ControlPoint CP_a\r\nObjectTemplate.setControlPointName CPNAME_a\r\nObjectTemplate.team 1\r\nObjectTemplate.unableToChangeTeam 1\r\nObjectTemplate.controlPointId 7\r\n"
    "ObjectTemplate.create ControlPoint CP_b\r\nObjectTemplate.team 0\r\nObjectTemplate.controlPointId 8\r\n"
    "ObjectTemplate.create ObjectSpawner CP_a_tank\r\nObjectTemplate.setObjectTemplate 1 RUTNK_T90\r\nObjectTemplate.setObjectTemplate 2 USTNK_M1A2\r\nObjectTemplate.minSpawnDelay 50\r\nObjectTemplate.maxSpawnDelay 70\r\n"
    "ObjectTemplate.create ObjectSpawner CP_a_tank2\r\nObjectTemplate.setObjectTemplate 1 rutnk_t90\r\n"
    "ObjectTemplate.create ObjectSpawner CP_b_heli\r\nObjectTemplate.setObjectTemplate 2 us_the_uh60\r\n"
    "ObjectTemplate.create ObjectSpawner CP_a_gun\r\nObjectTemplate.setObjectTemplate 1 ch_bipod\r\n"
    "ObjectTemplate.create ObjectSpawner never\r\nObjectTemplate.setObjectTemplate 1 rutnk_t90\r\n"
    "ObjectTemplate.create SpawnPoint CP_a_1\r\nObjectTemplate.team 2\r\n"
    "Object.create CP_a\r\n   Object.absolutePosition 100.5/20/-200\r\n   Object.create CP_a_tank\r\n   Object.absolutePosition 110/20/-210\r\n   Object.setControlPointId 7\r\n"
    "   Object.create CP_a_tank2\r\n   Object.setControlPointId 7\r\n   Object.create CP_a_gun\r\n   Object.setControlPointId 7\r\n"
    "Object.create CP_b\r\n   Object.absolutePosition -100/20/300\r\n   Object.create CP_b_heli\r\n   Object.setControlPointId 8\r\n"
    "CombatArea.create small\r\nCombatArea.addAreaPoint 0/0\r\nCombatArea.addAreaPoint 10/0\r\nCombatArea.addAreaPoint 10/10\r\n"
    "CombatArea.create large\r\nCombatArea.addAreaPoint -400/-300\r\nCombatArea.addAreaPoint 400/-300\r\nCombatArea.addAreaPoint 400/500\r\nCombatArea.addAreaPoint -400/500\r\n";

int main(int count, char** given)
{
    check(!planOf("ObjectTemplate.create ObjectSpawner a\n", "", "").ranges && planOf("run ../../../../../Objects/mapsettings/ranges_64.con\n", "", "").ranges
          && planOf("weaponTemplate.maxRange 140\n", "", "").ranges, "whether a layout sets the reach of the weapons");
    if (count > 3)
    {
        const Plan plan = planOf(whole(given[1]), whole(given[2]), whole(given[3]));
        std::printf("%s / %s, %.0f m; %d corners, square of %.0f m at %.0f %.0f\n", plan.team[1].c_str(), plan.team[2].c_str(), plan.size,
                    static_cast<int>(plan.area.size()), plan.side, plan.middle.x, plan.middle.z);
        for (const Flag& flag : plan.flags)
            std::printf("  %s #%d of %d at %.0f %.0f\n", flag.name.c_str(), flag.id, flag.team, flag.x, flag.z);
        for (int team = 0; team < 3; ++team)
        {
            std::printf("  side %d:", team);
            for (const auto& kind : kindsAt(plan, team))
                std::printf(" %d %s", kind.second, kind.first.c_str());
            std::printf("\n");
        }
        if (count > 4)
        {
            std::ofstream file(given[4], std::ios::binary);
            const std::string picture = hatchingOf(plan, std::vector<Leg>(), 1024);
            file.write(picture.data(), static_cast<std::streamsize>(picture.size()));
        }
        return 0;
    }
    Plan plan = planOf(kObjects, "heightmapcluster.setHeightmapSize 1024\r\n", "gameLogic.setTeamName 1 \"RU\"\r\ngameLogic.setTeamName 2 \"US\"\r\n");
    check(plan.size == 1024.0 && plan.team[1] == "RU" && plan.team[2] == "US", "size and sides");
    check(plan.flags.size() == 2, "flags, without the spawn points");
    check(plan.flags.size() == 2 && plan.flags[0].name == "CPNAME_a" && plan.flags[0].id == 7 && plan.flags[0].team == 1
          && plan.flags[0].x == 100.5 && plan.flags[0].z == -200.0 && plan.flags[1].name == "CP_b" && plan.flags[1].team == 0, "each where it stands");
    check(kindsAt(plan, 1).size() == 1 && kindsAt(plan, 1)["tank"] == 2 && kindsAt(plan, 2).empty() && kindsAt(plan, 0)["helicopter"] == 1,
          "vehicles by side: no gun, none that is not placed");
    check(plan.flags[0].base && !plan.flags[1].base, "a flag that cannot be taken");
    check(plan.placed.size() == 4 && plan.placed[0].x == 110.0 && plan.placed[0].z == -210.0 && plan.placed[0].soonest == 50.0 && plan.placed[0].latest == 70.0
          && plan.placed[1].soonest < 0.0, "where a vehicle stands, and when the next one comes");

    const char kTickets[] = "gameLogic.setDefaultNumberOfTicketsEx 16 1 100\r\ngameLogic.setDefaultNumberOfTicketsEx 64 1 225\r\n"
                            "gameLogic.setDefaultNumberOfTicketsEx 64 2 235\r\nrem gameLogic.setDefaultNumberOfTicketsEx 64 1 1\r\ngameLogic.setDefaultNumberOfTicketsEx 16 1 90\r\n";
    check(ticketsOf(kTickets, "gpm_cq", 64, 1) == 225 && ticketsOf(kTickets, "gpm_cq", 32, 1) == 225 && ticketsOf(kTickets, "gpm_cq", 128, 1) == 225
          && ticketsOf(kTickets, "gpm_cq", 16, 1) == 90, "tickets: the next larger size, the last word counts");
    check(ticketsOf(kTickets, "gpm_coop", 64, 1) == 90 && ticketsOf(kTickets, "gpm_coop", 64, 2) == 235, "co-operative: those of 16 players");
    check(ticketsOf("", "gpm_cq", 64, 1) < 0 && ticketsOf("gameLogic.setDefaultNumberOfTickets 1 70", "gpm_cq", 64, 1) == 70, "tickets that no size has");

    const std::map<std::string, std::string> files = { { "GameModes/gpm_cq/64/GamePlayObjects.con", "a\nrun ../../../Init_64.con\nrun ../../../../../Objects/x.con 1\nb\n" },
                                                       { "Init_64.con", "c\nrun More.con\n" }, { "More.con", "d\nrun Init_64.con\n" } };
    const std::string joined = withRuns("GameModes/gpm_cq/64/GamePlayObjects.con",
                                        [&files](const std::string& path) { return files.count(path) ? files.at(path) : std::string(); });
    check(joined.compare(0, 6, "a\nc\nd\n") == 0 && joined.find("run ../../../../../Objects/x.con 1\nb\n") != std::string::npos, "scripts that run others, without end");

    const Look look = lookOf("ObjectTemplate.create PlayerControlObject us_ahe_ah1z\r\nObjectTemplate.vehicleHud.hudName \"ah1z\"\r\n"
                             "ObjectTemplate.vehicleHud.miniMapIcon Ingame\\Vehicles\\mini.tga\r\nObjectTemplate.vehicleHud.vehicleType 2\r\n"
                             "ObjectTemplate.create PlayerControlObject seat\r\nObjectTemplate.vehicleHud.hudName \"seat\"\r\n");
    check(look.name == "ah1z" && look.icon == "Ingame\\Vehicles\\mini.tga" && look.kind == "helicopter", "how the game shows a vehicle");
    check(lookOf("ObjectTemplate.create PlayerControlObject m3a1\r\nObjectTemplate.vehicleHud.hudName \"M3A1 Halftrack\"\r\n").name == "M3A1 Halftrack"
          && lookOf("ObjectTemplate.vehicleHud.hudName \"Type 95\r\n").name == "Type 95", "a name of several words, and one whose mark is not closed");

    const std::string picture = hatchingOf(plan, std::vector<Leg>(), 256);
    check(picture.size() == 18 + 256 * 256 * 4 && at(picture, 256, 0.5, 0.5, 3) == 0 && at(picture, 256, 0.01, 0.5, 3) > 100, "clear where one fights, dark outside");
    const Leg leg = { { -100.0, 52.0 }, { 100.0, 52.0 }, 1 };
    check(at(hatchingOf(plan, std::vector<Leg>(1, leg), 256), 256, 0.5, 0.5, 2) > 240, "a line between two flags");
    check(hatchingOf(planOf("", "", ""), std::vector<Leg>(), 256).empty(), "no picture of nothing");
    check(plan.area.size() == 4, "the largest area");
    const Plan twice = planOf("CombatArea.create sky\nCombatArea.vehicles 5\nCombatArea.addAreaPoint 0/0\nCombatArea.addAreaPoint 900/0\nCombatArea.addAreaPoint 900/900\n"
                              "CombatArea.create ground\nCombatArea.addAreaPoint 0/0\nCombatArea.addAreaPoint 9/0\nCombatArea.addAreaPoint 9/9\n"
                              "CombatArea.addAreaPoint 0/0\nCombatArea.addAreaPoint 9/0\nCombatArea.addAreaPoint 9/9\n", "", "");
    check(twice.area.size() == 3 && twice.area[1].x == 9.0, "that of the ground, without corners written twice");
    check(std::fabs(plan.side - 920.0) < 0.1 && plan.middle.x == 0.0 && std::fabs(plan.middle.z - 52.0) < 0.1, "a square around it, inside the terrain");

    plan = planOf("Object.create CP\nObjectTemplate.create ControlPoint CP\nObject.create CP\nObject.absolutePosition 5/0/5\n", "", "");
    check(plan.flags.size() == 1 && plan.area.empty() && plan.side == 100.0 && plan.middle.x == 5.0, "no area, no terrain: around the flags");
    plan = planOf("", "", "run ../../Objects/faction_init.con 1 \"ch\"\nrun ../../Objects/faction_init.con 2 \"us\"\n");
    check(plan.team[1] == "CH" && plan.team[2] == "US", "the sides of an AIX level");
    plan = planOf("", "", "");
    check(plan.flags.empty() && plan.side == 0.0, "nothing at all");

    const char* const kinds[][2] = { { "ustnk_m1a2", "tank" }, { "us_tnk_m1a2_level1", "tank" }, { "ch_the_z8", "helicopter" }, { "chthe_z8", "helicopter" },
                                     { "US_AHE_AH1Z", "attackHelicopter" }, { "xpak2_tiger", "attackHelicopter" }, { "usair_f18", "jet" }, { "ru_jet_su39", "jet" },
                                     { "aav_type95", "antiair" }, { "apc_btr90", "apc" }, { "us_ifv_m2a2", "apc" }, { "jep_nanjing", "jeep" }, { "aix_atv", "jeep" },
                                     { "boat_rib", "boat" }, { "gerartil_fh70", "artillery" }, { "usaas_stinger", "" }, { "mobileradar_us_dest", "" },
                                     { "wasp_defence_front", "" }, { "medic_ak47", "" }, { "ats_tow", "" }, { "aircontroltower", "" } };
    for (const auto& one : kinds)
        check(kindOf(one[0]) == one[1], one[0]);

    std::printf(s_failed ? "%d FAILED\n" : "map plan: all checks passed\n", s_failed);
    return s_failed != 0;
}
