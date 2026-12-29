// [CHOSEN, not recovered] docs/stun.md, docs/suppression.md: what a mod writes about a bomb that stuns, a hit and rounds that pass close, and what comes of it (Game/Feel/FeelRules).
#include "../BF2/Game/Feel/FeelRules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

using namespace dice::hfe::feel;

static int s_checks = 0, s_failed = 0;
static void check(bool right, const char* what)
{
    ++s_checks;
    if (!right)
    {
        ++s_failed;
        std::printf("feel rules: %s\n", what);
    }
}
static bool near(float a, float b, float within = 0.001f) { return std::fabs(a - b) < within; }

template<class Values> static bool say(Values& values, const char* text, std::string* why = 0)
{
    std::istringstream       in(text);
    std::string              line, complaint;
    std::vector<std::string> words;
    in >> line;
    for (std::string one; in >> one;)
        words.push_back(one);
    const bool good = values.says(line, words, complaint);
    if (why)
        *why = complaint;
    return good && complaint.empty();
}

// What it writes about itself is read again as the same.
template<class Values> static bool again(const Values& values, const char* object)
{
    std::istringstream in(values.script());
    Values             other;
    const std::string  before = std::string("ObjectTemplate.") + object + ".";
    for (std::string line; std::getline(in, line);)
        if (line.compare(0, before.size(), before) != 0 || !say(other, line.substr(before.size()).c_str()))
            return false;
    return other.script() == values.script();
}

static void lines()
{
    Stun stun;
    check(say(stun, "radius 8 30") && say(stun, "time 4.5") && say(stun, "trail 0.4") && say(stun, "blur 60") && say(stun, "sway 2") && say(stun, "sprint 1") && say(stun, "muffle 80")
              && say(stun, "soundSpeed 55") && stun.whole == 8.0f && stun.gone == 30.0f && stun.time == 4.5f && stun.sprint && stun.soundSpeed == 55.0f, "the lines of a bomb that stuns are read");
    check(say(stun, "sound S_Ring") && say(stun, "sound S_Heart") && say(stun, "sound S_Ring") && stun.sounds.names.size() == 2, "sounds lie over each other, and the same one twice is one");
    check(say(stun, "sound S_Third") && !say(stun, "sound S_Fourth") && stun.sounds.names.size() == 3, "no more than three of them");
    check(again(stun, "explosionStun"), "a bomb writes what it has read");
    check(say(stun, "sound none") && stun.sounds.silent && stun.sounds.names.empty() && again(stun, "explosionStun"), "none is silence");
    check(say(stun, "sound S_Ring") && !stun.sounds.silent && stun.sounds.names.size() == 1, "a name after that is heard again");
    const Stun before = stun;
    check(!say(stun, "radius 30 8") && !say(stun, "time -1") && !say(stun, "blur 200") && !say(stun, "soundSpeed 0") && !say(stun, "sound") && !say(stun, "time x") && !say(stun, "speed 3")
              && stun.script() == before.script(), "what is wrong changes nothing");

    Down down;
    check(say(down, "sound S_Man_Down") && say(down, "muffle 25") && say(down, "active 0") && !down.active && again(down, "downState") && !say(down, "muffle 101"), "the lines of a soldier who lies there");

    Flinch flinch;
    check(say(flinch, "view 5") && say(flinch, "weapon 11") && say(flinch, "time 0.05 0.4") && say(flinch, "fullDamage 25") && flinch.comes == 0.05f && flinch.goes == 0.4f && again(flinch, "hitReaction"),
          "the lines of a hit");
    check(!say(flinch, "time 0 0.3") && !say(flinch, "time 0.1") && !say(flinch, "fullDamage 0") && !say(flinch, "view 90"), "a hit without a time or without a measure is refused");

    Presses presses;
    check(say(presses, "nearMiss 12") && say(presses, "explosion 60") && say(presses, "explosionHold 3") && say(presses, "nearMissRadius 4") && say(presses, "impact 8") && say(presses, "maxLevel 60")
              && again(presses, "suppression") && !say(presses, "nearMiss -1") && !say(presses, "nearMissRadius 100") && !say(presses, "maxLevel 0"), "the lines of a round");

    Meter meter;
    check(say(meter, "size 150") && say(meter, "lockTime 0.5") && say(meter, "reductionPerSecond 25") && say(meter, "sound S_Fear") && again(meter, "suppressionMeter") && !say(meter, "size 0"),
          "the lines of a meter");
}

static void stunning()
{
    Stun stun;
    stun.whole = 8.0f;
    stun.gone = 30.0f;
    stun.time = 4.5f;
    check(stunShare(0.0f, stun, false) == 1.0f && stunShare(8.0f, stun, false) == 1.0f && stunShare(30.0f, stun, false) == 0.0f && stunShare(100.0f, stun, false) == 0.0f, "whole in the middle, nothing outside");
    check(near(stunShare(19.0f, stun, false), 0.25f), "half of the way there is a quarter of it: he is still shaken, hardly stunned any more");
    check(near(stunShare(0.0f, stun, true), 0.5f), "a wall takes half of it");

    Stunned one;
    check(!one.is() && one.runs() && !one.add(stun, 0.0f) && !one.add(stun, 0.02f) && !one.is(), "a tenth of a second is nothing");
    check(one.add(stun, 1.0f) && one.is() && !one.runs() && near(one.left(), 4.5f), "a bomb beside him");
    const Senses first = one.senses();
    check(first.deaf > 0.9f && first.flash > 0.5f && first.dull > 0.9f, "white and silent at first");
    float   longest = 0.0f, last = 0.0f;
    bool    smooth = true, ears = true;
    Senses  before = first;
    for (int i = 1; i <= 144 * 5; ++i)
    {
        one.step(1.0f / 144.0f);
        const Senses now = one.senses();
        const float  t = i / 144.0f;
        if (now.dazed > 0.0f)
            longest = t;
        if (now.dull > 0.0f)
            last = t;
        smooth = smooth && std::fabs(now.dazed - before.dazed) < 0.08f && std::fabs(now.rings - before.rings) < 0.08f && std::fabs(now.dull - before.dull) < 0.08f;
        ears = ears && !(t > 1.0f && now.dull > now.dazed + 0.001f);
        before = now;
    }
    check(near(longest, 4.5f, 0.03f) && !one.is() && one.runs(), "it lasts as long as it says");
    check(last > 3.0f && last < 4.0f, "he hears again before he sees again");
    check(smooth && ears, "nothing jumps after the first moment");

    Stunned slow, fast;
    slow.add(stun, 0.6f);
    fast.add(stun, 0.6f);
    bool alike = true;
    for (int i = 0; i < 30 * 3; ++i)
    {
        slow.step(1.0f / 30.0f);
        for (int k = 0; k < 5; ++k)
            fast.step(1.0f / 150.0f);
        alike = alike && near(slow.senses().dazed, fast.senses().dazed, 0.01f) && near(slow.left(), fast.left(), 0.01f);
    }
    check(alike, "at 30 pictures a second as at 150");
    check(near(keeps(0.4f, 1.0f / 30.0f), std::pow(keeps(0.4f, 1.0f / 150.0f), 5.0f), 0.001f) && keeps(0.0f, 0.01f) == 0.0f && keeps(0.4f, 5.0f) < 0.001f && keeps(0.4f, 0.4f) < 0.06f, "so does what a picture leaves behind");

    Stunned rain;
    float   whole = 0.0f;
    int     flashes = 0;
    float   was = 0.0f;
    for (int i = 0; i < 100 * 20; ++i)
    {
        if (i % 10 == 0 && i < 100 * 12)
            rain.add(stun, 1.0f);
        rain.step(0.01f);
        const float now = rain.senses().flash;
        flashes += now > was + 0.3f && i < 100 ? 1 : 0;
        was = now;
        whole = rain.is() ? (std::max)(whole, i * 0.01f) : whole;
        if (i == 850)
            check(rain.left() < 2.6f, "after eight seconds in a row the next one counts half");
    }
    check(flashes <= 3, "no more than three flashes in a second");
    check(!rain.is(), "and it ends");

    Stunned weak;
    weak.add(stun, 1.0f);
    for (int i = 0; i < 100; ++i)
        weak.step(0.01f);
    const float left = weak.left();
    weak.add(stun, 0.1f);
    check(near(weak.left(), left, 0.01f), "a far one takes nothing from a close one");
    Stun runner = stun;
    runner.sprint = true;
    Stunned free;
    free.add(runner, 1.0f);
    check(free.is() && free.runs(), "a mod may let him run");
    free.add(stun, 1.0f);
    check(!free.runs(), "but not after one that does not");
    free.clear();
    check(!free.is() && free.senses().dazed == 0.0f && free.senses().flash == 0.0f, "death ends all of it");
}

static void hit()
{
    Flinch      flinch;
    const float right[2] = { 1.0f, 0.0f }, ahead[2] = { 0.0f, 1.0f };
    Flinches    one;
    one.add(flinch, 30.0f, right);
    float most = 0.0f, weapon = 0.0f, turned = 0.0f, when = 0.0f, side = 0.0f;
    for (int i = 1; i <= 100; ++i)
    {
        one.step(0.01f);
        if (std::fabs(one.now().view.roll) > most)
        {
            most = std::fabs(one.now().view.roll);
            when = i * 0.01f;
        }
        turned = (std::max)(turned, one.now().view.roll);
        weapon = (std::max)(weapon, std::sqrt(one.now().across * one.now().across + one.now().up * one.now().up));
        side = (std::max)(side, (std::max)(std::fabs(one.now().view.side), std::fabs(one.now().view.rise)));
    }
    check(most > 4.0f && most <= 5.001f && near(when, 0.08f, 0.021f) && turned > 4.0f, "a shot from the right throws the head over, in 0.08 seconds");
    check(weapon > 8.0f && weapon <= 11.01f && side < 2.0f, "the weapon jumps further than the view, which aims nearly as before");
    check(one.still() && one.now().view.roll == 0.0f, "and all of it comes back");

    Flinches left, front, small;
    const float other[2] = { -1.0f, 0.0f };
    left.add(flinch, 30.0f, other);
    left.step(0.08f);
    check(left.now().view.roll < -4.0f, "from the left to the other side");
    front.add(flinch, 30.0f, ahead);
    front.step(0.08f);
    check(std::fabs(front.now().view.roll) > 1.0f && front.now().view.rise > 0.3f, "from the front it throws the head back");
    small.add(flinch, 6.0f, right);
    small.step(0.08f);
    check(small.now().view.roll > 0.5f && small.now().view.roll < 2.6f, "a scratch is less");

    Flinches burst;
    float    all = 0.0f;
    for (int i = 0; i < 200; ++i)
    {
        if (i % 6 == 0 && i < 100)
            burst.add(flinch, 30.0f, right);
        burst.step(0.01f);
        all = (std::max)(all, std::fabs(burst.now().view.roll));
    }
    check(all > 5.0f && all <= 8.01f, "a burst adds up to 1.6 times one hit and no further");
}

static void pressed()
{
    check(nearMissPart(0.0f, 4.0f) == 1.0f && nearMissPart(2.0f, 4.0f) == 1.0f && near(nearMissPart(3.0f, 4.0f), 0.5f) && nearMissPart(4.0f, 4.0f) == 0.0f, "all of it up to half of the radius");
    const float start[3] = { 0, 1, 0 }, end[3] = { 0, 1, 20 }, body[3] = { 1.5f, 1, 10 }, later[3] = { 1.5f, 1, 30 }, behind[3] = { 1.5f, 1, -5 };
    float       distance = 0.0f;
    check(passes(start, end, body, distance) && near(distance, 1.5f), "a round passes at 1.5 metres");
    check(!passes(start, end, later, distance) && !passes(start, end, behind, distance) && !passes(start, start, body, distance), "each pass counts in one step alone");

    Level level;
    level.add(30.0f, 100.0f, 1.0, 10.0);
    check(near((float)level.at(10.5), 30.0f) && near((float)level.at(12.0), 10.0f) && level.at(20.0) == 0.0, "held for a second, then 20 a second less");
    level.add(500.0f, 100.0f, 1.0, 10.0);
    check(near((float)level.at(10.0), 100.0f), "never more than all of it");
    Level some;
    for (int i = 0; i < 100; ++i)
        some.add(2.0f, 60.0f, 1.0, 1.0 + i * 0.01);
    check(near((float)some.at(2.0), 60.0f), "a small round frightens, and does not pin him down");
    some.add(50.0f, 100.0f, 1.0, 2.0);
    some.add(2.0f, 60.0f, 1.0, 2.0);
    check(near((float)some.at(2.0), 100.0f), "nor does it take from what a big one has done");
    Level shorter;
    shorter.add(60.0f, 100.0f, 3.0, 0.0);
    shorter.add(1.0f, 100.0f, 1.0, 0.1);
    check(near((float)shorter.at(2.9), 61.0f), "a bullet does not cut short what a shell holds");

    Claims claims;
    float  given = 0.0f;
    for (int i = 0; i < 12; ++i)
        given += claims.claim(1, 2, 100, 3.0f, 3.0f, 5.0);
    check(near(given, 12.0f), "twelve pellets of one shot count as four");
    check(near(claims.claim(1, 2, 101, 3.0f, 3.0f, 5.05), 3.0f) && near(claims.claim(3, 2, 101, 3.0f, 3.0f, 5.05), 3.0f) && near(claims.claim(1, 4, 100, 3.0f, 3.0f, 5.05), 3.0f), "the next shot, another shooter and another victim are their own");

    Presses rifle, heavy, none;
    rifle.nearMiss = 2.0f;
    heavy.nearMiss = 12.0f;
    check(near(botWeight(rifle), 1.0f) && near(botWeight(heavy), 3.0f) && botWeight(none) == 0.0f, "a bot fears a rifle as before, a heavy gun three times as much, and what presses nobody not at all");
}

static void faint()
{
    check(isFile("Common/Soldier/states/Man_Down1.wav") && isFile("a.ogg") && !isFile("S_Man_Down") && !isFile(".wav") && !isFile(""), "a file and a template are told apart");
    Down down;
    check(say(down, "sound Common/Soldier/states/Man_Down1.wav") && down.sounds.names.size() == 1 && again(down, "downState"), "a file is a sound as well");
    check(say(down, "far 60") && down.away[0] == 60.0f && down.away[1] == 60.0f, "how weak the others are is read");
    check(say(down, "far 15 95") && down.away[0] == 15.0f && down.away[1] == 95.0f && again(down, "downState"), "when he falls and at the end");
    check(!say(down, "far 101") && !say(down, "far") && !say(down, "far 1 2 3"), "and nothing else");
    down.muffle = 100.0f;
    down.away[0] = 20.0f;
    down.away[1] = 80.0f;
    Faint faint;
    float most = 0.0f, last = 0.0f;
    for (int i = 0; i < 101; ++i)
    {
        faint.step(&down, 0.0f, true, 0.01f);
        most = (std::max)(most, faint.shut() - last);
        last = faint.shut();
    }
    check(near(faint.shut(), 1.0f) && near(faint.away(), 0.2f) && most < 0.011f, "it comes over him within a second and never at once");
    faint.step(&down, 1.0f, true, 0.01f);
    check(near(faint.away(), 0.8f), "and is what the mod says at the end of his time");
    Faint helped = faint, dead = faint;
    for (int i = 0; i < 41; ++i)
    {
        helped.step(0, 1.0f, true, 0.01f);
        dead.step(0, 1.0f, false, 0.01f);
    }
    check(!helped.is() && near(dead.shut(), 1.0f), "helped up he hears at once");
    dead.step(0, 1.0f, false, 2.4f);
    check(near(dead.shut(), 1.0f) && near(dead.away(), 0.8f), "the fight does not come back for who dies, until the page of the spawn is there");
    dead.step(0, 1.0f, false, 3.0f);
    check(!dead.is() && dead.away() == 0.0f, "and at last all is as ever");
}

int main()
{
    lines();
    stunning();
    hit();
    faint();
    pressed();
    std::printf("feel rules: %d checks, %d failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
