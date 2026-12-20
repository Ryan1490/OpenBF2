// [TEMP] [CHOSEN, not recovered] GasCloudScan against the retail walk, on made-up particle systems. No game file is read.

#include "../BF2/Game/GameLogic/GasCloudScan.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

struct Template
{
    int type;
    int getGasCloudType() const { return type; }
};

int g_templatesRead = 0;

struct System
{
    Template kind;
    const Template* getTemplate() const
    {
        ++g_templatesRead;
        return &kind;
    }
};

typedef dice::hfe::world::GasCloudScan<System> Scan;
typedef std::vector<System*> List;

unsigned int g_seed = 1;
unsigned int draw(unsigned int below)
{
    g_seed = g_seed * 1103515245u + 12345u;
    return ((g_seed >> 8) & 0xFFFFFFu) % below;
}

// One player's walk: the clouds met, in order. `grow` adds a system while the walk is under way, as a hit can.
void retail(List& systems, List& met, System* grow)
{
    for (unsigned int i = 0; i < static_cast<unsigned int>(systems.size()); ++i)
    {
        System* const system = systems[i];
        if (!system->getTemplate()->getGasCloudType())
            continue;
        met.push_back(system);
        if (grow)
            systems.push_back(grow);
        grow = 0;
    }
}

void shared(List& systems, List& met, System* grow)
{
    Scan own;
    Scan& scan = Scan::shared() ? *Scan::shared() : own;
    if (!scan.isOpen())
        scan.open(&systems);
    for (unsigned int i = 0; System* system = scan.cloud(i); ++i)
    {
        met.push_back(system);
        if (grow)
            systems.push_back(grow);
        grow = 0;
    }
}

int g_checks = 0;
void check(bool good, const char* what)
{
    ++g_checks;
    if (good)
        return;
    std::printf("FAILED: %s\n", what);
    std::exit(1);
}

} // namespace

int main()
{
    std::vector<System> made(400);
    for (int round = 0; round < 2000; ++round)
    {
        const unsigned int gasOneIn = 1 + draw(60);
        List left, right;
        for (unsigned int i = draw(300); i > 0; --i)
        {
            System* const system = &made[draw(400)];
            system->kind.type = draw(gasOneIn) ? 0 : 1 + static_cast<int>(draw(2));
            left.push_back(system);
        }
        right = left;

        const dice::hfe::world::SharedGasCloudScan<System> frame;
        for (int player = 0; player < 64; ++player)
        {
            // Between two players, and during a walk, systems can only be added.
            if (!draw(10))
            {
                System* const added = &made[draw(400)];
                left.push_back(added);
                right.push_back(added);
            }
            System* const grow = draw(10) ? 0 : &made[draw(400)];
            List a, b;
            retail(left, a, grow);
            shared(right, b, grow);
            check(a == b, "the same clouds in the same order");
            check(left == right, "the same list afterwards");
        }
    }

    // Outside the loop over the players, each call walks the list again.
    check(Scan::shared() == 0, "no scan is shared outside a frame");
    List systems(1, &made[0]), met;
    made[0].kind.type = 0;
    shared(systems, met, 0);
    made[0].kind.type = 1;
    shared(systems, met, 0);
    check(met.size() == 1, "a call outside a frame sees the list as it is");

    // What the sharing is for: 64 players, 300 systems, no gas.
    List plain(300, &made[1]);
    made[1].kind.type = 0;
    g_templatesRead = 0;
    for (int player = 0; player < 64; ++player)
        retail(plain, met, 0);
    const int before = g_templatesRead;
    g_templatesRead = 0;
    {
        const dice::hfe::world::SharedGasCloudScan<System> frame;
        for (int player = 0; player < 64; ++player)
            shared(plain, met, 0);
    }
    check(before == 64 * 300 && g_templatesRead == 300, "one walk for 64 players");

    // No particle system manager.
    Scan none;
    none.open(0);
    check(none.isOpen() && none.cloud(0) == 0, "no manager, no cloud");

    std::printf("gas_cloud_scan: %d checks, templates read %d -> %d\n", g_checks, before, g_templatesRead);
    return 0;
}
