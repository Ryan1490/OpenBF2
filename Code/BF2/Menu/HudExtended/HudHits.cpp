// [CHOSEN, not recovered] See HudHits.h.
#include "HudHits.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {
namespace hud {
namespace extended {

namespace {

const char* const kHits[] = { "Any", "Bullet", "Burst", "Explosion", "Head", "Fall", "Vehicle" };
const char* const kBlows[] = { "Shake", "Kick", "Drop", "Glitch", "Split", "Ghost", "Flicker", "Dark", "Edge", "Side", "Crack", "Spark", "Blur", "Grey", "Heat", "White" };

bool alike(const std::string& a, const char* b)
{
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i)
        if ((a[i] | 32) != (b[i] | 32))
            return false;
    return i == a.size() && !b[i];
}

template<class T, size_t N> bool named(const std::string& name, const char* const (&names)[N], T& out)
{
    for (size_t i = 0; i < N; ++i)
        if (alike(name, names[i]))
            return out = static_cast<T>(i), true;
    return false;
}

template<size_t N> std::string all(const char* const (&names)[N])
{
    std::string out;
    for (size_t i = 0; i < N; ++i)
        out += std::string(i ? ", " : "") + names[i];
    return out;
}

// From its beginning to its end: there at once, and then less and less.
double left(double gone, double seconds)
{
    if (gone < 0.0 || gone >= seconds || seconds <= 0.0)
        return 0.0;
    const double part = 1.0 - gone / seconds;
    return part * part;
}

} // anonymous namespace

bool        hitNamed(const std::string& name, Hit& out) { return named(name, kHits, out); }
bool        blowNamed(const std::string& name, Blow& out) { return named(name, kBlows, out); }
const char* hitName(Hit hit) { return kHits[static_cast<int>(hit)]; }
std::string hitNames() { return all(kHits); }
std::string blowNames() { return all(kBlows); }

double usualSeconds(Blow blow)
{
    switch (blow)
    {
    case Blow::Crack: return 6.0;
    case Blow::Dark: return 0.7;
    case Blow::Side: return 1.0;
    case Blow::Kick: case Blow::Shake: case Blow::White: return 0.35;
    case Blow::Drop: return 0.7;
    case Blow::Heat: case Blow::Grey: return 1.4;
    default: return 0.6;
    }
}

void Blows::set(Hit hit, Blow blow, double strength, double seconds)
{
    for (Rule& rule : m_rules)
        if (rule.hit == hit && rule.blow == blow)
        {
            rule.strength = strength;
            rule.seconds = seconds;
            return;
        }
    m_rules.push_back(Rule{ hit, blow, strength, seconds });
}

void Blows::forget()
{
    m_rules.clear();
    calm();
}

bool Blows::has(Blow blow) const
{
    return std::any_of(m_rules.begin(), m_rules.end(), [&](const Rule& rule) { return rule.blow == blow && rule.strength > 0.0; });
}

void Blows::note(Hit hit, double lost, bool sided, double side, double now, double yaw)
{
    m_now.erase(std::remove_if(m_now.begin(), m_now.end(), [&](const Now& one) { return now - one.began >= one.seconds || now < one.began; }), m_now.end());
    if (hit == Hit::Bullet)
    {
        m_bullets.push_back(now);
        m_bullets.erase(std::remove_if(m_bullets.begin(), m_bullets.end(), [&](double at) { return now - at > 1.0 || at > now; }), m_bullets.end());
        if (m_bullets.size() >= 3 && std::any_of(m_rules.begin(), m_rules.end(), [](const Rule& rule) { return rule.hit == Hit::Burst; }))
            hit = Hit::Burst;
    }
    // A scratch is felt too, and what takes half of his life is as strong as it gets.
    const double strong = std::min(1.0, 0.35 + 1.3 * std::max(0.0, lost));
    ++m_count;
    bool own = false;
    for (int turn = 0; turn < 2 && !own; ++turn)                    // the lines about Any are for what has none of its own
        for (const Rule& rule : m_rules)
            if (rule.hit == (turn ? Hit::Any : hit) && rule.strength > 0.0)
            {
                own = own || !turn;
                if (m_now.size() < 48)
                    m_now.push_back(Now{ rule.blow, strong * rule.strength, rule.seconds > 0.0 ? rule.seconds : usualSeconds(rule.blow), now, side, sided, m_count, yaw });
            }
}

double Blows::level(Blow blow, double now) const
{
    double out = 0.0;
    for (const Now& one : m_now)
        if (one.blow == blow)
            out = std::max(out, one.strength * left(now - one.began, one.seconds));
    return out;
}

void Blows::push(double now, double& x, double& y) const
{
    x = y = 0.0;
    for (const Now& one : m_now)
    {
        const double gone = now - one.began, there = left(gone, one.seconds) * one.strength;
        if (there <= 0.0)
            continue;
        const double way = one.which * 2.399963;                    // each its own
        if (one.blow == Blow::Shake)
        {
            x += there * 10.0 * std::sin(gone * 78.0 + way);
            y += there * 8.0 * std::cos(gone * 67.0 + way);
        }
        else if (one.blow == Blow::Kick)
        {
            const double turn = one.sided ? one.side * 3.14159265358979323846 / 180.0 : way;
            x -= there * 14.0 * std::sin(turn);
            y += there * 14.0 * std::cos(turn);
        }
        else if (one.blow == Blow::Drop)
            y += there * 34.0 * std::cos(gone * 17.0);
    }
}

std::vector<Blows::Seen> Blows::seen(Blow blow, double now) const
{
    std::vector<Seen> out;
    for (const Now& one : m_now)
        if (one.blow == blow && now >= one.began && now - one.began < one.seconds)
            out.push_back(Seen{ one.strength, now - one.began, one.seconds, one.side, one.sided, one.which, one.yaw });
    return out;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice
