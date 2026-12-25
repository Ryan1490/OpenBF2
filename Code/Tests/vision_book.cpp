// [CHOSEN, not recovered] docs/visions.md: what a mod writes of visions and of warmth, and what its keys do (Game/Vision/VisionBook).
#include "../BF2/Game/Vision/VisionBook.h"

#include <cmath>
#include <cstdio>
#include <sstream>

using namespace dice::hfe::vision;

static int s_checks = 0, s_failed = 0;
static void check(bool right, const char* what)
{
    ++s_checks;
    if (!right)
    {
        ++s_failed;
        std::printf("vision book: %s\n", what);
    }
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

static bool say(VisionBook& book, const char* model, const char* text, std::string* why = 0)
{
    std::istringstream       in(text);
    std::string              line, complaint;
    std::vector<std::string> words;
    in >> line;
    for (std::string one; in >> one;)
        words.push_back(one);
    const bool good = book.says(model, line, words, complaint);
    if (why)
        *why = complaint;
    return good && complaint.empty();
}

int main()
{
    VisionBook  book;
    std::string why;
    check(book.empty() && !book.device("m1a2_gunner"), "nothing without a line");
    check(!say(book, "m1a2_gunner", "vision.range 1200", &why) && why.find("comes first") != std::string::npos, "a vision comes first");
    check(say(book, "M1A2_gunner", "vision.add day") && say(book, "m1a2_gunner", "vision.add night PIVision2") && say(book, "m1a2_gunner", "vision.add thermal PIVision3") &&
              say(book, "m1a2_gunner", "vision.add thermalBlack PIVision4") && say(book, "m1a2_gunner", "vision.add fusion pivision5"), "five visions of one seat, each with its key");
    check(!say(book, "m1a2_gunner", "vision.add thermal PIVision6", &why) && why.find("already") != std::string::npos, "none of them twice");
    check(!say(book, "m1a2_gunner", "vision.add sonar") && !say(book, "x", "vision.add night PIVision0") && !say(book, "x", "vision.add night PIFire") && !book.device("x"), "neither a kind nor a key that there is not");
    check(book.device("M1A2_GUNNER")->senses.size() == 5 && book.has(3) && !book.has(1) && !book.has(6), "the options know which keys there are");
    check(say(book, "m1a2_gunner", "vision.transition iris 0.5") && say(book, "m1a2_gunner", "vision.battery 10 20") && say(book, "m1a2_gunner", "vision.throughSmoke 1") && say(book, "m1a2_gunner", "vision.range 99999"),
          "how it changes, how long it lasts, what it sees through");
    const Device tank = *book.device("m1a2_gunner");
    check(tank.transition == "iris" && near(tank.seconds, 0.5f) && near(tank.range, 5000.0f) && tank.throughSmoke && near(tank.charge, 20.0f), "all of it as it was said");
    check(!say(book, "m1a2_gunner", "vision.transition slide") && book.device("m1a2_gunner")->transition == "iris", "a wrong line changes nothing");

    check(say(book, "us_soldier", "heat.body 0.9") && say(book, "m1a2", "heat.engine 1 0/1.2/-3.1 1.8") && say(book, "m1a2", "heat.barrel 0.8 0/2.1/4") && say(book, "m1a2", "heat.time 30 200") && say(book, "m1a2", "heat.wreck 7"), "what is warm");
    check(book.warmth("M1A2")->spots.size() == 2 && near(book.warmth("m1a2")->spots[0].place[2], -3.1f) && near(book.warmth("m1a2")->spots[1].radius, 0.7f) && near(book.warmth("m1a2")->wreck, 1.0f) &&
              book.warmth("m1a2")->body < 0.0f && !book.warmth("tree"), "and where");
    check(!say(book, "m1a2", "heat.engine 1 0/1") && !say(book, "m1a2", "heat.time 3") && book.warmth("m1a2")->spots.size() == 2, "wrong lines of warmth");
    check(VisionBook::lines().size() == 13, "all lines are known to the console");
    check(!book.hasBeacons() && say(book, "us_soldier", "infrared.beacon 0/0.4/-0.1 1.5 400") && book.hasBeacons(), "a beacon");
    check(!say(book, "us_soldier", "infrared.beacon 0/1") && book.beacons("US_Soldier") && book.beacons("us_soldier")->size() == 1 && near(book.beacons("us_soldier")->front().every, 1.5f) && !book.beacons("tree"),
          "where, how often, how far");
    const Beacon beacon = book.beacons("us_soldier")->front();
    float        most = 0.0f, lit = 0.0f;
    for (int i = 0; i < 1500; ++i)
    {
        const float now = flash(beacon, 0.01 * i, 3);
        most = now > most ? now : most;
        lit += now > 0.0f ? 0.01f : 0.0f;
    }
    check(most > 0.9f && most <= 1.0f && lit > 0.6f && lit < 2.5f, "it flashes for a moment, and then it is dark");
    Beacon steady = beacon;
    steady.every = 0.0f;
    check(near(flash(steady, 12.34, 0), 1.0f), "or it shines all the time");
    check(amplified(Night) && amplified(Fusion) && !amplified(Thermal) && !amplified(Day), "who sees it");

    Goggles goggles;
    goggles.step(0.1, true);
    check(goggles.now() == Day && !goggles.press(3) && !goggles.next(), "without a device there is nothing to press");
    goggles.hold("m1a2_gunner", &tank);
    check(goggles.press(3) && goggles.chosen() == Thermal, "its key");
    goggles.step(0.2, true);
    check(goggles.now() == Day && near(goggles.shown(), 0.4f), "in the first half of the change the old picture is seen");
    goggles.step(0.2, true);
    check(goggles.now() == Thermal && near(goggles.shown(), 0.8f) && goggles.changes() == 1, "in the second the new one");
    goggles.step(0.2, true);
    check(near(goggles.shown(), 1.0f), "and then it is there");
    check(!goggles.press(8) && goggles.chosen() == Thermal, "a key that it has not");
    check(goggles.press(3) && goggles.chosen() == Day, "the same key again goes back");
    check(goggles.next() && goggles.chosen() == Night && goggles.next() && goggles.next() && goggles.next() && goggles.chosen() == Fusion && goggles.next() && goggles.chosen() == Day, "one after the other");
    goggles.press(2);
    for (int i = 0; i < 200; ++i)
        goggles.step(0.1, true);
    check(goggles.battery() < 60.0f && goggles.chosen() == Day && goggles.now() == Day, "an empty battery ends it, and fills again");
    for (int i = 0; i < 250; ++i)
        goggles.step(0.1, true);
    check(near(goggles.battery(), 100.0f), "until it is full");
    goggles.press(3);
    goggles.step(1.0, true);
    goggles.hold("", 0);
    goggles.step(1.0, true);
    check(goggles.now() == Day && !goggles.has(), "he gets out: he sees as ever");
    goggles.hold("m1a2_gunner", &tank);
    goggles.step(1.0, true);
    check(goggles.now() == Thermal, "and in again: it is as he left it");
    Device sight;
    sight.senses.resize(2);
    sight.senses[1].kind = Thermal;
    sight.senses[1].key = 3;
    sight.zoomed = true;
    goggles.hold("sniper", &sight);
    goggles.press(3);
    goggles.step(1.0, false);
    check(goggles.now() == Day, "a sight that he does not look through shows nothing");
    goggles.step(1.0, true);
    check(goggles.now() == Thermal, "and warmth when he does");

    Wheel wheel;
    check(letGo(wheel, 0.1) == kNextWay, "a short press: the next one");
    wheel.opens(4);
    check(letGo(wheel, 0.3) == kNextWay, "also when a slow frame has made it look long");
    check(letGo(wheel, 0.6) == kSameWay, "he has looked at the wheel and pointed at nothing");
    wheel.moves(1.0f, 0.0f);
    check(letGo(wheel, 0.3) == 1 && letGo(wheel, 3.0) == 1, "what he points at");
    wheel.closes();
    check(!wheel.isOpen() && wheel.pointed() == -1, "a wheel that is not open");
    wheel.opens(4);
    check(wheel.isOpen() && wheel.pointed() == -1, "he has not moved: none of them");
    wheel.moves(0.0f, 0.8f);
    check(wheel.pointed() == 0, "the first one is above");
    wheel.moves(5.0f, -0.8f);
    check(wheel.pointed() == 1 && wheel.x() <= 1.001f, "the second one to the right, and the mouse stays on the wheel");
    wheel.moves(-2.0f, 0.0f);
    check(wheel.pointed() == 3, "the last one to the left");
    wheel.moves(1.0f, -3.0f);
    check(wheel.pointed() == 2, "and the third one below");
    wheel.closes();
    check(!wheel.isOpen() && wheel.pointed() == -1, "closed again");
    goggles.hold("m1a2_gunner", &tank);
    check(goggles.choose(2) && goggles.chosen() == Thermal && goggles.choose(2) && goggles.chosen() == Thermal && !goggles.choose(9), "chosen on the wheel, twice the same is no change");

    Warmth warmth;
    check(near(engineAfter(0.0f, true, 10.0f, warmth), 0.5f) && near(engineAfter(1.0f, false, 15.0f, warmth), 0.9f) && near(engineAfter(0.9f, true, 500.0f, warmth), 1.0f), "an engine gets warm and cools down");
    check(barrelAfter(0.0f, 30, 0.1f) > 0.9f && barrelAfter(1.0f, 0, 14.0f) < 0.4f && near(barrelAfter(0.0f, 0, 1.0f), 0.0f), "and so does a barrel");

    std::printf("vision book: %d checks, %d failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
