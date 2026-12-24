// [CHOSEN, not recovered] See ModernMenuDrops.h and docs/match-rules.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuDrops.h"
#include "ModernMenuWords.h"

#include <algorithm>
#include <cstdlib>

namespace modernmenu {

using namespace dice::hfe::command;

namespace {

const int kTogether = 2;                    // how many the original lets a side have at a time, where the map does not say it
const float kAsset = 60.0f;                 // seconds from one to the next whatever it is: the asset itself

struct Kind                                 // what can be set of a vehicle, in the order of the page
{
    const char* name;                       // of drops::set(), and of the texts "drop.<name>"
    float drops::Choice::* seconds;
    int drops::Choice::* count;
    std::vector<int> values;                // the first one is that of a vehicle of which nothing is said
};
const std::vector<Kind>& kinds()
{
    static const std::vector<Kind> all = {
        { "reload",  &drops::Choice::reload, 0, { 0, 90, 120, 150, 180, 240, 300, 360, 480, 600, 900, 1200, 1800 } },
        { "limit",   0, &drops::Choice::limit, { 0, 1, 2, 3, 4, 5, 6, 8, 10, 15, 20 } },
        { "atonce",  0, &drops::Choice::atOnce, { 0, 1, 2, 3, 4, 5, 6 } },
        { "first",   &drops::Choice::first, 0, { 0, 30, 60, 90, 120, 180, 240, 300, 420, 600, 900 } },
        { "players", 0, &drops::Choice::players, { 0, 4, 8, 12, 16, 24, 32, 48, 64 } } };
    return all;
}
int valueOf(const Kind& kind, const drops::Choice& one)
{
    const float value = kind.seconds ? one.*kind.seconds : static_cast<float>(one.*kind.count);
    return value > 0.0f && !(std::string(kind.name) == "reload" && value <= kAsset) ? static_cast<int>(value + 0.5f) : 0;
}

std::string clock(int seconds) { return seconds % 60 ? std::to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60) : std::to_string(seconds / 60) + " min"; }

Rml::String image(const std::string& file) { return file.empty() ? Rml::String("none") : "image( \"" + file + "\" contain center center )"; }

bool same(const drops::Choice& a, const drops::Choice& b)
{
    if (!drops::alike(a.vehicle, b.vehicle))
        return false;
    for (const Kind& kind : kinds())
        if (valueOf(kind, a) != valueOf(kind, b))
            return false;
    return true;
}
bool same(const std::vector<drops::Choice>& a, const std::vector<drops::Choice>& b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const drops::Choice& one, const drops::Choice& other) { return same(one, other); });
}
int numberOf(const Rml::VariantList& with, std::size_t place) { return place < with.size() ? with[place].Get<int>(-1) : -1; }

} // anonymous namespace

void DropsPanel::bind(Rml::DataModelConstructor& model, std::function<void(bool click)> changed)
{
    if (auto set = model.RegisterStruct<ShownDropSet>())
    {
        set.RegisterMember("name", &ShownDropSet::name);
        set.RegisterMember("value", &ShownDropSet::value);
        set.RegisterMember("first", &ShownDropSet::first);
        set.RegisterMember("last", &ShownDropSet::last);
        set.RegisterMember("own", &ShownDropSet::own);
    }
    model.RegisterArray<std::vector<ShownDropSet>>();
    if (auto drop = model.RegisterStruct<ShownDrop>())
    {
        drop.RegisterMember("icon", &ShownDrop::icon);
        drop.RegisterMember("name", &ShownDrop::name);
        drop.RegisterMember("told", &ShownDrop::told);
        drop.RegisterMember("open", &ShownDrop::open);
        drop.RegisterMember("first", &ShownDrop::first);
        drop.RegisterMember("sets", &ShownDrop::sets);
    }
    model.RegisterArray<std::vector<ShownDrop>>();
    if (auto offer = model.RegisterStruct<ShownDropOffer>())
    {
        offer.RegisterMember("icon", &ShownDropOffer::icon);
        offer.RegisterMember("name", &ShownDropOffer::name);
        offer.RegisterMember("kind", &ShownDropOffer::kind);
    }
    model.RegisterArray<std::vector<ShownDropOffer>>();
    model.Bind("drops", &m_drops);
    model.Bind("dropOffers", &m_offers);
    model.Bind("dropSide", &m_sideShown);
    model.Bind("dropFirst", &m_names[0]);
    model.Bind("dropSecond", &m_names[1]);
    model.Bind("dropTogether", &m_together);
    model.Bind("dropOwn", &m_own);
    model.Bind("dropAdds", &m_adds);
    model.Bind("dropAll", &m_all);
    model.Bind("dropReads", &m_reads);
    model.Bind("dropFolds", &m_folds);
    model.Bind("dropSum", &m_sum);
    model.Bind("dropAny", &m_any);

    const auto on = [&](const char* name, std::function<void(const Rml::VariantList&)> action) {
        model.BindEventCallback(name, [action, changed](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& with) {
            action(with);
            event.StopPropagation();            // the cross of a line is not a press on the line
            changed(true);
        });
    };
    on("dropFold", [this](const Rml::VariantList&) { m_folds = !m_folds; m_model.DirtyVariable("dropFolds"); });
    on("dropShow", [this](const Rml::VariantList& with) {
        m_side = numberOf(with, 0) == 2 ? 2 : 1;
        m_open.clear();
    });
    on("dropOpen", [this](const Rml::VariantList& with) {
        const std::vector<drops::Choice> all = now();
        const int place = numberOf(with, 0);
        if (place >= 0 && place < static_cast<int>(all.size()))
            m_open = m_open == all[place].vehicle ? std::string() : all[place].vehicle;
    });
    on("dropSet", [this](const Rml::VariantList& with) { step(numberOf(with, 0), numberOf(with, 1), numberOf(with, 2)); });
    on("dropOut", [this](const Rml::VariantList& with) {
        std::vector<drops::Choice> all = now();
        const int place = numberOf(with, 0);
        if (place < 0 || place >= static_cast<int>(all.size()))
            return;
        all.erase(all.begin() + place);
        put(all, together());
    });
    on("dropUp", [this](const Rml::VariantList& with) {
        std::vector<drops::Choice> all = now();
        const int place = numberOf(with, 0);
        if (place < 1 || place >= static_cast<int>(all.size()))
            return;
        std::swap(all[place], all[place - 1]);
        put(all, together());
    });
    on("dropMany", [this](const Rml::VariantList& with) { put(now(), std::max(1, std::min(drops::kMostTogether, together() + numberOf(with, 0)))); });
    on("dropMore", [this](const Rml::VariantList&) { m_adds = !m_adds; m_all = false; m_model.DirtyVariable("dropAdds"); m_model.DirtyVariable("dropAll"); });
    on("dropEvery", [this](const Rml::VariantList&) { m_all = true; m_model.DirtyVariable("dropAll"); });
    on("dropAdd", [this](const Rml::VariantList& with) {
        std::vector<drops::Choice> all = now();
        const int place = numberOf(with, 0);
        if (place < 0 || place >= static_cast<int>(m_offered.size()) || all.size() >= drops::kMost || drops::placeOf(all, m_offered[place]) >= 0)
            return;
        drops::Choice one;
        one.vehicle = m_offered[place];
        const int there = m_card ? drops::placeOf(m_card->drops.of(m_side), one.vehicle) : -1;      // with what the map says of it
        all.push_back(there < 0 ? one : m_card->drops.of(m_side)[there]);
        m_open = one.vehicle;
        put(all, together());
    });
    on("dropBack", [this](const Rml::VariantList&) {
        if (!m_card)
            return;
        m_open.clear();
        put(m_card->drops.of(m_side), m_card->drops.most(m_side));
    });
}

drops::OfMatch DropsPanel::match() const
{
    const drops::OfMatch of = drops::matchOf(m_setup.drops);
    return drops::alike(of.map, m_setup.map) ? of : drops::OfMatch();
}

std::vector<drops::Choice> DropsPanel::of(int side) const { return m_card ? drops::together(m_card->drops, match(), side) : std::vector<drops::Choice>(); }

int DropsPanel::together() const
{
    const drops::OfMatch of = match();
    const int own = of.own[m_side - 1] ? of.total[m_side - 1] : -1, map = m_card ? m_card->drops.most(m_side) : -1;
    return own >= 0 ? own : map >= 0 ? map : kTogether;
}

// What is the same as on the map is not kept: it stays that of the map when somebody writes something else there.
void DropsPanel::put(const std::vector<drops::Choice>& all, int together)
{
    if (!m_card)
        return;
    drops::OfMatch of = match();
    const int map = m_card->drops.most(m_side) < 0 ? kTogether : m_card->drops.most(m_side), side = m_side - 1;
    const bool plain = same(all, m_card->drops.of(m_side)) && (together < 0 || together == map);
    of.map = m_setup.map;
    of.own[side] = !plain;
    of.all[side] = plain ? std::vector<drops::Choice>() : all;
    of.total[side] = plain || together == map ? -1 : together;
    const std::string text = drops::write(of);
    if (text == m_setup.drops)
        return;
    m_setup.drops = text;
    keepBots(m_matches, m_setup, m_setup.map);
    m_changed = true;
}

void DropsPanel::step(int place, int set, int by)
{
    std::vector<drops::Choice> all = now();
    if (place < 0 || place >= static_cast<int>(all.size()) || set < 0 || set >= static_cast<int>(kinds().size()) || !by)
        return;
    const Kind& kind = kinds()[set];
    const int from = valueOf(kind, all[place]);
    int to = from;
    for (const int value : kind.values)         // from one that the page does not offer to the next that it does
        if (by > 0 ? value > from : value < from)
        {
            to = value;
            if (by > 0)
                break;
        }
    if (kind.seconds)
        all[place].*kind.seconds = to ? static_cast<float>(to) : -1.0f;
    else
        all[place].*kind.count = to ? to : -1;
    put(all, together());
}

bool DropsPanel::changed()
{
    const bool was = m_changed;
    m_changed = false;
    return was;
}

const CardRide* DropsPanel::rideOf(const std::string& vehicle) const
{
    bool done = false;
    for (const std::vector<CardRide>* const all : { m_card ? &m_card->rides : 0, m_rides && m_all ? &m_rides(done) : 0 })
        if (all)
            for (const CardRide& one : *all)
                if (drops::alike(one.vehicle, vehicle))
                    return &one;
    return 0;
}

void DropsPanel::show(const MapCard* card, const std::string (&sides)[2], bool there)
{
    m_card = card;
    if (m_map != m_setup.map)
    {
        m_map = m_setup.map;
        m_open.clear();
    }
    if (!there || !card)
    {
        m_adds = m_all = false;
        return;
    }
    const auto say = [this](auto& shown, const auto& value, const char* name) {
        if (shown == value)
            return;
        shown = value;
        m_model.DirtyVariable(name);
    };
    for (int t = 0; t < 2; ++t)
        say(m_names[t], Rml::String(sides[t].empty() ? m_text("rule.side") + " " + std::to_string(t + 1) : sides[t]), t ? "dropSecond" : "dropFirst");
    // Folded: how many each side has.
    say(m_sum, m_names[0] + " " + std::to_string(of(1).size()) + "  \xC2\xB7  " + m_names[1] + " " + std::to_string(of(2).size()), "dropSum");
    say(m_any, match().says(), "dropAny");
    if (!m_folds)
        return;
    say(m_sideShown, m_side, "dropSide");
    say(m_together, Rml::String(std::to_string(together())), "dropTogether");
    say(m_own, match().own[m_side - 1], "dropOwn");

    const auto called = [this](const std::string& vehicle, const CardRide* ride) {
        const std::string kind = ride && !ride->kind.empty() ? m_text("kind." + ride->kind) : std::string();
        return ride && !ride->name.empty() ? ride->name : !kind.empty() ? kind + " (" + vehicle + ")" : vehicle;
    };
    const std::vector<drops::Choice> all = now();
    std::vector<ShownDrop> shown;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const CardRide* const ride = rideOf(all[i].vehicle);
        ShownDrop one;
        one.icon = image(ride ? ride->icon : std::string());
        const std::string named = all[i].name.empty() ? std::string() : m_text(all[i].name);
        one.name = named.empty() ? called(all[i].vehicle, ride) : named;
        one.open = m_open == all[i].vehicle;
        one.first = i == 0;
        for (const Kind& kind : kinds())
        {
            const int value = valueOf(kind, all[i]);
            const std::string key = std::string("drop.") + kind.name;
            ShownDropSet set;
            set.name = m_text(key);
            set.value = value ? kind.seconds ? clock(value) : std::to_string(value) : m_text(key + ".none");
            set.first = value <= kind.values.front();
            set.last = value >= kind.values.back();
            set.own = value != 0;
            if (value && &kind != &kinds().back())      // on one line, what is said of it
                one.told += (one.told.empty() ? "" : "  \xC2\xB7  ") + filled(m_text(key + ".told"), "#", set.value);
            if (one.open)
                one.sets.push_back(set);
        }
        if (one.told.empty())
            one.told = m_text("drop.plain");
        if (ride && dice::hfe::matchrules::removes(m_setup.rules[dice::hfe::matchrules::Vehicles], ride->kind))
            one.told = m_text("drop.removed");      // the rule of the match that takes its kind away
        shown.push_back(one);
    }
    say(m_drops, shown, "drops");

    // What else could fall: what the map has, of this side first; then, when he wants, everything of the mod.
    std::vector<ShownDropOffer> offers;
    std::vector<std::string> offered;
    bool done = true;
    const auto offer = [&](const CardRide& ride) {
        if (drops::placeOf(all, ride.vehicle) >= 0 || std::find(offered.begin(), offered.end(), ride.vehicle) != offered.end())
            return;
        ShownDropOffer one;
        one.icon = image(ride.icon);
        one.name = called(ride.vehicle, &ride);
        one.kind = ride.kind.empty() || ride.name.empty() ? std::string() : m_text("kind." + ride.kind);
        offers.push_back(one);
        offered.push_back(ride.vehicle);
    };
    if (m_adds && all.size() < drops::kMost)
    {
        for (const int team : { m_side, 3 - m_side, 0 })
            for (const CardRide& ride : card->rides)
                if (ride.team == team)
                    offer(ride);
        if (m_all && m_rides)
            for (const CardRide& ride : m_rides(done))
                offer(ride);
    }
    // Two that are called the same are told apart by what the scripts call them.
    for (std::size_t i = 0; i < offers.size(); ++i)
    {
        int same = 0;
        for (const ShownDropOffer& other : offers)
            same += other.name == offers[i].name;
        for (const ShownDrop& other : m_drops)
            same += other.name == offers[i].name;
        if (same > 1)
            offers[i].kind = offered[i];
    }
    say(m_reads, !done, "dropReads");
    m_offered.swap(offered);
    say(m_offers, offers, "dropOffers");
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
