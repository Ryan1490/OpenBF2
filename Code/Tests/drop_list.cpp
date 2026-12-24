// The vehicles that a commander can let fall, docs/command-assets.md: Game/Command/DropList.h. No engine.
#include "../BF2/Game/Command/DropList.h"
#include <cstdio>
#include <cstring>

using namespace dice::hfe::command::drops;

namespace {
int s_failed = 0;
void check(bool right, const std::string& what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what.c_str());
}
bool is(const Answer& answer, const char* why) { return !std::strcmp(answer.why, why) && answer.ready == !*why; }
}

int main()
{
    std::string why;
    List list;
    list.first(1, "ch_jeep_paratrooper");
    list.first(2, "us_jeep_faav");
    check(list.of(1).size() == 1 && list.of(2)[0].vehicle == "us_jeep_faav", "a map as the original has it: one for each side");
    check(list.add(2, "usapc_lav25", why) && list.add(2, "ustnk_m1a2", why) && list.of(2).size() == 3 && list.of(1).size() == 1, "and others for one of them");
    check(list.add(2, "USAPC_LAV25", why) && list.of(2).size() == 3, "none of them twice, however it is written");
    check(list.tune(2, "ustnk_m1a2", "limit", "1", why) && list.tune(2, "ustnk_m1a2", "reload", "180", why) && list.tune(2, "UStnk_M1A2", "atonce", "1", why) && list.tune(2, "ustnk_m1a2", "first", "120", why)
          && list.tune(2, "ustnk_m1a2", "players", "16", why) && list.tune(2, "ustnk_m1a2", "name", "Abrams", why), "everything can be said of it");
    check(list.of(2)[2].limit == 1 && list.of(2)[2].reload == 180.0f && list.of(2)[2].name == "Abrams" && list.of(2)[1].limit == -1, "and of it alone");
    check(!list.tune(1, "ustnk_m1a2", "limit", "1", why) && why.find("addTeamDropVehicle") != std::string::npos, "not of one that the side does not have");
    for (const char* const bad : { "-1", "100", "many", "", "1x" })
        check(!list.tune(2, "ustnk_m1a2", "limit", bad, why) && !why.empty() && list.of(2)[2].limit == 1, std::string("no number of tanks: ") + bad);
    check(!list.tune(2, "ustnk_m1a2", "colour", "red", why) && !list.tune(2, "ustnk_m1a2", "name", "", why) && !list.add(3, "x", why) && !list.add(1, "", why), "what makes no sense is said");
    list.first(2, "us_jeep_hmmwv");
    check(list.of(2).size() == 3 && list.of(2)[0].vehicle == "us_jeep_hmmwv" && list.of(2)[1].vehicle == "usapc_lav25", "another first one takes the place of the first one");
    list.first(2, "ustnk_m1a2");
    check(list.of(2).size() == 2 && list.of(2)[0].limit == 1 && list.of(2)[1].vehicle == "usapc_lav25", "one that has been added already keeps what has been said of it");
    list.first(2, "");
    check(list.of(2).size() == 1 && list.of(2)[0].vehicle == "usapc_lav25", "without vehicles the original takes its own away, not ours");
    const unsigned int before = list.stamp();
    check(list.add(0, "both_boat", why) && list.of(1).size() == 2 && list.of(2).size() == 2 && list.stamp() != before, "0 is for both sides");
    for (int i = 0; i < 20; ++i)
        list.add(1, "x" + std::to_string(i), why);
    check(list.of(1).size() == kMost && !why.empty(), "there is an end to it");
    list.clear(1);
    check(list.of(1).empty() && list.of(2).size() == 2, "and it can be emptied");
    List late;
    late.add(1, "tank", why);
    late.first(1, "jeep");
    check(late.of(1).size() == 2 && late.of(1)[0].vehicle == "jeep" && late.of(1)[1].vehicle == "tank", "in whatever order the lines come");

    // What can fall now.
    Choice tank;
    tank.vehicle = "tank";
    tank.reload = 180.0f;
    tank.first = 120.0f;
    tank.limit = 2;
    tank.atOnce = 1;
    tank.players = 8;
    Use use;
    Case now;
    now.round = 1000.0;
    now.now = 1030.0;
    now.players = 20;
    check(is(judge(tank, use, now), "cooldown") && std::fabs(judge(tank, use, now).left - 90.0f) < 0.01f && judge(tank, use, now).whole == 120.0f && judge(tank, use, now).remain == 2, "not in the first two minutes");
    now.now = 1121.0;
    check(is(judge(tank, use, now), ""), "then it is there");
    use.used = use.there = 1;
    use.ready = now.now + 180.0;
    now.now += 60.0;
    check(is(judge(tank, use, now), "there"), "one of them still stands");
    use.there = 0;
    check(is(judge(tank, use, now), "cooldown") && std::fabs(judge(tank, use, now).left - 120.0f) < 0.01f && judge(tank, use, now).remain == 1, "it is lost: two minutes until the next one");
    now.now += 121.0;
    check(is(judge(tank, use, now), ""), "the second one");
    use.used = 2;
    check(is(judge(tank, use, now), "empty") && judge(tank, use, now).remain == 0, "and there is no third");
    tank.limit = tank.atOnce = 0;
    use.used = 50;
    use.there = 5;
    check(is(judge(tank, use, now), "") && judge(tank, use, now).remain == -1, "unless there is no limit at all");
    tank.limit = 2;
    tank.atOnce = 1;
    now.players = 7;
    check(is(judge(tank, Use(), now), "few"), "with fewer than eight there is none");
    Choice plain;
    plain.vehicle = "jeep";
    now.players = 0;
    now.now = now.round = 0.0;
    check(is(judge(plain, Use(), now), "") && judge(plain, Use(), now).remain == -1, "one of which nothing is said is there from the beginning, and never ends");
    use = Use();
    use.used = 9;
    use.ready = 1.0e9;
    check(is(judge(plain, use, now), ""), "a time that is far off belongs to another round");

    Choice back;
    tank.name = "Char | M1A2";
    check(heard(tell(tank), back) && back.vehicle == "tank" && back.name == "Char   M1A2" && back.reload == 180.0f && back.first == 120.0f && back.limit == 2 && back.atOnce == 1 && back.players == 8, "it comes as it was sent");
    for (const char* const bad : { "", "drop", "drop||x|1|1|1|1|1", "drop|a|b|1|1|1|1", "drop|a|b|x|1|1|1|1", "drop|a|b|1|1|1|1|9999", "fall|a|b|1|1|1|1|1" })
        check(!heard(bad, back) && back.vehicle == "tank", std::string("no line of ours: ") + bad);

    // The lists of a match.
    OfMatch match;
    check(!match.says() && write(match).empty(), "a match of which nothing was said");
    match.map = "Dalian_plant";
    match.own[1] = true;
    match.total[1] = 3;
    tank.name.clear();
    match.all[1] = { tank, plain };
    check(write(match) == "Dalian_plant*2=3!tank~180~120~2~1~8;jeep~-1~-1~-1~-1~-1", write(match));
    OfMatch read_ = matchOf(write(match));
    check(read_.map == "Dalian_plant" && !read_.own[0] && read_.own[1] && read_.total[1] == 3 && read_.all[1].size() == 2 && read_.all[1][0].first == 120.0f && read_.all[1][0].atOnce == 1 && read_.all[1][1].reload == -1.0f && write(read_) == write(match),
          "it is read as it was written");
    match.own[0] = true;                    // nothing falls for them
    read_ = matchOf(write(match));
    check(read_.own[0] && read_.all[0].empty() && read_.total[0] == -1 && read_.all[1].size() == 2, "a side can have none at all: " + write(match));
    for (const char* const bad : { "", "*", "x", "a b*1=1!x", "map*3=1!x", "map*1", "map*1=1", "map*=1!x" })
        check(!matchOf(bad).says(), std::string("no lists: ") + bad);
    read_ = matchOf("m*1=99!a~x~5~5~5~5;a;b c;b~1;~1~1");
    check(read_.total[0] == kMostTogether && read_.all[0].size() == 2 && read_.all[0][0].reload == -1.0f && read_.all[0][0].first == 5.0f && read_.all[0][1].vehicle == "b" && read_.all[0][1].reload == 1.0f, "of a word that was changed by hand what makes sense stays");

    List said;
    said.add(1, "jeep", why);
    said.add(2, "tank", why);
    said.tune(2, "tank", "name", "CALLED_TANK", why);
    check(together(said, match, 2).size() == 2 && together(said, match, 2)[0].name == "CALLED_TANK" && together(said, match, 1).empty() && together(said, OfMatch(), 1).size() == 1, "the match has the last word, side by side");

    // The lines as they stand in a script.
    List lines;
    check(line(lines, "gameLogic.setTeamDropVehicle", { "2", "us_jeep" }, why) && line(lines, "GAMELOGIC.addteamdropvehicle", { "2", "us_tank" }, why)
          && line(lines, "gameLogic.setDropVehicleReload", { "2", "us_tank", "180" }, why) && line(lines, "gameLogic.setDropVehicleLimit", { "2", "us_tank", "1" }, why)
          && line(lines, "gameLogic.setDropVehicleAtOnce", { "2", "us_tank", "1" }, why) && line(lines, "gameLogic.setDropVehicleFirst", { "2", "us_tank", "120" }, why)
          && line(lines, "gameLogic.setDropVehiclePlayers", { "2", "us_tank", "16" }, why) && line(lines, "gameLogic.setDropVehicleName", { "2", "us_tank", "Abrams" }, why) && why.empty()
          && lines.of(2).size() == 2 && lines.of(2)[1].reload == 180.0f && lines.of(2)[1].limit == 1 && lines.of(2)[1].first == 120.0f && lines.of(2)[1].name == "Abrams" && lines.of(2)[1].players == 16, "the lines of an Init.con");
    check(!line(lines, "gameLogic.setTeamName", { "2", "US" }, why) && !line(lines, "run", { "x.con" }, why) && !line(lines, "gameLogic.addTeamDropVehicle", {}, why) && !line(lines, "gameLogic.setDropVehicleLimit", { "2", "x" }, why), "and none of the others");
    check(line(lines, "gameLogic.setDropVehicleLimit", { "1", "us_tank", "1" }, why) && !why.empty() && line(lines, "gameLogic.clearTeamDropVehicles", { "0" }, why) && lines.of(2).empty(), "what is wrong with one is said");

    if (s_failed == 0)
        std::printf("drop list: all checks passed\n");
    return s_failed ? 1 : 0;
}
