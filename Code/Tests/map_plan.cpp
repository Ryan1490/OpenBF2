// Flags, combat area and vehicles out of a level's scripts (Game/MapPlan.h).
// cl /std:c++14 /EHsc map_plan.cpp ..\BF2\Game\MapPlan.cpp ..\BF2\Game\MapHatching.cpp ..\BF2\Game\MapDescription.cpp ..\BF2\Game\Pages\PageBook.cpp ..\BF2\Game\Pages\PageContents.cpp && map_plan
// With arguments, GamePlayObjects.con Heightdata.con Init.con: tells what it finds in them.
#include "../BF2/Game/MapHatching.h"
#include "../BF2/Game/MapPlan.h"
#include "shipped_contents.h"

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

static std::map<std::string, int> kindsAt(const Plan& plan, int team, bool later = false)
{
    std::map<std::string, int> kinds;
    for (const Placed& one : plan.placed)
        if (one.team == team && one.later == later && !kindOf(one.vehicle).empty())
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

static const char kTaken[] =
    "ObjectTemplate.create ControlPoint A\nObjectTemplate.team 1\nObjectTemplate.controlPointId 1\nObjectTemplate.radius 35\nObjectTemplate.timeToGetControl 20\n"
    "ObjectTemplate.timeToLoseControl 15\nObjectTemplate.areaValueTeam1 50\nObjectTemplate.areaValueTeam2 100\nObjectTemplate.minNrToTakeControl 2\n"
    "ObjectTemplate.enemyTicketLossWhenCaptured 25\nObjectTemplate.radiusOffset 4/9/-6\nObjectTemplate.radiusVehicle 60\n"
    "ObjectTemplate.create ControlPoint B\nObjectTemplate.controlPointId 2\nObjectTemplate.onlyTakeableByTeam 2\n"
    "ObjectTemplate.create ControlPoint C\nObjectTemplate.controlPointId 3\nObjectTemplate.captureBox 12/8/50\n"
    "ObjectTemplate.create ObjectSpawner tank\nObjectTemplate.setObjectTemplate 1 ch_tnk_type98\nObjectTemplate.setObjectTemplate 2 ustnk_m1a2\nObjectTemplate.minSpawnDelay 30\n"
    "ObjectTemplate.create ObjectSpawner heli\nObjectTemplate.setObjectTemplate 2 us_ahe_ah1z\n"
    "ObjectTemplate.create ObjectSpawner jeep\nObjectTemplate.setObjectTemplate 1 ch_jeep_nanjing\nObjectTemplate.setObjectTemplate 2 us_jep_hmmwv\n"
    "ObjectTemplate.create ObjectSpawner boat\nObjectTemplate.setObjectTemplate 0 boat_rib\nObjectTemplate.setObjectTemplate 2 boat_rib\n"
    "Object.create A\nObject.absolutePosition 0/0/0\nObject.create B\nObject.absolutePosition 100/0/0\nObject.create C\nObject.absolutePosition 0/0/100\nObject.rotation 45.0/0/0\n"
    "Object.create tank\nObject.absolutePosition 5/0/5\nObject.setControlPointId 1\nObject.create heli\nObject.setControlPointId 1\n"
    "Object.create jeep\nObject.setControlPointId 2\nObject.create boat\nObject.setControlPointId 3\n";

int main(int count, char** given)
{
    const dice::hfe::pages::Contents& shipped = dice::hfe::pages::contents();
    callThem(std::vector<std::string>());
    check(kindOf("ustnk_m1a2").empty() && kindOf("ustnk_m1a2", "tank") == "tank", "without a list a name says nothing");
    callThem(shipped.list("vehicles.named"));
    check(!planOf("ObjectTemplate.create ObjectSpawner a\n", "", "").ranges && planOf("weaponTemplate.maxRange 140\n", "", "").ranges, "whether a layout sets the reach of the weapons");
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
            for (const auto& kind : kindsAt(plan, team, true))
                std::printf(" (%d %s)", kind.second, kind.first.c_str());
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
    check(kindsAt(plan, 1).size() == 1 && kindsAt(plan, 1)["tank"] == 2 && kindsAt(plan, 2).empty() && kindsAt(plan, 2, true)["helicopter"] == 1
          && kindsAt(plan, 0).empty() && kindsAt(plan, 0, true).empty(), "vehicles by side: no gun, none that is not placed; at a flag of nobody only once it is taken");
    check(kindsAt(plan, 2, true).size() == 1, "a base is never taken: what the other side would have there is not told");
    check(plan.flags[0].base && !plan.flags[1].base, "a flag that cannot be taken");
    check(plan.placed.size() == 4 && plan.placed[0].x == 110.0 && plan.placed[0].z == -210.0 && plan.placed[0].soonest == 50.0 && plan.placed[0].latest == 70.0
          && plan.placed[1].soonest < 0.0, "where a vehicle stands, and when the next one comes");

    const Plan taken = planOf(kTaken, "", "");
    check(taken.flags.size() == 3 && taken.flags[0].radius == 35.0 && taken.flags[0].toGet == 20.0 && taken.flags[0].toLose == 15.0 && taken.flags[0].value[0] == 50
          && taken.flags[0].value[1] == 100 && taken.flags[0].least == 2 && taken.flags[0].loss == 25 && taken.flags[0].only == 0, "what taking a flag asks for and brings");
    check(taken.flags[0].centreX == 4.0 && taken.flags[0].centreZ == -6.0 && taken.flags[0].box[0] == 0.0 && taken.flags[0].radiusVehicle == 60.0
          && taken.flags[2].box[0] == 12.0 && taken.flags[2].box[1] == 50.0 && taken.flags[2].turn == 45.0 && taken.flags[0].turn == 0.0, "where it is taken: beside the flag, or in a box that turns with it");
    check(taken.flags[1].radius == 1.0 && taken.flags[1].toGet == 10.0 && taken.flags[1].value[0] == 0 && taken.flags[1].least == 1 && taken.flags[1].only == 2,
          "what a flag does not say is what the game has for it");
    check(taken.placed.size() == 6, "what each spawner can make");
    if (taken.placed.size() == 6)
    {
        const Placed* const p = &taken.placed[0];
        check(p[0].vehicle == "ch_tnk_type98" && p[0].team == 1 && !p[0].later && p[0].flag == 0, "a tank that is there at the start");
        check(p[1].vehicle == "ustnk_m1a2" && p[1].team == 2 && p[1].later && p[1].flag == 0 && p[1].x == p[0].x && p[1].soonest == 30.0, "and that of the other side, in its place");
        check(p[2].vehicle == "us_ahe_ah1z" && p[2].team == 2 && p[2].later && p[2].flag == 0, "a helicopter that comes only once the flag is taken");
        check(p[3].vehicle == "us_jep_hmmwv" && p[3].team == 2 && p[3].later && p[3].flag == 1, "a flag that one side alone can take");
        check(p[4].team == 0 && !p[4].later && p[4].vehicle == "boat_rib" && p[4].flag == 2 && p[5].team == 2 && p[5].later, "one that is there at a flag of nobody");
    }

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

    std::string asked;
    check(outsideRuns("run Init_64.con\r\nrun ../../../../../Objects/mapsettings/bots_64.con\r\nrem run ../../Objects/no.con\nrun ../../Objects/faction_init.con 1 \"ch\"\n",
                      [&asked](const std::string& path) { asked += path + ";"; return std::string("x"); }) == "x\nx\n"
          && asked == "Objects/mapsettings/bots_64.con;Objects/faction_init.con;", "the files of the mod that a level runs");

    const Look look = lookOf("ObjectTemplate.create PlayerControlObject us_ahe_ah1z\r\nObjectTemplate.vehicleHud.hudName \"ah1z\"\r\n"
                             "ObjectTemplate.vehicleHud.miniMapIcon Ingame\\Vehicles\\mini.tga\r\nObjectTemplate.vehicleHud.vehicleType 2\r\n"
                             "ObjectTemplate.create PlayerControlObject seat\r\nObjectTemplate.vehicleHud.hudName \"seat\"\r\n");
    check(look.name == "ah1z" && look.icon == "Ingame\\Vehicles\\mini.tga" && look.kind == "helicopter", "how the game shows a vehicle");
    check(lookOf("ObjectTemplate.create PlayerControlObject m3a1\r\nObjectTemplate.vehicleHud.hudName \"M3A1 Halftrack\"\r\n").name == "M3A1 Halftrack"
          && lookOf("ObjectTemplate.vehicleHud.hudName \"Type 95\r\n").name == "Type 95", "a name of several words, and one whose mark is not closed");

    const auto strategic = [](const char* message) {
        return lookOf("ObjectTemplate.create PlayerControlObject x\r\nObjectTemplate.createComponent StrategicObject\r\n"
                      "ObjectTemplate.StrategicObject.destroyedIcon a\\broken.tga\r\nObjectTemplate.StrategicObject.intactIcon a\\whole.tga\r\n"
                      "ObjectTemplate.Radio.destroyedMessage " + std::string(message) + "\r\nObjectTemplate.setVehicleType VTArtillery\r\n");
    };
    check(strategic("artillery_destroyed").asset == "artillery" && strategic("satellite_destroyed").asset == "radar" && strategic("uav_destroyed").asset == "uav"
          && strategic("bridge_gone").asset == "asset" && strategic("uav_destroyed").assetIcon == "a\\whole.tga" && strategic("uav_destroyed").gun.empty(),
          "what the commander uses, also when a soldier can use it");
    check(look.asset.empty() && look.gun.empty() && lookOf("ObjectTemplate.setVehicleType VTStationaryMG\nObjectTemplate.setVehicleType VTATGun\n").gun == "mg"
          && lookOf("ObjectTemplate.setVehicleType VTAAGun\n").gun == "aaGun" && lookOf("ObjectTemplate.setVehicleType VTHeavyTank\n").gun.empty()
          && lookOf("ObjectTemplate.Radio.destroyedMessage uav_destroyed\n").asset.empty(), "a weapon that stays where it is");

    const std::string picture = hatchingOf(plan, std::vector<Leg>(), 256);
    check(picture.size() == 18 + 256 * 256 * 4 && at(picture, 256, 0.5, 0.5, 3) == 0 && at(picture, 256, 0.01, 0.5, 3) > 100, "clear where one fights, dark outside");
    const std::string plain = hatchingOf(plan, std::vector<Leg>(), 256, false);
    check(plain.size() == picture.size() && at(plain, 256, 0.5, 0.5, 3) == 0 && at(plain, 256, 0.01, 0.5, 3) > 140 && at(plain, 256, 0.01, 0.5, 3) == at(plain, 256, 0.03, 0.52, 3),
          "without stripes it is as dark everywhere outside");
    Plan beside = plan, farther = plan;
    check(squareOf("@h/dalian.gpm_cq.tga", "@h/dalian.gpm_cq", beside) == 1024 && beside.middle.x == plan.middle.x, "the square of the card");
    check(squareOf("@h/dalian.gpm_cq.5.-4.tga", "@h/dalian.gpm_cq", beside) == 512 && beside.middle.x == plan.middle.x + 5.0 * plan.side && beside.middle.z == plan.middle.z + 4.0 * plan.side
              && squareOf("@h/dalian.gpm_cq.6.-4.tga", "@h/dalian.gpm_cq", farther) == 512, "squares beside it");
    check(squareOf("@h/karkand.tga", "@h/dalian.gpm_cq", farther) == 0, "another card");
    check(hatchingOf(beside, std::vector<Leg>(), 256) == hatchingOf(farther, std::vector<Leg>(), 256), "the stripes go on from one to the next");
    const Leg leg = { { -100.0, 52.0 }, { 100.0, 52.0 }, 1 };
    check(at(hatchingOf(plan, std::vector<Leg>(1, leg), 256), 256, 0.5, 0.5, 2) > 240, "a line between two flags");
    check(hatchingOf(planOf("", "", ""), std::vector<Leg>(), 256).empty(), "no picture of nothing");
    check(plan.area.size() == 4, "the largest area");
    const Plan twice = planOf("CombatArea.create sky\nCombatArea.vehicles 5\nCombatArea.addAreaPoint 0/0\nCombatArea.addAreaPoint 900/0\nCombatArea.addAreaPoint 900/900\n"
                              "CombatArea.create ground\nCombatArea.addAreaPoint 0/0\nCombatArea.addAreaPoint 9/0\nCombatArea.addAreaPoint 9/9\n"
                              "CombatArea.addAreaPoint 0/0\nCombatArea.addAreaPoint 9/0\nCombatArea.addAreaPoint 9/9\n", "", "");
    check(twice.area.size() == 3 && twice.area[1].x == 9.0, "that of the ground, without corners written twice");
    check(std::fabs(plan.side - 920.0) < 0.1 && plan.middle.x == 0.0 && std::fabs(plan.middle.z - 52.0) < 0.1, "a square around it, inside the terrain");
    const Plan far = planOf("CombatArea.create ground\nCombatArea.addAreaPoint 0/0\nCombatArea.addAreaPoint 100/0\nCombatArea.addAreaPoint 100/100\n"
                            "ObjectTemplate.create ControlPoint base\nObject.create base\nObject.absolutePosition 300/0/50\n", "", "");
    check(far.flags.size() == 1 && std::fabs(far.side - 345.0) < 0.1 && far.middle.x == 150.0, "a base outside of the area is on the map too");

    plan = planOf("Object.create CP\nObjectTemplate.create ControlPoint CP\nObject.create CP\nObject.absolutePosition 5/0/5\n", "", "");
    check(plan.flags.size() == 1 && plan.area.empty() && plan.side == 100.0 && plan.middle.x == 5.0, "no area, no terrain: around the flags");
    // A script of the mod gives a side its army, as AIX and Project Reality have it.
    const std::string factions = "beginrem \nrun this 1 \"mec\"\nendrem\nif v_arg1 == 1\n\tgameLogic.setTeamFlag 0 \"flag_neutral\"\nendIf\n"
                                 "if v_arg2 == \"mec\"\n\tgameLogic.setTeamName v_arg1 \"MEC\"\n\tif v_arg1 != 2\n\t\tgameLogic.setKit v_arg1 0 \"MEC_Specops\"\n\tendIf\n"
                                 "elseIf v_arg2 == \"us\"\r\n\tgameLogic.setTeamName v_arg1 \"US\"\r\nelse\n\tgameLogic.setTeamName v_arg1 \"NOBODY\"\nendIf\nelse\nendIf\n";
    check(runWith(factions, { "2", "us" }) == "gamelogic.setteamname \"2\" \"US\"\n" && runWith(factions, { "1", "mec" }).find("gamelogic.setkit \"1\" \"0\" \"MEC_Specops\"") != std::string::npos
          && runWith(factions, { "2", "mec" }).find("setkit") == std::string::npos && runWith(factions, { "2" }).find("NOBODY") != std::string::npos && runWith("", {}).empty(),
          "a script as it runs with its arguments");
    std::string asks;
    const auto reads = [&](const std::string& path) { asks += path + ";"; return factions; };
    const char* const sides = "run ../../Objects/faction_init.con 1 \"mec\"\nrun ../../Objects/faction_init.con 2 \"us\"\nrun Sky.con 1 \"us\"\nrun ../ 1 \"us\"\n";
    plan = Plan();
    armiesOf(plan, sides, reads);
    check(plan.team[1] == "MEC" && plan.team[2] == "US" && asks == "Objects/faction_init.con;Objects/faction_init.con;", "the sides of an AIX level");
    plan = planOf("", "", "gameLogic.setTeamName 1 \"CH\"\n");
    armiesOf(plan, sides, reads);
    check(plan.team[1] == "CH" && plan.team[2] == "US", "what the level says itself goes before");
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
