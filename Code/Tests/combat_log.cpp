// [CHOSEN, not recovered] docs/combat.md: who did how much to whom, the numbers over the one who was hit, the lost part of the own life, and what is
// sent. Without the engine and without files of the game.
#include "../BF2/Game/Combat/CombatLink.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace dice::hfe::combat;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

Hit shot(int by, int to, float damage, double at, int flags = 0, const char* weapon = "usrif_scar", float metres = 84.0f)
{
    Hit hit;
    hit.by = by;
    hit.to = to;
    hit.thing = 1000 + to;
    hit.damage = damage;
    hit.at = at;
    hit.flags = flags;
    hit.weapon = weapon;
    hit.metres = metres;
    return hit;
}

void fights()
{
    Log log;
    log.hit(shot(7, 3, 34.0f, 10.0));
    log.hit(shot(7, 3, 34.0f, 10.2));
    log.hit(shot(3, 7, 28.0f, 10.3, 0, "usrif_m16a2"));
    log.hit(shot(7, 3, 34.0f, 10.4, Head | Kills));
    const Fight got = log.between(7, 3), gave = log.between(3, 7);
    check(got.hits == 3 && got.heads == 1 && std::fabs(got.damage - 102.0f) < 0.01f && got.shots == std::vector<int>({ 34, 34, 34 }), "three shots, one into the head");
    check(std::fabs(got.last - got.first - 0.4) < 1e-6 && got.metres == 84.0f && got.weapon == "usrif_scar", "in less than half a second, from there, with that");
    check(gave.hits == 1 && gave.shots == std::vector<int>({ 28 }), "and what the other one had done");
    log.lives(3);
    check(!log.between(7, 3).hits && log.between(3, 7).hits == 1, "a new life forgets what was done to it, not what it did to one who still lives");
    log.leaves(3);
    check(!log.between(3, 7).hits, "who leaves is forgotten");
    log.hit(shot(7, 7, 50.0f, 1.0));
    log.hit(shot(7, -1, 50.0f, 1.0));
    log.hit(shot(7, 4, 0.0f, 1.0));
    check(!log.between(7, 7).hits && !log.between(7, -1).hits && !log.between(7, 4).hits, "his own grenade, an empty car and a scratch are no fight");
    for (int i = 0; i < 40; ++i)
        log.hit(shot(1, 2, 3.0f, i * 0.05));
    check(log.between(1, 2).hits == 40 && log.between(1, 2).shots.size() == kShots, "of a long burst the last shots are told one by one");
}

void numbers()
{
    Numbers each;
    each.add(shot(1, 2, 34.4f, 0.0), Show::Each, true);
    each.add(shot(1, 2, 34.4f, 0.1), Show::Each, true);
    each.add(shot(1, 5, 20.0f, 0.1), Show::Each, true);
    each.add(shot(1, 2, 68.0f, 0.2, Head), Show::Each, true);
    check(each.all().size() == 4 && each.all()[0].amount == 34 && each.all()[3].amount == 68 && (each.all()[3].flags & Head), "a number for each hit");
    check(each.all()[0].above == 2 && each.all()[1].above == 1 && each.all()[3].above == 0 && each.all()[2].above == 0, "the older ones of the same man make room above the new one");
    each.step(1.45);
    check(each.all().size() == 3 && each.all()[0].above == 1, "the oldest goes first");
    check(Numbers::seen(each.all()[2], 0.3) == 1.0f && Numbers::seen(each.all()[2], 1.5) < 0.5f && Numbers::seen(each.all()[2], 9.0) == 0.0f, "it fades at its end");
    each.step(5.0);
    check(each.all().empty(), "and all of them go");

    Numbers total;
    total.add(shot(1, 2, 12.4f, 0.0), Show::Total, true);
    total.add(shot(1, 2, 12.4f, 0.5), Show::Total, true);
    total.add(shot(1, 2, 12.4f, 1.0, Head), Show::Total, false);
    check(total.all().size() == 1 && total.all()[0].amount == 37 && total.all()[0].last == 1.0 && !total.all()[0].placed, "one sum, without the errors of three roundings");
    total.add(shot(1, 5, 9.0f, 1.0), Show::Total, true);
    check(total.all().size() == 2, "another man has his own");
    total.add(shot(1, 2, 10.0f, 9.0), Show::Total, true);
    check(total.all().size() == 3 && total.all()[2].amount == 10, "much later it begins anew");

    Numbers one;                                // what a player sees who has chosen nothing
    for (int i = 0; i < 12; ++i)
    {
        Hit hit = shot(1, 2, 8.0f, 0.1 * i);
        hit.thing = i < 6 ? 40 : 41;            // he has got into his car meanwhile
        one.add(hit, showNamed(""), true);
        one.step(0.1 * i);
    }
    check(one.all().size() == 1 && one.all()[0].amount == 96 && one.all()[0].above == 0, "one man has one number, and it grows with each hit");
    one.step(3.5);
    check(one.all().size() == 1 && Numbers::seen(one.all()[0], 3.4) == 1.0f, "it is there as long as the next hit may add to it");
    one.add(shot(1, 2, 4.0f, 3.6, Kills), Show::Total, true);
    check(one.all().size() == 1 && one.all()[0].amount == 100 && (one.all()[0].flags & Kills), "also after a pause");
    one.step(5.4);
    check(one.all().empty(), "once he is down it does not stay long");

    Numbers never;
    never.add(shot(1, 2, 34.0f, 0.0), Show::Never, true);
    check(never.all().empty() && showNamed("never") == Show::Never && showNamed("total") == Show::Total && showNamed("each") == Show::Each && showNamed("") == Show::Total, "or none; one that adds up if he has not said");
    Numbers small;
    small.add(shot(1, 2, 0.2f, 0.0), Show::Each, true);
    check(small.all()[0].amount == 1, "a hit is never nothing");
    for (int i = 0; i < 100; ++i)
        small.add(shot(1, i, 5.0f, 0.01 * i), Show::Each, true);
    check(small.all().size() <= 24, "never more than one can read");
}

void sounds()
{
    const auto with = [](std::vector<std::string> names) { return [names](const char* name) { return std::find(names.begin(), names.end(), name) != names.end(); }; };
    const auto all = with({ "HitIndication", "VehicleIndication", "HeadshotIndication", "KillIndication" }), plain = with({ "HitIndication" }), none = with({});
    check(soundFor(0, all) == "HitIndication" && soundFor(Machine, all) == "VehicleIndication" && soundFor(Head, all) == "HeadshotIndication" && soundFor(Head | Kills, all) == "KillIndication" && soundFor(Machine | Kills, all) == "KillIndication",
          "each has a sound of its own");
    check(soundFor(Head, plain) == "HitIndication" && soundFor(Machine, plain) == "HitIndication" && soundFor(Kills, plain) == "HitIndication", "a mod that has one has it for all of them");
    check(soundFor(Head | Kills, with({ "HitIndication", "HeadshotIndication" })) == "HeadshotIndication" && soundFor(Kills, with({ "HitIndication", "HeadshotIndication" })) == "HitIndication", "the nearest one stands for what is missing");
    check(soundFor(0, none).empty() && soundFor(0, with({ "HeadshotIndication" })).empty() && soundFor(Head, with({ "HeadshotIndication" })) == "HeadshotIndication", "a mod without them is silent");
    check(soundOf("sound.playSound HitIndication") == "HitIndication" && soundOf("  Sound.PlaySound   hitIndicator1\n") == "hitIndicator1", "a button of the HUD tells what it plays");
    check(soundOf("sound.playSound").empty() && soundOf("game.sayAll HitIndication").empty() && soundOf("").empty(), "and nothing else does");
    check(worth(Kills) > worth(Head) && worth(Head) > worth(Machine) && worth(Machine) > worth(0), "of several at once the one that says most");
}

void ownLife()
{
    Loss loss;
    loss.begin(1.0f);
    double now = 0.0;
    loss.step(1.0f, now);
    check(loss.late() == 1.0f && loss.lost(now) == 0.0f, "nothing has happened");
    loss.step(0.8f, now = 1.0);
    check(loss.late() == 1.0f && std::fabs(loss.lost(now) - 0.2f) < 1e-5f, "a fifth is lost, and is seen on the bar");
    loss.step(0.7f, now = 1.1);
    check(std::fabs(loss.lost(now) - 0.3f) < 1e-5f, "the next hit comes with it");
    for (int i = 0; i < 60; ++i)
        loss.step(0.7f, now += 1.0 / 60.0);
    check(std::fabs(loss.late() - 0.7f) < 1e-5f, "after a moment the lost part has run out");
    for (int i = 0; i < 60; ++i)
        loss.step(0.7f, now += 1.0 / 60.0);
    check(loss.lost(now) == 0.0f, "and the number has gone");
    loss.step(1.0f, now += 0.1);
    check(loss.late() == 1.0f && loss.lost(now) == 0.0f, "a medic leaves no trace");
}

void wire()
{
    Rules rules, told;
    rules.numbers = false;
    rules.view = -1;
    rules.panel = true;
    std::vector<Hit> hits;
    Hit hit = shot(1, 2, 34.4f, 5.0, Head);
    hit.x = -512.25f;
    hit.y = 31.0f;
    hit.z = 1024.5f;
    {
        // Who is hit is told how, and a program that does not know the line skips it.
        Hurt hurt;
        hurt.flags = Head;
        hurt.share = 0.375f;
        Rules says, got;
        says.hurts = true;
        std::vector<Hit>  none;
        std::vector<Hurt> hurts;
        const std::string line = write(says, none, { hurt });
        check(read(line, got, none, &hurts) && got.hurts && hurts.size() == 1 && hurts[0].flags == Head && std::fabs(hurts[0].share - 0.375f) < 0.001f, "how he was hit");
        check(read(line, got, none) && none.empty(), "a program that does not ask for it");
        check(read(write(Rules(), none), got, none) && !got.hurts, "a server that does not say it");
        std::string many = "v 1\nrules 1 0 0 1\n";
        for (int i = 0; i < 100; ++i)
            many += "hurt 1 7\nhurt x\nhurt 1 -1\n";
        hurts.clear();
        check(read(many, got, none, &hurts) && hurts.size() <= 32 && hurts[0].share == 1.0f, "nonsense stays small");
    }
    {
        // Where the missile is that follows him.
        Missile sent, got;
        sent.there = true;
        sent.x = -1250.5f;
        sent.vz = 340.0f;
        Rules            none;
        std::vector<Hit> nobody;
        bool             tells = false;
        check(read(write(sent), none, nobody, 0, &got, &tells) && tells && got.there && got.x == -1250.5f && got.vz == 340.0f && !none.numbers, "where the missile is, and no word about the rules");
        check(read(write(Missile()), none, nobody, 0, &got, &tells) && tells && !got.there, "and that it is gone");
        tells = false;
        check(read("v 1\nmissile 1 5 x\n", none, nobody, 0, &got, &tells) && tells && !got.there, "nonsense is no missile");
    }
    const std::string text = write(rules, { hit, shot(1, -1, 250.0f, 5.0, Machine | Blast) });
    check(read(text, told, hits) && !told.numbers && told.view == -1 && told.panel && hits.size() == 2, "the rules and two hits");
    check(hits[0].to == 2 && std::fabs(hits[0].damage - 34.4f) < 0.06f && hits[0].flags == Head && std::fabs(hits[0].x + 512.25f) < 0.06f && std::fabs(hits[0].z - 1024.5f) < 0.06f && hits[1].to == -1, "as they were sent");
    hits.clear();
    check(!read("hello", told, hits) && !read("", told, hits) && hits.empty(), "what is no such text changes nothing");
    check(read("v 2\nnew thing 5\nhit 3\nhit a b c\nhit 3 9 -5 0 1 1 1\nrules 1 900\n", told, hits) && hits.empty() && told.numbers && told.view == 60 && !told.panel, "nor do lines that nobody knows or that are broken");
    std::string flood = "v 1\n";
    for (int i = 0; i < 5000; ++i)
        flood += "hit 3 9 5 0 1 1 1\n";
    check(read(flood, told, hits) && hits.size() <= 64, "nor does a flood");

    Death death, back;
    death.by = 9;
    death.life = 72;
    Log log;
    for (int i = 0; i < 3; ++i)
        log.hit(shot(9, 3, 34.0f, 1.0 + 0.2 * i, i == 2 ? Head : 0));
    log.hit(shot(3, 9, 28.0f, 1.1, 0, "usrif_m16a2"));
    death.got = log.between(9, 3);
    death.gave = log.between(3, 9);
    check(read(write(death), back) && back.by == 9 && back.life == 72 && back.got.hits == 3 && back.got.heads == 1 && back.got.damage == 102.0f && back.got.shots.size() == 3, "who it was, and with what");
    check(std::fabs(back.got.last - 0.4) < 0.01 && back.got.metres == 84.0f && back.got.weapon == "usrif_scar" && back.gave.damage == 28.0f && back.gave.weapon == "usrif_m16a2", "in how long, from where, and what was given back");
    check(!read("v 1\nby 900 5\n", back) && !read("v 1\ngot 5 1 0 0 0 x\n", back) && back.by == 9, "nobody is no killer");
}

// He is dead or lies there: what he is told, the look at the one who did it, and how long the page of the spawn waits for that.
void killer()
{
    Killer one;
    const int may = 5;
    check(!one.told() && !one.press(0.0) && !one.holds(0.0) && !one.shows(0.0), "nobody has killed him");
    one.dies(10.0);
    one.step(10.0, may, Look::Key, false);
    check(one.told() && one.shows(10.0) && one.holds(10.0) && !one.watches() && one.may(), "he reads who it was, and may look");
    one.step(12.0, may, Look::Key, false);
    check(!one.watches() && one.holds(12.0), "he is not taken there");
    one.step(14.0, may, Look::Key, false);
    check(!one.holds(14.0) && one.shows(14.0), "without his key the page opens soon");

    one.dies(20.0);
    one.step(20.5, may, Look::Key, false);
    check(one.press(21.0) && one.watches() && std::fabs(one.left(22.0) - 4.0) < 1e-6, "his key takes him there, and says for how long");
    one.step(24.5, may, Look::Key, false);
    check(one.holds(24.5) && one.watches(), "the page waits as long");
    check(one.press(24.6) && !one.watches() && one.press(24.8) && one.watches() && std::fabs(one.left(25.0) - 1.0) < 1e-6, "back to himself, and there again; the time goes on");
    one.step(26.1, may, Look::Key, false);
    check(!one.watches() && !one.holds(26.1) && !one.press(26.2) && !one.may(), "then it is over");

    one.dies(30.0);
    one.step(30.5, may, Look::Auto, false);
    const bool body = one.watches();
    one.step(31.5, may, Look::Auto, false);
    check(!body && one.watches(), "or it goes there by itself, after his own fall");
    one.skip();
    one.step(31.6, may, Look::Auto, false);
    check(!one.watches() && !one.holds(31.6), "he does not want to: the page comes at once");

    one.dies(40.0);
    one.step(41.5, 0, Look::Auto, false);
    check(!one.press(41.5) && !one.watches() && one.told() && one.shows(41.5) && !one.may(), "a server without it still tells who it was");
    one.dies(50.0);
    one.step(51.5, may, Look::Never, false);
    check(!one.watches() && !one.holds(51.5) && !one.shows(51.5), "nothing of it for who does not want it");
    one.dies(60.0);
    one.step(60.1, -1, Look::Key, false);
    check(one.press(61.0) && one.left(1000.0) < 0.0, "until he is back");
    one.step(1000.0, -1, Look::Key, false);
    check(one.watches() && one.holds(1000.0), "as long as he likes");
    one.lives();
    check(!one.watches() && !one.told() && !one.holds(1000.0), "a new life ends it");

    one.dies(70.0);
    one.step(70.1, may, Look::Key, true);
    one.step(80.0, may, Look::Key, true);
    check(one.shows(80.0) && one.may(), "while he lies there it stays to read");
    one.step(82.0, may, Look::Key, false);
    check(one.shows(82.1) && !one.holds(82.1), "then the page need not wait any more");
    one.step(88.0, may, Look::Key, false);
    check(!one.shows(88.0), "and with no page of ours it goes by itself");
    check(lookNamed("never") == Look::Never && lookNamed("auto") == Look::Auto && lookNamed("key") == Look::Key && lookNamed("") == Look::Key, "names");
}

} // anonymous namespace

int main()
{
    fights();
    killer();
    numbers();
    sounds();
    ownLife();
    wire();
    std::printf(s_failed ? "combat log: %d check(s) failed\n" : "combat log: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
