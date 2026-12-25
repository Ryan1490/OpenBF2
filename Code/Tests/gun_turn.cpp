// [CHOSEN, not recovered] docs/hud-extended.md, "A key that turns the gun": Game/GameClient/GunTurn.h without the engine.
#include "../BF2/Game/GameClient/GunTurn.h"

#include <cstdio>

namespace {

int s_checks = 0, s_failed = 0;

void check(bool good, const char* what)
{
    ++s_checks;
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

double wrapped(double angle) { return std::remainder(angle, 360.0); }

// A turret: degrees per second for an input of 1, at most so many, and as far as it goes up and down.
struct Turret { double yaw = 0.0, pitch = 0.0, rate = 40.0, most = 40.0, way = 1.0, low = -8.0, high = 25.0; };

// Seconds until it says that it has ended; the furthest that it went past in `past`.
double turned(Turret& turret, double yaw, double pitch, double& past)
{
    dice::hfe::gunturn::Turn turn;
    const double step = 1.0 / 30.0, first = wrapped(yaw - turret.yaw) >= 0.0 ? 1.0 : -1.0;
    double       time = 0.0;
    past = 0.0;
    turn.begin();
    for (float x = 0.0f, y = 0.0f; time < 30.0 && turn.step(wrapped(yaw - turret.yaw), pitch - turret.pitch, step, 0.0, x, y); time += step)
    {
        const auto speed = [&](float input) { return (std::max)(-turret.most, (std::min)(turret.most, turret.way * input * turret.rate)); };
        turret.yaw = wrapped(turret.yaw + speed(x) * step);
        turret.pitch = (std::max)(turret.low, (std::min)(turret.high, turret.pitch + speed(y) * step));
        past = (std::max)(past, -first * wrapped(yaw - turret.yaw));
    }
    return time;
}

} // anonymous namespace

int main()
{
    double past = 0.0;
    {
        Turret       tank;
        const double time = turned(tank, 100.0, 5.0, past);
        check(std::fabs(wrapped(100.0 - tank.yaw)) < 1.0 && std::fabs(5.0 - tank.pitch) < 1.0, "a tank gets to a contact on its right");
        check(time > 2.4 && time < 6.5, "no faster than its turret turns, and not much slower");
        check(past < 4.0, "without going far past it");
    }
    {
        Turret tank;
        tank.yaw = 170.0;
        turned(tank, -170.0, 0.0, past);
        check(std::fabs(wrapped(-170.0 - tank.yaw)) < 1.0 && past < 4.0, "the short way round, over the back");
    }
    {
        Turret gun;
        gun.rate = 4.0;
        gun.most = 12.0;
        const double time = turned(gun, -60.0, 10.0, past);
        check(std::fabs(wrapped(-60.0 - gun.yaw)) < 1.0 && time < 14.0, "a slow gun that takes much of the mouse");
    }
    {
        Turret quick;
        quick.rate = 400.0;
        quick.most = 300.0;
        turned(quick, 90.0, 12.0, past);
        check(std::fabs(wrapped(90.0 - quick.yaw)) < 1.0 && std::fabs(12.0 - quick.pitch) < 1.0, "a quick one that takes little");
    }
    {
        Turret other;
        other.way = -1.0;
        turned(other, 45.0, 8.0, past);
        check(std::fabs(wrapped(45.0 - other.yaw)) < 1.0 && std::fabs(8.0 - other.pitch) < 1.0, "one that turns the other way");
    }
    {
        Turret fixed;
        fixed.rate = 0.0;
        check(turned(fixed, 45.0, 0.0, past) < 2.0, "a gun that does not turn: it gives up soon");
        Turret low;
        const double time = turned(low, 30.0, 60.0, past);
        check(std::fabs(wrapped(30.0 - low.yaw)) < 1.0 && time < 8.0, "a plane too high for it: it points below it, and ends");
    }
    {
        dice::hfe::gunturn::Turn turn;
        float x = 0.0f, y = 0.0f;
        check(!turn.step(10.0, 0.0, 0.03, 0.0, x, y), "nobody has asked for it");
        turn.begin();
        check(turn.step(10.0, 0.0, 0.03, 0.0, x, y) && x != 0.0f && turn.on(), "it begins");
        check(!turn.step(10.0, 0.0, 0.03, 3.0, x, y) && !turn.on(), "he takes the mouse: it is his again");
    }
    std::printf("gun turn: %d checks, %d failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
