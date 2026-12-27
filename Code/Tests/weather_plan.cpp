// What comes in the course of a round, docs/weather.md: openbf2.weather.then. No engine.
#include "../BF2/Game/Weather/WeatherPlan.h"
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

using namespace dice::hfe::weather;

namespace {
int s_failed = 0;
void check(bool right, const std::string& what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what.c_str());
}

std::vector<std::string> wordsOf(const std::string& line)
{
    std::istringstream from(line);
    std::vector<std::string> words;
    for (std::string word; from >> word;)
        words.push_back(word);
    return words;
}

Turn turn(const std::string& line)
{
    Turn one;
    check(turnOf(wordsOf(line), one), "understood: " + line);
    return one;
}

// What is there after each minute of a round, "-" for nothing: tickets go from all to `last` percent of 200 over the round.
std::string course(Plan& plan, int minutes, float last = 100.0f)
{
    std::string text;
    int changes = 0;
    for (int minute = 1; minute <= minutes; ++minute)
    {
        for (int i = 0; i < 60 * 30; ++i)
        {
            const float gone = (minute - 1 + (i + 1) / 1800.0f) / minutes;
            changes += plan.step(1.0 / 30.0, 200.0f * (1.0f - gone * (1.0f - last / 100.0f)));
        }
        text += plan.now() ? plan.now()->kind.substr(0, 1) : "-";
    }
    return text + " " + std::to_string(changes);
}
}

int main()
{
    for (const char* line : { "blizzard 10", "blizzard 10 5", "blizzard 10 5 again", "storm 50%", "storm 50% 5", "clear 2.5 0.5" })
        check(textOf(turn(line)) == line, std::string("said again as it was: ") + line);
    Turn no;
    for (const char* line : { "", "blizzard", "blizzard soon", "blizzard -1", "blizzard 10 5 6", "blizzard 10 again", "blizzard 0 5 again", "storm 50% 5 again", "storm 101%", "storm %",
                              "storm 10 5 again 3", "storm 10x", "storm nan" })
        check(!turnOf(wordsOf(line), no), std::string("no sense in: ") + line);

    Plan plan;
    check(course(plan, 5) == "----- 0", "nothing comes by itself");
    plan = Plan();
    plan.take({ turn("blizzard 2.5 2") });
    check(course(plan, 8) == "--bb---- 2", "it comes, stays for two minutes and goes");
    plan.roundBegins();
    check(!plan.now() && course(plan, 8) == "--bb---- 2", "and in the next round too");
    plan = Plan();
    plan.take({ turn("blizzard 2.5") });
    check(course(plan, 8) == "--bbbbbb 1", "till the end");
    plan = Plan();
    plan.take({ turn("blizzard 1.5 1.2 again") });
    check(course(plan, 9) == "-b--b-bb- 6", "again and again");
    plan = Plan();
    plan.take({ turn("storm 52% 2") });
    check(course(plan, 10, 0.0f) == "----ss---- 2", "at half of the tickets, once");
    plan = Plan();
    plan.take({ turn("snow 1.5"), turn("blizzard 3.5 2") });
    check(course(plan, 8) == "-ssbbsss 3", "one over the other, and back");
    plan = Plan();
    plan.take({ turn("storm +1.5"), turn("blizzard +2") });
    check(course(plan, 8) == "-ssbbbbb 2", "each so many minutes after the one before");
    plan = Plan();
    plan.take({ turn("storm +1.4"), turn("blizzard +2"), turn("again +1") });
    check(course(plan, 12) == "-ssb-ssb--ss 7", "and all of it begins again");
    plan = Plan();
    plan.take({ turn("storm 52%"), turn("blizzard +2") });
    check(course(plan, 10, 0.0f) == "----ssbbbb 2", "minutes after one that has waited for the tickets");
    check(!turnOf(wordsOf("again 50%"), no) && !turnOf(wordsOf("storm +5 2 again"), no) && textOf(turn("again +5")) == "again +5", "what makes no sense");
    plan = Plan();
    plan.take({ turn("storm 50%") });
    check(!plan.step(1.0, 0.0f), "a match without tickets has no half of them");

    check(Plan::changeOf(turn("storm 5 2")) == 30.0f && Plan::changeOf(turn("storm 5 20")) < 0.0f && Plan::changeOf(turn("storm 5")) < 0.0f, "a short one comes quickly");

    std::printf(s_failed ? "%d failed\n" : "weather plan: all right\n", s_failed);
    return s_failed != 0;
}
