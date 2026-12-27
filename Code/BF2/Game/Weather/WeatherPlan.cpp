// [CHOSEN, not recovered] docs/weather.md, "What comes in the course of a round"
#include "WeatherPlan.h"

#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace weather {

bool Turn::operator==(const Turn& other) const
{
    return kind == other.kind && ofTickets == other.ofTickets && when == other.when && lasts == other.lasts && again == other.again;
}

// A number of minutes or percent, and nothing behind it.
static bool numberOf(const std::string& word, float most, float& value)
{
    char* end = 0;
    const double number = std::strtod(word.c_str(), &end);
    if (word.empty() || *end || !(number >= 0.0 && number <= most))
        return false;
    value = static_cast<float>(number);
    return true;
}

bool turnOf(const std::vector<std::string>& words, Turn& turn)
{
    Turn one;
    if (words.size() < 2 || words.size() > 4 || words[0].empty())
        return false;
    one.kind = words[0];
    std::string when = words[1];
    one.ofTickets = !when.empty() && when.back() == '%';
    if (one.ofTickets)
        when.pop_back();
    if (!numberOf(when, one.ofTickets ? 100.0f : 1440.0f, one.when))
        return false;
    for (size_t i = 2; i < words.size(); ++i)
        if (words[i] == "again" && i + 1 == words.size())
            one.again = true;
        else if (i != 2 || !numberOf(words[i], 1440.0f, one.lasts))
            return false;
    // Tickets do not come back, and what stays does not come again.
    if (one.again && (one.ofTickets || one.lasts <= 0.0f || one.when <= 0.0f))
        return false;
    turn = one;
    return true;
}

std::string textOf(const Turn& turn)
{
    char numbers[64];
    std::snprintf(numbers, sizeof(numbers), turn.ofTickets ? " %g%%" : " %g", turn.when);
    std::string text = (turn.kind.find_first_of(" ,/") == std::string::npos ? turn.kind : "\"" + turn.kind + "\"") + numbers;
    if (turn.lasts > 0.0f)
    {
        std::snprintf(numbers, sizeof(numbers), " %g", turn.lasts);
        text += numbers;
    }
    return turn.again ? text + " again" : text;
}

float Plan::changeOf(const Turn& turn)
{
    const float quarter = turn.lasts * 60.0f / 4.0f;
    return turn.lasts > 0.0f && quarter < 60.0f ? quarter : -1.0f;
}

void Plan::take(const std::vector<Turn>& turns)
{
    m_taken = turns;
    m_turns.clear();
    for (const Turn& one : turns)
        m_turns.push_back(State(one));
    m_now = -1;
}

void Plan::roundBegins()
{
    m_time = 0.0;
    m_most = 0.0f;
    take(std::vector<Turn>(m_taken));
}

bool Plan::step(double seconds, float tickets)
{
    m_time += seconds;
    m_most = tickets > m_most ? tickets : m_most;
    const float left = m_most > 0.0f ? 100.0f * tickets / m_most : 100.0f;
    int now = -1;
    for (size_t i = 0; i < m_turns.size(); ++i)
    {
        State& one = m_turns[i];
        if (one.begun >= 0.0 && one.turn.lasts > 0.0f && m_time >= one.begun + 60.0 * one.turn.lasts)
        {
            one.begun = -1.0;
            one.from = m_time;
            one.over = !one.turn.again;
        }
        if (one.begun < 0.0 && !one.over && (one.turn.ofTickets ? m_most > 0.0f && left <= one.turn.when : m_time >= one.from + 60.0 * one.turn.when))
        {
            one.begun = m_time;
            one.place = ++m_count;
        }
        if (one.begun >= 0.0 && (now < 0 || one.place > m_turns[now].place))
            now = static_cast<int>(i);
    }
    const bool other = now != m_now;
    m_now = now;
    return other;
}

} // namespace weather
} // namespace hfe
} // namespace dice
