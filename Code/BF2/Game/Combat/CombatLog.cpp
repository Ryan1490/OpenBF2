// [CHOSEN, not recovered] See CombatLog.h.
#include "CombatLog.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace dice {
namespace hfe {
namespace combat {

namespace {

const double kSeconds = 1.4, kFades = 0.45;         // that a number is there; at the end of it, it fades
const double kGoesOn = 3.0;                         // a sum is there, and grows, as long as the next hit comes within
const std::size_t kMost = 24;                       // numbers at a time: a burst into a crowd
const double kHolds = 0.35, kAdds = 1.0;            // of the own life: the lost part stays; hits so close are one number
const float  kRunsOut = 0.9f;                       // of the whole bar in a second

int whole(float value) { return static_cast<int>(std::floor(value + 0.5f)); }

} // anonymous namespace

void Log::hit(const Hit& hit)
{
    if (hit.by < 0 || hit.to < 0 || hit.by == hit.to || !(hit.damage > 0.0f))
        return;
    Fight& fight = m_fights[std::make_pair(hit.by, hit.to)];
    if (!fight.hits)
        fight.first = hit.at;
    fight.damage += hit.damage;
    ++fight.hits;
    fight.heads += hit.flags & Head ? 1 : 0;
    fight.shots.push_back((std::max)(1, whole(hit.damage)));
    if (fight.shots.size() > kShots)
        fight.shots.erase(fight.shots.begin());
    fight.last = hit.at;
    fight.metres = hit.metres;
    fight.weapon = hit.weapon;
}

Fight Log::between(int by, int to) const
{
    const auto found = m_fights.find(std::make_pair(by, to));
    return found == m_fights.end() ? Fight() : found->second;
}

void Log::lives(int player)
{
    for (auto it = m_fights.begin(); it != m_fights.end();)
        it = it->first.second == player ? m_fights.erase(it) : std::next(it);
}

void Log::leaves(int player)
{
    for (auto it = m_fights.begin(); it != m_fights.end();)
        it = it->first.first == player || it->first.second == player ? m_fights.erase(it) : std::next(it);
}

Show showNamed(const std::string& name) { return name == "never" ? Show::Never : name == "each" ? Show::Each : Show::Total; }

float Numbers::seen(const Number& number, double now)
{
    const double left = number.stays - (now - number.last);
    return static_cast<float>((std::max)(0.0, (std::min)(1.0, left / kFades)));
}

void Numbers::add(const Hit& hit, Show show, bool placed)
{
    if (show == Show::Never || !(hit.damage > 0.0f))
        return;
    if (show == Show::Total)
        for (Number& one : m_all)
            if ((hit.to >= 0 ? one.to == hit.to : one.to < 0 && one.thing == hit.thing) && !(one.flags & Kills) && hit.at - one.last <= kGoesOn)
            {
                one.thing = hit.thing;      // the same man, in his car or out of it
                one.stays = hit.flags & Kills ? kSeconds : kGoesOn;
                const float sum = static_cast<float>(one.amount) + one.rest + hit.damage;
                one.amount = (std::max)(1, whole(sum));
                one.rest = sum - static_cast<float>(one.amount);
                one.flags = (one.flags & ~Head) | hit.flags;
                one.last = hit.at;
                one.placed = placed;
                one.x = hit.x;
                one.y = hit.y;
                one.z = hit.z;
                return;
            }
    Number one;
    one.to = hit.to;
    one.thing = hit.thing;
    one.amount = (std::max)(1, whole(hit.damage));
    one.rest = hit.damage - static_cast<float>(one.amount);
    one.flags = hit.flags;
    one.begun = one.last = hit.at;
    one.stays = show == Show::Total && !(hit.flags & Kills) ? kGoesOn : kSeconds;
    one.x = hit.x;
    one.y = hit.y;
    one.z = hit.z;
    one.placed = placed;
    m_all.push_back(one);
    if (m_all.size() > kMost)
        m_all.erase(m_all.begin());
    rank();
}

void Numbers::step(double now)
{
    const std::size_t before = m_all.size();
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [now](const Number& one) { return now - one.last >= one.stays || now < one.last - 1.0; }), m_all.end());
    if (m_all.size() != before)
        rank();
}

void Numbers::rank()
{
    for (std::size_t i = 0; i < m_all.size(); ++i)
    {
        m_all[i].above = 0;
        for (std::size_t j = i + 1; j < m_all.size(); ++j)
            m_all[i].above += m_all[j].thing == m_all[i].thing && m_all[j].placed == m_all[i].placed;
    }
}

int worth(int flags) { return flags & Kills ? 3 : flags & Head ? 2 : flags & Machine ? 1 : 0; }

std::string soundFor(int flags, const std::function<bool(const char*)>& has)
{
    const struct { bool fits; const char* name; } all[] = {
        { (flags & Kills) != 0, "KillIndication" }, { (flags & Head) != 0, "HeadshotIndication" }, { (flags & Machine) != 0, "VehicleIndication" }, { true, "HitIndication" } };
    for (const auto& one : all)
        if (one.fits && has(one.name))
            return one.name;
    return std::string();
}

std::string soundOf(const std::string& command)
{
    std::istringstream words(command);
    std::string what, name;
    words >> what >> name;
    std::transform(what.begin(), what.end(), what.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return what == "sound.playsound" ? name : std::string();
}

void Loss::step(float life, double now)
{
    life = (std::max)(0.0f, (std::min)(1.0f, life));
    const float seconds = static_cast<float>((std::max)(0.0, (std::min)(now - m_now, 0.25)));
    m_now = now;
    if (life < m_life - 0.0005f)
    {
        if (now - m_at > kAdds)
            m_amount = 0.0f;
        m_amount += m_life - life;
        m_at = now;
    }
    m_life = life;
    if (m_late <= life)
        m_late = life;                      // healed: nothing is lost any more
    else if (now - m_at >= kHolds)
        m_late = (std::max)(life, m_late - kRunsOut * seconds);
}

float Loss::lost(double now) const { return now - m_at < kSeconds ? m_amount : 0.0f; }

float Loss::seen(double now) const { return static_cast<float>((std::max)(0.0, (std::min)(1.0, (kSeconds - (now - m_at)) / kFades))); }

Look lookNamed(const std::string& name) { return name == "never" ? Look::Never : name == "auto" ? Look::Auto : Look::Key; }

namespace {

const double kReads = 3.5;                  // seconds that the page of the spawn waits, so that he can read who it was
const double kStays = 5.0;                  // that it is told, where no page comes
const double kFalls = 1.2;                  // that he sees himself fall before he is taken there

} // anonymous namespace

void Killer::step(double now, int may, Look look, bool down)
{
    if (!m_told)
        return;
    if (m_down && !down)
        m_since = now;                      // no medic came
    m_down = down;
    m_may = may;
    m_look = look;
    if (look == Look::Never || !may)
        m_on = false;
    else if (look == Look::Auto && m_begun < 0.0 && !m_over && now >= m_at + kFalls)
    {
        m_begun = now;
        m_on = true;
    }
    if (m_begun >= 0.0 && may > 0 && now >= m_begun + may)
    {
        m_on = false;
        m_over = true;
    }
}

bool Killer::may() const { return m_told && !m_over && m_may != 0 && m_look != Look::Never; }

bool Killer::press(double now)
{
    if (!may())
        return false;
    if (!m_on && m_begun < 0.0)
        m_begun = now;
    m_on = !m_on;
    return true;
}

bool Killer::shows(double now) const { return m_told && !m_skipped && m_look != Look::Never && (m_on || m_down || now < m_since + kStays); }
bool Killer::holds(double now) const { return m_told && !m_skipped && m_look != Look::Never && (m_on || now < m_at + kReads); }
double Killer::left(double now) const { return m_may < 0 ? -1.0 : m_begun < 0.0 ? m_may : (std::max)(0.0, m_begun + m_may - now); }

} // namespace combat
} // namespace hfe
} // namespace dice
