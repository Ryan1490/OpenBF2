// [CHOSEN, not recovered] What a message says about a player when that player is an autoController.
#include "../BF2/Game/GameServer/AutoControllerNumbers.h"
#include <cstdio>
#include <set>
using dice::hfe::autocontroller::sentPlayerId;
static int failures=0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n",__LINE__,#x);++failures; } } while(0)
int main() {
    std::set<int> players;
    const auto taken=[&](int id) { return players.count(id)!=0; };
    for (int i=0;i<32;++i) { players.insert(i);players.insert(255-i); }     // 32 humans, 32 bots
    for (int id:players) CHECK(sentPlayerId(id,taken)==id);
    // What 8 bits leave of the number names nobody: 256 was player 0, 300 player 44.
    for (int id=256;id<600;++id) {
        const int sent=sentPlayerId(id,taken);
        CHECK(sent>=0 && sent<=0xFF && !taken(sent));
    }
    // Also with players on every number down from the middle.
    for (int i=60;i<=127;++i) players.insert(i);
    CHECK(sentPlayerId(256,taken)==59);
    if (!failures) std::puts("AutoController numbers OK: players keep theirs, an autoController names nobody");
    return failures!=0;
}
