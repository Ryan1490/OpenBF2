// The plan of a commander: Game/Orders/BattlePlan.h, docs/battle-plan.md
#include "../BF2/Game/Orders/BattlePlan.h"

#include <cstdio>
#include <limits>

using namespace dice::hfe::plan;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { std::printf("line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)

static Part part(Tool tool, int squad, std::vector<Point> path)
{
    Part one;
    one.tool = tool;
    one.squad = squad;
    one.path = path;
    return one;
}

static Point at(float x, float z) { Point one; one.x = x; one.z = z; return one; }

static Plan pincer()
{
    Plan plan;
    plan.name = "Tenaille";
    plan.steps.resize(3);
    plan.steps[0].parts.push_back(part(Arrow, 2, { at(-100, 100), at(0, 160), at(200, 100) }));
    plan.steps[0].parts.push_back(part(Position, 3, { at(-300, 0) }));
    plan.steps[1].when = OnTaken;
    plan.steps[1].flag = 7;
    plan.steps[1].parts.push_back(part(Artillery, 0, { at(100, -200) }));
    plan.steps[1].parts.push_back(part(Arrow, 1, { at(0, 0), at(100, -180) }));
    plan.steps[2].when = OnDelay;
    plan.steps[2].seconds = 30;
    plan.steps[2].parts.push_back(part(Position, 0, { at(100, -200) }));
    return plan;
}

int main()
{
    std::string why;
    {
        const Plan plan = pincer();                         // written and read again it is the same one
        Plan again;
        CHECK(read(write(plan), again) && write(again) == write(plan) && again.name == "Tenaille" && again.steps.size() == 3);
        CHECK(again.steps[0].parts[0].path.size() == 3 && again.steps[1].when == OnTaken && again.steps[1].flag == 7 && again.steps[2].seconds == 30);
        CHECK(fits(plan, 1024.0f, why) && fits(again, 1024.0f, why));
        CHECK(!read("", again) && !read("nonsense", again) && !read("step taken 3 0", again) && again.steps.size() == 3);
        CHECK(read("plan 1 -1 a name of several words\nstep nothing 1 2\npart arrow 1\npart laser 1 5 5\npart meet 4 10 20\nwhat is this\n", again));
        CHECK(again.name == "a name of several words" && again.steps.size() == 1 && again.steps[0].when == OnSignal && again.steps[0].parts.size() == 1);
        Plan named;
        named.name = "one\nstep delay 0 0\ntwo";            // a name writes no lines of its own
        CHECK(read(write(named), again) && again.steps.empty());
    }
    {
        Plan plan = pincer();                               // what the server does not take
        plan.steps[0].parts[0].path[1].x = 5000.0f;
        CHECK(!fits(plan, 1024.0f, why) && why == "place");
        plan.steps[0].parts[0].path[1].x = std::numeric_limits<float>::quiet_NaN();
        CHECK(!fits(plan, 1024.0f, why) && why == "place");
        plan = pincer();
        plan.steps[0].parts[1].squad = 10;
        CHECK(!fits(plan, 1024.0f, why) && why == "squad");
        plan = pincer();
        plan.steps[0].parts[1].path.push_back(at(0, 0));
        CHECK(!fits(plan, 1024.0f, why) && why == "path");
        plan = pincer();
        plan.steps.resize(9);
        CHECK(!fits(plan, 1024.0f, why) && why == "steps");
        plan = pincer();
        plan.steps[1].parts.resize(15, plan.steps[1].parts[0]);
        CHECK(!fits(plan, 1024.0f, why) && why == "parts");
        plan = pincer();
        plan.instead = 3;
        CHECK(!fits(plan, 1024.0f, why) && why == "instead");
        CHECK(!fits(Plan(), 1024.0f, why) && why == "empty");
        plan = Plan();
        plan.steps.resize(2);
        CHECK(!fits(plan, 1024.0f, why) && why == "empty");
        std::string much = "plan 1 -1 x\nstep signal 0 0\npart arrow 1";
        for (int i = 0; i < 500; ++i)
            much += " 1 1";
        CHECK(read(much, plan) && !fits(plan, 1024.0f, why) && plan.steps[0].parts[0].path.size() < 20);
    }
    {
        Runner runner;                                      // step after step
        Field now;
        now.team = 2;
        now.flags[7] = 1;
        now.time = 10.0;
        CHECK(runner.look(now) == -1 && !runner.there());
        runner.begin(pincer());
        CHECK(runner.there() && runner.step() == -1 && runner.look(now) == -1);
        now.flags[7] = 2;
        CHECK(runner.look(now) == -1);                      // it waits for the signal, whatever happens
        now.flags[7] = 1;
        now.signal = true;
        CHECK(runner.look(now) == 0 && runner.step() == 0);
        now.signal = false;
        now.time = 100.0;
        CHECK(runner.look(now) == -1);
        now.flags[7] = 2;
        CHECK(runner.look(now) == 1 && !runner.done());
        now.time = 129.0;
        CHECK(runner.look(now) == -1);
        now.time = 130.0;
        CHECK(runner.look(now) == 2 && runner.done() && runner.look(now) == -1);
        now.signal = true;
        CHECK(runner.look(now) == -1 && !runner.fails(now));
        runner.stop();
        CHECK(!runner.there() && runner.step() == -1);
    }
    {
        Runner runner;                                      // the signal also takes him on before the time has come
        Field now;
        now.signal = true;
        runner.begin(pincer());
        CHECK(runner.look(now) == 0 && runner.look(now) == 1 && runner.look(now) == 2 && runner.look(now) == -1);
    }
    {
        Plan plan = pincer();                               // everybody in place; enemies near the way; a flag that is lost
        plan.steps[1].when = OnPlaced;
        plan.steps[2].when = OnSpotted;
        Runner runner;
        runner.begin(plan);
        Field now;
        now.team = 1;
        now.signal = true;
        CHECK(runner.look(now) == 0);
        now.signal = false;
        CHECK(runner.look(now) == -1);                      // nobody is there: nobody is in place
        now.squads[2].there = true;
        now.squads[2].at = at(190, 90);
        now.squads[3].there = true;
        now.squads[3].at = at(0, 0);
        CHECK(runner.look(now) == -1);
        now.squads[3].there = false;                        // who is dead is not waited for
        CHECK(runner.look(now) == 1);
        now.spotted.push_back(at(800, 800));
        CHECK(runner.look(now) == -1);
        now.spotted.push_back(at(60, -100));
        CHECK(runner.look(now) == 2);
        plan = pincer();
        plan.steps[1].when = OnLost;
        plan.steps[1].flag = 4;
        runner.begin(plan);
        now.signal = true;
        now.flags[4] = 1;
        CHECK(runner.look(now) == 0);
        now.signal = false;
        CHECK(runner.look(now) == -1);
        now.flags[4] = 0;                                   // nobody's: he has it no longer
        CHECK(runner.look(now) == 1);
    }
    {
        Plan plan = pincer();                               // if it goes wrong
        plan.instead = 2;
        CHECK(fits(plan, 1024.0f, why));
        Runner runner;
        runner.begin(plan);
        Field now;
        now.signal = true;
        CHECK(!runner.fails(now) && runner.look(now) == 0 && runner.look(now) == 1 && runner.look(now) == -1);         // it does not come by itself
        CHECK(runner.fails(now) && runner.step() == 2 && !runner.fails(now) && runner.look(now) == -1);
    }
    {
        const Plan plan = pincer();
        CHECK(metresOf(plan.steps[0].parts[0]) > 320.0f && metresOf(plan.steps[0].parts[0]) < 326.0f && secondsOf(plan.steps[0]) == 72 && secondsOf(plan.steps[2]) == 0);
        CHECK(std::string(toolName(Meet)) == "meet" && std::string(triggerName(OnPlaced)) == "placed" && std::string(toolName(99)).empty());
    }
    {
        const auto to = [](Tool tool, float x, float z, int flag) {
            Next one;
            one.part.tool = tool;
            one.part.squad = 2;
            one.part.path.push_back(at(x, z));
            one.flag = flag;
            return one;
        };
        Chain chain;                                        // one order after the other
        Field now;
        now.team = 1;
        now.time = 100.0;
        now.flags[7] = 2;
        CHECK(!chain.on() && !chain.adds(to(Arrow, 0, 0, -1)));
        chain.begins(to(Arrow, 200, 100, 7));
        CHECK(chain.look(now, 2) == 0);                     // nothing waits
        CHECK(chain.adds(to(Position, 300, 100, -1)) && chain.adds(to(Arrow, 400, 100, -1)));
        now.squads[2].there = true;
        now.squads[2].at = at(190, 90);
        CHECK(chain.look(now, 2) == 0);
        now.time += 60.0;
        CHECK(chain.look(now, 2) == 0);                     // there, and the flag is not taken
        now.flags[7] = 1;
        const Next* begun = chain.look(now, 2);
        CHECK(begun && begun->part.goal().x == 300.0f && chain.waiting().size() == 1);
        now.squads[2].at = at(301, 101);
        CHECK(chain.look(now, 2) == 0);
        now.time += 10.0;
        CHECK(chain.look(now, 2) == 0);                     // a position is held for a while
        now.squads[2].there = false;
        CHECK(chain.look(now, 2) == 0);                     // he is dead: it begins anew
        now.squads[2].there = true;
        now.time += 11.0;
        CHECK(chain.look(now, 2) == 0);
        now.time += 20.5;
        begun = chain.look(now, 2);
        CHECK(begun && begun->part.goal().x == 400.0f && chain.waiting().empty());
        chain.begins(to(Arrow, 0, 0, 7));                   // to help hold what is ours: once he is there
        chain.adds(to(Arrow, 50, 50, -1));
        CHECK(chain.look(now, 2) == 0);
        now.squads[2].at = at(5, 5);
        CHECK(chain.look(now, 2) == 0);
        now.time += 4.0;
        CHECK(chain.look(now, 2) != 0);
        for (std::size_t i = 0; i < kChain; ++i)
            CHECK(chain.adds(to(Arrow, 1, 1, -1)));
        CHECK(!chain.adds(to(Arrow, 1, 1, -1)));
        chain.clear();                                      // they give up what they cannot reach, and the order is taken off them: on to the next
        chain.begins(to(Arrow, 200, 100, -1));
        chain.adds(to(Arrow, 400, 100, -1));
        now.squads[2].at = at(20, 100);
        CHECK(chain.look(now, 2) == 0);                     // it does not lie there yet
        now.squads[2].told = true;
        now.squads[2].to = at(210, 105);
        now.time += 30.0;
        CHECK(chain.look(now, 2) == 0);
        now.squads[2].told = false;
        begun = chain.look(now, 2);
        CHECK(begun && begun->part.goal().x == 400.0f && chain.waiting().empty());
        chain.adds(to(Arrow, 600, 100, -1));
        now.squads[2].told = true;                          // the old one still lies there: that one says nothing
        CHECK(chain.look(now, 2) == 0);
        now.squads[2].to = at(400, 100);
        CHECK(chain.look(now, 2) == 0);
        now.squads[2].to = at(-300, 0);                     // somebody else has sent them elsewhere
        CHECK(chain.look(now, 2) != 0);
    }
    std::printf(s_failed ? "%d failed\n" : "battle_plan: all well\n", s_failed);
    return s_failed ? 1 : 0;
}
