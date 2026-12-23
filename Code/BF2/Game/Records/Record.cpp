// [CHOSEN, not recovered] See Record.h.
#include "Record.h"

#include <algorithm>
#include <sstream>

namespace dice {
namespace hfe {
namespace records {

namespace {

const char* const kDeedNames[kDeeds] = { "killed", "fell", "helped", "destroyed", "took", "healed", "revived", "repaired", "supplied", "ownSide" };
const char* const kWhatNames[Moment::kWhats] = { "kill", "death", "wound", "wreck", "flag", "heal", "revive", "repair", "supply", "spawn", "ownSide" };
const double kKept = 120.0;                 // seconds
const std::size_t kMost = 24;               // moments
const double kTogether = 4.0;               // seconds: wounds and help that follow each other are one line
const double kHelps = 20.0;                 // hit points that make a kill of somebody else one that he has helped with

std::string plainOf(const std::string& weapon) { return weapon.substr(0, weapon.find('+')); }

std::string line(const std::string& text)   // a tab parts what is on a line
{
    std::string all = text;
    for (char& one : all)
        one = one == '\t' || one == '\n' || one == '\r' ? ' ' : one;
    return all;
}

std::vector<std::string> parts(const std::string& text)
{
    std::vector<std::string> all(1);
    for (const char one : text)
        if (one == '\t')
            all.push_back(std::string());
        else if (one != '\r')
            all.back() += one;
    return all;
}

double number(const std::string& text)
{
    std::istringstream in(text);
    double value = 0.0;
    in >> value;
    return value;
}

int placeOf(const char* const* names, int count, const std::string& name)
{
    for (int i = 0; i < count; ++i)
        if (name == names[i])
            return i;
    return -1;
}

} // anonymous namespace

const char* deedName(int deed) { return deed >= 0 && deed < kDeeds ? kDeedNames[deed] : ""; }
const char* whatName(int what) { return what >= 0 && what < Moment::kWhats ? kWhatNames[what] : ""; }

void Book::tell(Own& own, double now, const Moment& moment)
{
    const bool grows = moment.what == Moment::Wound || moment.what == Moment::Heal || moment.what == Moment::Repair || moment.what == Moment::Supply;
    if (grows && !own.events.empty())
    {
        Event& last = own.events.front();
        if (last.moment.what == moment.what && last.moment.who == moment.who && now - last.at < kTogether)
        {
            last.at = now;
            last.moment.amount += moment.amount;
            return;
        }
    }
    own.events.push_front({ now, moment });
    while (own.events.size() > kMost || now - own.events.back().at > kKept)
        own.events.pop_back();
}

void Book::hit(int by, int to, double now, double damage, const std::string& weapon, double metres, bool kills, bool enemy, const std::string& byName, const std::string& toName)
{
    Own& victim = m_all[to];
    if (by != to)
    {
        victim.underFire = now;
        victim.hurtBy[by] += damage;
    }
    Moment told;
    if (!kills)
    {
        told.what = Moment::Wound;
        told.amount = static_cast<int>(damage + 0.5);
        tell(victim, now, told);
    }
    if (by == to)
        return;
    Own& own = m_all[by];
    if (!enemy)
    {
        ++own.deeds[OwnSide];
        told = Moment();
        told.what = Moment::OwnSide;
        told.who = toName;
        tell(own, now, told);
        return;
    }
    Weapon& used = own.weapons[weapon];
    used.name = weapon;
    used.metres += metres;
    ++used.hits;
    if (!kills)
        return;
    ++used.kills;
    ++own.deeds[Killed];
    told = Moment();
    told.who = toName;
    told.with = weapon;
    told.amount = static_cast<int>(metres + 0.5);
    tell(own, now, told);
    told.what = Moment::Death;
    told.who = byName;
    tell(m_all[to], now, told);
    for (const auto& one : m_all[to].hurtBy)
        if (one.first != by && one.second >= kHelps)
            ++m_all[one.first].deeds[Helped];
}

void Book::wrecks(int by, double now, const std::string& machine, const std::string& weapon, double metres)
{
    Own& own = m_all[by];
    ++own.deeds[Destroyed];
    Moment told;
    told.what = Moment::Wreck;
    told.who = machine;
    told.with = weapon;
    told.amount = static_cast<int>(metres + 0.5);
    tell(own, now, told);
}

void Book::did(int player, Deed deed, Moment::What what, double now, const std::string& who)
{
    Own& own = m_all[player];
    ++own.deeds[deed];
    Moment told;
    told.what = what;
    told.who = who;
    told.amount = 1;
    tell(own, now, told);
}

void Book::spawns(int player, double now, const std::string& where)
{
    Own& own = m_all[player];
    own.lives = now;
    own.underFire = -1.0;
    own.hurtBy.clear();
    Moment told;
    told.what = Moment::Spawn;
    told.who = where;
    tell(own, now, told);
}

void Book::dies(int player, double now)
{
    (void)now;
    Own& own = m_all[player];
    if (own.lives >= 0.0)
        ++own.deeds[Fell];
    own.lives = -1.0;
    own.hurtBy.clear();
}

void Book::shots(int player, const std::map<std::string, std::pair<int, int>>& fired) { m_all[player].fired = fired; }

Sheet Book::of(int player, const std::vector<int>& side, double now) const
{
    Sheet sheet;
    sheet.player = player;
    const auto found = m_all.find(player);
    for (const int one : side)
    {
        const auto mate = m_all.find(one);
        for (int i = 0; mate != m_all.end() && i < kDeeds; ++i)
            sheet.usual[i] += static_cast<double>(mate->second.deeds[i]) / side.size();
    }
    if (found == m_all.end())
        return sheet;
    const Own& own = found->second;
    std::copy(own.deeds, own.deeds + kDeeds, sheet.deeds);
    sheet.lives = own.lives < 0.0 ? -1 : static_cast<int>(now - own.lives);
    sheet.underFire = own.underFire < 0.0 ? -1 : static_cast<int>(now - own.underFire);

    // The engine counts shots for the weapon alone, whatever is on it: the one of its kind that he has used most gets them.
    std::map<std::string, Weapon*> most;
    std::vector<Weapon> all;
    for (const auto& one : own.weapons)
        all.push_back(one.second);
    for (Weapon& one : all)
    {
        one.metres = one.hits ? one.metres / one.hits : 0.0;
        Weapon*& first = most[plainOf(one.name)];
        first = !first || one.hits > first->hits ? &one : first;
    }
    std::vector<Weapon> unused;
    for (const auto& one : own.fired)
    {
        const auto used = most.find(one.first);
        if (used != most.end())
        {
            used->second->shots = one.second.first;
            used->second->hits = (std::max)(used->second->hits, one.second.second);
        }
        else if (one.second.first > 0)
        {
            Weapon other;
            other.name = one.first;
            other.shots = one.second.first;
            other.hits = one.second.second;
            unused.push_back(other);
        }
    }
    all.insert(all.end(), unused.begin(), unused.end());
    std::stable_sort(all.begin(), all.end(), [](const Weapon& a, const Weapon& b) { return a.kills != b.kills ? a.kills > b.kills : a.hits != b.hits ? a.hits > b.hits : a.shots > b.shots; });
    if (all.size() > 6)
        all.resize(6);
    sheet.weapons = all;
    for (const Event& one : own.events)
        if (now - one.at <= kKept)
        {
            Moment told = one.moment;
            told.ago = static_cast<int>(now - one.at);
            sheet.moments.push_back(told);
        }
    return sheet;
}

std::string write(const Sheet& sheet)
{
    std::ostringstream out;
    out.precision(4);
    out << "v 1\nplayer\t" << sheet.player << "\nlives\t" << sheet.lives << "\npoints\t" << sheet.points << '\t' << sheet.usualPoints
        << "\nnow\t" << sheet.health << '\t' << sheet.breath << '\t' << sheet.underFire << '\n';
    for (int i = 0; i < kDeeds; ++i)
        if (sheet.deeds[i] || sheet.usual[i] > 0.0)
            out << "deed\t" << kDeedNames[i] << '\t' << sheet.deeds[i] << '\t' << sheet.usual[i] << '\n';
    for (const Weapon& one : sheet.weapons)
        out << "weapon\t" << line(one.name) << '\t' << one.shots << '\t' << one.hits << '\t' << one.kills << '\t' << one.metres << '\n';
    for (const Moment& one : sheet.moments)
        out << "moment\t" << one.ago << '\t' << kWhatNames[one.what] << '\t' << line(one.who) << '\t' << line(one.with) << '\t' << one.amount << '\n';
    for (const Load& one : sheet.loads)
        out << "load\t" << line(one.name) << '\t' << one.rounds << '\t' << one.more << '\t' << one.whole << '\n';
    return out.str();
}

bool read(const std::string& text, Sheet& sheet)
{
    std::istringstream in(text);
    std::string all;
    if (text.size() > 16000 || !std::getline(in, all) || all.compare(0, 2, "v ") != 0)
        return false;
    Sheet next;
    while (std::getline(in, all))
    {
        const std::vector<std::string> words = parts(all);
        const auto whole = [&words](std::size_t at) { return at < words.size() ? static_cast<int>(number(words[at])) : 0; };
        if (words[0] == "player")
            next.player = whole(1);
        else if (words[0] == "lives")
            next.lives = whole(1);
        else if (words[0] == "points")
            next.points = whole(1), next.usualPoints = whole(2);
        else if (words[0] == "now")
            next.health = whole(1), next.breath = whole(2), next.underFire = whole(3);
        else if (words[0] == "deed" && words.size() == 4)
        {
            const int deed = placeOf(kDeedNames, kDeeds, words[1]);
            if (deed >= 0)
                next.deeds[deed] = whole(2), next.usual[deed] = number(words[3]);
        }
        else if (words[0] == "weapon" && words.size() == 6 && next.weapons.size() < 12)
        {
            Weapon one;
            one.name = words[1];
            one.shots = whole(2);
            one.hits = whole(3);
            one.kills = whole(4);
            one.metres = number(words[5]);
            next.weapons.push_back(one);
        }
        else if (words[0] == "moment" && words.size() == 6 && next.moments.size() < 2 * kMost)
        {
            const int what = placeOf(kWhatNames, Moment::kWhats, words[2]);
            if (what < 0)
                continue;
            Moment one;
            one.ago = whole(1);
            one.what = static_cast<Moment::What>(what);
            one.who = words[3];
            one.with = words[4];
            one.amount = whole(5);
            next.moments.push_back(one);
        }
        else if (words[0] == "load" && words.size() == 5 && next.loads.size() < 12)
        {
            Load one;
            one.name = words[1];
            one.rounds = whole(2);
            one.more = whole(3);
            one.whole = whole(4);
            next.loads.push_back(one);
        }
    }
    sheet = next;
    return true;
}

} // namespace records
} // namespace hfe
} // namespace dice
