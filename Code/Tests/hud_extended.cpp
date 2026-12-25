// What a HUD file can say beyond the hudBuilder of 2005, without the engine: docs/hud-extended.md.
#include "../BF2/Menu/HudExtended/HudAnimation.h"
#include "../BF2/Menu/HudExtended/HudBook.h"
#include "../BF2/Menu/HudExtended/HudEvents.h"
#include "../BF2/Menu/HudExtended/HudExpression.h"
#include "../BF2/Menu/HudExtended/HudPictures.h"
#include "../BF2/Menu/HudExtended/HudDesk.h"
#include "../BF2/Game/Command/CommandLink.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <string>

using namespace dice::hfe::hud::extended;

namespace {

int s_failed = 0;

void check(bool right, const std::string& what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("hud extended: %s\n", what.c_str());
}

struct Values : Names
{
    bool           reloading = false, near = true;
    int            index = 12;
    float          ammo = 30.0f, health = 0.5f, speed = 10.0f;
    const char*    weapon = "scar-h";
    const wchar_t* player = L"\u00c9lodie";
    double         hit = -1.0;

    Source find(const std::string& name) const override
    {
        Source s;
        const auto is = [&](const char* one, Source::Kind kind, const void* at) { if (name == one) { s.kind = kind; s.at = at; } };
        is("Reloading", Source::Bool, &reloading);
        is("Near", Source::Bool, &near);
        is("GuiIndex", Source::Int, &index);
        is("PrimaryAmmo", Source::Float, &ammo);
        is("PlayerHealth", Source::Float, &health);
        is("Speed", Source::Float, &speed);
        is("Weapon", Source::Text, &weapon);
        is("Player", Source::WideText, &player);
        is("Hit", Source::Event, &hit);
        if (name == "Red") { s.kind = Source::Constant; s.fixed = 3.0; }
        return s;
    }
    std::string meant(const std::string& name) const override { return name == "PrimaryAmo" ? "PrimaryAmmo" : ""; }
};

Values v;
Clock  c;

double of(const std::string& text)
{
    std::string error;
    int at = -1;
    const std::unique_ptr<Expression> e = Expression::read(text, v, error, at);
    if (!e)
    {
        check(false, "\"" + text + "\" could not be read: " + error);
        return -999.0;
    }
    ++c.frame;
    return e->value(c);
}
bool same(double a, double b) { return std::fabs(a - b) < 1e-6; }
void is(const std::string& text, double value)
{
    const double got = of(text);
    check(same(got, value), "\"" + text + "\" is " + std::to_string(got) + ", not " + std::to_string(value));
}
void wrong(const std::string& text, const std::string& told, int where = -1)
{
    std::string error;
    int at = -1;
    const std::unique_ptr<Expression> e = Expression::read(text, v, error, at);
    check(!e, "\"" + text + "\" should not be read");
    check(error.find(told) != std::string::npos, "\"" + text + "\" says \"" + error + "\", not \"" + told + "\"");
    if (where >= 0)
        check(at == where, "\"" + text + "\" is wrong at " + std::to_string(at) + ", not " + std::to_string(where));
}

void calculations()
{
    is("1 + 2 * 3", 7);
    is("(1 + 2) * 3", 9);
    is("7 - 2 - 1", 4);
    is("12 / 3 / 2", 2);
    is("7 % 4", 3);
    is("-7 % 4", -3);
    is("1 / 0", 0);
    is("5 % 0", 0);
    is("-2 * -3", 6);
    is("- - 4", 4);
    is(".5 + 1.25", 1.75);
    is("1 < 2", 1);
    is("2 <= 2", 1);
    is("2 > 2", 0);
    is("3 >= 4", 0);
    is("2 == 2.0", 1);
    is("2 != 2", 0);
    is("1 && 0", 0);
    is("0 || 5", 1);
    is("!0", 1);
    is("!3", 0);
    is("not 0 and 1 or 0", 1);
    is("1 || 0 && 0", 1);
    is("1 < 2 == 1", 1);
    is("0 ? 10 : 20", 20);
    is("1 ? 0 ? 1 : 2 : 3", 2);
    is("0 ? 1 : 0 ? 2 : 3", 3);
    is("true + false", 1);
    is("min(4, 2, 3)", 2);
    is("max(4, 2, 9, 3)", 9);
    is("abs(-3)", 3);
    is("round(2.5) + round(-2.5) + round(2.4)", 2);
    is("floor(-1.5)", -2);
    is("ceil(1.2)", 2);
    is("clamp(12, 0, 10)", 10);
    is("clamp(-2, 0, 10)", 0);
    is("part(15, 10, 20)", 0.5);
    is("part(35, 10, 20)", 1);
    is("part(5, 10, 10)", 0);
    is("part(15, 20, 10)", 0.5);
    is("mix(10, 20, 0.25)", 12.5);
    is("sin(90) + cos(0)", 2);
    is("deg(3.14159265358979) - 180", 0);
    is("rad(180) - 3.14159265358979", 0);
    is("sqrt(16) + sqrt(-1)", 4);
}

void variables()
{
    is("PrimaryAmmo < 8", 0);
    v.ammo = 7;
    is("PrimaryAmmo < 8 && !Reloading", 1);
    v.reloading = true;
    is("PrimaryAmmo < 8 && !Reloading", 0);
    v.reloading = false;
    v.ammo = 30;
    is("GuiIndex == 12", 1);
    is("Speed * 3.6", 36);
    is("PlayerHealth < 0.3 ? Red : 0", 0);
    is("Near ? Red : 0", 3);
    is("Weapon == 'scar-h'", 1);
    is("Weapon == 'SCAR-H'", 1);
    is("Weapon != 'm16'", 1);
    is("'m16' == Weapon", 0);
    is("Weapon == ''", 0);
    is("Player == '\xc3\x89lodie'", 1);
    v.weapon = nullptr;
    is("Weapon == ''", 1);
    v.weapon = "scar-h";

    std::string error;
    int at = -1;
    const auto e = Expression::read("PrimaryAmmo + Near * PrimaryAmmo", v, error, at);
    check(e && e->uses().size() == 2 && e->uses()[0] == "PrimaryAmmo" && e->uses()[1] == "Near", "the names in a calculation, each once");
    check(e && !e->fixed(), "a calculation with a variable is not fixed");
    const auto f = Expression::read("2 * 3", v, error, at);
    check(f && f->fixed(), "one of numbers is");
}

void mistakes()
{
    wrong("", "nothing");
    wrong("1 +", "ends");
    wrong("(1 + 2", ")");
    wrong("1 2", "2", 2);
    wrong("PrimaryAmo < 8", "PrimaryAmmo", 0);
    wrong("1 + Nothing", "there is no variable \"Nothing\"", 4);
    wrong("smoth(1, 2)", "smooth", 0);
    wrong("min()", "min(");
    wrong("clamp(1, 2)", "clamp(");
    wrong("1 = 2", "==", 2);
    wrong("1 & 2", "&&", 2);
    wrong("1 ? 2", ":");
    wrong("'a'", "words");
    wrong("Weapon < 'b'", "== and !=");
    wrong("Weapon + 1", "words");
    wrong("Weapon == 'b", "'");
    wrong("since(PrimaryAmmo)", "event");
    wrong("Hit", "since(");
    wrong("1 $ 2", "$", 2);
    wrong(std::string(600, '('), "deep");
}

void time()
{
    std::string error;
    int at = -1;
    c.now = 100.0;
    v.ammo = 0;
    auto smooth = Expression::read("smooth(PrimaryAmmo, 0.3)", v, error, at);
    ++c.frame;
    check(smooth && same(smooth->value(c), 0), "a smooth value begins where it is");
    v.ammo = 10;
    double before = 0, last = 0;
    for (int i = 0; i < 30; ++i)
    {
        c.now += 0.01;
        ++c.frame;
        last = smooth->value(c);
        check(last > before && last < 10, "and climbs");
        before = last;
    }
    check(last > 9.4 && last < 9.6, "it is there, but for a twentieth, after its time: " + std::to_string(last));
    check(same(smooth->value(c), last), "within a picture it is worked out once");
    c.now += 50;
    ++c.frame;
    check(same(smooth->value(c), 10), "a long time unseen: it is there");
    v.ammo = 0;
    smooth->forget();
    ++c.frame;
    check(same(smooth->value(c), 0), "a new round begins anew");

    auto hold = Expression::read("hold(Near, 0.5)", v, error, at);
    v.near = false;
    ++c.frame;
    check(hold && !hold->isTrue(c), "nothing to hold yet");
    v.near = true;
    ++c.frame;
    check(hold->isTrue(c), "it is");
    v.near = false;
    c.now += 0.4;
    ++c.frame;
    check(hold->isTrue(c), "and is held");
    c.now += 0.2;
    ++c.frame;
    check(!hold->isTrue(c), "for its time");

    auto delay = Expression::read("delay(Near, 0.5)", v, error, at);
    v.near = true;
    ++c.frame;
    check(delay && !delay->isTrue(c), "not at once");
    c.now += 0.4;
    ++c.frame;
    check(!delay->isTrue(c), "not yet");
    c.now += 0.2;
    ++c.frame;
    check(delay->isTrue(c), "after its time");
    v.near = false;
    ++c.frame;
    check(!delay->isTrue(c), "it ends at once");

    c.now = 10.0;
    is("blink(1)", 1);
    c.now = 10.6;
    is("blink(1)", 0);
    c.now = 10.0;
    is("wave(2)", 0);
    c.now = 11.0;
    is("wave(2)", 1);
    is("blink(0)", 1);
    is("Time", 11);

    is("since(Hit) > 1000", 1);
    v.hit = 10.5;
    is("since(Hit)", 0.5);

    auto changed = Expression::read("changed(GuiIndex, 0.3)", v, error, at);
    ++c.frame;
    check(changed && !changed->isTrue(c), "nothing has changed yet");
    v.index = 13;
    ++c.frame;
    check(changed->isTrue(c), "now it has");
    c.now += 0.2;
    ++c.frame;
    check(changed->isTrue(c), "for a while");
    c.now += 0.2;
    ++c.frame;
    check(!changed->isTrue(c), "and no longer");
    v.index = 12;

    const double a = of("noise(10)");
    check(a >= -1 && a <= 1, "noise lies between -1 and 1");
    check(same(a, of("noise(10)")), "and is the same at the same time");
}

std::string words(const std::string& text)
{
    std::string error;
    int at = -1;
    const auto t = Template::read(text, v, error, at);
    if (!t)
        return "wrong: " + error;
    ++c.frame;
    return t->words(c);
}
void say(const std::string& text, const std::string& is)
{
    const std::string got = words(text);
    check(got == is, "\"" + text + "\" says \"" + got + "\", not \"" + is + "\"");
}

void templates()
{
    v.speed = 10.0f;
    say("plain", "plain");
    v.weapon = "WEAPON_scar_h";
    say("{Weapon}", "WEAPON_scar_h");
    readWith([](const std::string& name) { return name == "WEAPON_scar_h" ? std::string("SCAR-H") : name == "HUD_TEXT_AMMO" ? std::string("Munitions") : name; });
    say("{Weapon}", "SCAR-H");
    say("{Weapon} x{GuiIndex}", "SCAR-H x12");
    say("HUD_TEXT_AMMO", "Munitions");
    say("HUD_TEXT_AMMO {GuiIndex}", "HUD_TEXT_AMMO 12");            // among other words it is one of them
    say("HUD_TEXT_OTHER", "HUD_TEXT_OTHER");
    say("{GuiIndex > 1 ? Weapon : 'none'}", "SCAR-H");
    check(of("Weapon == 'WEAPON_scar_h'") == 1.0, "a comparison has the name itself, in every language");
    readWith([](const std::string& name) { return name.find("#PIUse#") != std::string::npos ? "E" + name.substr(name.find("#PIUse#") + 7) : name; });
    say("#PIUse#", "E");
    say("#PIUse#: {GuiIndex}", "E: 12");                            // a key of the player also among other words
    say("{GuiIndex} # {Weapon}", "12 # WEAPON_scar_h");
    check(isTextName("HUD_TEXT_1") && !isTextName("HUD TEXT_1") && !isTextName("HUDTEXT") && !isTextName(""), "what can be the name of a text");
    readWith(nullptr);
    v.weapon = "scar-h";
    say("", "");
    say("{Speed}", "10");
    say("{Speed * 3.65:%d} km/h", "37 km/h");
    say("{Speed / 3:%.2f}", "3.33");
    say("{GuiIndex:%04d}|{GuiIndex:%4d}|{GuiIndex:%+d}", "0012|  12|+12");
    say("{-0.4:%d}", "0");
    say("{125:%t} {59.6:%t} {-3:%t}", "2:05 0:59 0:00");
    say("{Weapon} {Weapon:%s}", "scar-h scar-h");
    say("{Player}", "\xc3\x89lodie");
    say("{Near ? 1 : 0}{Speed > 5 ? 1 : 2}", "01");
    say("{{Speed}}", "{Speed}");
    say("{Near ? 'near' : Speed > 5 ? 'far' : ''}!", "far!");
    say("{Weapon == 'scar-h' ? 'yes' : 'no':%s}", "yes");
    v.near = true;
    say("{Near ? Weapon : '-'} {!Near ? Weapon : '-'} {Near ? Player : Weapon}", "scar-h - \xc3\x89lodie");
    check(words("{Near ? Weapon : 2}").find("words") != std::string::npos, "the words of a variable and a number in one choice");
    check(words("{Near ? 'near' : 2}").find("words") != std::string::npos, "words and numbers in one choice");
    check(words("{Near ? 'near' : 'far':%d}").find("wrong") == 0, "a number of chosen words");
    {
        std::string error;
        int at = -1;
        auto t = Template::read("{GuiIndex}", v, error, at);
        t->roll(1.0);
        v.index = 0;
        ++c.frame;
        check(t->words(c) == "0", "a number that runs begins where it is");
        v.index = 1000;
        ++c.frame;
        t->words(c);
        c.now += 0.5;
        ++c.frame;
        const std::string half = t->words(c);
        check(half == "875", "and runs to the next one: " + half);
        c.now += 0.6;
        ++c.frame;
        check(t->words(c) == "1000", "until it is there");
        v.index = 12;
    }
    check(words("{Speed").find("wrong") == 0, "a brace that is not closed");
    check(words("{Speed:%x}").find("%d") != std::string::npos, "a form that there is not");
    check(words("{Weapon:%d}").find("wrong") == 0, "a number of words");
    check(words("{Nothing}").find("Nothing") != std::string::npos, "a variable that there is not");
    check(words("{Speed:%99999d}").find("wrong") == 0, "a width without sense");
}

void curves()
{
    for (int i = 0; i < static_cast<int>(Curve::Count); ++i)
    {
        const Curve curve = static_cast<Curve>(i);
        Curve       again = Curve::Linear;
        check(same(curved(curve, 0), 0) && same(curved(curve, 1), 1) && same(curved(curve, -1), 0) && same(curved(curve, 2), 1), std::string("both ends of ") + curveName(curve));
        check(curveNamed(curveName(curve), again) && again == curve, std::string("its name: ") + curveName(curve));
        if (curve != Curve::Back && curve != Curve::Elastic && curve != Curve::Steps)
            check(curved(curve, 0.5) > 0 && curved(curve, 0.5) < 1, std::string("its middle: ") + curveName(curve));
    }
    double most = 0;
    for (double p = 0; p < 1; p += 0.01)
        most = std::fmax(most, curved(Curve::Back, p));
    check(most > 1.05 && most < 1.2, "back goes a little beyond");
    check(same(curved(Curve::Steps, 0.99), 0), "steps waits until the end");
    for (int i = 0; i < static_cast<int>(Property::Count); ++i)
    {
        Property again = Property::X;
        check(propertyNamed(propertyName(static_cast<Property>(i)), again) && again == static_cast<Property>(i), "the name of each property");
    }
    Property none = Property::X;
    check(!propertyNamed("Wdth", none), "and no other");
}

void eases()
{
    Ease ease;
    ease.set(1.0, Curve::Linear, 0.0);
    check(same(ease.follow(5, 10), 5), "the first value is there at once");
    check(same(ease.follow(9, 11), 5) && same(ease.follow(9, 11.5), 7) && same(ease.follow(9, 12), 9) && same(ease.follow(9, 20), 9), "the next one glides");
    check(same(ease.follow(1, 21), 9) && same(ease.follow(1, 21.5), 5) && same(ease.follow(9, 21.5), 5) && same(ease.follow(9, 22), 7), "turned round on its way it goes from where it is");
    ease.forget();
    check(same(ease.follow(3, 30), 3), "forgotten: there at once again");
    Ease late;
    late.set(1.0, Curve::Linear, 0.5);
    late.follow(0, 0);
    check(same(late.follow(10, 1), 0) && same(late.follow(10, 1.5), 0) && same(late.follow(10, 2), 5), "after a wait");
    late.follow(10, 9);
    late.follow(8, 10);
    double last = 10;
    for (double t = 10.1; t < 12; t += 0.1)
        last = late.follow(8 - (t - 10), t);
    check(last < 9, "a value that goes on falling is followed, and not waited for each time: " + std::to_string(last));
    Ease none;
    check(same(none.follow(1, 0), 1) && same(none.follow(2, 0.1), 2), "without a time it is there at once");
}

void animations()
{
    Animation a;
    a.name = "Pulse";
    a.seconds = 0.4;
    Key key;
    key.property = Property::Scale;
    key.time = 0.4;
    key.value = 1.0;
    a.add(key);
    key.time = 0.1;
    key.value = 1.5;
    a.add(key);
    check(a.keys[0].time < a.keys[1].time, "keys lie in the order of their times");
    check(same(a.at(Property::Scale, 0), 1) && same(a.at(Property::Scale, 0.05), 1.25) && same(a.at(Property::Scale, 0.1), 1.5) && same(a.at(Property::Scale, 0.25), 1.25) && same(a.at(Property::Scale, 0.4), 1),
          "between its keys, and from as it is before the first");
    check(same(a.at(Property::Alpha, 0.1), 1) && same(a.at(Property::OffsetX, 0.1), 0) && a.has(Property::Scale) && !a.has(Property::Alpha), "what it does not say stays");
    SoundKey sound;
    sound.time = 0.05;
    sound.sound = "Click";
    a.add(sound);
    sound.time = 0.0;
    sound.sound = "Start";
    a.add(sound);

    Player player(&a);
    Pose   pose;
    std::vector<std::string> sounds;
    check(!player.play(1, pose, sounds) && pose.still(), "it does not run before it starts");
    player.start(10);
    check(player.play(10, pose, sounds) && sounds.size() == 1 && sounds[0] == "Start", "the sound at its beginning");
    pose = Pose();
    check(player.play(10.1, pose, sounds) && same(pose.scaleX, 1.5) && same(pose.scaleY, 1.5) && sounds.size() == 2 && sounds[1] == "Click", "its height, and the next sound");
    pose = Pose();
    check(!player.play(10.5, pose, sounds) && pose.still() && !player.running() && sounds.size() == 2, "it ends, and the part is as it was");
    player.start(20);
    sounds.clear();
    pose = Pose();
    check(!player.play(25, pose, sounds) && sounds.size() == 2, "a long picture jumps over it, and both sounds are played");

    a.repeat = Repeat::Loop;
    bool over = true;
    check(same(a.folded(0.9, over), 0.1) && !over, "a loop begins again");
    a.repeat = Repeat::Swing;
    check(same(a.folded(0.5, over), 0.3) && same(a.folded(0.9, over), 0.1) && !over, "a swing goes back and forth");
    a.repeat = Repeat::Loop;
    player.start(30);
    sounds.clear();
    for (double t = 30; t < 30.81; t += 0.01)
        player.play(t, pose, sounds);
    check(sounds.size() == 5 && player.running(), "a loop plays its sounds in each round: " + std::to_string(sounds.size()));

    Animation b;
    b.seconds = 1;
    key.property = Property::Scale;
    key.time = 0;
    key.value = 2;
    b.add(key);
    key.property = Property::OffsetX;
    key.value = 5;
    b.add(key);
    pose = Pose();
    pose.join(b, 0.5);
    pose.join(b, 0.5);
    check(same(pose.scaleX, 4) && same(pose.offsetX, 10), "two at once: sizes multiply, ways add up");
}

void events()
{
    Events e;
    check(e.find("hit") && e.find("Hit") == e.find("HIT") && !e.find("Hitt"), "an event in any case of its letters");
    check(e.raise("Hit", 5) && same(e.find("Hit")->last, 5) && e.find("Hit")->count == 1, "raised");
    check(!e.raise("Nothing", 5), "one that there is not");
    const Event* const before = e.find("Hit");
    Event& mine = e.make("MyAlarm");
    for (int i = 0; i < 200; ++i)
        e.make("Another" + std::to_string(i));
    check(mine.ofMod && &e.make("myalarm") == &mine && e.find("Hit") == before && !e.make("hit").ofMod, "one of the mod, once, and all stay where they are");
    e.forget();
    check(e.find("Hit")->last < 0, "a new round: it has never been");
}

bool says(const std::string& name, const std::vector<std::string>& words, const std::string& told)
{
    const Command* const one = command(name);
    std::string          complaint;
    return one && !fits(*one, words, complaint) && complaint.find(told) != std::string::npos;
}

void book()
{
    std::string complaint;
    for (const Command& one : commands())
    {
        bool optional = false;
        for (const Argument& argument : one.arguments)
        {
            check(!argument.name.empty() && (argument.wants != Wants::One || argument.choices.size() > 1), one.name + ": its " + argument.name);
            check(argument.optional || !optional, one.name + ": nothing that is needed after what can be left out");
            optional = optional || argument.optional;
        }
        check(command(one.name) == &one && !one.about.empty() && one.arguments.size() <= 10, one.name + " is there once, with a word about it");
    }
    const Command* const ring = command("CREATERINGNODE");
    check(ring && ring->form() == "createRingNode parent name x y radius thickness" && ring->arguments[0].wants == Wants::Part, "the form of a command");
    check(ring && fits(*ring, { "IngameHud", "MyRing", "400", "-30.5", "20", "4" }, complaint), "words that fit: " + complaint);
    check(says("createRingNode", { "IngameHud", "MyRing" }, "createRingNode parent name x y"), "too few");
    check(says("createRingNode", { "IngameHud", "My Ring", "1", "2", "3", "4" }, "name"), "a name with a gap");
    check(says("createRingNode", { "IngameHud", "MyRing", "1", "2", "big", "4" }, "a number (radius)"), "no number");
    check(says("setNodeEase", { "Wdth", "0.2" }, "\"Width\""), "a property that is meant");
    check(says("setNodeEase", { "Width", "0.2", "fast" }, "linear, in, out"), "a curve that there is not");
    check(says("setNodeAnchor", { "right", "botom" }, "top, middle, bottom or tall"), "one of some words");
    check(fits(*command("setNodeAnchor"), { "Right", "BOTTOM" }, complaint), "in any case of its letters");
    check(fits(*command("setNodeEase"), { "Width", "0.2" }, complaint) && fits(*command("setNodeEase"), { "Width", "0.2", "out", "0.1" }, complaint), "with and without what can be left out");
    check(says("outline", { "2" }, "0 or 1") && says("setRingNodeParts", { "2.5" }, "whole"), "a flag, a whole number");
    check(fits(*command("beginModel"), { "Tank", "Name=\"x\"", "a=1", "b=2" }, complaint), "as many values as he likes");
    double value = 0;
    check(number("-12.5", value) && same(value, -12.5) && number(".5", value) && same(value, 0.5) && !number("1,5", value) && !number("1e5", value) && !number("", value) && !number("-", value), "numbers");
    check(help("createRingNode").find("radius") != std::string::npos && help("setNodeAncor").find("setNodeAnchor") != std::string::npos && help("").find("animation\n") != std::string::npos, "help");
    check(nearest("PrimaryAmo", { "SecondaryAmmo", "PrimaryAmmo", "Time" }) == "PrimaryAmmo" && nearest("xyz", { "PrimaryAmmo" }).empty(), "the name that is meant");
}

} // anonymous namespace

// What the game of 2005 has named, and the mod draws itself.
void pictures()
{
    Pictures all;
    const auto there = [](const std::string& file) { return file == "MyMod/Map/minimap_cp.dds" || file == "MyMod/Map/icons/unitspotted.dds" || file == "Other/unitspotted.dds"; };
    check(!all.any() && all.of("Ingame/Minimap/map_Mask.tga", there).empty(), "nothing is replaced without a line");
    check(all.put("Ingame/Minimap/map_Mask.tga", "MyMod/round.dds"), "a picture for a picture");
    check(all.of("ingame\\minimap\\MAP_mask.dds", there) == "MyMod/round.dds", "case, slashes and the ending do not matter");
    check(all.of("Menu/HUD/Texture/Ingame/Minimap/map_Mask.tga", there) == "MyMod/round.dds", "nor whether it is named from the root on");
    check(all.of("Ingame/Minimap/map_Frame.tga", there).empty(), "its neighbour stays");
    check(!all.put("Ingame/Minimap/", "MyMod/one.dds") && !all.put("Ingame/Minimap/a.tga", "MyMod/Map/") && !all.put("", "x.dds") && !all.put("x.dds", ""), "a folder for a folder");
    check(all.put("Ingame/Flags/", "MyMod/Map/") && all.put("Ingame/Minimap/", "MyMod/Map/") && all.put("Ingame/Minimap/Icons/", "Other/"), "folders");
    check(all.of("Ingame/Flags/miniMap_CP.tga", there) == "MyMod/Map/minimap_cp.dds", "what is in the folder of the mod: " + all.of("Ingame/Flags/miniMap_CP.tga", there));
    check(all.of("Ingame/Flags/miniMap_flag.tga", there).empty(), "what is not in it stays that of the game");
    check(all.of("Ingame/Minimap/Icons/unitSpotted.tga", there) == "Other/unitspotted.dds", "the deeper folder first: " + all.of("Ingame/Minimap/Icons/unitSpotted.tga", there));
    check(all.of("Ingame/Minimap/map_Mask.tga", there) == "MyMod/round.dds", "a picture goes before its folder");
    check(all.put("Ingame/Minimap/map_Mask.tga", "MyMod/square.dds") && all.of("Ingame/Minimap/map_Mask.tga", there) == "MyMod/square.dds", "the last line counts");
    all.forget();
    check(!all.any() && all.of("Ingame/Minimap/map_Mask.tga", there).empty(), "forgotten with its HUD");
}

// Which sounds may be heard now.
void sounds()
{
    Desk desk;
    check(desk.begin("a", 0, 0.1, 1.0), "the first is heard");
    check(!desk.begin("a", 0, 0.1, 1.05) && desk.begin("b", 0, 0.1, 1.05), "not again right after itself, but another one");
    check(desk.begin("a", 0, 0.1, 1.11), "and then again");
    desk.heard(5, 3.0);
    check(!desk.begin("c", 0, 0.0, 2.0) && desk.begin("c", 5, 0.0, 2.0) && desk.begin("d", 9, 0.0, 2.0), "none below a graver one that is heard");
    desk.heard(5, 2.5);
    check(!desk.begin("e", 4, 0.0, 2.9) && desk.begin("e", 4, 0.0, 3.1), "until that has ended");
    desk.heard(1, 99.0);
    desk.forget();
    check(desk.begin("f", 0, 0.0, 0.0), "forgotten with its HUD");
}

// A way that a part goes along.
void ways()
{
    Animation way;
    double    x = 0.0, y = 0.0, turn = 0.0;
    check(!way.along(0.5, x, y, turn), "no way without a point");
    way.seconds = 2.0;
    way.add(Stop{ 0.0, 0.0, 0.0 });
    way.add(Stop{ 2.0, 100.0, 0.0 });
    way.add(Stop{ 1.0, 50.0, 40.0 });
    check(way.along(0.0, x, y, turn) && x == 0.0 && y == 0.0, "it begins at the first point");
    check(way.along(1.0, x, y, turn) && std::fabs(x - 50.0) < 1.0e-6 && std::fabs(y - 40.0) < 1.0e-6, "it goes through the one in the middle, though that was said last");
    check(std::fabs(turn) < 1.0e-6, "at its top it looks to the right");
    check(way.along(0.5, x, y, turn) && y > 20.0 && y < 40.0 && turn > 0.0, "bent, and downwards on the screen");
    check(way.along(9.0, x, y, turn) && x == 100.0, "and stays at the last");
    double before = -1.0;
    bool   smooth = true;
    for (int i = 0; i <= 200; ++i)
    {
        way.along(i / 100.0, x, y, turn);
        smooth = smooth && x > before - 1.0e-9 && (i == 0 || x - before < 1.5);
        before = x;
    }
    check(smooth, "without a leap");
    Pose pose;
    way.turns = true;
    pose.join(way, 1.0);
    check(pose.offsetX > 49.0 && pose.rotation < 1.0e-6 && pose.reveal == 1.0 && pose.draw == 1.0 && pose.shine == 0.0, "it moves the part and leaves all the rest");
    Animation wipe;
    wipe.seconds = 1.0;
    wipe.add(Key{ Property::Reveal, 0.0, 0.0, Curve::Linear });
    wipe.add(Key{ Property::Reveal, 1.0, 1.0, Curve::Linear });
    wipe.add(Key{ Property::Shine, 1.0, 1.0, Curve::Linear });
    Pose half;
    half.join(wipe, 0.5);
    check(half.reveal == 0.5 && half.shine == 0.5 && !half.still(), "uncovered by half, with a gleam in its middle");
}

// How good a link is, from what the server says of an installation.
void links()
{
    using namespace dice::hfe;
    command::State state;
    check(command::serves(state, command::PostSatellite) == 100 && command::torn(state) == 0.0f, "a server that says nothing, or a level without one: a clear picture");
    command::PostState dish;
    dish.post = command::PostSatellite;
    dish.total = 1;
    dish.standing = 1;
    dish.health = 80;
    state.posts.push_back(dish);
    check(command::serves(state, command::PostSatellite) == 80 && command::torn(state) == 0.0f, "80 per cent: clear");
    state.posts[0].health = 59;
    check(command::torn(state) == command::kWorn, "below 60: worn");
    state.posts[0].health = 24;
    check(command::torn(state) == 1.0f, "below 25: torn");
    state.posts[0].health = 90;
    state.posts[0].standing = 0;
    check(command::serves(state, command::PostSatellite) == 0 && command::torn(state) == 1.0f, "none of them serves: gone, whatever is left of it");
    check(command::serves(state, command::PostUav) == 100, "the others have nothing to do with it");
    state.posts[0].standing = 1;
    state.jam.camera = true;
    check(command::torn(state) == 1.0f, "a jammer tears the picture of the camera as well");
}

int main()
{
    calculations();
    variables();
    mistakes();
    time();
    templates();
    curves();
    eases();
    animations();
    events();
    book();
    pictures();
    links();
    sounds();
    ways();
    if (!s_failed)
        std::printf("hud extended: all right\n");
    return s_failed ? 1 : 0;
}
