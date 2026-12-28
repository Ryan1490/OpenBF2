// [CHOSEN, not recovered] See EffectVeil.h.
#include "EffectVeil.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace effects {

namespace {

const int   kSamples = 48;              // of each source
const float kStep = 0.1f;               // seconds
const float kLongest = 40.0f;
const int   kParts = 4;                 // the sources that hide most

float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
float graph(const float g[4], float t) { return clamp01(((g[0] * t + g[1]) * t + g[2]) * t + g[3]); }

// The same numbers on every computer.
class Chance
{
public:
    explicit Chance(unsigned seed) : m_state(seed * 2654435761u + 12345u) {}
    float next() { m_state = m_state * 1664525u + 1013904223u; return (m_state >> 8) / 16777216.0f; }
    float either() { return 2.0f * next() - 1.0f; }

private:
    unsigned m_state;
};

struct Grain
{
    float at[3], way[3], born, life, size;      // size: by how much it is larger than the others
    float blown;                        // seconds of the wind
    float many;                         // that it stands for
};

void turn(float v[3], int axis, float degrees)
{
    const float a = degrees * 0.0174532925f, c = std::cos(a), s = std::sin(a);
    const int   u = (axis + 1) % 3, w = (axis + 2) % 3;
    const float x = v[u], y = v[w];
    v[u] = x * c - y * s;
    v[w] = x * s + y * c;
}

float bornIn(const Cards& c, float whole) { return c.time > 0.0f && !c.again ? c.time : (std::max)(whole - c.delay, 0.0f); }

Grain born(const Cards& c, float whole, float each, float when, Chance& chance)
{
    Grain g = Grain();
    g.born = when;
    g.many = each;
    g.life = (std::max)(c.life + chance.next() * c.moreLife, 0.05f);
    g.size = chance.next() * c.moreSize;
    for (int k = 0; k < 3; ++k) g.way[k] = c.ahead[k];
    if (c.shape == Cards::Standard)
    {
        float v[3], length = 0.0f;
        do { length = 0.0f; for (int k = 0; k < 3; ++k) { v[k] = chance.either(); length += v[k] * v[k]; } } while (length > 1.0f);
        for (int k = 0; k < 3; ++k) g.at[k] = v[k] * c.wide[k];
    }
    else
    {
        for (int k = 0; k < 3; ++k) g.at[k] = c.least[k] + chance.next() * (c.most[k] - c.least[k]);
        if (c.shape != Cards::Box)
        {
            const int   axis = c.wide[1] > c.wide[0] ? c.wide[2] > c.wide[1] ? 2 : 1 : c.wide[2] > c.wide[0] ? 2 : 0;       // round the longest
            const float a = 6.2831853f * chance.next(), turns[2] = { std::cos(a), std::sin(a) };
            g.at[(axis + 1) % 3] *= turns[0];
            g.at[(axis + 2) % 3] *= turns[1];
            if (c.shape == Cards::Radial)
            {
                g.way[axis] = 0.0f;
                g.way[(axis + 1) % 3] = turns[0];
                g.way[(axis + 2) % 3] = turns[1];
            }
        }
    }
    float length = std::sqrt(g.way[0] * g.way[0] + g.way[1] * g.way[1] + g.way[2] * g.way[2]);
    for (int axis = 0; axis < 3; ++axis) turn(g.way, axis, chance.either() * c.aside[axis]);
    for (int k = 0; k < 3; ++k) g.at[k] += c.from[k];
    const float in = bornIn(c, whole), speed = (c.speed - chance.next() * c.lessSpeed) * graph(c.speeds, in > 0.0f ? clamp01((when - c.delay) / in) : 0.0f);
    for (int k = 0; k < 3; ++k) g.way[k] *= length > 0.0f ? speed / length : 0.0f;
    return g;
}

// As the renderer moves them (ParticleInstanceType0Update.inl): the air brakes by the square of the speed.
void move(const Cards& c, Grain& g, float age, bool level)
{
    const float t = clamp01(age / g.life), drag = graph(c.brakes, t) * c.brake * kStep, pull = graph(c.pulls, t) * c.pull * kStep;
    const float speed = std::sqrt(g.way[0] * g.way[0] + g.way[1] * g.way[1] + g.way[2] * g.way[2]), left = 1.0f / (1.0f + drag * speed);
    for (int k = 0; k < 3; ++k) g.way[k] *= left;
    g.way[level ? 2 : 1] += pull;
    for (int k = 0; k < 3; ++k) g.at[k] += g.way[k] * kStep;
    if (!level && g.at[1] < 0.0f) g.at[1] = 0.0f;
    // What the wind takes along: as much as the air has brought to rest.
    g.blown += c.wind * clamp01(8.0f * graph(c.brakes, t) * c.brake) * kStep;
}

std::vector<Puff> puffsOf(const Cards& c, float whole, float each, bool level, unsigned seed)
{
    std::vector<Puff> out;
    const float       in = bornIn(c, whole);
    float             flowing = (std::max)(c.frequency, 0.0f) * in, thrown = 0.0f;
    for (int i = 0; i < c.bursts; ++i) thrown += c.burst[i].many;
    const float all = flowing + thrown;
    if (!(all > 0.0f) || !(c.size > 0.0f) || !(c.solid > 0.0f))
        return out;
    Chance             chance(seed);
    std::vector<Grain> grains;
    const int          many = all < kSamples ? (std::max)(static_cast<int>(all + 0.5f), 1) : kSamples;
    for (int i = 0; i < many; ++i)
    {
        float at = (i + 0.5f) / many * all, when = c.delay;
        if (at < flowing) when += at / flowing * in;
        else
        {
            at -= flowing;
            int k = 0;
            while (k + 1 < c.bursts && at >= c.burst[k].many) at -= c.burst[k++].many;
            when += c.burst[k].at;
        }
        grains.push_back(born(c, whole, all / many, when, chance));
    }
    const float end = (std::min)(c.delay + (std::max)(in, c.bursts ? c.burst[c.bursts - 1].at : 0.0f) + c.life + c.moreLife, kLongest);
    const int   steps = static_cast<int>(end / kStep) + 1, by = (std::max)(static_cast<int>(each / kStep + 0.5f), 1);
    float       deepest = 0.0f;
    for (int step = 0; step <= steps; ++step)
    {
        const float now = step * kStep;
        double      sum = 0.0, middle[3] = { 0.0, 0.0, 0.0 }, square = 0.0, sizes = 0.0, blown = 0.0;
        for (const Grain& g : grains)
        {
            const float age = now - g.born;
            if (age < 0.0f || age > g.life)
                continue;
            const float t = age / g.life, size = c.size * (c.sizePoints ? effectCurve(c.sizeCurve, c.sizePoints, t) : graph(c.sizes, t)) + g.size;
            const float covers = (c.coverPoints ? effectCurve(c.coverCurve, c.coverPoints, t) : graph(c.covers, t)) * c.solid;
            const double much = 4.0 * covers * size * size * g.many;
            sum += much;
            for (int k = 0; k < 3; ++k) { middle[k] += much * g.at[k]; square += much * g.at[k] * g.at[k]; }
            sizes += much * size;
            blown += much * g.blown;
        }
        if (step % by == 0)
        {
            Puff puff = Puff();
            if (sum > 1.0e-6)
            {
                for (int k = 0; k < 3; ++k) { middle[k] /= sum; square -= sum * middle[k] * middle[k]; puff.at[k] = static_cast<float>(middle[k]); }
                puff.radius = static_cast<float>(std::sqrt((std::max)(square / sum, 0.0) * 7.0 / 3.0) + 0.6 * sizes / sum);
                puff.depth = static_cast<float>(2.5 * sum / (3.14159265 * puff.radius * puff.radius));
                puff.blown = static_cast<float>(blown / sum);
                deepest = (std::max)(deepest, puff.radius > 0.6f ? puff.depth : 0.0f);
            }
            out.push_back(puff);
        }
        for (Grain& g : grains)
            if (now >= g.born && now - g.born <= g.life) move(c, g, now - g.born, level);
    }
    if (deepest < 0.35f)                                        // three quarters of what is behind it are left at its best
        out.clear();
    while (!out.empty() && out.back().depth < 0.05f) out.pop_back();
    return out;
}

float worth(const std::vector<Puff>& puffs)
{
    float sum = 0.0f;
    for (const Puff& puff : puffs) sum += (std::min)(puff.depth, 4.0f) * puff.radius * puff.radius;
    return sum;
}

} // namespace

float Veil::lasts() const
{
    std::size_t most = 0;
    for (const std::vector<Puff>& part : parts) most = (std::max)(most, part.size());
    return most * each;
}

Puff Veil::puff(std::size_t part, float seconds) const
{
    const std::vector<Puff>& puffs = parts[part];
    const Puff               none = Puff();
    if (!(seconds >= 0.0f))
        return none;
    const float       at = seconds / each;
    const std::size_t first = static_cast<std::size_t>(at);
    if (first >= puffs.size())
        return none;
    const Puff &a = puffs[first], &b = first + 1 < puffs.size() ? puffs[first + 1] : a;
    if (!(a.depth > 0.0f)) return a;
    if (!(b.depth > 0.0f)) return a;
    const float share = at - first;
    Puff        out;
    for (int k = 0; k < 3; ++k) out.at[k] = a.at[k] + (b.at[k] - a.at[k]) * share;
    out.radius = a.radius + (b.radius - a.radius) * share;
    out.depth = a.depth + ((first + 1 < puffs.size() ? b.depth : 0.0f) - a.depth) * share;
    out.blown = a.blown + (b.blown - a.blown) * share;
    return out;
}

Veil veilOf(const std::vector<Cards>& all, float whole, bool level)
{
    Veil veil;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        std::vector<Puff> puffs = puffsOf(all[i], whole, veil.each, level, static_cast<unsigned>(i) + 1u);
        if (!puffs.empty()) veil.parts.push_back(puffs);
    }
    std::sort(veil.parts.begin(), veil.parts.end(), [](const std::vector<Puff>& a, const std::vector<Puff>& b) { return worth(a) > worth(b); });
    if (veil.parts.size() > static_cast<std::size_t>(kParts)) veil.parts.resize(kParts);
    return veil;
}

Veil veilOf(float radius, float thick, float thins)
{
    Veil              veil;
    std::vector<Puff> puffs;
    const float       grows = (std::min)(0.4f, 0.5f * thick);
    for (float t = 0.0f; t < thick + thins && t < kLongest; t += veil.each)
    {
        Puff puff = Puff();
        puff.radius = radius * (0.4f + 0.6f * clamp01((t + 0.1f) / grows));
        puff.at[1] = 0.3f * puff.radius;
        puff.depth = 6.0f * (t <= thick ? 1.0f : 1.0f - (t - thick) / thins);
        puffs.push_back(puff);
    }
    if (!puffs.empty()) veil.parts.push_back(puffs);
    return veil;
}

float depthAlong(const float a[3], const float b[3], const float middle[3], float radius, float depth)
{
    const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, o[3] = { middle[0] - a[0], middle[1] - a[1], middle[2] - a[2] };
    const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(radius > 0.0f) || !(length > 0.001f))
        return 0.0f;
    const float closest = (o[0] * d[0] + o[1] * d[1] + o[2] * d[2]) / length;           // where the way comes closest to the middle
    const float half2 = radius * radius - (o[0] * o[0] + o[1] * o[1] + o[2] * o[2] - closest * closest);
    if (!(half2 > 0.0f))
        return 0.0f;
    const float half = std::sqrt(half2), from = (std::max)(-closest, -half), to = (std::min)(length - closest, half);
    if (!(to > from))
        return 0.0f;
    return depth * 0.75f / radius * (half2 * (to - from) - (to * to * to - from * from * from) / 3.0f) / (radius * radius);
}

} // namespace effects
} // namespace hfe
} // namespace dice
