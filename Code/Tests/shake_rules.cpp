// [CHOSEN, not recovered] docs/camera-shake.md: what a mod writes of the shaking of the view, and what comes of it (Game/Feel/ShakeRules).
#include "../BF2/Game/Feel/ShakeRules.h"

#include <cmath>
#include <cstdio>
#include <limits>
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
        std::printf("shake rules: %s\n", what);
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

static float largest(const Angles& a) { return (std::max)(std::fabs(a.roll), (std::max)(std::fabs(a.side), std::fabs(a.rise))); }

static void lines()
{
    Blow        blow;
    std::string why;
    check(blow.active && blow.power == 0.0f && near(blow.time, 0.25f) && near(blow.axes[2], 0.6f), "a component without a line: there, and still");
    check(say(blow, "power 60") && say(blow, "radius 6 45") && say(blow, "time 0.3") && say(blow, "axes 0.6 0.5 1"), "the four lines of a blow");
    check(blow.power == 60.0f && blow.whole == 6.0f && blow.gone == 45.0f && near(blow.axes[0], 0.6f) && near(blow.axes[2], 1.0f), "and what they say");
    check(say(blow, "active 0") && !blow.active && say(blow, "active 1") && blow.active, "off and on again");
    check(!say(blow, "radius 45 6", &why) && !why.empty() && blow.gone == 45.0f, "a radius the wrong way round is refused, and the old one stays");
    check(!say(blow, "power -3") && !say(blow, "power much") && !say(blow, "power nan") && !say(blow, "power inf") && blow.power == 60.0f, "no power below nothing, no word, no number that is none");
    check(!say(blow, "time 0") && !say(blow, "time 60") && near(blow.time, 0.3f), "a time that is one");
    check(!say(blow, "radius 6") && !say(blow, "power") && !say(blow, "power 3 4"), "as many words as the line has");
    check(near(blow.burst(false), 60.0f) && near(blow.burst(true), 60.0f), "without a line a wreck shakes as much as its vehicle");
    check(say(blow, "wreck 0.4") && near(blow.burst(true), 24.0f) && near(blow.burst(false), 60.0f), "a share for the wreck, and none for the vehicle");
    check(say(blow, "wreck 0") && blow.burst(true) == 0.0f && !say(blow, "wreck -1") && !say(blow, "wreck 11") && !say(blow, "wreck") && blow.wreck == 0.0f && say(blow, "wreck 0.4"), "a still wreck, and what is no share");
    check(!say(blow, "strength 3", &why) && why.find("no such line") != std::string::npos, "an unknown line is told");

    Rumble rumble;
    check(say(rumble, "power 6") && say(rumble, "radius 4 35") && say(rumble, "speed 1 12") && say(rumble, "frequency 11") && !say(rumble, "speed 12 1"), "the lines of a vehicle");
    Response response;
    check(say(response, "threshold 40") && say(response, "hitThreshold 15") && say(response, "explosion 0.5") && say(response, "fire 0") && say(response, "vehicle 1")
          && !say(response, "explosion -1"), "the lines of who feels it");
    Blow copy;
    std::istringstream script(blow.script());
    int                count = 0;
    for (std::string line; std::getline(script, line);)
    {
        const std::size_t dot = line.find("cameraShake.");
        check(dot != std::string::npos && say(copy, line.substr(dot + 12).c_str()), "what it writes of itself is read again");
        ++count;
    }
    check(count == 6 && near(copy.wreck, 0.4f) && copy.power == blow.power && copy.gone == blow.gone && near(copy.axes[1], blow.axes[1]), "and says the same");
}

static void wrecks()
{
    OneBurst  one;
    const int a = 0, b = 0;
    check(!one.again(&a, 10.0) && one.again(&a, 10.025) && one.again(&a, 10.8), "a wreck that bursts step after step is felt once");
    check(!one.again(&b, 10.81) && one.again(&a, 10.82) && one.again(&b, 10.83), "several at a time");
    check(!one.again(&b, 11.9) && !one.again(&a, 12.5) && !one.again(&a, 14.0), "another one, and the same later on, are felt");
    check(!one.again(&a, 1.0), "a clock that begins anew");
}

static void felt()
{
    check(near(part(3.0f, 6.0f, 45.0f), 1.0f) && near(part(45.0f, 6.0f, 45.0f), 0.0f) && near(part(25.5f, 6.0f, 45.0f), 0.5f) && part(500.0f, 6.0f, 45.0f) == 0.0f, "less with the distance");
    check(near(part(0.0f, 0.0f, 0.0f), 1.0f) && part(1.0f, 0.0f, 0.0f) == 0.0f, "a radius of nothing divides by nothing");
    Response tank;
    tank.threshold = 40.0f;
    tank.hitThreshold = 15.0f;
    check(arrives(10.0f, tank, OfBlast, false) == 0.0f && arrives(35.0f, tank, OfBlast, false) == 0.0f, "a grenade and a rocket beside a tank");
    check(near(arrives(60.0f, tank, OfBlast, false), 20.0f) && near(arrives(120.0f, tank, OfBlast, false), 80.0f), "a shell and a bomb");
    check(near(arrives(35.0f, tank, OfBlast, true), 20.0f), "the rocket on its own armour");
    tank.fire = 0.5f;
    check(near(arrives(60.0f, tank, OfShot, false), 10.0f), "a share for each thing it comes from");
    const Response closed = usual(false), open = usual(true);
    check(near(arrives(100.0f, open, OfBlast, false), 100.0f) && near(arrives(100.0f, closed, OfBlast, false), 20.0f), "without a component: a closed seat has a fifth, as in 2005");
    check(near(degrees(0.0f), 0.0f) && near(degrees(20.0f), 1.7f, 0.02f) && degrees(1.0e9f) <= kMost + 0.001f && degrees(200.0f) > degrees(120.0f), "degrees, and never more than the most");
}

static void shaking()
{
    Shaker shaker;
    shaker.step(0.016f);
    check(shaker.still() && largest(shaker.angles()) == 0.0f, "nothing moves by itself");
    const float axes[3] = { 1.0f, 1.0f, 0.6f }, ahead[2] = { 0.0f, 1.0f };
    shaker.add(8.0f, 0.25f, axes, ahead, 0.0f);
    float most = 0.0f, rise = 0.0f;
    for (int i = 0; i < 12; ++i)
    {
        shaker.step(1.0f / 144.0f);
        most = (std::max)(most, largest(shaker.angles()));
        if (i == 3)
            rise = shaker.angles().rise;
    }
    check(most > 2.0f && most <= kMost, "a blow is felt at once");
    check(rise > 0.5f, "a blast ahead throws the head back");
    for (int i = 0; i < 1000; ++i)
        shaker.step(1.0f / 144.0f);
    check(shaker.still() && largest(shaker.angles()) == 0.0f, "and it is over");

    Shaker late;
    late.add(8.0f, 0.25f, axes, ahead, 0.5f);
    for (int i = 0; i < 40; ++i)
        late.step(0.01f);
    check(!late.still() && largest(late.angles()) == 0.0f, "it comes with the sound, not before");
    for (int i = 0; i < 20; ++i)
        late.step(0.01f);
    check(largest(late.angles()) > 0.0f, "and then it is there");

    Shaker many;
    float  worst = 0.0f;
    for (int i = 0; i < 300; ++i)
    {
        if (i % 5 == 0)
            many.add(14.0f, 0.5f, axes, ahead, 0.0f);
        many.step(0.01f);
        worst = (std::max)(worst, largest(many.angles()));
    }
    check(worst <= kMost + 0.001f && worst > 5.0f, "sixty blasts in three seconds stay within the most");
    many.step(100.0f);
    many.step(0.01f);
    check(many.still(), "a picture that took long, and it is over");
    many.add(std::numeric_limits<float>::quiet_NaN(), 0.25f, axes, ahead, 0.0f);
    many.step(0.01f);
    check(largest(many.angles()) == 0.0f, "what is no number is nothing");
    many.add(5.0f, 0.25f, axes, ahead, 0.0f);
    many.clear();
    many.step(0.01f);
    check(many.still() && largest(many.angles()) == 0.0f, "a death ends it");

    Shaker hum;
    float  low = 0.0f;
    for (int i = 0; i < 200; ++i)
    {
        hum.hum(0.5f, 11.0f);
        hum.step(0.01f);
        low = (std::max)(low, largest(hum.angles()));
    }
    check(low > 0.2f && low < 1.0f, "a tank goes by");
    const float before = largest(hum.angles());
    hum.step(0.01f);
    check(std::fabs(largest(hum.angles()) - before) < 0.3f, "and does not stop with a jump");
    for (int i = 0; i < 300; ++i)
        hum.step(0.01f);
    check(hum.still() && largest(hum.angles()) == 0.0f, "and is gone");
}

static void turning()
{
    float m[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 5,6,7,1 };
    Angles a;
    a.roll = 8.0f;
    a.side = 5.0f;
    a.rise = -3.0f;
    turn(m, a);
    bool right = near(m[12], 5.0f) && near(m[13], 6.0f) && near(m[14], 7.0f) && near(m[15], 1.0f);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            right = right && near(m[i * 4] * m[j * 4] + m[i * 4 + 1] * m[j * 4 + 1] + m[i * 4 + 2] * m[j * 4 + 2], i == j ? 1.0f : 0.0f, 0.0001f);
    check(right, "the view turns where it stands and stays a view");
    check(m[8] > 0.05f && m[9] < -0.03f, "to the right, and down");
    float still[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
    turn(still, Angles());
    check(still[0] == 1.0f && still[1] == 0.0f && still[8] == 0.0f && still[10] == 1.0f, "nothing changes nothing, to the bit");

    Angles sight = zoomed(a, 0.25f, 1.0f);
    check(near(sight.roll, 8.0f) && std::fabs(sight.side) < 1.3f && std::fabs(sight.rise) < 0.8f, "through a sight it is no further on the screen");
    sight = zoomed(a, 1.0f, 1.0f);
    check(near(sight.side, 5.0f) && near(zoomed(a, 1.4f, 1.0f).side, 5.0f) && near(zoomed(a, 0.0f, 0.0f).side, 5.0f), "without a sight it is as it was");
}

int main()
{
    lines();
    wrecks();
    felt();
    shaking();
    turning();
    std::printf("shake rules: %d checks, %d failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
