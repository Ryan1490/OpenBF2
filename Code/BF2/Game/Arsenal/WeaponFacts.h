// [CHOSEN, not recovered] docs/arsenal.md. What a weapon does, in numbers that a player can compare, and how two of them differ. No engine:
// Code/Tests/weapon_facts.cpp. WeaponReader.h reads them from the templates of the mod.
#ifndef GAME_ARSENAL_WEAPONFACTS_H
#define GAME_ARSENAL_WEAPONFACTS_H

#include <vector>

namespace dice {
namespace hfe {
namespace arsenal {

enum Fact
{
    Damage,                     // hit points that a shot takes from the body of a soldier nearby, all its pellets together
    Shots,                      // until he falls
    Blast, Radius,              // of what bursts: hit points in its middle; metres
    Rate,                       // shots in a minute
    Standing, Aimed,            // centimetres beside the middle at 100 metres, for who stands still: most shots lie nearer
    Moving,                     // likewise, for who runs without aiming
    Recoil,                     // of the mod's own measure
    Speed,                      // metres in a second
    AimTime,                    // seconds until he looks through the sights
    Magazine,                   // shots in one, of a weapon that has more than one there
    Magazines,                  // how many he carries, the one in the weapon with them; shots, for what has one in each
    Reload,                     // seconds
    Noise,                      // metres to which bots hear it
    FactCount
};

enum Mode { Single = 1, Burst = 2, Automatic = 4 };

// What it is: a number means something else for each, and is told in other words (the text "fact.speed.thrown" where there is one).
enum Sort { Gun, Launcher, Thrown, Placed, Blade, SortCount };
const char* sortName(Sort sort);                // "gun", "launcher", "thrown", "placed", "blade"

struct Facts
{
    double value[FactCount];    // negative: it has none
    int    modes = 0;           // of Mode: how it fires; 0: not told
    int    burst = 0;           // shots
    int    pellets = 1;
    Sort   sort = Gun;
    // Damage on the way: whole up to `from` metres, `least` beyond `to`. Without `from` and `to` it stays the same. What bursts: whole up to `from`,
    // nothing beyond Radius.
    double least = 0.0, from = 0.0, to = 0.0;
    double head = 0.0;          // of a shot into the head nearby
    double life = 100.0;        // of a soldier

    Facts() { for (double& one : value) one = -1.0; }
    bool any() const;
    bool bursts() const { return value[Blast] > 0.0; }
};

double damageAt(const Facts& facts, double metres);         // of what bursts: that far from its middle
int    shotsAt(const Facts& facts, double metres);          // 0: he does not fall
bool   lessIsBetter(Fact fact);

// The worst and the best of the weapons that one can have here: any mod has its own.
struct Scale
{
    double low[FactCount], high[FactCount];

    Scale() { for (int i = 0; i < FactCount; ++i) low[i] = high[i] = -1.0; }
    void   add(const Facts& facts);
    double part(Fact fact, double value) const;             // 0 to 1, more is better; never quite nothing
};

struct Row
{
    Fact   fact;
    double before, after;       // negative: it has none
    double partBefore, partAfter;
    int    better;              // 1, 0 or -1
};
std::vector<Row> rows(const Facts& before, const Facts& after, const Scale& scale);

// The damage by the distance, as straight pieces from 0 to 1 across and up. `reach` metres and `top` hit points are the ends of the picture.
struct Piece { double x0, y0, x1, y1; };
std::vector<Piece> curve(const Facts& facts, double reach, double top);
double reachOf(const Facts& one, const Facts& other);       // a round number of metres that shows how both lose
double topOf(const Facts& one, const Facts& other);

} // namespace arsenal
} // namespace hfe
} // namespace dice

#endif // GAME_ARSENAL_WEAPONFACTS_H
