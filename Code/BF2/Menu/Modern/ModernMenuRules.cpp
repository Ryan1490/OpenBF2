// [CHOSEN, not recovered] See ModernMenuRules.h and docs/match-rules.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuRules.h"

#include "ModernMenuCard.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace modernmenu {

using namespace dice::hfe::matchrules;

namespace {

const int kMostBots = 63;                   // and the player

int ruleNamed(const std::string& name)
{
    for (int i = 0; i < RuleCount; ++i)
        if (name == offer(static_cast<Rule>(i)).name)
            return i;
    return -1;
}

std::string word(const Rml::VariantList& with, size_t place)
{
    return place < with.size() ? with[place].Get<Rml::String>() : std::string();
}

bool same(const ShownRule& a, const ShownRule& b)
{
    return a.name == b.name && a.title == b.title && a.value == b.value && a.advice == b.advice && a.fill == b.fill && a.rail == b.rail
        && a.choice == b.choice && a.toggle == b.toggle && a.on == b.on && a.first == b.first && a.last == b.last && a.met == b.met;
}

bool same(const ShownMatch& a, const ShownMatch& b) { return a.name == b.name && a.note == b.note && a.chosen == b.chosen; }

template <class T> bool differs(const std::vector<T>& a, const std::vector<T>& b)
{
    return a.size() != b.size() || !std::equal(a.begin(), a.end(), b.begin(), [](const T& one, const T& other) { return same(one, other); });
}

} // anonymous namespace

Rules::Rules(GameSetup& setup, Matches& matches, Text text) : m_setup(setup), m_matches(matches), m_text(std::move(text)) {}

void Rules::bind(Rml::DataModelConstructor& model, std::function<void(bool click)> changed)
{
    if (auto rule = model.RegisterStruct<ShownRule>())
    {
        rule.RegisterMember("name", &ShownRule::name);
        rule.RegisterMember("title", &ShownRule::title);
        rule.RegisterMember("value", &ShownRule::value);
        rule.RegisterMember("advice", &ShownRule::advice);
        rule.RegisterMember("fill", &ShownRule::fill);
        rule.RegisterMember("rail", &ShownRule::rail);
        rule.RegisterMember("choice", &ShownRule::choice);
        rule.RegisterMember("toggle", &ShownRule::toggle);
        rule.RegisterMember("on", &ShownRule::on);
        rule.RegisterMember("first", &ShownRule::first);
        rule.RegisterMember("last", &ShownRule::last);
        rule.RegisterMember("met", &ShownRule::met);
    }
    model.RegisterArray<std::vector<ShownRule>>();
    if (auto match = model.RegisterStruct<ShownMatch>())
    {
        match.RegisterMember("name", &ShownMatch::name);
        match.RegisterMember("note", &ShownMatch::note);
        match.RegisterMember("chosen", &ShownMatch::chosen);
    }
    model.RegisterArray<std::vector<ShownMatch>>();
    model.Bind("ruleTab", &m_tab);
    model.Bind("rules", &m_rows);
    model.Bind("ownBots", &m_own);
    model.Bind("advisedBots", &m_met);
    model.Bind("savedMatches", &m_saved);
    model.Bind("matchName", &m_name);

    const auto on = [&](const char* name, std::function<void(const Rml::VariantList&)> action) {
        model.BindEventCallback(name, [action, changed](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& with) {
            action(with);
            changed(true);
        });
    };
    on("ruleShow", [this](const Rml::VariantList& with) { showTab(word(with, 0)); });
    on("ruleStep", [this](const Rml::VariantList& with) {
        const std::string name = word(with, 0);
        const int* const now = place(name);
        const std::vector<int> all = values(name);
        if (!now || all.empty())
            return;
        const int by = std::atoi(word(with, 1).c_str());
        const auto at = std::lower_bound(all.begin(), all.end(), *now);
        const int next = static_cast<int>(at - all.begin()) + (by > 0 && (at == all.end() || *at != *now) ? 0 : by);
        set(name, all[std::max(0, std::min(static_cast<int>(all.size()) - 1, next))]);
    });
    on("ruleSwitch", [this](const Rml::VariantList& with) {
        const std::string name = word(with, 0);
        if (name == "bots")
            m_setup.bots = !m_setup.bots;
        else if (name == "open")
            m_setup.open = !m_setup.open;
        else if (const int* const now = place(name))
            set(name, *now ? 0 : 1);
    });
    model.BindEventCallback("ruleRail", [this, changed](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& with) {
        const std::string name = word(with, 0);
        const std::vector<int> all = values(name);
        Rml::Element* const rail = event.GetCurrentElement();
        const float width = rail ? rail->GetBox().GetSize().x : 0.0f;
        if (width <= 0.0f || all.empty())
            return;
        const float x = event.GetParameter<float>("mouse_x", 0.0f) - rail->GetAbsoluteOffset(Rml::BoxArea::Content).x;
        set(name, all[static_cast<size_t>(std::max(0.0f, std::min(1.0f, x / width)) * (all.size() - 1) + 0.5f)]);
        changed(false);
    });
    on("botsAdvised", [this](const Rml::VariantList&) {
        for (const char* one : { "count", "share", "level1", "level2", "range" })
            if (advised(one) != -2)
                set(one, advised(one));
    });
    on("botsOfMap", [this](const Rml::VariantList&) {
        takeBots(m_setup, GameSetup());
        keepBots(m_matches, m_setup, m_setup.map);
        m_changed = true;
    });
    on("botsEverywhere", [this](const Rml::VariantList&) {
        m_matches.maps.clear();
        keepBots(m_matches, m_setup, "*");
        recallBots(m_matches, m_setup);
        for (GameSetup& one : m_matches.list)
            takeBots(one, m_setup);
        m_changed = true;
    });
    on("matchPick", [this](const Rml::VariantList& with) { pick(word(with, 0)); });
    on("matchSave", [this](const Rml::VariantList&) {
        const std::string name = plainName(m_name);
        if (name.empty())
            return;
        keepMatch(m_matches, m_setup, name);
        m_name.clear();
        m_model.DirtyVariable("matchName");
        m_changed = true;
    });
    on("matchDrop", [this](const Rml::VariantList& with) {
        dropMatch(m_matches, word(with, 0));
        m_changed = true;
    });
}

void Rules::showTab(const std::string& tab)
{
    m_turns = m_turns || m_tab != tab;
    m_tab = tab;
    m_model.DirtyVariable("ruleTab");
}

bool Rules::changed()
{
    const bool was = m_changed;
    m_changed = false;
    return was;
}

int* Rules::place(const std::string& name)
{
    if (name == "count")
        return &m_setup.botCount;
    if (name == "minutes")
        return &m_setup.minutes;
    if (name == "tickets")
        return &m_setup.tickets;
    const int rule = ruleNamed(name);
    return rule < 0 ? 0 : &m_setup.rules.value[rule];
}

// From the lowest.
std::vector<int> Rules::values(const std::string& name) const
{
    std::vector<int> all;
    if (name == "count")
    {
        all.push_back(-1);
        for (int i = 1; i <= kMostBots; ++i)
            all.push_back(i);
    }
    else if (name == "minutes")
        all = { 0, 10, 15, 20, 25, 30, 40, 45, 60, 90, 120 };
    else if (name == "tickets")
        for (int i = 10; i <= 400; i += i < 200 ? 5 : 10)
            all.push_back(i);
    else if (ruleNamed(name) >= 0)
    {
        all = offer(static_cast<Rule>(ruleNamed(name))).values;
        if (name == "rounds" && m_matches.edited >= 0)          // the next map of the list would never come
            all.erase(std::remove(all.begin(), all.end(), 0), all.end());
    }
    return all;
}

std::string Rules::told(const std::string& name, int value) const
{
    if (name == "count")
        return value < 0 ? m_text("rule.byMap") : std::to_string(value);
    if (name == "minutes")
        return value ? std::to_string(value) + " min" : m_text("menu.noLimit");
    if (name == "tickets")
    {
        const std::string own[] = { m_card ? Card::ticketsOf(*m_card, 0, value) : std::string(), m_card ? Card::ticketsOf(*m_card, 1, value) : std::string() };
        return own[0].empty() || own[1].empty() ? std::to_string(value) + " %" : own[0] == own[1] ? own[0] : own[0] + " / " + own[1];
    }
    if (name == "share")
    {
        const int bots = m_setup.botCount;
        const int first = bots < 0 ? value : static_cast<int>(std::floor(bots * value / 100.0 + 0.5));
        const std::string unit = bots < 0 ? " %" : "";
        return std::to_string(first) + unit + " / " + std::to_string((bots < 0 ? 100 : bots) - first) + unit;
    }
    if (name == "level1" || name == "level2")
        return m_text(value < 0 ? "level.mod" : "level." + std::to_string(value));
    if (name == "rounds")
        return value ? std::to_string(value) : m_text("rule.noEnd");
    if (name == "spawnTime" || name == "downTime" || name == "startDelay")
        return value < 0 ? m_text("rule.byServer") : std::to_string(value) + " s";
    if (name == "range" || name == "regenSpeed" || name == "vehicleDelay")
        return "\xC3\x97 " + std::to_string(value / 100) + (value % 100 ? "." + std::to_string(value % 100 / 10) + (value % 10 ? std::to_string(value % 10) : "") : "");
    return m_text("rule." + name + std::to_string(value));
}

int Rules::advised(const std::string& name) const
{
    if (!m_card)
        return -2;
    return name == "count" ? m_advice.count : name == "share" ? m_advice.share : name == "range" ? m_advice.range
         : name == "level1" || name == "level2" ? m_advice.level : -2;
}

void Rules::set(const std::string& name, int value)
{
    int* const now = place(name);
    if (!now || *now == value)
        return;
    *now = value;
    const int rule = ruleNamed(name);
    if (name == "count" || (rule >= 0 && ofBots(static_cast<Rule>(rule))))
        keepBots(m_matches, m_setup, m_setup.map);      // of this map, from now on
    m_changed = true;
}

// Everything of it but the map; the size is the nearest one that the map has.
void Rules::pick(const std::string& name)
{
    for (const GameSetup& one : m_matches.saved)
        if (one.map == name)
        {
            const std::string map = m_setup.map;
            m_setup = one;
            m_setup.map = map;
            keepBots(m_matches, m_setup, map);
            m_changed = true;
            return;
        }
}

void Rules::row(std::vector<ShownRule>& rows, const std::string& name, const std::string& title)
{
    const std::vector<int> all = values(name);
    const int* const now = place(name);
    if (!now || all.size() < 2)
        return;
    ShownRule one;
    one.name = name;
    one.title = title.empty() ? m_text("rule." + name) : title;
    one.toggle = all.size() == 2 && all[0] == 0 && all[1] == 1;
    one.choice = name == "level1" || name == "level2" || name == "brain" || name == "regen" || name == "vehicles" || name == "rounds"
              || name == "weather";
    one.rail = !one.toggle && !one.choice;
    one.on = one.toggle && *now != 0;
    if (!one.toggle)
        one.value = told(name, *now);
    const int at = static_cast<int>(std::lower_bound(all.begin(), all.end(), *now) - all.begin());
    one.fill = std::to_string(100.0 * std::min(at, static_cast<int>(all.size()) - 1) / (all.size() - 1)) + "%";
    one.first = *now <= all.front();
    one.last = *now >= all.back();
    if (advised(name) != -2)
    {
        one.met = *now == advised(name);
        one.advice = m_text("rule.advised") + " " + told(name, advised(name));
    }
    rows.push_back(one);
}

void Rules::yesNo(std::vector<ShownRule>& rows, const std::string& name, bool on, const std::string& note)
{
    ShownRule one;
    one.name = name;
    one.title = m_text("rule." + name);
    one.toggle = true;
    one.on = on;
    one.advice = note.empty() ? note : m_text(note);
    one.met = true;                         // it is said quietly
    rows.push_back(one);
}

void Rules::show(const MapCard* card, const std::string (&names)[2])
{
    m_card = card;
    for (int t = 0; t < 2; ++t)
        m_side[t] = names[t].empty() ? m_text("rule.side") + " " + std::to_string(t + 1) : names[t];
    m_advice = adviceFor(card ? groundOf(*card) : Ground());

    std::vector<ShownRule> rows;
    if (m_tab == "match")
    {
        if (m_matches.edited < 0)               // the same for a whole list
        {
            yesNo(rows, "bots", m_setup.bots, "");
            yesNo(rows, "open", m_setup.open, !m_setup.open ? "" : m_setup.bots ? "rule.openWithBots" : "rule.openAlone");
        }
        for (const char* one : { "tickets", "minutes", "rounds", "spawnTime", "vehicles", "weather" })
            row(rows, one);
    }
    else if (m_tab == "bots" && m_setup.bots)
    {
        row(rows, "count");
        row(rows, "share", m_side[0] + " / " + m_side[1]);
        if (m_setup.rules[Brain] == OriginalBots)       // they have one skill for both sides
            row(rows, "level1", m_text("rule.level"));
        else
            for (int t = 0; t < 2; ++t)
                row(rows, t ? "level2" : "level1", m_text("rule.level") + " " + m_side[t]);
        row(rows, "range");
        row(rows, "brain");
    }
    else if (m_tab == "rules")
        for (const char* one : { "downTime", "startDelay", "vehicleDelay", "regen", "regenSpeed", "hurtSoldiers", "hurtVehicles", "blastSoldiers",
                                 "blastVehicles", "mines", "realistic" })
            row(rows, one);
    if (differs(m_rows, rows))
    {
        m_rows.swap(rows);
        m_model.DirtyVariable("rules");
    }

    bool met = m_card != 0;
    for (const char* one : { "count", "share", "level1", "level2", "range" })
        met = met && *place(one) == advised(one);
    if (met != m_met)
    {
        m_met = met;
        m_model.DirtyVariable("advisedBots");
    }
    if (ownBots(m_setup) != m_own)
    {
        m_own = !m_own;
        m_model.DirtyVariable("ownBots");
    }

    std::vector<ShownMatch> saved;
    for (const GameSetup& one : m_matches.saved)
    {
        ShownMatch shown;
        shown.name = one.map;
        shown.note = m_text("mode." + one.mode) + ", " + std::to_string(one.size)
                   + (one.bots && one.botCount >= 0 ? ", " + std::to_string(one.botCount) + " " + m_text("menu.botsShort") : std::string())
                   + (one.rules[Vehicles] != EveryVehicle ? ", " + m_text("rule.vehicles" + std::to_string(one.rules[Vehicles])) : std::string());
        GameSetup here = one;
        here.map = m_setup.map;
        shown.chosen = here == m_setup;
        saved.push_back(shown);
    }
    if (differs(m_saved, saved))
    {
        m_saved.swap(saved);
        m_model.DirtyVariable("savedMatches");
    }
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
