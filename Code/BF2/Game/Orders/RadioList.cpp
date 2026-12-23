// [CHOSEN, not recovered] See RadioList.h.
#include "RadioList.h"

#include <algorithm>

namespace dice {
namespace hfe {
namespace orders {

namespace {
const double kSettles = 0.35;           // seconds: a key that was on its way to the one before does not answer the new one
}

void Radio::stands(const std::vector<Message>& now, double time)
{
    const auto among = [&now](const std::string& key) {
        return std::any_of(now.begin(), now.end(), [&key](const Message& one) { return one.key == key; });
    };
    for (auto it = m_done.begin(); it != m_done.end();)
        it = among(it->first) ? std::next(it) : m_done.erase(it);
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [&](const Item& one) { return one.stands && !among(one.message.key); }), m_items.end());
    for (const Message& one : now)
    {
        if (m_done.count(one.key))
            continue;
        const auto there = std::find_if(m_items.begin(), m_items.end(), [&one](const Item& item) { return item.message.key == one.key; });
        if (there != m_items.end())
        {
            there->message = one;
            continue;
        }
        Item item;
        item.message = one;
        item.since = time;
        item.stands = true;
        m_items.push_back(item);
    }
    step(time);
}

void Radio::hears(const Message& one, double time)
{
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [&one](const Item& item) { return item.message.key == one.key; }), m_items.end());
    Item item;
    item.message = one;
    item.message.answers = false;
    item.since = time;
    m_items.push_back(item);
    step(time);
}

void Radio::step(double time)
{
    for (std::size_t i = 0; i < m_items.size();)
    {
        const Item& one = m_items[i];
        if (one.message.lasts <= 0.0 || time - one.since < one.message.lasts)
        {
            ++i;
            continue;
        }
        if (one.stands)
            m_done[one.message.key] = time;
        m_items.erase(m_items.begin() + i);
    }
    choose(time);
}

void Radio::choose(double time)
{
    const Message* const now = chosen();
    if (now)
        return;
    std::string next;
    for (const Item& one : m_items)
        if (one.message.answers)
        {
            next = one.message.key;
            break;
        }
    if (next != m_chosen)
        m_chosenAt = time;
    m_chosen = next;
}

const Message* Radio::chosen() const
{
    for (const Item& one : m_items)
        if (one.message.answers && one.message.key == m_chosen)
            return &one.message;
    return 0;
}

bool Radio::ready(double time) const { return chosen() && time - m_chosenAt >= kSettles; }

void Radio::next(double time)
{
    std::size_t at = 0;
    while (at < m_items.size() && m_items[at].message.key != m_chosen)
        ++at;
    for (std::size_t i = 1; i <= m_items.size(); ++i)
    {
        const Item& one = m_items[(at + i) % m_items.size()];
        if (!one.message.answers)
            continue;
        if (one.message.key != m_chosen)
            m_chosenAt = time - 2.0 * kSettles;     // he has asked for this one
        m_chosen = one.message.key;
        return;
    }
}

void Radio::answered(double time)
{
    const std::string key = m_chosen;
    if (key.empty())
        return;
    m_done[key] = time;
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [&key](const Item& one) { return one.message.key == key; }), m_items.end());
    m_chosen.clear();
    choose(time);
}

std::vector<Radio::Shown> Radio::shown(std::size_t most, double time, int& more) const
{
    std::vector<Shown> all;
    int waiting = 0;
    for (const Item& one : m_items)
    {
        Shown shown;
        shown.message = &one.message;
        shown.age = std::max(0.0, time - one.since);
        const double whole = one.message.left >= 0.0 ? one.message.whole : one.message.answers ? one.message.lasts : 0.0;
        const double left = one.message.left >= 0.0 ? one.message.left : one.message.lasts - shown.age;
        shown.part = whole > 0.0 ? std::max(0.0, std::min(1.0, left / whole)) : -1.0;
        shown.chosen = one.message.answers && one.message.key == m_chosen;
        waiting += one.message.answers;
        all.push_back(shown);
    }
    // From the oldest on they go, but not the chosen one; and what waits stays longer than what he is only told.
    while (all.size() > most)
    {
        std::size_t goes = all.size();
        for (std::size_t i = 0; i < all.size() && goes == all.size(); ++i)
            if (!all[i].message->answers)
                goes = i;
        for (std::size_t i = 0; i < all.size() && goes == all.size(); ++i)
            if (!all[i].chosen)
                goes = i;
        if (goes == all.size())
            break;
        all.erase(all.begin() + goes);
    }
    more = waiting;
    for (const Shown& one : all)
        more -= one.message->answers;
    return all;
}

} // namespace orders
} // namespace hfe
} // namespace dice
