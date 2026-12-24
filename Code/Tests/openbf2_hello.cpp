// [CHOSEN, not recovered] A client that repeats its hello does not make the server repeat its answer.
#include "../BF2/Game/Common/OpenBF2Hello.h"
#include <cstdio>
using namespace dice::hfe::openbf2_channel;
static int failures=0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n",__LINE__,#x);++failures; } } while(0)
int main() {
    HelloGate gate;
    CHECK(gate.opens(100));                          // the first one, at any time of the clock
    CHECK(!gate.opens(100) && !gate.opens(100.5) && !gate.opens(100.99));
    CHECK(gate.opens(101.01));                       // the next map, however short its loading
    int answers=0;
    for (int n=0;n<100000;++n) if (gate.opens(200+n*.0001)) ++answers;      // ten seconds of nothing else
    CHECK(answers>=9 && answers<=11);
    CHECK(gate.opens(3));                            // a clock that starts again never shuts a client out
    HelloGate other;CHECK(other.opens(200));         // another client is not held back by it
    // On our server: everybody but an EA client at the controls.
    CHECK(movesAlike(true,HandNobody,false) && movesAlike(true,HandBot,false) && movesAlike(true,HandHere,false));
    CHECK(movesAlike(true,HandElsewhere,true));
    CHECK(!movesAlike(true,HandElsewhere,false));
    // Our client: only on a server that knows the settings.
    CHECK(movesAlike(false,HandHere,true));
    CHECK(!movesAlike(false,HandHere,false));
    if (!failures) std::puts("OpenBF2 hello OK: first, repeated, flood, next map, clock, other client, EA client, EA server");
    return failures!=0;
}
