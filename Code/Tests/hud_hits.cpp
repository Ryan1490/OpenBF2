// What a blow does to the HUD, without the engine: docs/hud-extended.md, "When he is hit".
#include "../BF2/Menu/HudExtended/HudAlerts.h"
#include "../BF2/Menu/HudExtended/HudHits.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace dice::hfe::hud::extended;

namespace {
int s_failed = 0;
void check(bool right, const std::string& what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("hud hits: %s\n", what.c_str());
}
}

int main()
{
    Hit  hit = Hit::Any;
    Blow blow = Blow::Shake;
    check(hitNamed("explosion", hit) && hit == Hit::Explosion && !hitNamed("explos", hit) && !hitNamed("", hit), "kinds by their names");
    check(blowNamed("CRACK", blow) && blow == Blow::Crack && !blowNamed("cracks", blow), "and effects");
    check(hitNames().find("Fall") != std::string::npos && blowNames().find("Spark") != std::string::npos, "all of them for a complaint");

    Blows blows;
    double x = 1.0, y = 1.0;
    blows.note(Hit::Bullet, 0.5, true, 90.0, 1.0);
    blows.push(1.01, x, y);
    check(!blows.any() && x == 0.0 && y == 0.0 && blows.level(Blow::Glitch, 1.01) == 0.0, "without a line of the mod nothing happens");

    blows.set(Hit::Any, Blow::Shake, 1.0, 0.0);
    blows.set(Hit::Bullet, Blow::Kick, 1.0, 0.0);
    blows.set(Hit::Explosion, Blow::Glitch, 1.0, 2.0);
    check(blows.any() && blows.has(Blow::Kick) && !blows.has(Blow::Crack), "what the lines are about");
    blows.note(Hit::Bullet, 0.5, true, 90.0, 10.0);
    blows.push(10.0, x, y);
    check(x < -5.0 && std::fabs(y) < 0.01, "a shot from the right pushes to the left, and the lines about Any are not for it");
    blows.push(10.36, x, y);
    check(x == 0.0 && y == 0.0, "and it is over");

    blows.note(Hit::Fall, 0.1, false, 0.0, 20.0);
    bool moved = false;
    for (double t = 20.0; t < 20.3; t += 0.01)
    {
        blows.push(t, x, y);
        moved = moved || std::fabs(x) > 1.0;
        check(std::fabs(x) <= 10.0 && std::fabs(y) <= 10.0, "it shakes no farther than it may");
    }
    check(moved, "what has no line of its own takes those about Any");

    blows.note(Hit::Explosion, 1.0, false, 0.0, 30.0);
    check(std::fabs(blows.level(Blow::Glitch, 30.0) - 1.0) < 1.0e-9, "what costs all is as strong as its line says");
    check(blows.level(Blow::Glitch, 31.0) < 0.5 && blows.level(Blow::Glitch, 31.0) > 0.0 && blows.level(Blow::Glitch, 32.0) == 0.0, "less and less, for as long as its line says");
    blows.note(Hit::Explosion, 0.0, false, 0.0, 40.0);
    check(blows.level(Blow::Glitch, 40.0) > 0.3 && blows.level(Blow::Glitch, 40.0) < 0.4, "a scratch is felt less");

    blows.set(Hit::Burst, Blow::Split, 0.5, 1.0);
    blows.note(Hit::Bullet, 0.1, false, 0.0, 50.0);
    blows.note(Hit::Bullet, 0.1, false, 0.0, 50.2);
    check(blows.level(Blow::Split, 50.2) == 0.0, "two bullets are two bullets");
    blows.note(Hit::Bullet, 0.1, false, 0.0, 50.4);
    check(blows.level(Blow::Split, 50.4) > 0.0, "three within a second are a burst");
    blows.note(Hit::Bullet, 0.1, false, 0.0, 60.0);
    check(blows.level(Blow::Split, 60.0) == 0.0, "one a long time after is not");

    blows.set(Hit::Any, Blow::Crack, 1.0, 5.0);
    blows.note(Hit::Head, 0.9, true, -45.0, 70.0);
    const auto seen = blows.seen(Blow::Crack, 71.0);
    check(seen.size() == 1 && seen[0].sided && seen[0].side == -45.0 && std::fabs(seen[0].gone - 1.0) < 1.0e-9, "what is drawn knows since when and from where");
    check(blows.seen(Blow::Crack, 75.1).empty(), "and when it is over");
    for (int i = 0; i < 1000; ++i)
        blows.note(Hit::Head, 0.5, false, 0.0, 80.0 + i * 0.001);
    check(blows.seen(Blow::Crack, 81.0).size() <= 48, "a thousand blows at once stay few");
    blows.calm();
    check(blows.any() && blows.seen(Blow::Crack, 81.0).empty(), "a new life begins without them, the lines stay");
    blows.forget();
    check(!blows.any(), "forgotten with their HUD");

    // One warning at a time, the gravest.
    Alerts alerts;
    const int fuel = alerts.add(10), missile = alerts.add(90), hull = alerts.add(90);
    check(alerts.choose(0.0) == -1, "none is true");
    alerts.is(fuel, true, 1.0);
    check(alerts.choose(1.0) == fuel && alerts.turns() == 1, "the only one");
    alerts.is(missile, true, 2.0);
    check(alerts.choose(2.0) == missile && alerts.count() == 2, "a graver one goes before it at once");
    alerts.is(hull, true, 3.0);
    check(alerts.choose(3.0) == missile, "one as grave waits");
    alerts.is(missile, false, 4.0);
    check(alerts.choose(4.0) == hull, "then it is its turn");
    alerts.is(hull, false, 4.1);
    check(alerts.choose(4.1) == fuel, "and the least grave after all of them");
    alerts.is(fuel, false, 4.2);
    check(alerts.choose(4.2) == fuel && alerts.choose(4.89) == fuel && alerts.choose(4.95) == -1, "one that is over can still be read for a moment");
    alerts.is(fuel, true, 9.0);
    check(alerts.choose(9.0) == fuel, "and again");
    alerts.calm();
    check(alerts.count() == 0 && alerts.choose(20.0) == -1 && alerts.size() == 3, "a new round begins without them, the lines stay");

    if (!s_failed)
        std::printf("hud hits: all right\n");
    return s_failed != 0;
}
