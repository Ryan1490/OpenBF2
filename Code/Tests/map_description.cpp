// Info/map.con, its translations and what a level's own folders tell (Game/MapDescription.h).
// cl /std:c++14 /EHsc map_description.cpp ..\BF2\Game\MapDescription.cpp && map_description
#include "../BF2/Game/MapDescription.h"

#include <cstdio>

using namespace dice::hfe;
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

int main()
{
    std::vector<std::string> complaints;

    // ---- map.con ----
    Description map;
    read("\xEF\xBB\xBFrem the plant\r\n"
         "map.name \"Dalian Plant\"\r\n"
         "\r\n"
         "MAP.Text \"Les forces am\xC3\xA9ricaines, \xC2\xAB partout \xC2\xBB.\"\r\n"
         "map.goal gpm_cq \"Prenez les drapeaux.\"\n"
         "map.music \"common/music/Load_music_ch2.ogg\"\n"
         "map.night 1\n"
         "map.hide gpm_cq 16\n"
         "map.hide gpm_ctf", map, complaints);
    {
        Description routed;
        std::vector<std::string> wrong;
        read("map.route gpm_cq CPNAME_a CPNAME_b CPNAME_c\nmap.hideVehicle US_Bipod\nmap.route gpm_cq CPNAME_a\n", routed, wrong);
        check(routed.routes["gpm_cq"].size() == 3 && routed.noVehicles.size() == 1 && routed.noVehicles[0] == "us_bipod" && wrong.size() == 1,
              "the order of the flags, a vehicle left out, a route of one flag refused");
    }
    check(complaints.empty(), "a good file has no complaint");
    check(map.name == "Dalian Plant" && map.music == "common/music/Load_music_ch2.ogg", "name and music");
    check(map.text == "Les forces am\xC3\xA9ricaines, \xC2\xAB partout \xC2\xBB.", "UTF-8 is kept, its mark is not");
    check(map.goals.size() == 1 && map.goals["gpm_cq"] == "Prenez les drapeaux.", "a goal by mode");
    check(map.night && map.nightTold, "night");
    check(hidden(map, "GPM_CQ", 16) && !hidden(map, "gpm_cq", 32) && hidden(map, "gpm_ctf", 64), "hidden: one size, or a whole mode");

    // An editor that writes Windows' code page.
    Description old;
    read("map.text \"Am\xE9ricains\"", old, complaints);
    check(old.text == "Am\xC3\xA9ricains" && complaints.empty(), "Windows-1252 is read too");

    // Wrong lines are named and left out; the others count.
    Description wrong;
    read("map.nam \"x\"\nmap.name\nmap.name \"Good\"\nmap.night maybe\nmap.goal \"no mode\"\nmap.hide gpm_cq seven\nmap.text \"no end\nother.thing 1", wrong, complaints);
    check(complaints.size() == 7, "seven wrong lines, seven complaints");
    check(!complaints.empty() && complaints[0].find("line 1") != std::string::npos && complaints[0].find("map.nam") != std::string::npos,
          "a complaint has the number of the line and its text");
    check(wrong.name == "Good" && !wrong.nightTold && wrong.goals.empty() && wrong.hides.empty() && wrong.text.empty(), "the good line counts");

    // ---- translations ----
    Texts french;
    complaints.clear();
    readTexts("# un commentaire\n\ndalian_plant.text | La centrale | ses tours.\nDalian_Plant.goal.gpm_cq |  Gardez-les.  \nsans barre\nvide.text | \n",
              french, complaints);
    check(french.size() == 2 && french["dalian_plant.text"] == "La centrale | ses tours." && french["dalian_plant.goal.gpm_cq"] == "Gardez-les.",
          "one line for each text; names in any case; a bar in the text");
    check(complaints.size() == 1, "a line without a bar is named, an empty one is waiting to be filled");
    Description shown = map;
    translate("Dalian_plant", french, shown);
    check(shown.text == "La centrale | ses tours." && shown.goals["gpm_cq"] == "Gardez-les." && shown.name == "Dalian Plant",
          "translated where there is a line, the author's words elsewhere");
    const std::string missing = missingTexts("Dalian_plant", map, french);
    check(missing == "# Dalian Plant\ndalian_plant.name | \n", "what is still to be translated");

    // ---- the folders of a level ----
    const std::vector<std::string> names = { "Init.con", "AI/ai.ai", "GameModes/", "GameModes/gpm_coop/", "GameModes/gpm_coop/16/GamePlayObjects.con",
                                             "gamemodes/GPM_CQ/64/GamePlayObjects.con", "GameModes/gpm_cq/32/GamePlayObjects.con",
                                             "GameModes/gpm_cq/32/AI/StrategicAreas.ai", "GameModes/sp1/16/GamePlayObjects.con", "GameModes/gpm_cq/note.txt" };
    const std::vector<Layout> layouts = layoutsOf(names);
    check(layouts.size() == 4, "four layouts");
    check(layouts.size() == 4 && layouts[0].mode == "gpm_coop" && layouts[0].size == 16 && layouts[1].mode == "gpm_cq" && layouts[1].size == 32
          && layouts[2].size == 64 && layouts[3].mode == "sp1", "by mode, then by size");
    check(layouts.size() == 4 && !layouts[0].bots && layouts[1].bots && !layouts[2].bots && !layouts[3].bots,
          "bots play a layout that has strategic areas, and no other one of the level");
    const std::vector<Layout> bare = layoutsOf({ "GameModes/gpm_cq/16/GamePlayObjects.con", "GameModes/gpm_cq/16/AI/StrategicAreas.ai" });
    check(bare.size() == 1 && !bare[0].bots, "nor one of a level without AI/AI.ai");
    check(titleOf("strike_at_karkand") == "Strike At Karkand" && titleOf("1_navmeshtests") == "1 Navmeshtests", "a name out of the folder's");

    // ---- the .desc of a level, for the game as it is sold ----
    Desc desc;
    desc.gameSpyId = -1;
    desc.name = "Dalian & <Plant>";
    desc.briefing = "Two\nlines, \"quoted\".";
    desc.night = true;
    desc.sizes = { { "gpm_cq", 16, true, "", "", "Hold them." }, { "gpm_cq", 32, false, "assault", "GOAL", "" }, { "gpm_coop", 16, true, "", "", "" } };
    const std::string file = descFileOf(desc);
    check(file.find("<name> Dalian and Plant </name>") != std::string::npos && file.find("Two lines, 'quoted'.") != std::string::npos,
          "nothing that the old reader cannot read");
    check(file.compare(0, 7, "<map>\r\n") == 0 && file.find("<isnightmap>1</isnightmap>") != std::string::npos && file.find("<music>") == std::string::npos,
          "no identity, a night, no music");
    check(file.find("<maptype ai=\"1\" players=\"16\" type=\"headon\" locid=\"\">Hold them.</maptype>") != std::string::npos
          && file.find("<maptype players=\"32\" type=\"assault\" locid=\"GOAL\"></maptype>") != std::string::npos, "one line for each size");
    const auto count = [&file](const std::string& what) { int n = 0; for (std::size_t at = file.find(what); at != std::string::npos; at = file.find(what, at + 1)) ++n; return n; };
    check(count("<mode type=") == 2 && count("</mode>") == 2, "one part for each mode");

    std::printf(s_failed ? "%d FAILED\n" : "map descriptions: all checks passed\n", s_failed);
    return s_failed != 0;
}
