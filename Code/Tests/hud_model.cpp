// The models of the HUD, without the engine (Menu/HudExtended/HudModel.h): docs/hud-extended.md.
#include "../BF2/Menu/HudExtended/HudModel.h"

#include <cstdio>

using namespace dice::hfe::hud::extended;

namespace {

int s_failed = 0;

void check(bool right, const char* what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("hud model: %s\n", what);
}

void values()
{
    Values all;
    check(readValue("Colour=White", all) && readValue("Title=Main gun", all) && readValue("Empty=", all) && readValue("Sum=a=b", all), "values are read");
    check(!readValue("White", all) && !readValue("=White", all) && !readValue("1x=2", all) && !readValue("a b=2", all) && all.size() == 4, "what is none is not");
    check(valueOf(all, "colour") && *valueOf(all, "COLOUR") == "White" && *valueOf(all, "Title") == "Main gun" && valueOf(all, "Empty")->empty() && *valueOf(all, "Sum") == "a=b", "and found in any case");
    check(!valueOf(all, "Col") && !valueOf(all, "Colours"), "but not by a part of their name");
    readValue("Colour=Red", all);
    check(*valueOf(all, "Colour") == "Red", "the last one counts");
}

void lines()
{
    Values all;
    readValue("Name=M1", all);
    readValue("NameBar=Other", all);
    readValue("X=10", all);
    std::string unknown;
    check(filledIn("create $Name ${Name}Icon $X", all, unknown) == "create M1 M1Icon 10" && unknown.empty(), "values take the place of their names");
    {
        Sheets      sheets;
        Values      some, more, into;
        readValue("Colour=0 0.8 0", some);
        readValue("Wait=WAIT", some);
        readValue("Wait=ZHDAT", more);
        sheets.add("Tank", some);
        sheets.add("tank", more);
        check(sheets.of("TANK") && sheets.of("TANK")->size() == 3 && *valueOf(*sheets.of("Tank"), "Wait") == "ZHDAT", "a sheet goes on with its next line, and the last one counts");
        check(sheets.read("Wait=RDY", into) && sheets.read("Tank", into) && *valueOf(into, "Wait") == "ZHDAT", "its name stands for its values, there where it is");
        check(sheets.read("Wait=RDY", into) && *valueOf(into, "Wait") == "RDY" && *valueOf(into, "Colour") == "0 0.8 0", "one of the line behind it is stronger");
        check(!sheets.read("Tenk", into) && sheets.names().size() == 1, "a name that is none is not taken");
        sheets.clear();
        check(!sheets.of("Tank") && !sheets.read("Tank", into), "gone with the HUD");
    }
    check(filledIn("$NameIcon $NameBar $NameBars", all, unknown) == "M1Icon Other Others" && unknown.empty(), "the longest name that fits");
    check(filledIn("5$ $ $5 100$", all, unknown) == "5$ $ $5 100$" && unknown == "5", "a $ alone is one");
    unknown.clear();
    check(filledIn("$Wrong ${Nam}", all, unknown) == "$Wrong ${Nam}" && unknown == "Wrong", "an unknown one stays, and is told");
    unknown.clear();
    check(filledIn("\"{Speed:%d} $X\"", all, unknown) == "\"{Speed:%d} 10\"" && unknown.empty(), "words with variables stay as they are");
}

void models()
{
    Model model;
    readValue("Icon=$Folder/tank.dds", model.values);
    readValue("Folder=Mine", model.values);
    readValue("X=0", model.values);
    readValue("Self=$Self", model.values);
    model.lines = { "a $Name $X", "b $Icon", "c $What $What" };
    Values own;
    readValue("Name=T90", own);
    readValue("X=7", own);
    std::vector<std::string> unknown;
    check(filledIn(model, own, unknown) == "a T90 7\nb Mine/tank.dds\nc $What $What\n", "its own values before those of the model, and values within values");
    check(unknown.size() == 1 && unknown[0] == "What", "each unknown one once");
    readValue("Folder=Yours", own);
    unknown.clear();
    check(filledIn(model, own, unknown).find("Yours/tank.dds") != std::string::npos, "a value of its own within one of the model");
    Model turns;
    readValue("A=$B$B", turns.values);
    readValue("B=$A$A", turns.values);
    turns.lines = { "$A" };
    unknown.clear();
    check(filledIn(turns, Values(), unknown).size() < 4000, "two that need each other come to an end");
}

} // anonymous namespace

int main()
{
    values();
    lines();
    models();
    std::printf(s_failed ? "hud model: %d wrong\n" : "hud model: all right\n", s_failed);
    return s_failed != 0;
}
