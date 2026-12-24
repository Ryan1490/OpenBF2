// [CHOSEN, not recovered] See SquadRules.h and docs/squads.md.
#include "SquadRules.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace dice {
namespace hfe {
namespace squads {

State stateOf(const Mate& mate)
{
    if (mate.down)
        return State::Down;
    if (!mate.alive)
        return State::Away;
    return mate.health < 0.4f ? State::Hurt : mate.asks ? State::Asks : State::Fine;
}

std::vector<std::size_t> byNeed(const std::vector<Mate>& mates)
{
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < mates.size(); ++i)
        order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&mates](std::size_t a, std::size_t b) { return stateOf(mates[a]) < stateOf(mates[b]); });
    return order;
}

Level levelNamed(const std::string& name)
{
    return name == "discreet" ? Level::Discreet : name == "full" ? Level::Full : Level::Normal;
}

Show showNamed(const std::string& name)
{
    return name == "never" ? Show::Never : name == "needed" ? Show::Needed : name == "always" ? Show::Always : Show::Usual;
}

Row rowOf(Level level, Show show, State state)
{
    if (show == Show::Never)
        return Row::None;
    if (show == Show::Always || needs(state) || (show == Show::Usual && level == Level::Full))
        return Row::Whole;
    return show == Show::Usual && level == Level::Normal ? Row::Bar : Row::None;
}

int Leads::left(int seconds, double now, const Squad& squad, int leader) const
{
    const std::map<Squad, Change>::const_iterator last = m_changes.find(squad);
    if (last == m_changes.end() || last->second.leader != leader)
        return 0;
    const double rest = last->second.at + seconds - now;
    return rest <= 0.0 ? 0 : (std::min)(seconds, static_cast<int>(std::ceil(rest - 1e-6)));
}

int Leads::untilChange(const Rules& rules, double now, const Squad& squad, int leader) const { return left(rules.change, now, squad, leader); }
int Leads::untilSpawn(const Rules& rules, double now, const Squad& squad, int leader) const { return left(rules.spawn, now, squad, leader); }

Call callOf(const Called& bot, int men)
{
    if (!bot.mate || bot.here || bot.commands || bot.led || men >= 6)
        return Call::Never;
    return bot.stands ? Call::Now : Call::Later;
}

Answer Leads::name(const Rules& rules, double now, const Squad& squad, int leader, int who, int to, bool member, bool bot)
{
    if (who != leader)
        return Answer::NotLeader;
    if (!member || bot || to == who)
        return Answer::NotMember;
    if (untilChange(rules, now, squad, leader) > 0)
        return Answer::TooSoon;
    const Change change = { to, now };
    m_changes[squad] = change;
    return Answer::Yes;
}

Answer Leads::take(const Rules& rules, double now, const Squad& squad, int leader, int who, bool member, double quietFor)
{
    if (!member || who == leader)
        return Answer::NotMember;
    if (untilChange(rules, now, squad, leader) > 0)
        return Answer::TooSoon;
    if (rules.idle <= 0 || quietFor < rules.idle)
        return Answer::Busy;
    const Change change = { who, now };
    m_changes[squad] = change;
    return Answer::Yes;
}

void Leads::keepOnly(const std::set<Squad>& there)
{
    for (std::map<Squad, Change>::iterator at = m_changes.begin(); at != m_changes.end();)
        at = there.count(at->first) ? std::next(at) : m_changes.erase(at);
}

void Leads::leaves(int player)
{
    for (std::map<Squad, Change>::iterator at = m_changes.begin(); at != m_changes.end();)
        at = at->second.leader != player ? std::next(at) : m_changes.erase(at);
}

void Quiet::sample(int player, unsigned int hands, double now)
{
    const std::map<int, One>::iterator last = m_players.find(player);
    if (last != m_players.end() && last->second.hands == hands && last->second.at <= now)
        return;
    const One one = { hands, now };
    m_players[player] = one;
}

double Quiet::since(int player, double now) const
{
    const std::map<int, One>::const_iterator last = m_players.find(player);
    return last == m_players.end() ? 0.0 : (std::max)(0.0, now - last->second.at);
}

int Falls::left(int player, bool down, int lies, double now)
{
    const std::map<int, One>::iterator last = m_players.find(player);
    One one = { down, false, now, now };
    if (last != m_players.end() && down)
    {
        one.fell = last->second.down ? last->second.fell : now;
        one.known = last->second.down ? last->second.known : now >= last->second.seen && now - last->second.seen < 1.0;
    }
    m_players[player] = one;
    return one.known && lies > 0 ? (std::max)(0, static_cast<int>(std::ceil(lies - (now - one.fell) - 1e-6))) : -1;
}

bool Removals::has(const Squad& squad, const std::string& name) const
{
    const std::map<Squad, std::set<std::string> >::const_iterator all = m_names.find(squad);
    return all != m_names.end() && all->second.count(name) != 0;
}

void Removals::forgive(const Squad& squad, const std::string& name)
{
    const std::map<Squad, std::set<std::string> >::iterator all = m_names.find(squad);
    if (all != m_names.end())
        all->second.erase(name);
}

void Removals::keepOnly(const std::set<Squad>& there)
{
    for (std::map<Squad, std::set<std::string> >::iterator at = m_names.begin(); at != m_names.end();)
        at = there.count(at->first) ? std::next(at) : m_names.erase(at);
}

} // namespace squads
} // namespace hfe
} // namespace dice
