// [CHOSEN, not recovered] A list that is kept up to date a part at a time (Core/SlicedList.h, docs/kits.md).
// cl /std:c++14 /EHsc sliced_list.cpp && sliced_list
#include "../BF2/Core/SlicedList.h"

#include <cstdio>
#include <map>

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
    typedef std::map<unsigned int, int> Things;
    Things things;
    for (unsigned int i = 0; i < 1000; ++i)
        things[i * 3] = i % 100 == 7 ? 1 : 0;               // ten of them
    std::size_t seen = 0;
    const auto keep = [&seen](unsigned int, int value) { ++seen; return value == 1; };

    dice::hfe::SlicedList<unsigned int> list;
    check(list.look(things, 50, keep).size() == 10 && seen == 1000, "all of them the first time");

    seen = 0;
    things[5] = 1;
    things.erase(21);                                       // the first of the ten
    check(list.look(things, 50, keep).size() == 10 && seen == 50, "then a part, and the list as it was");
    int calls = 1;
    while (list.look(things, 50, keep).front() == 21 && calls < 100)
        ++calls;
    check(calls <= 20, "after the whole way round it is the new one");
    check(list.look(things, 50, keep).size() == 10 && list.look(things, 50, keep).front() == 5, "with what has come, without what has gone");

    things.clear();                                         // while it is under way
    list.look(things, 50, keep);                            // what it had found on the way so far
    check(list.look(things, 50, keep).empty(), "nothing is left with the next time round");
    check(list.look(things, 50, keep).empty(), "and nothing comes back");

    things[4000000000u] = 1;
    list.look(things, 50, keep);
    check(list.look(things, 50, keep).size() == 1, "any number");
    list.clear();
    check(list.look(Things(), 50, keep).empty(), "from the beginning");

    std::printf(s_failed ? "%d failed\n" : "sliced_list: all good\n", s_failed);
    return s_failed ? 1 : 0;
}
