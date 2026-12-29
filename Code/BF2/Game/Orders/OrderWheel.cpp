// [CHOSEN, not recovered] See OrderWheel.h.
#include "OrderWheel.h"

#include "../Command/CommandLink.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace dice {
namespace hfe {
namespace orders {

namespace {

const float kDead = 0.22f;                  // so near to the middle he has chosen nothing
const float kRim = 1.32f;                   // the mouse goes no further out
const float kFirst = 28.0f, kEach = 28.0f;  // the means: degrees from the top, clockwise
const float kDegree = 57.29578f;

float angleOf(float x, float y)             // from the top, clockwise, 0 to 360
{
    const float turned = std::atan2(x, -y) * kDegree;
    return turned < 0.0f ? turned + 360.0f : turned;
}

} // anonymous namespace

const char* nameOf(Deed deed)
{
    static const char* const names[kDeeds] = { "attack", "cover", "go", "mount", "hold", "regroup", "follow", "destroy" };
    return deed >= 0 && deed < kDeeds ? names[deed] : "";
}

const char* nameOf(Means means)
{
    static const char* const names[kMeans] = { "artillery", "drone", "crate", "vehicle" };
    return means >= 0 && means < kMeans ? names[means] : "";
}

Wheel::Wheel()
{
    for (int i = 0; i < kDeeds; ++i)
        m_deeds.push_back(static_cast<Deed>(i));
    for (int i = 0; i < kMeans; ++i)
        m_asks.push_back(static_cast<Means>(i));
}

void Wheel::has(const std::vector<Deed>& deeds, const std::vector<Means>& asks)
{
    m_deeds = deeds;
    m_asks = asks;
}

void Wheel::opens(Chair chair, int rides)
{
    m_open = true;
    m_rides = rides;
    m_ride = 0;
    m_chair = chair;
    m_x = m_y = 0.0f;
    m_picks.clear();
}

void Wheel::moves(float right, float down)
{
    m_x += right;
    m_y += down;
    const float far = std::sqrt(m_x * m_x + m_y * m_y);
    if (far > kRim)
    {
        m_x *= kRim / far;
        m_y *= kRim / far;
    }
}

void Wheel::rolls(int notches)
{
    if (!notches)
        return;
    const int now = ask(), ride = m_ride + (notches > 0 ? 1 : -1), last = static_cast<int>(m_asks.size()) - 1;
    if (last < 0)
        return;
    const auto rides = [this](int place) { return place >= 0 && place < static_cast<int>(m_asks.size()) && m_asks[place] == Vehicle; };
    if (rides(now) && m_rides > 1 && ride >= 0 && ride < m_rides)
    {
        m_ride = ride;
        return;
    }
    const int next = now < 0 ? (notches > 0 ? 0 : last) : now + (notches > 0 ? 1 : -1);
    if (!rides(now))
        m_ride = rides(next) && notches < 0 && m_rides > 0 ? m_rides - 1 : 0;      // from the other end the last one comes first
    if (next < 0 || next > last)
    {
        m_x = m_y = 0.0f;                   // back to the middle
        return;
    }
    const float turned = (kFirst + kEach * (static_cast<float>(next) + 0.5f)) / kDegree;
    m_x = 1.16f * std::sin(turned);
    m_y = -1.16f * std::cos(turned);
}

void Wheel::picks(int number)
{
    const std::vector<int>::iterator at = std::find(m_picks.begin(), m_picks.end(), number);
    if (at != m_picks.end())
        m_picks.erase(at);
    else
        m_picks.push_back(number);
}

bool Wheel::picked(int number) const { return std::find(m_picks.begin(), m_picks.end(), number) != m_picks.end(); }

int Wheel::slice() const
{
    const float far = std::sqrt(m_x * m_x + m_y * m_y);
    const int count = static_cast<int>(m_deeds.size());
    if (!m_open || !count || far < kDead || ask() >= 0)
        return -1;
    return static_cast<int>(std::floor(angleOf(m_x, m_y) / (360.0f / count) + 0.5f)) % count;
}

int Wheel::ask() const
{
    const float far = std::sqrt(m_x * m_x + m_y * m_y), turned = angleOf(m_x, m_y);
    if (!m_open || far < 1.08f || turned < kFirst || turned >= kFirst + kEach * static_cast<float>(m_asks.size()))
        return -1;
    return static_cast<int>((turned - kFirst) / kEach);
}

bool makesSense(Chair chair, Deed deed, const Aim& aim)
{
    if (chair == Member)
        return false;
    switch (deed)
    {
    case Attack: return aim.kind != Aim::Nothing && !(aim.kind == Aim::Machine && aim.side == 1);
    case Cover: case Go: return aim.kind != Aim::Nothing;
    case Destroy: return aim.kind != Aim::Nothing;
    case Mount: case Hold: case Regroup: case Follow: return chair == Leader;       // a commander is not there
    default: return false;
    }
}

std::vector<Act> actsOf(Chair chair, Deed deed, const Aim& aim, const std::vector<int>& bots, const std::vector<int>& squads)
{
    std::vector<Act> acts;
    if (!makesSense(chair, deed, aim))
        return acts;
    int order = OrderMove, job = command::JobMove, stance = -1;
    Act::Where where = Act::There;
    switch (deed)
    {
    case Attack:
        order = OrderAttack;                    // a flag as well: 10 is for the object of one, which the game itself never sends (BF2HudManager::sendOrder)
        job = command::JobTake;
        break;
    case Cover:
        order = OrderDefend;
        job = command::JobHold;
        break;
    case Go: break;
    case Destroy:
        // What is ours is not destroyed: he means the one that is broken.
        order = aim.side == 1 && (aim.kind == Aim::Post || aim.kind == Aim::Machine) ? OrderRepair : OrderDestroy;
        job = order == OrderRepair ? command::JobRepair : command::JobDestroy;
        break;
    case Mount:
        stance = command::StanceMount;
        where = aim.kind == Aim::Machine && aim.side != 2 ? Act::There : Act::AtHimself;
        break;
    case Hold:
        stance = command::StanceHold;
        order = OrderDefend;
        where = Act::AtHimself;
        break;
    case Regroup:
        stance = command::StanceRegroup;
        where = Act::AtHimself;
        break;
    case Follow:
        stance = command::StanceFollow;
        where = Act::AtHimself;
        break;
    default: break;
    }

    if (chair == Commander)
    {
        for (const int squad : squads)
        {
            Act act;
            act.kind = Act::FromCommander;
            act.order = order;
            act.who = squad;
            acts.push_back(act);
        }
        return acts;
    }
    if (!bots.empty())                      // these alone: the others go on with what they do
    {
        for (const int bot : bots)
        {
            Act act;
            act.kind = stance >= 0 ? Act::Stance : Act::Bot;
            act.who = bot;
            act.job = stance >= 0 ? stance : job;
            act.where = stance >= 0 && !(deed == Mount && where == Act::There) ? Act::Nowhere : Act::There;
            acts.push_back(act);
        }
        return acts;
    }
    if (stance >= 0)
    {
        Act all;
        all.kind = Act::Stance;
        all.job = stance;
        all.where = deed == Mount && where == Act::There ? Act::There : Act::Nowhere;       // into what he looks at; else into his own
        acts.push_back(all);
    }
    else
    {
        Act free;                           // what was told to them one by one gives way to an order for all
        free.kind = Act::Stance;
        free.job = command::StanceFree;
        free.where = Act::Nowhere;
        acts.push_back(free);
    }
    Act squad;                              // and the players among them see it on their map
    squad.kind = Act::ToSquad;
    squad.order = order;
    squad.where = where;
    acts.push_back(squad);
    return acts;
}

std::vector<Act> actsOf(Chair chair, Means means, const Aim& aim)
{
    std::vector<Act> acts;
    if (chair == Member || aim.kind == Aim::Nothing || means < 0 || means >= kMeans)
        return acts;
    static const int asks[kMeans] = { AsksArtillery, AsksDrone, AsksCrate, AsksVehicle };
    static const int uses[kMeans] = { command::AssetArtillery, command::AssetDrone, command::AssetCrate, command::AssetVehicle };
    Act act;
    act.kind = chair == Commander ? Act::Use : Act::Request;
    act.order = asks[means];
    act.job = uses[means];
    acts.push_back(act);
    return acts;
}

// ---- the line

namespace {

// Small letters without accents; what is no letter and no number parts two words. The texts are UTF-8.
std::string plain(const std::string& text)
{
    static const struct { const char* letters; char plain; } kLetters[] = {
        { "\xC3\xA0\xC3\xA1\xC3\xA2\xC3\xA3\xC3\xA4\xC3\x80\xC3\x81\xC3\x82\xC3\x84", 'a' }, { "\xC3\xA7\xC3\x87", 'c' },
        { "\xC3\xA8\xC3\xA9\xC3\xAA\xC3\xAB\xC3\x88\xC3\x89\xC3\x8A\xC3\x8B", 'e' }, { "\xC3\xAC\xC3\xAD\xC3\xAE\xC3\xAF\xC3\x8E\xC3\x8F", 'i' },
        { "\xC3\xB2\xC3\xB3\xC3\xB4\xC3\xB5\xC3\xB6\xC3\x94\xC3\x96", 'o' }, { "\xC3\xB9\xC3\xBA\xC3\xBB\xC3\xBC\xC3\x99\xC3\x9B\xC3\x9C", 'u' } };
    std::string words;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const unsigned char one = static_cast<unsigned char>(text[i]);
        if (one < 0x80)
        {
            words += std::isalnum(one) ? static_cast<char>(std::tolower(one)) : ' ';
            continue;
        }
        char letter = 0;
        if (one == 0xC3 && i + 1 < text.size())
            for (const auto& known : kLetters)
                for (const char* at = known.letters; *at; at += 2)
                    if (at[1] == text[i + 1])
                        letter = known.plain;
        if (letter)
            words += letter;
        else
            words += text[i];                       // letters of another writing stay as they are
        if (letter)
            ++i;
    }
    return words;
}

std::vector<std::string> split(const std::string& text)
{
    std::vector<std::string> words;
    std::string word;
    for (const char one : text + ' ')
        if (one != ' ')
            word += one;
        else if (!word.empty())
            words.push_back(word), word.clear();
    return words;
}

int best(const std::string& word, const std::vector<Called>& of, int& at)
{
    int most = 0;
    at = -1;
    for (std::size_t i = 0; i < of.size(); ++i)
    {
        const int worth = fits(word, of[i].name);
        if (worth > most)
        {
            most = worth;
            at = static_cast<int>(i);
        }
    }
    return most;
}

} // anonymous namespace

int fits(const std::string& typed, const std::string& name)
{
    const std::string word = plain(typed), whole = plain(name);
    const std::vector<std::string> parts = split(whole);
    if (word.empty() || parts.empty())
        return 0;
    const int length = static_cast<int>(word.size());
    if (parts[0].compare(0, word.size(), word) == 0)
        return 100 + length * 4 - (std::min)(20, static_cast<int>(whole.size())) + (parts[0] == word ? 30 : 0);
    for (std::size_t i = 1; i < parts.size(); ++i)
        if (parts[i].compare(0, word.size(), word) == 0)
            return 70 + length * 4 - static_cast<int>(i);
    if (parts.size() > 1 && word.size() > 1)                                // "pp" for Power Plant
    {
        std::string first;
        for (const std::string& part : parts)
            first += part[0];
        if (first.compare(0, word.size(), word) == 0)
            return 60 + length;
    }
    return 0;
}

std::vector<Guess> guesses(const std::string& text, const std::vector<Called>& squads, const std::vector<Called>& places, const std::vector<Called>& deeds,
                           const std::vector<Called>& means, std::size_t most)
{
    std::vector<Guess> all;
    const std::vector<std::string> words = split(plain(text));
    if (words.empty())
        return all;
    Guess said;
    // Every word goes to what it fits best and has not been said yet; a word that fits nothing makes the line one that nobody understands.
    for (const std::string& word : words)
    {
        int at[4];
        const int worth[4] = { said.squad < 0 ? best(word, squads, at[0]) : 0, said.place < 0 ? best(word, places, at[1]) : 0,
                               said.deed < 0 && said.means < 0 ? best(word, deeds, at[2]) : 0, said.deed < 0 && said.means < 0 ? best(word, means, at[3]) : 0 };
        const int which = static_cast<int>(std::max_element(worth, worth + 4) - worth);
        if (!worth[which])
        {
            // "power pl": the second word of the same name
            if (said.place >= 0 && fits(word, places[said.place].name))
                continue;
            return all;
        }
        (which == 0 ? said.squad : which == 1 ? said.place : which == 2 ? said.deed : said.means) = at[which];
        said.worth += worth[which];
    }
    const auto add = [&](int deed, int use, int less) {
        Guess one = said;
        one.deed = deed;
        one.means = use;
        one.worth -= less;
        if (all.size() < most)
            all.push_back(one);
    };
    if (said.deed >= 0 || said.means >= 0)
    {
        add(said.deed, said.means, 0);
        return all;
    }
    int less = 0;
    for (std::size_t i = 0; i < deeds.size() && i < 2; ++i)
        add(static_cast<int>(i), -1, less++);
    if (said.place >= 0)
        for (std::size_t i = 0; i < means.size(); ++i)
            add(-1, static_cast<int>(i), less++);
    return all;
}

} // namespace orders
} // namespace hfe
} // namespace dice
