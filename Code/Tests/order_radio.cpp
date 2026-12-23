// The radio of a leader and of a commander: Game/Orders/RadioList.h, docs/orders.md
#include "../BF2/Game/Orders/RadioList.h"

#include <cstdio>

using namespace dice::hfe::orders;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { std::printf("line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)

static Message asks(const char* key, double lasts = 25.0)
{
    Message one;
    one.key = one.says = key;
    one.answers = true;
    one.lasts = lasts;
    return one;
}

static std::string chosen(const Radio& radio) { return radio.chosen() ? radio.chosen()->key : std::string("-"); }

static std::string all(const Radio& radio, std::size_t most, double time, int* more = 0)
{
    int rest = 0;
    std::string names;
    for (const Radio::Shown& one : radio.shown(most, time, rest))
        names += (names.empty() ? "" : " ") + one.message->key + (one.chosen ? "*" : "");
    if (more)
        *more = rest;
    return names;
}

int main()
{
    {
        Radio radio;                                        // one thing after the other: the oldest one gets the answer
        radio.stands({ asks("a") }, 10.0);
        CHECK(chosen(radio) == "a" && !radio.ready(10.2) && radio.ready(10.4));
        radio.stands({ asks("a"), asks("b") }, 11.0);
        CHECK(chosen(radio) == "a" && radio.ready(11.0));
        radio.next(11.5);
        CHECK(chosen(radio) == "b" && radio.ready(11.5));   // he went there himself
        radio.next(11.6);
        CHECK(chosen(radio) == "a");
        radio.answered(12.0);
        CHECK(chosen(radio) == "b" && !radio.ready(12.1) && radio.ready(12.5));     // the same key twice does not answer both
        CHECK(all(radio, 5, 12.0) == "b*");
        radio.stands({ asks("a"), asks("b") }, 12.1);       // the server has not heard the answer yet
        CHECK(all(radio, 5, 12.1) == "b*");
        radio.stands({ asks("b") }, 12.4);
        radio.stands({ asks("a"), asks("b") }, 20.0);       // it is asked anew
        CHECK(all(radio, 5, 20.0) == "b* a");
        radio.stands({ asks("a") }, 21.0);                  // somebody else has seen to it
        CHECK(chosen(radio) == "a" && all(radio, 5, 21.0) == "a*");
        radio.stands({}, 22.0);
        CHECK(!radio.chosen() && !radio.ready(30.0) && all(radio, 5, 22.0).empty());
        radio.next(23.0);
        radio.answered(23.0);
        CHECK(!radio.chosen());
    }
    {
        Radio radio;                                        // nobody answers: it goes, and does not come back as long as it stands
        radio.stands({ asks("a", 5.0) }, 0.0);
        radio.stands({ asks("a", 5.0) }, 4.9);
        CHECK(chosen(radio) == "a");
        radio.stands({ asks("a", 5.0) }, 5.1);
        radio.stands({ asks("a", 5.0) }, 9.0);
        CHECK(!radio.chosen() && all(radio, 5, 9.0).empty());
        radio.stands({}, 10.0);
        radio.stands({ asks("a", 5.0) }, 11.0);
        CHECK(chosen(radio) == "a");
    }
    {
        Radio radio;                                        // what he is told: no key answers it, and it goes by itself
        Message told;
        told.key = "done";
        told.lasts = 8.0;
        told.answers = true;
        radio.hears(told, 0.0);
        CHECK(!radio.chosen() && all(radio, 5, 1.0) == "done");
        radio.stands({ asks("a") }, 2.0);
        CHECK(all(radio, 5, 2.0) == "done a*");
        CHECK(all(radio, 1, 2.0) == "a*");
        radio.hears(told, 3.0);                             // again: it is new again, and only once there
        CHECK(all(radio, 5, 3.0) == "a* done");
        radio.stands({ asks("a") }, 10.9);
        CHECK(all(radio, 5, 10.9) == "a* done");
        radio.stands({ asks("a") }, 11.1);
        CHECK(all(radio, 5, 11.1) == "a*");
        radio.next(12.0);
        CHECK(chosen(radio) == "a");
    }
    {
        Radio radio;                                        // more than there is room for
        int more = -1;
        radio.stands({ asks("a"), asks("b"), asks("c"), asks("d") }, 0.0);
        CHECK(all(radio, 1, 0.0, &more) == "a*" && more == 3);
        radio.next(1.0);
        radio.next(1.0);
        CHECK(all(radio, 1, 1.0, &more) == "c*" && more == 3);
        CHECK(all(radio, 2, 1.0, &more) == "c* d" && more == 2);
        CHECK(all(radio, 9, 1.0, &more) == "a b c* d" && more == 0);
        Message told;
        told.key = "told";
        told.lasts = 8.0;
        radio.hears(told, 2.0);
        CHECK(all(radio, 4, 2.0, &more) == "a b c* d" && more == 0);       // what waits comes first
        CHECK(all(radio, 0, 2.0, &more) == "c*" && more == 3);              // the chosen one is always there
    }
    {
        Radio radio;                                        // the time that is left: reckoned, told, or none
        Message told = asks("vote", 0.0);
        told.left = 5.0;
        told.whole = 20.0;
        Message ever = asks("ever", 0.0);
        radio.stands({ asks("a", 20.0), told, ever }, 0.0);
        int more = 0;
        const std::vector<Radio::Shown> shown = radio.shown(5, 5.0, more);
        CHECK(shown.size() == 3 && shown[0].part == 0.75 && shown[1].part == 0.25 && shown[2].part < 0.0 && shown[0].age == 5.0);
        radio.stands({ ever }, 500.0);
        CHECK(chosen(radio) == "ever");
        radio.clear();
        CHECK(!radio.chosen());
    }
    std::printf(s_failed ? "%d failed\n" : "order_radio: all well\n", s_failed);
    return s_failed ? 1 : 0;
}
