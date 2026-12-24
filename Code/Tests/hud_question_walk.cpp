// [CHOSEN, not recovered] Going through the questions of the HUD while the answers change them (docs/retail-fixes.md).
// cl /std:c++14 /EHsc /fsanitize=address hud_question_walk.cpp && hud_question_walk
#include "../BF2/Menu/HudQuestionWalk.h"

#include <cstdio>

using dice::hfe::hud::eachQuestion;

struct Question { int id; double left; };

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
    Question a = { 1, 0.1 }, b = { 2, 0.1 }, c = { 3, 5.0 }, fresh = { 4, 20.0 };
    std::vector<int> seen;

    // The post of the commander: nobody answers in time, he declines, and the server asks the same player once more.
    std::vector<Question*> live(1, &a);
    eachQuestion(live, [&](Question* one) {
        seen.push_back(one->id);
        std::vector<Question*>().swap(live);            // addQuestion empties the list, with its memory
        live.reserve(64);
        live.push_back(&fresh);
    });
    check(seen.size() == 1 && seen[0] == 1, "only the question that was there is gone through");
    check(live.size() == 1 && live[0] == &fresh, "the new one stays");

    seen.clear();
    live.assign({ &a, &b, &c });
    eachQuestion(live, [&](Question* one) {
        seen.push_back(one->id);
        live.erase(std::find(live.begin(), live.end(), one));
    });
    check(seen.size() == 3 && seen[1] == 2 && live.empty(), "each one that is taken away is seen once, none is passed over");

    seen.clear();
    live.assign({ &a, &b, &c });
    eachQuestion(live, [&](Question* one) {
        seen.push_back(one->id);
        if (one == &a)
            live.erase(live.begin() + 1);               // an answer that settles another question as well
    });
    check(seen.size() == 2 && seen[1] == 3, "a question that has gone meanwhile is not answered");

    seen.clear();
    live.assign({ &a, nullptr, &c });
    eachQuestion(live, [&](Question* one) { seen.push_back(one->id); live.clear(); });
    check(seen.size() == 1, "an empty list ends it, and an empty place is passed over");

    live.clear();
    eachQuestion(live, [&](Question*) { check(false, "nothing in an empty list"); });

    std::printf(s_failed ? "%d failed\n" : "hud_question_walk: all good\n", s_failed);
    return s_failed ? 1 : 0;
}
