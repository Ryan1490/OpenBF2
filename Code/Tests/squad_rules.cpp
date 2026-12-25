// [CHOSEN, not recovered] The rules of the squad page and what server and client tell each other, without the engine (docs/squads.md).
// cl /std:c++14 /EHsc squad_rules.cpp ..\BF2\Game\Squads\SquadRules.cpp && squad_rules
#include "../BF2/Game/Squads/SquadLink.h"
#include "../BF2/Game/Squads/SquadMarks.h"
#include "../BF2/Game/Squads/SquadRules.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe::squads;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

static Mate mate(int player, bool alive, float health, bool down = false, bool asks = false, bool leader = false)
{
    Mate one;
    one.player = player;
    one.alive = alive;
    one.health = health;
    one.down = down;
    one.asks = asks;
    one.leader = leader;
    return one;
}

static void states()
{
    check(stateOf(mate(1, true, 1.0f)) == State::Fine && stateOf(mate(1, true, 0.41f)) == State::Fine, "well");
    check(stateOf(mate(1, true, 0.39f)) == State::Hurt, "hurt below two fifths");
    check(stateOf(mate(1, true, 0.0f, true)) == State::Down && stateOf(mate(1, false, 0.0f, true)) == State::Down, "on the ground, whatever the game calls alive");
    check(stateOf(mate(1, true, 0.9f, false, true)) == State::Asks && stateOf(mate(1, true, 0.1f, false, true)) == State::Hurt, "asks for something; hurt counts first");
    check(stateOf(mate(1, false, 1.0f)) == State::Away, "waits to come back");

    std::vector<Mate> all;
    all.push_back(mate(10, true, 1.0f, false, false, true));
    all.push_back(mate(11, false, 0.0f));
    all.push_back(mate(12, true, 0.3f));
    all.push_back(mate(13, true, 0.8f, false, true));
    all.push_back(mate(14, true, 0.0f, true));
    all.push_back(mate(15, true, 0.2f));
    const std::vector<std::size_t> order = byNeed(all);
    const int wanted[] = {14, 12, 15, 13, 10, 11};
    bool same = order.size() == 6;
    for (std::size_t i = 0; same && i < 6; ++i)
        same = all[order[i]].player == wanted[i];
    check(same, "down, hurt, who asks, the others, who is not there; else as in the squad");
    all[2].health = 0.05f;
    all[5].health = 0.35f;
    check(byNeed(all) == order, "a point of health more or less moves nobody");
    check(byNeed(std::vector<Mate>()).empty(), "nobody");
}

static void shown()
{
    check(rowOf(Level::Discreet, Show::Usual, State::Fine) == Row::None && rowOf(Level::Discreet, Show::Usual, State::Hurt) == Row::Whole, "discreet: who needs something");
    check(rowOf(Level::Normal, Show::Usual, State::Fine) == Row::Bar && rowOf(Level::Normal, Show::Usual, State::Down) == Row::Whole, "normal: the others as a bar");
    check(rowOf(Level::Full, Show::Usual, State::Fine) == Row::Whole && rowOf(Level::Full, Show::Usual, State::Away) == Row::Whole, "full: everybody");
    check(rowOf(Level::Full, Show::Never, State::Down) == Row::None, "never is never");
    check(rowOf(Level::Discreet, Show::Always, State::Away) == Row::Whole, "always is always");
    check(rowOf(Level::Full, Show::Needed, State::Fine) == Row::None && rowOf(Level::Discreet, Show::Needed, State::Asks) == Row::Whole, "when it is needed");
    check(levelNamed("discreet") == Level::Discreet && levelNamed("full") == Level::Full && levelNamed("normal") == Level::Normal && levelNamed("?") == Level::Normal, "levels by name");
    check(showNamed("never") == Show::Never && showNamed("needed") == Show::Needed && showNamed("always") == Show::Always && showNamed("") == Show::Usual, "parts by name");
}

static void leading()
{
    const Rules rules;
    Leads leads;
    const Squad alpha = {1, 1}, bravo = {1, 2};
    check(leads.name(rules, 100.0, alpha, 10, 10, 11, true, false) == Answer::Yes, "the leader names a member");
    check(leads.untilSpawn(rules, 100.0, alpha, 11) == 20 && leads.untilChange(rules, 100.0, alpha, 11) == 60, "20 s until one comes in at him, 60 s until the next change");
    check(leads.untilSpawn(rules, 110.5, alpha, 11) == 10 && leads.untilSpawn(rules, 120.0, alpha, 11) == 0, "whole seconds, rounded up");
    check(leads.name(rules, 130.0, alpha, 11, 11, 12, true, false) == Answer::TooSoon, "not twice in a minute");
    check(leads.name(rules, 130.0, bravo, 20, 20, 21, true, false) == Answer::Yes, "another squad has its own minute");
    check(leads.name(rules, 160.0, alpha, 11, 11, 12, true, false) == Answer::Yes, "after a minute again");
    check(leads.name(rules, 170.0, alpha, 13, 13, 12, true, false) == Answer::Yes, "at once when the one who was named has gone");
    check(leads.untilSpawn(rules, 171.0, alpha, 14) == 0, "nor does anything hold for another leader");

    check(leads.name(rules, 500.0, alpha, 12, 11, 13, true, false) == Answer::NotLeader, "a member names nobody");
    check(leads.name(rules, 500.0, alpha, 12, 12, 30, false, false) == Answer::NotMember, "nor the leader somebody of another squad");
    check(leads.name(rules, 500.0, alpha, 12, 12, 14, true, true) == Answer::NotMember, "nor a bot");
    Called bot;
    bot.mate = bot.stands = true;
    check(callOf(bot, 1) == Call::Now && callOf(bot, 5) == Call::Now, "a leader calls a bot, who comes");
    check(callOf(bot, 6) == Call::Never, "not to a squad that is full");
    bot.stands = false;
    check(callOf(bot, 2) == Call::Later, "one who lies there comes once he stands");
    bot.led = true;
    check(callOf(bot, 2) == Call::Never, "one whose leader is another player stays with him");
    bot = Called();
    bot.stands = true;
    check(callOf(bot, 2) == Call::Never, "nobody calls a bot of the other side");
    bot.mate = bot.here = true;
    check(callOf(bot, 2) == Call::Never, "nor one who is there already");
    bot.here = false;
    bot.commands = true;
    check(callOf(bot, 2) == Call::Never, "nor the commander");
    check(leads.name(rules, 500.0, alpha, 12, 12, 12, true, false) == Answer::NotMember, "nor himself");

    check(leads.take(rules, 900.0, alpha, 12, 13, true, 179.0) == Answer::Busy, "a leader who does something keeps the lead");
    check(leads.take(rules, 900.0, alpha, 12, 13, false, 500.0) == Answer::NotMember, "only a member takes it");
    check(leads.take(rules, 900.0, alpha, 12, 13, true, 180.0) == Answer::Yes, "after three quiet minutes a member takes it");
    check(leads.untilSpawn(rules, 901.0, alpha, 13) == 19, "and is no spawn point at first either");
    check(leads.take(rules, 910.0, alpha, 13, 12, true, 500.0) == Answer::TooSoon, "the minute holds here too");
    Rules never;
    never.idle = 0;
    check(leads.take(never, 2000.0, alpha, 13, 12, true, 99999.0) == Answer::Busy, "0: nobody takes it from who is there");
    leads.keepOnly(std::set<Squad>{alpha});
    check(leads.untilChange(rules, 911.0, alpha, 13) > 0, "a squad that is there goes on");
    leads.leaves(12);
    check(leads.untilChange(rules, 911.0, alpha, 13) > 0, "also when somebody else leaves the server");
    leads.leaves(13);
    check(leads.untilChange(rules, 911.0, alpha, 13) == 0, "a leader who leaves it is forgotten, for the next one with the number");
    check(leads.name(rules, 2000.0, alpha, 13, 13, 12, true, false) == Answer::Yes, "the squad names again");
    leads.keepOnly(std::set<Squad>{bravo});
    check(leads.untilChange(rules, 2001.0, alpha, 12) == 0, "a squad that has ended is forgotten");
    leads.clear();
    check(leads.untilChange(rules, 131.0, bravo, 21) == 0, "and all of them with the round");
}

static void quiet()
{
    Quiet quiet;
    check(quiet.since(7, 50.0) == 0.0, "unknown: he has just come");
    quiet.sample(7, 1u, 50.0);
    quiet.sample(7, 1u, 100.0);
    check(quiet.since(7, 100.0) == 50.0, "the same hands on the keys");
    quiet.sample(7, 2u, 101.0);
    check(quiet.since(7, 103.0) == 2.0, "he moves");
    quiet.sample(8, 1u, 0.0);
    quiet.leaves(7);
    check(quiet.since(7, 200.0) == 0.0 && quiet.since(8, 200.0) == 200.0, "who leaves is forgotten, for the next one with the number");
}

static void falls()
{
    Falls falls;
    check(falls.left(7, false, 15, 10.0) == -1, "he stands");
    check(falls.left(7, true, 15, 10.2) == 15 && falls.left(7, true, 15, 14.3) == 11 && falls.left(7, true, 15, 40.0) == 0, "he has fallen before one's eyes");
    check(falls.left(8, true, 15, 10.0) == -1 && falls.left(8, true, 15, 10.2) == -1, "he lay there already");
    falls.left(9, false, 15, 10.0);
    check(falls.left(9, true, 15, 16.0) == -1, "nobody has looked at him for six seconds");
    falls.left(7, false, 15, 41.0);
    check(falls.left(7, true, 15, 41.2) == 15, "somebody had helped him up");
    check(falls.left(7, true, 0, 41.4) == -1, "a server that does not say for how long");
    falls.clear();
    check(falls.left(7, true, 15, 41.6) == -1, "another match");
}

static void removed()
{
    Removals list;
    const Squad alpha = {1, 1}, other = {2, 1};
    check(!list.has(alpha, "Kim"), "nobody at first");
    list.add(alpha, "Kim");
    check(list.has(alpha, "Kim") && !list.has(other, "Kim") && !list.has(alpha, "Lee"), "who was removed, from this squad");
    list.forgive(alpha, "Kim");
    check(!list.has(alpha, "Kim"), "an invitation lets him in again");
    list.add(alpha, "Kim");
    list.add(other, "Bob");
    list.emptied(alpha);
    check(!list.has(alpha, "Kim") && list.has(other, "Bob"), "a squad that nobody is left in forgets");
    list.add(alpha, "Kim");
    list.keepOnly(std::set<Squad>{alpha});
    check(list.has(alpha, "Kim") && !list.has(other, "Bob"), "the same for all that are gone");
    list.add(other, "Bob");
    list.clear();
    check(!list.has(other, "Bob"), "and all with the round");
}

static void link()
{
    Lead state;
    state.change = 42;
    state.spawn = 12;
    state.idle = true;
    state.lies = 15;
    Lead back;
    check(read(write(state), back) && back.speaks && back.change == 42 && back.spawn == 12 && back.idle && back.lies == 15, "the state goes and comes");
    check(read("v 7\nspawn 3\nmoon 1 2 3\nchange x\n\n", back) && back.spawn == 3 && back.change == 0 && !back.idle, "a newer server: what is unknown is skipped");
    back.spawn = 9;
    check(!read("", back) && !read("hello", back) && !read(std::string("\0\0\0", 3), back) && back.spawn == 9, "what is no state changes nothing");
    check(read("v 1\nspawn 99999999999999\nchange -5\n", back) && back.spawn == 0 && back.change == 0, "numbers that make no sense");

    Wish wish;
    check(read(write(wishToName(17)), wish) && wish.what == Wish::Name && wish.player == 17, "a name");
    check(read(write(wishToTake()), wish) && wish.what == Wish::Take, "to take the lead");
    check(!read("v 1\n", wish) && !read("v 1\nlead\n", wish) && !read("v 1\nlead 300\n", wish) && !read("v 1\nlead -1\n", wish) && !read("v 1\nlead 5x\n", wish)
          && !read("lead 5\n", wish) && !read(std::string(5000, 'a'), wish), "nothing else is a wish");
}

// What a mate points at.
void marks()
{
    Marks all;
    check(all.add(3, 0, 10.0f, 20.0f, 30.0f, 1.0), "he points at something");
    check(!all.add(3, 0, 11.0f, 20.0f, 30.0f, 1.3) && all.add(4, 1, 1.0f, 2.0f, 3.0f, 1.3), "not again at once, but another one can");
    check(all.add(3, 7, 12.0f, 20.0f, 30.0f, 2.0) && all.all().size() == 3 && all.all().back().mark.kind == 0, "a second one, and a kind that nobody knows is the usual one");
    check(all.add(3, 0, 13.0f, 20.0f, 30.0f, 3.0) && all.all().size() == 3, "of a third one the first goes");
    int own = 0;
    for (const Marks::One& one : all.all())
        own += one.mark.player == 3 ? 1 : 0;
    check(own == 2, "two for each");
    check(!all.add(5, 0, 1.0e9f, 0.0f, 0.0f, 4.0) && !all.add(5, 0, std::nanf(""), 0.0f, 0.0f, 5.0), "no such place");
    all.step(12.5, 10.0);
    check(all.all().size() == 1, "their time is over");
    all.leaves(3);
    check(all.all().empty(), "gone with him");

    Lead lead;
    lead.marks = 12;
    Mark mark;
    mark.id = 5;
    mark.player = 3;
    mark.kind = 1;
    mark.x = -512.25f;
    mark.age = 1.5f;
    lead.seen.push_back(mark);
    Lead got;
    check(read(write(lead), got) && got.marks == 12 && got.seen.size() == 1 && got.seen[0].id == 5 && got.seen[0].player == 3 && got.seen[0].kind == 1 && std::fabs(got.seen[0].x + 512.25f) < 0.06f, "his mates are told");
    check(read(write(Lead()), got) && got.marks == 0 && got.seen.empty(), "a server without them says nothing of them");
    Wish wish;
    check(read(write(wishToPoint(1, 100.0f, -5.5f, -2000.0f)), wish) && wish.what == Wish::Point && wish.kind == 1 && wish.z == -2000.0f && write(wishToPoint(1, -19999.9f, -19999.9f, -19999.9f)).size() <= kWishBytes, "what he asks for");
    check(!read("v 1\npoint 1 2\n", wish), "half a place is none");
}

int main()
{
    marks();
    states();
    shown();
    leading();
    quiet();
    falls();
    removed();
    link();
    if (s_failed)
        std::printf("%d FAILED\n", s_failed);
    else
        std::printf("squad rules: all checks passed\n");
    return s_failed ? 1 : 0;
}
