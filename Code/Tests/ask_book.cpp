// docs/squads.md, "What he asks for": what a leader wants of his commander, and what becomes of it; and the lines between a client and the server for that.
#include <cstdio>

#include "../BF2/Game/Command/CommandLink.h"
#include "../BF2/Game/Orders/AskBook.h"

using namespace dice::hfe;
using namespace dice::hfe::orders;

namespace {
int failures = 0;
void check(bool good, const char* what)
{
    if (!good)
    {
        std::printf("not so: %s\n", what);
        ++failures;
    }
}

void aRequest()
{
    AskBook book;
    check(book.of("artillery", 10.0).stand == AskNone, "nothing asked, nothing to say");
    book.asks("artillery", "Reactors", 100.0, -40.0, 10.0);
    AskTold told = book.of("artillery", 16.0);
    check(told.stand == AskWaits && told.since == 6.0 && told.place == "Reactors" && told.x == 100.0, "asked for, six seconds ago, and where");
    check(book.of("drone", 16.0).stand == AskNone, "that, and nothing else");
    check(book.of("artillery", 71.0).stand == AskNone, "nobody has answered: it is forgotten");

    book.asks("artillery", "Reactors", 100.0, -40.0, 100.0);
    book.answers("artillery", "soon", 102.0);
    told = book.of("artillery", 150.0);
    check(told.stand == AskPromised && told.place == "Reactors", "promised, and it is still known where");
    book.answers("artillery", "soon", 160.0);
    check(book.of("artillery", 160.0).since == 58.0, "said twice is once");
    book.answers("artillery", "comes", 170.0);
    check(book.of("artillery", 175.0).stand == AskComes && book.of("artillery", 175.0).why.empty(), "on its way");
    check(book.of("artillery", 191.0).stand == AskNone, "and over");
}

void aRefusal()
{
    AskBook book;
    book.asks("scan", "", 0.0, 0.0, 10.0);
    book.answers("scan", "destroyed", 12.0);
    book.answers("scan", "", 12.5);
    check(book.of("scan", 13.0).stand == AskRefused && book.of("scan", 13.0).why == "destroyed", "why not is worth more than the voice that says no");
    book.asks("scan", "", 0.0, 0.0, 14.0);
    check(book.of("scan", 14.5).stand == AskWaits && book.of("scan", 14.5).why.empty(), "he may ask again");
    book.answers("scan", "", 15.0);
    check(book.of("scan", 16.0).stand == AskRefused && book.of("scan", 16.0).why.empty(), "a plain no");
    check(book.of("scan", 36.0).stand == AskNone, "over");
    book.answers("crate", "cooldown", 40.0);
    check(book.of("crate", 41.0).stand == AskRefused, "also of what he has asked for in another way");
    check(book.all(41.0).size() == 1 && book.all(41.0).count("crate") == 1, "all that there is to say");
}

void withoutAWord()
{
    AskBook book;
    book.asks("drone", "Docks", 5.0, 5.0, 10.0);
    book.stays("drone");
    book.gone("drone", false, 12.0);
    book.gone("drone", false, 13.0);
    check(book.of("drone", 13.0).stand == AskWaits, "the request is gone: the answer may still come");
    book.gone("drone", true, 13.5);
    check(book.of("drone", 14.0).stand == AskComes, "he has used one");
    book.asks("drone", "Docks", 5.0, 5.0, 40.0);
    book.gone("drone", false, 41.0);
    book.gone("drone", false, 44.5);
    check(book.of("drone", 44.5).stand == AskNone, "nothing has come of it, and nobody has said why");
    book.asks("drone", "Docks", 5.0, 5.0, 50.0);
    book.gone("drone", false, 51.0);
    book.stays("drone");                        // it was only not there yet
    book.gone("drone", false, 60.0);
    book.gone("drone", false, 62.0);
    check(book.of("drone", 62.0).stand == AskWaits, "the seconds are counted from when it was gone for good");
    book.answers("drone", "cooldown", 63.0);
    book.gone("drone", true, 64.0);
    check(book.of("drone", 64.0).stand == AskRefused, "a no stays a no, although somebody else has it");
}

// What a commander who is a player reads of the wishes that the game itself has no word for, and how he says no.
void words()
{
    check(whyText("artillery", "cooldown") == "ask.why.cooldown.artillery" && whyText("drone", "cooldown") == "ask.why.cooldown", "its own word, or that of all");
    check(whyText("scan", "destroyed") == "ask.why.destroyed.scan" && whyText("jammer", "destroyed") == "ask.why.destroyed", "likewise");
    check(whyText("drone", "chief").empty() && whyText("drone", "").empty() && whyText("drone", "nonsense") == "ask.why.other", "a plain no, and what nobody knows");
}

void lines()
{
    command::State state, heard;
    command::WantState want;
    want.squad = 3;
    want.what = "jammercontrolobject";
    want.x = -120;
    want.z = 88;
    want.placed = true;
    state.wants.push_back(want);
    want.squad = 5;
    want.what = "scan";
    want.placed = false;
    state.wants.push_back(want);
    check(command::read(command::write(state), heard) && heard.wants.size() == 2 && heard.wants[0].squad == 3 && heard.wants[0].what == "jammercontrolobject" && heard.wants[0].x == -120
              && heard.wants[0].z == 88 && heard.wants[0].placed && heard.wants[1].what == "scan" && !heard.wants[1].placed, "what squads want of him");
    command::Order order, back;
    check(command::read("deny 3 jammercontrolobject", order) && order.kind == command::OrderDeny && order.who == 3 && order.own == "jammercontrolobject" && order.asset < 0, "no");
    check(command::read(command::write(order), back) && back.kind == command::OrderDeny && back.who == 3 && back.own == order.own, "there and back");
    check(command::read("deny 5 scan", order) && order.asset == command::AssetScan && order.own.empty() && command::write(order) == "deny 5 scan", "also of one of the game");
    for (const char* const bad : { "deny", "deny 0 scan", "deny 10 scan", "deny x scan", "deny 3", "deny 3 a/b", "deny 3 scan 1/2/3" })
        check(!command::read(bad, order), "nonsense");
    check(command::read("ask jammercontrolobject 10.0/2.0/-4.0", order) && std::string(command::refusedName(order)) == "jammercontrolobject", "a no says of what");
    check(command::read("ask scan 10.0/2.0/-4.0", order) && std::string(command::refusedName(order)) == "scan" && command::read("first guns", order)
              && std::string(command::refusedName(order)) == "first", "or which order");
}
}

int main()
{
    aRequest();
    aRefusal();
    withoutAWord();
    words();
    lines();
    if (!failures)
        std::printf("ask_book: all good\n");
    return failures ? 1 : 0;
}
