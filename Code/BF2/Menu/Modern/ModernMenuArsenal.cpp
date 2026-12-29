// [CHOSEN, not recovered] See ModernMenuArsenal.h and docs/arsenal.md.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuArsenal.h"
#include "ModernMenuWords.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace modernmenu {

using dice::hfe::pages::contents;

namespace {

namespace arsenal = dice::hfe::arsenal;

const double kPause = 0.25;                     // seconds between two looks at his kit
const char* const kFacts[] = { "damage", "shots", "blast", "radius", "rate", "standing", "aimed", "moving", "recoil", "speed", "aimTime", "magazine", "magazines", "reload", "noise" };
static_assert(sizeof(kFacts) / sizeof(kFacts[0]) == arsenal::FactCount, "a text for each");

bool same(const ArsenalThing& a, const ArsenalThing& b)
{
    return a.slot == b.slot && a.item == b.item && std::set<std::string>(a.with.begin(), a.with.end()) == std::set<std::string>(b.with.begin(), b.with.end());
}
std::string wordsOf(const ArsenalThing& thing)
{
    std::string words = std::to_string(thing.slot) + ' ' + thing.item;
    for (const std::string& one : thing.with)
        words += '+' + one;
    return words;
}

Rml::String image(const std::string& file) { return file.empty() ? Rml::String("none") : "image( \"" + file + "\" contain center center )"; }
Rml::String pixels(double at) { char text[32]; std::snprintf(text, sizeof text, "%.1fpx", at); return text; }
Rml::String percent(double part) { char text[32]; std::snprintf(text, sizeof text, "%.1f%%", 100.0 * std::max(0.0, std::min(1.0, part))); return text; }

std::string withWord(std::string text, const std::string& word)
{
    const std::size_t at = text.find('#');
    return at == std::string::npos ? text : text.replace(at, 1, word);
}

} // anonymous namespace

void ArsenalPage::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownArm>())
    {
        one.RegisterMember("name", &ShownArm::name);
        one.RegisterMember("kind", &ShownArm::kind);
        one.RegisterMember("icon", &ShownArm::icon);
        one.RegisterMember("key", &ShownArm::key);
        one.RegisterMember("why", &ShownArm::why);
        one.RegisterMember("worn", &ShownArm::worn);
        one.RegisterMember("badges", &ShownArm::badges);
        one.RegisterMember("chosen", &ShownArm::chosen);
        one.RegisterMember("held", &ShownArm::held);
        one.RegisterMember("off", &ShownArm::off);
    }
    model.RegisterArray<std::vector<ShownArm>>();
    if (auto one = model.RegisterStruct<ShownPart>())
    {
        one.RegisterMember("name", &ShownPart::name);
        one.RegisterMember("icon", &ShownPart::icon);
        one.RegisterMember("chosen", &ShownPart::chosen);
        one.RegisterMember("off", &ShownPart::off);
        one.RegisterMember("left", &ShownPart::left);
    }
    model.RegisterArray<std::vector<ShownPart>>();
    if (auto one = model.RegisterStruct<ShownParts>())
    {
        one.RegisterMember("type", &ShownParts::type);
        one.RegisterMember("parts", &ShownParts::parts);
    }
    model.RegisterArray<std::vector<ShownParts>>();
    if (auto one = model.RegisterStruct<ShownStat>())
    {
        one.RegisterMember("name", &ShownStat::name);
        one.RegisterMember("before", &ShownStat::before);
        one.RegisterMember("after", &ShownStat::after);
        one.RegisterMember("part", &ShownStat::part);
        one.RegisterMember("from", &ShownStat::from);
        one.RegisterMember("gain", &ShownStat::gain);
        one.RegisterMember("better", &ShownStat::better);
        one.RegisterMember("plain", &ShownStat::plain);
    }
    model.RegisterArray<std::vector<ShownStat>>();
    if (auto one = model.RegisterStruct<ShownStroke>())
    {
        one.RegisterMember("left", &ShownStroke::left);
        one.RegisterMember("top", &ShownStroke::top);
        one.RegisterMember("width", &ShownStroke::width);
        one.RegisterMember("turn", &ShownStroke::turn);
        one.RegisterMember("other", &ShownStroke::other);
    }
    model.RegisterArray<std::vector<ShownStroke>>();
    if (auto one = model.RegisterStruct<ShownLabel>())
    {
        one.RegisterMember("type", &ShownLabel::type);
        one.RegisterMember("name", &ShownLabel::name);
        one.RegisterMember("left", &ShownLabel::left);
        one.RegisterMember("top", &ShownLabel::top);
        one.RegisterMember("lineLeft", &ShownLabel::lineLeft);
        one.RegisterMember("lineTop", &ShownLabel::lineTop);
        one.RegisterMember("line", &ShownLabel::line);
        one.RegisterMember("worn", &ShownLabel::worn);
        one.RegisterMember("there", &ShownLabel::there);
    }
    model.RegisterArray<std::vector<ShownLabel>>();

    model.Bind("armPlaces", &m_places);
    model.Bind("arms", &m_arms);
    model.Bind("armParts", &m_parts);
    model.Bind("armStats", &m_stats);
    model.Bind("armStrokes", &m_strokes);
    model.Bind("armLabels", &m_labels);
    model.Bind("armName", &m_name);
    model.Bind("armAbout", &m_about);
    model.Bind("armOtherOf", &m_otherOf);
    model.Bind("armStatsOf", &m_statsOf);
    model.Bind("armKnown", &m_known);
    model.Bind("armDiffers", &m_differs);
    model.Bind("armPins", &m_pins);
    model.Bind("armTake", &m_take);
    model.Bind("armMayTake", &m_mayTake);
    model.Bind("armOpens", &m_opens);
    model.Bind("armViews", &m_views);
    model.Bind("armBack", &m_back);
    model.Bind("armReach0", &m_reach[0]);
    model.Bind("armReach1", &m_reach[1]);
    model.Bind("armReach2", &m_reach[2]);
    model.Bind("armOfTried", &m_ofTried);
    model.Bind("armOfOther", &m_ofOther);

    const auto place = [](const Rml::VariantList& told, std::size_t which) { return which < told.size() ? told[which].Get<int>() : -1; };
    model.BindEventCallback("armPlace", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = place(told, 0);
        if (at < 0 || at >= static_cast<int>(m_now.slots.size()))
            return;
        m_game.say("press");
        open(m_now.slots[at].slot);
    });
    model.BindEventCallback("arm", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const SpawnSlot* const here = slot();
        const int at = place(told, 0);
        if (!here || at < 0 || at >= static_cast<int>(here->items.size()))
            return;
        m_game.say("press");
        const std::string& item = here->items[at].id;
        ArsenalThing next = m_held;             // back to his own, with what is on it
        if (item != m_held.item)
            next = m_game.arsenalAs(m_slot, item);
        m_tried = next;
        m_overArm.clear();
        m_next = 0.0;
    });
    model.BindEventCallback("armPart", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int type = place(told, 0), at = place(told, 1);
        if (type < 0 || at < 0 || type >= static_cast<int>(m_parts.size()) || at >= static_cast<int>(m_parts[type].parts.size()) || m_parts[type].parts[at].off)
            return;
        m_game.say("press");
        const ShownPart part = m_parts[type].parts[at];
        if (!part.id.empty())
            m_tried = m_game.arsenalPressed(m_tried, part.id);
        else
            for (const ShownPart& one : m_parts[type].parts)            // nothing of that kind
                if (one.chosen && !one.id.empty())
                    m_tried = m_game.arsenalPressed(m_tried, one.id);
        // What goes on the weapon that he has is on it at once: only another weapon waits for its button.
        if (const SpawnSlot* const here = slot())
            for (const SpawnItem& item : here->items)
                if (item.chosen && item.id == m_tried.item)
                    m_game.arsenalTakes(m_tried);
        m_overPart.clear();
        m_next = 0.0;
    });
    model.BindEventCallback("armOver", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const SpawnSlot* const here = slot();
        const int at = place(told, 0);
        m_overPart.clear();
        m_overArm = here && at >= 0 && at < static_cast<int>(here->items.size()) ? here->items[at].id : std::string();
    });
    model.BindEventCallback("armOverPart", [this, place](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int type = place(told, 0), at = place(told, 1);
        m_overArm.clear();
        m_overPart = type >= 0 && at >= 0 && type < static_cast<int>(m_parts.size()) && at < static_cast<int>(m_parts[type].parts.size()) ? m_parts[type].parts[at].id : Rml::String();
    });
    model.BindEventCallback("armTake", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        if (!m_mayTake)
            return;
        m_game.say("press");
        if (m_opens)
            m_game.spawnOpen();                 // his rank gives him this one: then he has it
        else
            m_game.arsenalTakes(m_tried);
        m_next = 0.0;
    });
    model.BindEventCallback("armPin", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("press");
        m_pinned = m_pinned.item.empty() ? m_tried : ArsenalThing();
        m_next = 0.0;
    });
    model.BindEventCallback("armBack", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        m_game.say("press");
        put(m_back, Rml::String(m_game.arsenalBack(told.empty() ? std::string() : told[0].Get<Rml::String>())), "armBack");
    });
    model.BindEventCallback("armHold", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        m_fromX = event.GetParameter<float>("mouse_x", 0.0f);
        m_fromY = event.GetParameter<float>("mouse_y", 0.0f);
    });
    model.BindEventCallback("armTurn", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        const float x = event.GetParameter<float>("mouse_x", 0.0f), y = event.GetParameter<float>("mouse_y", 0.0f);
        const Rml::Element* const area = event.GetCurrentElement();
        const float whole = area && area->GetContext() ? static_cast<float>(std::max(1, area->GetContext()->GetDimensions().y)) : 1080.0f;
        m_view.turn = std::remainder(m_view.turn - 300.0f * (x - m_fromX) / whole, 360.0f);
        m_view.tilt = std::max(-80.0f, std::min(80.0f, m_view.tilt - 200.0f * (y - m_fromY) / whole));       // the side that he sees follows the hand, both ways
        m_fromX = x;
        m_fromY = y;
    });
    model.BindEventCallback("armNearer", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) {
        m_view.larger = std::max(0.6f, std::min(5.0f, m_view.larger * std::pow(1.12f, -event.GetParameter<float>("wheel_delta_y", 0.0f))));
        event.StopPropagation();
    });
}

void ArsenalPage::opened()
{
    m_kit.clear();
    m_pinned = ArsenalThing();
    m_overArm.clear();
    m_overPart.clear();
    m_next = 0.0;
    put(m_back, Rml::String(m_game.arsenalBack(std::string())), "armBack");
}

void ArsenalPage::leaves() { m_game.arsenalBehind(false); }

const SpawnSlot* ArsenalPage::slot() const
{
    for (const SpawnSlot& one : m_now.slots)
        if (one.slot == m_slot)
            return &one;
    return nullptr;
}

const SpawnItem* ArsenalPage::tried() const
{
    if (const SpawnSlot* const here = slot())
        for (const SpawnItem& item : here->items)
            if (item.id == m_tried.item)
                return &item;
    return nullptr;
}

ArsenalThing ArsenalPage::over() const
{
    ArsenalThing thing;
    if (!m_overPart.empty())
        return m_game.arsenalPressed(m_tried, m_overPart);
    if (m_overArm.empty() || m_overArm == m_tried.item)
        return thing;
    return m_overArm == m_held.item ? m_held : m_game.arsenalAs(m_slot, m_overArm);
}

void ArsenalPage::open(int slot)
{
    m_slot = slot;
    m_held = m_tried = m_game.arsenalHas(slot);
    m_pinned = ArsenalThing();
    m_overArm.clear();
    m_overPart.clear();
    m_view = SpawnView();
    m_view.turn = 8.0f;
    m_view.tilt = 5.0f;
    m_next = 0.0;
}

static std::string numberTold(const std::function<std::string(const std::string&)>& words, double value, int places)
{
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", places, value);
    std::string told = text;
    const std::size_t point = told.find('.');
    return point == std::string::npos ? told : told.replace(point, 1, words("squad.comma"));
}

std::string ArsenalPage::number(double value, int places) const { return numberTold(m_text, value, places); }

const char* factName(arsenal::Fact fact) { return kFacts[fact]; }

std::string ArsenalPage::value(arsenal::Fact fact, const arsenal::Facts& facts) const { return factTold(m_text, fact, facts); }

// "auto, ×3, single": in the order in which a soldier would say it.
std::string modesTold(const std::function<std::string(const std::string&)>& text, const arsenal::Facts& facts)
{
    std::string told;
    const auto add = [&told](const std::string& one) { told += (told.empty() ? "" : ", ") + one; };
    if (facts.modes & arsenal::Automatic)
        add(text("fact.auto"));
    if (facts.modes & arsenal::Burst)
        add("\xC3\x97" + std::to_string(facts.burst > 1 ? facts.burst : 3));
    if (facts.modes & arsenal::Single)
        add(text(facts.modes == arsenal::Single ? "fact.singleOnly" : "fact.single"));
    return told;
}

std::string factTold(const std::function<std::string(const std::string&)>& text, arsenal::Fact fact, const arsenal::Facts& facts)
{
    const auto number = [&text](double value, int places) { return numberTold(text, value, places); };
    const double one = facts.value[fact];
    if (one < 0.0)
        return "\xE2\x80\x93";
    switch (fact)
    {
    case arsenal::Damage: return facts.pellets > 1 ? std::to_string(facts.pellets) + " \xC3\x97 " + number(one / facts.pellets, 0) : number(one, 0);
    case arsenal::Shots: return one > 0.0 ? number(one, 0) : std::string("\xE2\x80\x93");
    case arsenal::Radius: case arsenal::Noise: return number(one, one < 10.0 && std::fabs(one - std::round(one)) > 0.05 ? 1 : 0) + " m";
    case arsenal::Rate: return number(one, 0) + " " + text("fact.perMinute");
    case arsenal::Standing: case arsenal::Aimed: case arsenal::Moving: return one >= 100.0 ? number(one / 100.0, 1) + " m" : number(one, one < 10.0 ? 1 : 0) + " cm";
    case arsenal::Recoil: return number(one, 2);
    case arsenal::Speed: return number(one, 0) + " m/s";
    case arsenal::AimTime: return number(one, 2) + " s";
    case arsenal::Reload: return number(one, 1) + " s";
    default: return number(one, 0);
    }
}

std::string factCalled(const std::function<std::string(const std::string&)>& text, arsenal::Fact fact, const arsenal::Facts& facts)
{
    const std::string plain = std::string("fact.") + kFacts[fact], key = plain + "." + arsenal::sortName(facts.sort), own = text(key);
    return own == key || own.empty() ? text(plain) : own;
}

std::string fitCalled(const std::function<std::string(const std::string&)>& text, const SpawnFit& fit)
{
    const std::string key = "fit.is." + (fit.id.empty() || fit.id[0] != '=' ? fit.id : fit.id.substr(1)), own = text(key);
    return own == key || own.empty() ? fit.name.empty() ? fit.id : fit.name : own;
}

std::string wornTold(const std::function<std::string(const std::string&)>& text, const std::vector<SpawnFit>& fits)
{
    std::string told;
    for (const SpawnFit& fit : fits)
        if (fit.chosen)
            told += (told.empty() ? "" : ", ") + fitCalled(text, fit);
    return told;
}

std::string ArsenalPage::fitName(const SpawnFit& fit) const { return fitCalled(m_text, fit); }

void ArsenalPage::fillArms()
{
    std::vector<ShownArm> places, arms;
    for (const SpawnSlot& one : m_now.slots)
    {
        ShownArm shown;
        shown.kind = m_text(one.kind);
        shown.key = m_game.keyOf("weapon" + std::to_string(one.slot));
        if (shown.key.size() > 3)
            shown.key.clear();
        shown.chosen = one.slot == m_slot;
        for (const SpawnItem& item : one.items)
            if (item.chosen)
            {
                shown.name = item.name;
                shown.icon = image(one.icon.empty() ? item.icon : one.icon);
            }
        shown.worn = wornTold(m_text, one.fits);
        for (const SpawnFit& fit : one.fits)
            if (fit.chosen && !fit.icon.empty() && !fit.colours)
                shown.badges.push_back(image(fit.icon));
        places.push_back(shown);
    }
    if (const SpawnSlot* const here = slot())
        for (const SpawnItem& item : here->items)
        {
            ShownArm shown;
            shown.name = item.name;
            shown.icon = image(item.icon);
            shown.why = item.why.empty() ? Rml::String() : Rml::String(m_text(item.opens ? "arsenal.mayOpen" : item.why));
            shown.off = !item.why.empty() && !item.opens;
            shown.chosen = item.id == m_tried.item;
            shown.held = item.id == m_held.item;
            arms.push_back(shown);
        }
    const auto equal = [](const std::vector<ShownArm>& a, const std::vector<ShownArm>& b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const ShownArm& x, const ShownArm& y) {
            return x.name == y.name && x.kind == y.kind && x.icon == y.icon && x.key == y.key && x.why == y.why && x.worn == y.worn && x.badges == y.badges && x.chosen == y.chosen && x.held == y.held && x.off == y.off; });
    };
    if (!equal(m_places, places))
        m_places.swap(places), m_model.DirtyVariable("armPlaces");
    if (!equal(m_arms, arms))
        m_arms.swap(arms), m_model.DirtyVariable("arms");
}

void ArsenalPage::fillParts()
{
    std::vector<ShownParts> all;
    for (const SpawnFit& fit : m_sheet.fits)
    {
        auto type = std::find_if(all.begin(), all.end(), [&](const ShownParts& one) { return one.type == fit.type; });
        if (type == all.end())
        {
            ShownPart none;
            const std::string own = "fit.none." + fit.type, bare = m_text(own);        // without a colour of its own a weapon has that of the level
            none.name = bare == own ? m_text("fit.none") : bare;
            none.chosen = true;
            type = all.insert(all.end(), ShownParts{ fit.type, { none } });
        }
        ShownPart part;
        part.id = fit.id;
        part.name = fitName(fit);
        part.icon = image(fit.icon);
        part.chosen = fit.chosen;
        part.off = !fit.why.empty();
        part.left = !fit.why.empty() && fit.why[0] == '\x1f' ? Rml::String(cut(fit.why.substr(1), '\x1f')[1] + "/" + cut(fit.why.substr(1), '\x1f')[2]) : Rml::String();
        type->parts[0].chosen = type->parts[0].chosen && !fit.chosen;
        type->parts.push_back(part);
    }
    for (ShownParts& one : all)
    {
        const std::string key = "fit." + one.type, told = m_text(key);
        one.type = told == key ? one.type : Rml::String(told);
    }
    const bool equal = all.size() == m_parts.size() && std::equal(all.begin(), all.end(), m_parts.begin(), [](const ShownParts& a, const ShownParts& b) {
        return a.type == b.type && a.parts.size() == b.parts.size() && std::equal(a.parts.begin(), a.parts.end(), b.parts.begin(), [](const ShownPart& x, const ShownPart& y) {
            return x.id == y.id && x.name == y.name && x.icon == y.icon && x.chosen == y.chosen && x.off == y.off && x.left == y.left; }); });
    if (!equal)
        m_parts.swap(all), m_model.DirtyVariable("armParts");
}

// What changes from one to the other: the pieces by name for the same weapon, or the other weapon.
void ArsenalPage::fillStats()
{
    const ArsenalThing base = m_pinned.item.empty() ? m_held : m_pinned, looked = over();
    const ArsenalThing& now = looked.item.empty() ? m_tried : looked;
    const std::string said = wordsOf(base) + '|' + wordsOf(now) + '|' + m_kit;
    if (said == m_said)
        return;
    m_said = said;
    m_base = m_game.arsenalSheet(base);
    m_overSheet = looked.item.empty() ? m_sheet : m_game.arsenalSheet(looked);
    const arsenal::Facts& before = m_base.facts;
    const arsenal::Facts& after = m_overSheet.facts;
    const bool differs = !same(base, now) && before.any() && after.any();

    std::string of = m_text("arsenal.does");
    if (differs && base.item != now.item)
        of = withWord(m_text("arsenal.against"), m_base.name);
    else if (differs)
    {
        std::string more, less;
        for (const SpawnFit& fit : m_overSheet.fits)
        {
            const bool was = std::find(base.with.begin(), base.with.end(), fit.id) != base.with.end(), is = std::find(now.with.begin(), now.with.end(), fit.id) != now.with.end();
            if (is && !was)
                more += (more.empty() ? "" : ", ") + fitName(fit);
            if (was && !is)
                less += (less.empty() ? "" : ", ") + fitName(fit);
        }
        of = !more.empty() ? withWord(m_text("arsenal.with"), more) : !less.empty() ? withWord(m_text("arsenal.without"), less) : of;
    }
    put(m_statsOf, Rml::String(of), "armStatsOf");
    put(m_known, after.any(), "armKnown");
    put(m_differs, differs, "armDiffers");

    const arsenal::Scale scale = m_game.arsenalScale();
    m_stats.clear();
    std::vector<arsenal::Row> facts = arsenal::rows(differs ? before : after, after, scale);
    const std::vector<std::string>& wanted = contents().list("arsenal.facts");
    const auto place = [&wanted](const arsenal::Row& row) { return std::find(wanted.begin(), wanted.end(), kFacts[row.fact]) - wanted.begin(); };
    std::stable_sort(facts.begin(), facts.end(), [&place](const arsenal::Row& a, const arsenal::Row& b) { return place(a) < place(b); });
    for (const arsenal::Row& row : facts)
    {
        if (place(row) == static_cast<std::ptrdiff_t>(wanted.size()))
            continue;
        ShownStat one;
        one.name = factCalled(m_text, row.fact, after);
        one.before = differs ? Rml::String(value(row.fact, before)) : Rml::String();
        one.after = value(row.fact, after);
        const double low = std::min(row.partBefore, row.partAfter), high = std::max(row.partBefore, row.partAfter);
        one.part = percent(row.better || row.partBefore == row.partAfter ? low : row.partAfter);
        one.from = percent(low);
        one.gain = percent(row.better ? high - low : 0.0);
        one.better = row.better;
        if (row.fact == arsenal::Magazines && after.value[arsenal::Magazine] < 0.0)
            one.name = m_text("fact.carried");
        m_stats.push_back(one);
        if (row.fact == arsenal::Rate && after.modes)
        {
            ShownStat modes;
            modes.name = m_text("fact.modes");
            modes.before = differs ? Rml::String(modesTold(m_text, before)) : Rml::String();
            modes.after = modesTold(m_text, after);
            modes.plain = true;
            m_stats.push_back(modes);
        }
    }
    m_model.DirtyVariable("armStats");

    m_strokes.clear();
    const double reach = arsenal::reachOf(before, after), top = arsenal::topOf(before, after);
    if (Rml::Element* const area = m_find("armCurve"))
    {
        const Rml::Vector2f size = area->GetBox().GetSize();
        for (int other = differs ? 1 : 0; other >= 0; --other)
            for (const arsenal::Piece& piece : arsenal::curve(other ? before : after, reach, top))
            {
                const double x = piece.x0 * size.x, y = (1.0 - piece.y0) * size.y, across = (piece.x1 - piece.x0) * size.x, down = (piece.y0 - piece.y1) * size.y;
                ShownStroke stroke;
                stroke.left = pixels(x);
                stroke.top = pixels(y);
                stroke.width = pixels(std::sqrt(across * across + down * down) + 1.0);
                char turn[48];
                std::snprintf(turn, sizeof turn, "rotate(%.3fdeg)", std::atan2(down, across) * 57.29578);
                stroke.turn = turn;
                stroke.other = other != 0;
                m_strokes.push_back(stroke);
            }
        if (size.x < 1.0f || size.y < 1.0f)
            m_said.clear();                     // it is not laid out yet
    }
    m_model.DirtyVariable("armStrokes");
    put(m_reach[0], Rml::String("0 m"), "armReach0");
    put(m_reach[1], Rml::String(number(0.5 * reach, 0) + " m"), "armReach1");
    put(m_reach[2], Rml::String(number(reach, 0) + " m"), "armReach2");
    put(m_ofTried, Rml::String(m_overSheet.name), "armOfTried");
    put(m_ofOther, Rml::String(m_base.name), "armOfOther");
}

// The pieces that he can change, written round the weapon. Those that lie above its middle stand over it.
void ArsenalPage::fillLabels()
{
    Rml::Element* const area = m_views ? m_find("armShow") : nullptr;
    const float ratio = area && area->GetContext() ? area->GetContext()->GetDensityIndependentPixelRatio() : 1.0f;
    const Rml::Vector2f size = area ? area->GetBox().GetSize() : Rml::Vector2f(0.0f, 0.0f), from = area ? area->GetAbsoluteOffset() : Rml::Vector2f(0.0f, 0.0f);
    std::vector<ShownLabel> labels;
    struct Anchor { double x, y; };
    std::vector<Anchor> anchors;
    if (area && size.x > 1.0f)
        for (const ShownParts& type : m_parts)
        {
            std::string kind;
            for (const SpawnFit& fit : m_sheet.fits)
                for (const ShownPart& part : type.parts)
                    if (!part.id.empty() && part.id == fit.id)
                        kind = fit.type;
            const ArsenalSpot spot = m_game.arsenalSpot(kind);
            if (!spot.there || labels.size() >= 6)
                continue;
            ShownLabel label;
            label.type = type.type;
            for (const ShownPart& part : type.parts)
                if (part.chosen)
                {
                    label.name = part.name;
                    label.worn = !part.id.empty();
                }
            const Rml::Vector2i window = area->GetContext()->GetDimensions();
            const Anchor at = { spot.x * window.x - from.x, spot.y * window.y - from.y };
            label.there = at.x > 0.0 && at.x < size.x && at.y > 0.0 && at.y < size.y;
            anchors.push_back(at);
            labels.push_back(label);
        }
    const double wide = contents().number("arsenal.labelWidth") * ratio, high = contents().number("arsenal.labelHeight") * ratio, gap = contents().number("arsenal.labelGap") * ratio;
    for (const bool over : { true, false })
    {
        std::vector<std::size_t> row;
        for (std::size_t i = 0; i < labels.size(); ++i)
            if ((anchors[i].y < 0.5 * size.y) == over)
                row.push_back(i);
        std::sort(row.begin(), row.end(), [&](std::size_t a, std::size_t b) { return anchors[a].x < anchors[b].x; });
        double free = 0.0;
        std::vector<double> at;
        for (std::size_t place = 0; place < row.size(); ++place)
        {
            // no further right than those after it have room for
            const double most = size.x - (row.size() - place) * (wide + gap) + gap;
            at.push_back(std::max(free, std::min(most, anchors[row[place]].x - 0.5 * wide)));
            free = at.back() + wide + gap;
        }
        for (std::size_t place = 0; place < row.size(); ++place)
        {
            ShownLabel& label = labels[row[place]];
            const Anchor& anchor = anchors[row[place]];
            const double top = over ? 0.0 : size.y - high, x = std::max(at[place] + 8.0 * ratio, std::min(at[place] + wide - 8.0 * ratio, anchor.x));
            label.left = pixels(at[place]);
            label.top = pixels(top);
            label.lineLeft = pixels(x);
            label.lineTop = pixels(over ? high : anchor.y);
            label.line = pixels(label.there ? std::max(0.0, over ? anchor.y - high : top - anchor.y) : 0.0);
        }
    }
    const bool equal = labels.size() == m_labels.size() && std::equal(labels.begin(), labels.end(), m_labels.begin(), [](const ShownLabel& a, const ShownLabel& b) {
        return a.type == b.type && a.name == b.name && a.left == b.left && a.top == b.top && a.lineLeft == b.lineLeft && a.lineTop == b.lineTop && a.line == b.line && a.worn == b.worn; });
    if (!equal)
        m_labels.swap(labels), m_model.DirtyVariable("armLabels");
}

// The weapon in three dimensions: the game draws it behind the page, where the page has left room.
void ArsenalPage::view()
{
    put(m_views, m_game.arsenalViews() && !m_tried.item.empty(), "armViews");
    Rml::Element* const area = m_views ? m_find("armShow") : nullptr;
    if (!area || !area->IsVisible(true))
        return;
    const Rml::Vector2i window = area->GetContext()->GetDimensions();
    Rml::Rectanglef box = {};
    if (window.x < 1 || window.y < 1 || !Rml::ElementUtilities::GetBoundingBox(box, area, Rml::BoxArea::Border))
        return;
    m_view.slot = m_slot;
    m_view.thing = m_tried;
    m_view.left = box.Left() / window.x;
    m_view.width = box.Width() / window.x;
    m_view.top = (box.Top() + 0.14f * box.Height()) / window.y;     // between the labels
    m_view.height = 0.72f * box.Height() / window.y;
    m_view.aspect = static_cast<float>(window.x) / static_cast<float>(window.y);
    m_game.spawnView(m_view);
}

// For who makes a mod, and for tests: with OPENBF2_ARSENAL_TOUR=3 the page shows every weapon of the place that is open, bare and in each of its colours, for three
// seconds each, and says on the error stream which one it is.
void ArsenalPage::tour(double now)
{
    static const char* const s_wanted = std::getenv("OPENBF2_ARSENAL_TOUR");
    const double each = s_wanted ? std::atof(s_wanted) : 0.0;
    const SpawnSlot* const here = slot();
    if (each <= 0.0 || !here || now < m_tourAt)
        return;
    const std::string place = m_kit + '/' + std::to_string(m_slot);
    if (place != m_tourOf)
    {
        m_tourOf = place;
        m_tourLeft.clear();
        for (const SpawnItem& one : here->items)
            m_tourLeft.push_back(one.id);
    }
    if (m_tourLeft.empty())
        return;
    const std::string next = m_tourLeft.front();
    m_tourLeft.erase(m_tourLeft.begin());
    const std::size_t gap = next.find(' ');
    m_tried = m_game.arsenalAs(m_slot, next.substr(0, gap));
    if (gap != std::string::npos)
        m_tried = m_game.arsenalPressed(m_tried, next.substr(gap + 1));
    else
    {
        std::vector<std::string> more;
        for (const SpawnFit& fit : m_game.arsenalSheet(m_tried).fits)
            if (fit.type == "camo")
                more.push_back(next + ' ' + fit.id);
        m_tourLeft.insert(m_tourLeft.begin(), more.begin(), more.end());
    }
    m_tourAt = now + each;
    m_next = 0.0;
    std::fprintf(stderr, "arsenal tour: %s, %u left\n", next.c_str(), static_cast<unsigned>(m_tourLeft.size()));
    std::fflush(stderr);
}

void ArsenalPage::refresh(const SpawnScreen& spawn, double now)
{
    m_game.arsenalBehind(true);
    tour(now);
    if (now >= m_next || now < m_next - 2.0 * kPause)
    {
        m_next = now + kPause;
        m_now = spawn;
        std::string kit = std::to_string(spawn.side) + '/' + std::to_string(spawn.chosen);
        if (kit != m_kit || !slot())
        {
            m_kit = kit;
            int first = m_now.slots.empty() ? 0 : m_now.slots[0].slot;
            for (const SpawnSlot& one : m_now.slots)
                first = one.slot == 3 ? 3 : first;                  // the main weapon, in the original game and most mods
            open(first);
            m_next = now + kPause;
        }
        const ArsenalThing held = m_game.arsenalHas(m_slot);
        if (same(m_tried, m_held))
            m_tried = held;                     // he has changed it on the other page
        m_held = held;
        m_sheet = m_game.arsenalSheet(m_tried);
        fillArms();
        fillParts();

        const SpawnItem* const item = tried();
        put(m_name, Rml::String(m_sheet.name), "armName");
        std::string about;
        const arsenal::Facts& facts = m_sheet.facts;
        const auto add = [&about](const std::string& more) { about += (about.empty() || more.empty() ? "" : " \xC2\xB7 ") + more; };
        if (facts.value[arsenal::Magazine] > 0.0)
            add(withWord(m_text("arsenal.shots"), number(facts.value[arsenal::Magazine], 0)) + (facts.value[arsenal::Magazines] > 0.0 ? " \xC3\x97 " + number(facts.value[arsenal::Magazines], 0) : ""));
        else if (facts.value[arsenal::Magazines] > 0.0)
            add("\xC3\x97 " + number(facts.value[arsenal::Magazines], 0));
        if (facts.value[arsenal::Rate] > 0.0)
            add(value(arsenal::Rate, facts));
        add(modesTold(m_text, facts));
        put(m_about, Rml::String(about), "armAbout");
        put(m_otherOf, Rml::String(withWord(m_text("arsenal.instead"), m_game.arsenalSheet(m_held).name)), "armOtherOf");
        put(m_pins, !m_pinned.item.empty(), "armPins");
        const bool has = same(m_tried, m_held), opens = item && item->opens, may = item && (item->why.empty() || opens) && !has;
        put(m_opens, opens, "armOpens");
        put(m_mayTake, may, "armMayTake");
        put(m_take, Rml::String(m_text(has ? "arsenal.has" : opens ? "arsenal.open" : item && !item->why.empty() ? item->why : "arsenal.take")), "armTake");
    }
    fillStats();
    view();
    fillLabels();
}

} // namespace modernmenu
#endif
