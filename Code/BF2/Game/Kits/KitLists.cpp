// [CHOSEN, not recovered] See KitLists.h.
#include "KitLists.h"

#include <cctype>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace kits {

namespace {

std::string lower(std::string text)
{
    for (char& letter : text)
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return text;
}

// The names of templates are the same in large and small letters.
bool same(const std::string& a, const std::string& b) { return lower(a) == lower(b); }

std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> words(1);
    for (const char letter : line)
        if (!std::isspace(static_cast<unsigned char>(letter)))
            words.back() += letter;
        else if (!words.back().empty())
            words.push_back(std::string());
    if (words.back().empty())
        words.pop_back();
    return words;
}

// The whole word, or nothing.
bool numberOf(const std::string& word, double& value)
{
    char* end = 0;
    value = std::strtod(word.c_str(), &end);
    return !word.empty() && end && !*end;
}

bool slotOf(const std::string& word, int& slot)
{
    double value = 0.0;
    if (!numberOf(word, value) || value < kFirstSlot || value > kLastSlot || value != static_cast<int>(value))
        return false;
    slot = static_cast<int>(value);
    return true;
}

Offer offerOf(const std::string& item, int slot)
{
    const Offer offer = { item, slot, 0, 0, 0, 0, 0.0, false };
    return offer;
}

const Offer* offered(const std::vector<Offer>& offers, int slot, const std::string& item)
{
    for (const Offer& offer : offers)
        if (offer.slot == slot && same(offer.item, item))
            return &offer;
    return 0;
}

void add(std::vector<Offer>& offers, const Offer& offer)
{
    if (offer.slot >= kFirstSlot && offer.slot <= kLastSlot && !offered(offers, offer.slot, offer.item))
        offers.push_back(offer);
}

void add(std::vector<Offer>& offers, const Kit& kit, bool own)
{
    for (const Item& item : kit.items)
    {
        Offer offer = offerOf(item.name, item.slot);
        offer.level = item.level;
        offer.place = kit.place;
        offer.own = own && item.level == 0;
        add(offers, offer);
    }
}

bool mixes(const Kit& kit, const Kit& own, Mixing mixing)
{
    return mixing == Everything || (mixing == SameArmy && kit.team == own.team) || (mixing == SameClass && kit.place == own.place);
}

} // anonymous namespace

bool readFile(const std::string& text, File& file, std::vector<std::string>& complaints)
{
    std::map<std::string, int> unlocks, limits;
    bool said = false, silent = false;
    int number = 0;
    std::string::size_type at = 0;
    while (at <= text.size())
    {
        const std::string::size_type end = text.find('\n', at) == std::string::npos ? text.size() : text.find('\n', at);
        const std::vector<std::string> words = wordsOf(text.substr(at, end - at));
        at = end + 1;
        ++number;
        if (words.empty())
            continue;
        const std::string what = lower(words[0]);
        if (what == "beginrem" || what == "endrem")
            silent = what == "beginrem";
        if (silent || what == "rem" || what == "endrem")
            continue;
        const auto wrong = [&](const char* why) { complaints.push_back("line " + std::to_string(number) + ": " + why + ": " + words[0] + (words.size() > 1 ? " " + words[1] : "")); };
        int slot = 0;
        double value = 0.0;
        if (what == "kitbuilder.slot" || what == "kitbuilder.allow")
        {
            if (words.size() < 3 || !slotOf(words[1], slot))
            {
                wrong("a place from 1 to 9 and a name are needed");
                continue;
            }
            if (what == "kitbuilder.slot")
                file.kinds[slot] = words[2];
            else
                add(file.offers, offerOf(words[2], slot));
        }
        else if (what == "kitbuilder.maxweight")
        {
            if (words.size() < 2 || !numberOf(words[1], value) || value < 0.0)
            {
                wrong("a weight is needed");
                continue;
            }
            file.maxWeight = value;
        }
        else if (what == "kitbuilder.unlock" || what == "kitbuilder.limitperteam" || what == "kitbuilder.weight")
        {
            if (words.size() < 3 || !numberOf(words[2], value) || value < 0.0)
            {
                wrong("a thing and a number are needed");
                continue;
            }
            if (what == "kitbuilder.weight")
                file.weights[lower(words[1])] = value;
            else
                (what == "kitbuilder.unlock" ? unlocks : limits)[lower(words[1])] = static_cast<int>(value);
        }
        else
        {
            wrong("not known");
            continue;
        }
        said = true;
    }
    for (Offer& offer : file.offers)
    {
        const std::string name = lower(offer.item);
        offer.unlock = unlocks.count(name) ? unlocks[name] : 0;
        offer.perTeam = limits.count(name) ? limits[name] : 0;
    }
    return said;
}

std::vector<Offer> offersOf(const std::vector<Kit>& all, const Kit& own, Mixing mixing, const File* file, const Known& known)
{
    std::vector<Offer> offers;
    add(offers, own, true);
    if (file)
    {
        // The mod's own unlocks are for its own way of choosing; here its file has the last word on what goes where.
        for (std::size_t i = offers.size(); i-- > 0;)
            if (!offers[i].own)
                offers.erase(offers.begin() + i);
        for (const Offer& offer : file->offers)
            if (known(offer.item))
                add(offers, offer);
        for (Offer& offer : offers)
        {
            const std::map<std::string, double>::const_iterator weight = file->weights.find(lower(offer.item));
            offer.weight = weight == file->weights.end() ? 0.0 : weight->second;
        }
    }
    else if (mixing == AsTheMod)
    {
        for (std::size_t i = offers.size(); i-- > 0;)
            if (!offers[i].own)
                offers.erase(offers.begin() + i);
    }
    else
    {
        for (const bool mine : { true, false })         // one's own army first
            for (const Kit& kit : all)
                if ((kit.team == own.team) == mine && mixes(kit, own, mixing))
                    add(offers, kit, false);
    }

    std::vector<Offer> sorted;                          // by place, its own thing first
    for (int slot = kFirstSlot; slot <= kLastSlot; ++slot)
        for (const bool first : { true, false })
            for (const Offer& offer : offers)
                if (offer.slot == slot && offer.own == first)
                    sorted.push_back(offer);
    return sorted;
}

std::vector<Choice> drawn(const std::vector<Offer>& offers, const std::function<bool(const std::string&)>& suits,
                          const std::function<int(int)>& dice)
{
    std::vector<Choice> taken;
    for (int slot = kFirstSlot; slot <= kLastSlot; ++slot)
    {
        std::vector<const Offer*> good;                 // his own first, as in `offers`
        for (const Offer& offer : offers)
            if (offer.slot == slot && suits(offer.item))
                good.push_back(&offer);
        if (good.size() < 2 || !good.front()->own)
            continue;
        const int side = dice(static_cast<int>(good.size()) + 1);
        if (side < 2)
            continue;
        const Choice choice = { slot, good[side - 1]->item };
        taken.push_back(choice);
    }
    return taken;
}

std::vector<Choice> accepted(const Kit& own, const std::vector<Offer>& offers, double maxWeight, const std::vector<Choice>& wish,
                             const std::function<int(const std::string&)>& carried, const std::function<bool(const Offer&)>& unlocked)
{
    std::map<int, double> weights;                      // of what is at each place
    for (const Offer& offer : offers)
        if (offer.own)
            weights[offer.slot] = offer.weight;
    (void) own;

    std::vector<Choice> taken;
    for (const Choice& choice : wish)
    {
        const Offer* const offer = offered(offers, choice.slot, choice.item);
        bool twice = false;
        for (const Choice& before : taken)
            twice = twice || before.slot == choice.slot;
        if (!offer || offer->own || twice || !unlocked(*offer) || (offer->perTeam > 0 && carried(offer->item) >= offer->perTeam))
            continue;
        double before = 0.0;
        for (const auto& one : weights)
            before += one.second;
        const double after = before - (weights.count(offer->slot) ? weights[offer->slot] : 0.0) + offer->weight;
        if (maxWeight > 0.0 && after > maxWeight && after > before)
            continue;
        weights[offer->slot] = offer->weight;
        const Choice one = { offer->slot, offer->item };
        taken.push_back(one);
    }
    return taken;
}

std::string textOf(const std::vector<Choice>& choices)
{
    std::string text;
    for (const Choice& choice : choices)
        text += (text.empty() ? "" : " ") + std::to_string(choice.slot) + ":" + choice.item;
    return text;
}

std::vector<Choice> choicesOf(const std::string& text)
{
    std::vector<Choice> choices;
    for (const std::string& word : wordsOf(text))
    {
        const std::string::size_type colon = word.find(':');
        int slot = 0;
        if (colon == std::string::npos || colon + 1 >= word.size() || !slotOf(word.substr(0, colon), slot))
            continue;
        bool twice = false;
        for (const Choice& before : choices)
            twice = twice || before.slot == slot;
        const Choice one = { slot, word.substr(colon + 1) };
        if (!twice)
            choices.push_back(one);
    }
    return choices;
}

} // namespace kits
} // namespace hfe
} // namespace dice
