// [CHOSEN, not recovered] Who may do what to a squad, and how often, without the engine (docs/retail-fixes.md, "Server").
// cl /std:c++14 /EHsc squad_rights.cpp ..\BF2\Game\GameEvents\SquadRights.cpp && squad_rights
#include "../BF2/Game/GameEvents/SquadRights.h"

#include <cstdio>

using namespace dice::hfe::squadrights;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

static Sender player(int id, int team, int squad, bool leads)
{
    Sender one;
    one.id = id;
    one.team = team;
    one.squad = squad;
    one.leads = leads;
    return one;
}

static void removing()
{
    const Sender leader = player(4, 1, 2, true), member = player(5, 1, 2, false), other = player(6, 1, 3, true),
                 enemy = player(7, 2, 2, true), host = player(255, 1, 2, true);
    check(mayRemove(&leader, 4, 1, 2, 5), "a leader removes a member of his squad");
    check(mayRemove(&member, 5, 1, 2, 5), "a player leaves by himself");
    check(mayRemove(&member, 5, 2, 7, 5), "also when the message names a squad that he is no longer in");
    check(!mayRemove(&member, 5, 1, 2, 4), "a member removes nobody");
    check(!mayRemove(&other, 6, 1, 2, 5), "the leader of another squad removes nobody here");
    check(!mayRemove(&enemy, 7, 1, 2, 5), "nor does the enemy's leader of the same number");
    check(!mayRemove(0, 9, 1, 2, 5), "nor a connection without a player");
    check(mayRemove(&host, 255, 1, 2, 5), "the player who hosts the match, as any leader");
}

static void inviting()
{
    check(mayInvite(true, 4, 9, true) && mayInvite(true, 4, 9, false), "the leader invites and takes it back");
    check(!mayInvite(false, 5, 9, true), "nobody else invites");
    check(mayInvite(false, 9, 9, false), "the player who was asked says no");
    check(!mayInvite(false, 5, 9, false), "and nobody says no for him");
    check(!mayInvite(false, 9, 9, true), "a player does not invite himself");
}

static void leading()
{
    const Sender member = player(5, 1, 2, false), other = player(6, 1, 3, false), enemy = player(7, 2, 2, false);
    check(mayLead(&member, 1, 2, -1, false), "a member takes a squad that has no leader");
    check(mayLead(&member, 1, 2, 5, false), "the leader himself");
    check(!mayLead(&member, 1, 2, 4, false), "not while another player leads");
    check(mayLead(&member, 1, 2, 4, true), "from a bot, as the game itself proposes");
    check(!mayLead(&other, 1, 2, -1, false), "not from another squad");
    check(!mayLead(&other, 1, 2, 4, true), "not even from a bot");
    check(!mayLead(&enemy, 1, 2, -1, false), "not from the other team");
    check(!mayLead(0, 1, 2, -1, false), "not without a player");
    const Sender alone = player(8, 1, 0, false);
    check(!mayLead(&alone, 1, 0, -1, false), "squad 0 is no squad: nobody leads it");
}

static void orders()
{
    bool all = true;
    for (int id = 4; id <= 9; ++id)
        all = isKnownOrder(kSquadOrder, id, false) && isKnownOrder(kCommanderOrder, id, false) && all;
    check(all, "the six orders on a place, from the leader and from the commander");
    check(isKnownOrder(kSquadOrder, 5, true) && isKnownOrder(kCommanderOrder, 6, true), "orders on an object: bots give them");
    check(isKnownOrder(kSquadOrder, 10, true) && !isKnownOrder(kSquadOrder, 10, false), "a control point needs its object: there is no mark for it on the ground");
    check(isKnownOrder(kCommanderOrder, 0, false), "the client shows no mark for a commander's order below 4");
    check(!isKnownOrder(kSquadOrder, 3, false) && !isKnownOrder(kSquadOrder, 0, true), "a leader's order below 4 would end the members' games");
    check(!isKnownOrder(kSquadOrder, 11, true) && !isKnownOrder(kSquadOrder, 255, false) && !isKnownOrder(kCommanderOrder, 11, false), "unknown numbers");
    all = true;
    for (int id = 0; id <= 3; ++id)
        all = isKnownOrder(kRequest, id, false) && all;
    check(all, "the four requests");
    check(!isKnownOrder(kRequest, 4, false) && !isKnownOrder(kRequest, 255, false) && !isKnownOrder(kRequest, -1, false), "a fifth would be written past the four slots");
    check(!isKnownOrder(3, 5, false) && !isKnownOrder(-1, 5, false), "unknown kinds");
}

static void allowance()
{
    Allowance one;
    int taken = 0;
    for (int i = 0; i < 200; ++i)
        taken += one.take(100.0) ? 1 : 0;
    check(taken == Allowance::kBurst, "so many at once, and no more");
    check(!one.take(100.05), "a moment later still none");
    taken = 0;
    for (int i = 0; i < 200; ++i)
        taken += one.take(101.0) ? 1 : 0;
    check(taken == Allowance::kPerSecond, "after a second, a second's worth");
    taken = 0;
    for (int i = 0; i < 200; ++i)
        taken += one.take(5000.0) ? 1 : 0;
    check(taken == Allowance::kBurst, "a long rest gives no more than at first");
    check(!one.take(10.0), "a clock that goes back gives nothing");
    check(one.take(12.0), "and goes on from there");

    // The commander orders all nine squads, twice, and they answer. A leader asks a whole team of 64: one event each.
    Allowance commander, leader;
    bool all = true;
    for (int i = 0; i < 27; ++i)
        all = commander.take(1.0) && all;
    check(all, "orders to every squad are no abuse");
    for (int i = 0; i < 63; ++i)
        all = leader.take(1.0) && all;
    check(all, "nor are invitations to everybody");
}

int main()
{
    removing();
    inviting();
    leading();
    orders();
    allowance();
    if (s_failed)
        std::printf("%d FAILED\n", s_failed);
    else
        std::printf("squad rights: all checks passed\n");
    return s_failed ? 1 : 0;
}
