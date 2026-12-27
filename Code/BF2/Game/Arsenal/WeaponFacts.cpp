// [CHOSEN, not recovered] See WeaponFacts.h.
#include "WeaponFacts.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace arsenal {

namespace {

const double kLeast = 0.06;                 // of a bar: the worst weapon has one, too

bool same(double a, double b) { return std::fabs(a - b) <= 0.0005 * (std::max)(1.0, (std::max)(std::fabs(a), std::fabs(b))); }

} // anonymous namespace

bool Facts::any() const
{
    return std::any_of(value, value + FactCount, [](double one) { return one >= 0.0; });
}

double damageAt(const Facts& facts, double metres)
{
    if (facts.bursts())
    {
        const double radius = facts.value[Radius];
        return metres <= facts.from ? facts.value[Blast] : radius <= facts.from ? 0.0 : facts.value[Blast] * (std::max)(0.0, (radius - metres) / (radius - facts.from));
    }
    const double whole = (std::max)(0.0, facts.value[Damage]);
    if (facts.from <= 0.0 || facts.least >= whole || metres <= facts.from)
        return whole;
    if (metres >= facts.to || facts.to <= facts.from)
        return facts.least;
    return whole - (whole - facts.least) * (metres - facts.from) / (facts.to - facts.from);
}

int shotsAt(const Facts& facts, double metres)
{
    const double damage = damageAt(facts, metres);
    return damage < 0.05 ? 0 : static_cast<int>(std::ceil(facts.life / damage - 0.0001));
}

bool lessIsBetter(Fact fact)
{
    return fact == Shots || fact == Standing || fact == Aimed || fact == Moving || fact == Recoil || fact == AimTime || fact == Reload || fact == Noise;
}

void Scale::add(const Facts& facts)
{
    for (int i = 0; i < FactCount; ++i)
    {
        const double one = facts.value[i];
        if (one < 0.0)
            continue;
        low[i] = low[i] < 0.0 ? one : (std::min)(low[i], one);
        high[i] = (std::max)(high[i], one);
    }
}

double Scale::part(Fact fact, double value) const
{
    if (value < 0.0)
        return 0.0;
    const double from = low[fact], to = high[fact];
    if (from < 0.0 || same(from, to))
        return 0.5;                         // nothing to compare it with
    const double share = (std::max)(0.0, (std::min)(1.0, (value - from) / (to - from)));
    return kLeast + (1.0 - kLeast) * (lessIsBetter(fact) ? 1.0 - share : share);
}

const char* sortName(Sort sort)
{
    static const char* const kNames[SortCount] = { "gun", "launcher", "thrown", "placed", "blade" };
    return kNames[sort];
}

std::vector<Row> rows(const Facts& before, const Facts& after, const Scale& scale)
{
    std::vector<Row> all;
    for (int i = 0; i < FactCount; ++i)
    {
        const Fact fact = static_cast<Fact>(i);
        const double a = before.value[i], b = after.value[i];
        if (a < 0.0 && b < 0.0)
            continue;
        // Many mods let the first shot of every rifle go exactly where it is aimed: that says nothing about one of them.
        if ((fact == Standing || fact == Aimed || fact == Moving) && (std::max)(a, b) < 0.05)
            continue;
        Row row = { fact, a, b, scale.part(fact, a), scale.part(fact, b), 0 };
        if (a >= 0.0 && b >= 0.0 && !same(a, b))
            row.better = (b > a) != lessIsBetter(fact) ? 1 : -1;
        all.push_back(row);
    }
    return all;
}

std::vector<Piece> curve(const Facts& facts, double reach, double top)
{
    std::vector<Piece> pieces;
    const bool bursts = facts.bursts();
    if (reach <= 0.0 || top <= 0.0 || (!bursts && facts.value[Damage] <= 0.0))
        return pieces;
    std::vector<double> at(1, 0.0);
    if (bursts)
        at.push_back(facts.from), at.push_back(facts.value[Radius]);
    else if (facts.from > 0.0 && facts.to > facts.from && facts.least < facts.value[Damage])
        at.push_back(facts.from), at.push_back(facts.to);
    at.push_back(reach);
    for (std::size_t i = 1; i < at.size(); ++i)
    {
        const double from = (std::min)(at[i - 1], reach), to = (std::min)(at[i], reach);
        if (to - from < 0.0001 * reach)
            continue;
        const Piece piece = { from / reach, (std::min)(1.0, damageAt(facts, from) / top), to / reach, (std::min)(1.0, damageAt(facts, to) / top) };
        pieces.push_back(piece);
    }
    return pieces;
}

double reachOf(const Facts& one, const Facts& other)
{
    double most = 0.0;
    for (const Facts* const facts : { &one, &other })
        most = (std::max)(most, facts->bursts() ? 1.25 * facts->value[Radius] : facts->from > 0.0 && facts->least < facts->value[Damage] ? 1.15 * facts->to : 0.0);
    if (most <= 0.0)
        most = 300.0;
    for (const double round : { 5.0, 10.0, 20.0, 50.0, 100.0, 150.0, 200.0, 300.0, 400.0, 500.0, 750.0, 1000.0, 1500.0 })
        if (most <= round)
            return round;
    return 2000.0;
}

double topOf(const Facts& one, const Facts& other)
{
    const double most = (std::max)(damageAt(one, 0.0), damageAt(other, 0.0));
    for (const double round : { 20.0, 40.0, 60.0, 100.0, 150.0, 200.0, 300.0, 500.0, 1000.0 })
        if (most <= round)
            return round;
    return 1.1 * most;
}

} // namespace arsenal
} // namespace hfe
} // namespace dice
