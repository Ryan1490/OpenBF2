// [CHOSEN, not recovered] See ModernMenuAsking.h and docs/squads.md, "What he asks for".
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuAsking.h"
#include "ModernMenuWords.h"

#include "../../Game/Orders/AskBook.h"
#include "../../Game/Orders/OrderWheel.h"
#include "../../Game/Pages/PageContents.h"

#include <algorithm>

namespace modernmenu {
namespace {

namespace orders = dice::hfe::orders;
using dice::hfe::pages::contents;

std::string clock(int seconds) { return std::to_string(seconds / 60) + (seconds % 60 < 10 ? ":0" : ":") + std::to_string(seconds % 60); }
std::string joined(const std::string& one, const std::string& other) { return one.empty() ? other : other.empty() ? one : one + " \xC2\xB7 " + other; }
Rml::String percent(double part) { return std::to_string(static_cast<int>(100.0 * std::max(0.0, std::min(1.0, part)) + 0.5)) + "%"; }

} // anonymous namespace

void AskColumn::bind(Rml::DataModelConstructor& model, std::function<void(int id)> asks, std::function<void(int what)> orders, std::function<void()> again)
{
    m_again = std::move(again);
    if (auto one = model.RegisterStruct<ShownAsk>())
    {
        one.RegisterMember("icon", &ShownAsk::icon);
        one.RegisterMember("name", &ShownAsk::name);
        one.RegisterMember("key", &ShownAsk::key);
        one.RegisterMember("told", &ShownAsk::told);
        one.RegisterMember("part", &ShownAsk::part);
        one.RegisterMember("tone", &ShownAsk::tone);
        one.RegisterMember("on", &ShownAsk::on);
        one.RegisterMember("off", &ShownAsk::off);
        one.RegisterMember("bar", &ShownAsk::bar);
        one.RegisterMember("sets", &ShownAsk::sets);
        one.RegisterMember("open", &ShownAsk::open);
        one.RegisterMember("dials", &ShownAsk::dials);
    }
    model.RegisterArray<std::vector<ShownAsk>>();
    if (auto one = model.RegisterStruct<ShownSaying>())
    {
        one.RegisterMember("at", &ShownSaying::at);
        one.RegisterMember("who", &ShownSaying::who);
        one.RegisterMember("text", &ShownSaying::text);
        one.RegisterMember("tone", &ShownSaying::tone);
    }
    model.RegisterArray<std::vector<ShownSaying>>();
    model.Bind("chiefThere", &m_there);
    model.Bind("chiefOrdered", &m_ordered);
    model.Bind("chiefAnswers", &m_answers);
    model.Bind("chiefOrder", &m_order);
    model.Bind("chiefOrderTold", &m_orderTold);
    model.Bind("chiefOf", &m_of);
    model.Bind("chiefName", &m_commander);
    model.Bind("chiefAsks", &m_asks);
    model.Bind("chiefSaid", &m_said);
    model.Bind("chiefWhole", &m_whole);
    model.Bind("chiefMore", &m_more);
    model.BindEventCallback("chiefAsk", [this, asks](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        const int at = told.empty() ? -1 : told[0].Get<int>();
        if (at >= 0 && at < static_cast<int>(m_asks.size()) && !m_asks[at].off)
            asks(m_asks[at].id);
    });
    model.BindEventCallback("chiefSets", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        event.StopPropagation();                // the line below the arrow asks for it
        const int at = told.empty() ? -1 : told[0].Get<int>();
        if (at < 0 || at >= static_cast<int>(m_asks.size()))
            return;
        m_sets = m_asks[at].open ? -2 : m_asks[at].id;          // -2: folded up, although he has it in his hand
        m_game.say(m_sets >= 0 ? "open" : "close");
        m_again();
    });
    model.BindEventCallback("chiefDial", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        if (told.size() == 2)
            turned(told[0].Get<int>(-1), 0, told[1].Get<int>(-1));
    });
    model.BindEventCallback("chiefTurn", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) {
        if (told.size() == 2)
            turned(told[0].Get<int>(-1), told[1].Get<int>(0), -1);
    });
    model.BindEventCallback("chiefScroll", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) {
        const float wheel = event.GetParameter<float>("wheel_delta_y", 0.0f);
        if (told.empty() || wheel == 0.0f)
            return;
        event.StopPropagation();
        turned(told[0].Get<int>(-1), wheel < 0.0f ? 1 : -1, -1);
    });
    model.BindEventCallback("chiefDoes", [orders](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { orders(told.empty() ? 0 : told[0].Get<int>()); });
    model.BindEventCallback("chiefAll", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) {
        m_game.say("open");
        put(m_whole, !m_whole, "chiefWhole");
    });
}

void AskColumn::turned(int dial, int by, int notch)
{
    for (std::size_t i = 0; i < m_means.size(); ++i)
        if (idOf(m_means[i], i) == m_sets && (notch >= 0 ? m_dials.to(m_means[i].asset, dial, notch) : m_dials.turn(m_means[i].asset, dial, by)))
        {
            if (notch >= 0)
                m_game.say("press");
            m_again();
        }
}

double AskColumn::wide(const SquadMeans& one, bool& cone) const
{
    const std::vector<int> stand = m_dials.of(one.asset);
    cone = m_dials.cone(one.asset, stand);
    return m_dials.wide(one.asset, stand);
}

int AskColumn::idOf(const SquadMeans& one, std::size_t place)
{
    for (int i = 0; one.id.empty() && i < orders::kMeans; ++i)
        if (one.kind == orders::nameOf(static_cast<orders::Means>(i)))
            return i;
    return kOwnMeans + static_cast<int>(place);
}

std::string AskColumn::worded(const std::string& key, const SquadMeans& one) const
{
    const std::string own = key + "." + (one.id.empty() ? one.kind : "own"), told = m_text(own);
    return told.empty() || told == own ? m_text(key) : told;
}

std::string AskColumn::standOf(const SquadMeans& one, int& tone) const
{
    const std::string left = one.seconds > 0 ? clock(one.seconds) : std::string();
    switch (one.answer)
    {
    case orders::AskRefused:
        tone = 3;
        return (one.reason.empty() ? worded("ask.refused", one) : filled(filled(m_text("ask.refusedFor"), "#1", worded("ask.refused", one)), "#2", m_text(one.reason)))
             + (left.empty() || one.gone ? std::string() : ", " + left);
    case orders::AskPromised:
        tone = 1;
        return left.empty() ? worded("ask.promised", one) : filled(worded("ask.promisedIn", one), "#", left);
    case orders::AskComes:
        tone = 1;
        return one.place.empty() ? worded("ask.comes", one) : filled(worded("ask.comesTo", one), "#", one.place);
    case orders::AskWaits:
        tone = 2;
        return filled(worded("ask.waits", one), "#", clock(one.since));
    default:
        break;
    }
    if (one.gone)
    {
        tone = 3;
        return m_text(one.cut ? "command.cut" : one.why == "empty" || one.why == "few" ? "command.why." + one.why : "command.lost." + (one.id.empty() ? one.kind : std::string("own")));
    }
    if (one.running > 0)
    {
        tone = 1;
        return filled(m_text("command.runs"), "#", clock(one.running));
    }
    if (one.why == "busy" || one.why == "there")
    {
        tone = 2;
        return filled(m_text("command.why." + one.why), "#", left);
    }
    if (one.seconds > 0)
    {
        tone = 2;
        return filled(m_text("command.in"), "#", left);
    }
    tone = 0;
    if (!one.known)
        return m_text("ask.unknown");
    std::string rides;
    const std::size_t most = 3;
    for (std::size_t i = 0; i < one.rides.size() && i < most; ++i)
        rides += (i == 0 ? "" : i + 1 == one.rides.size() ? " " + m_text("ask.or") + " " : ", ") + one.rides[i];
    rides += one.rides.size() > most ? ", ..." : "";
    const std::string told = rides.empty() ? m_text("ask.ready") : joined(m_text("command.ready"), rides);
    return one.charges > 0 ? joined(told, filled(m_text("command.charges"), "#", std::to_string(one.charges))) : told;
}

void AskColumn::fill(const SquadScreen& now, const std::string& commander, const std::string& metres, bool there, bool may, int picked)
{
    put(m_there, there, "chiefThere");
    const SquadDuty& order = now.fromCommander;
    put(m_ordered, there && order.kind != 0, "chiefOrdered");
    put(m_answers, order.asks, "chiefAnswers");
    put(m_order, order.kind ? Rml::String(joined(m_text("squad.order." + std::to_string(order.kind)), order.place)) : Rml::String(), "chiefOrder");
    const std::string since = now.ordered < 60 ? filled(m_text("radio.ago"), "#", std::to_string(now.ordered)) : filled(m_text("command.minutesAgo"), "#", std::to_string(now.ordered / 60));
    put(m_orderTold, Rml::String(joined(joined(metres, since), order.kind && !order.asks ? m_text("squad.accepted") : std::string())), "chiefOrderTold");
    put(m_of, Rml::String(m_text(commander.empty() ? "squad.noChief" : "ask.of")), "chiefOf");
    put(m_commander, Rml::String(commander), "chiefName");

    // In the order of the pages, which a mod can change; what that does not name comes last.
    const std::vector<std::string> kinds = contents().list("squad.asks");
    std::vector<std::size_t> places;
    for (std::size_t i = 0; i < now.means.size(); ++i)
        places.push_back(i);
    std::stable_sort(places.begin(), places.end(), [&](std::size_t a, std::size_t b) {
        const auto rank = [&](std::size_t at) { return std::find(kinds.begin(), kinds.end(), now.means[at].kind) - kinds.begin(); };
        return rank(a) < rank(b);
    });
    m_means = now.means;
    if (picked != m_picked)                     // what he takes into his hand unfolds, and what he puts away folds up
        m_sets = picked;
    m_picked = picked;
    std::vector<ShownAsk> asks;
    std::vector<std::string> keys;
    for (const std::size_t place : places)
    {
        const SquadMeans& one = now.means[place];
        ShownAsk shown;
        shown.id = idOf(one, place);
        shown.icon = one.icon.empty() ? Rml::String("image( \"images/order_" + one.kind + ".png\" contain center center )") : Rml::String("image( \"" + one.icon + "\" contain center center )");
        shown.name = m_text(one.name);
        shown.on = may && picked == shown.id;
        shown.told = shown.on ? m_text(one.placed ? "ask.where" : "ask.now") : standOf(one, shown.tone);
        const std::vector<int> stand = m_dials.of(one.asset);
        std::vector<ShownDial> dials;
        std::string cost;
        m_dials.show(one.asset, stand, dials, cost);
        shown.sets = std::any_of(dials.begin(), dials.end(), [](const ShownDial& dial) { return !dial.quiet; });
        shown.open = shown.sets && m_sets == shown.id;
        if (shown.open)
            shown.dials = dials;
        else if (shown.sets && shown.tone == 0 && !m_dials.touched(one.asset).empty())          // how he has set it, without unfolding it
            shown.told = joined(shown.told, m_dials.summary(one.asset, stand, dials));
        shown.tone = shown.on ? 0 : shown.tone;
        shown.off = !may || commander.empty() || (one.gone && one.answer != orders::AskWaits);
        const std::string key = m_game.commandKey(one.kind);
        if (!key.empty() && std::find(keys.begin(), keys.end(), key) == keys.end())       // of two of a kind the first one has it
        {
            keys.push_back(key);
            shown.key = key;
        }
        shown.bar = !shown.on && one.answer != orders::AskRefused && !one.gone && (one.seconds > 0 || one.running > 0 || one.answer == orders::AskWaits);
        shown.part = one.seconds > 0 && one.whole > 0 ? percent(1.0 - static_cast<double>(one.seconds) / one.whole) : one.running > 0 ? percent(1.0) : percent(1.0 - one.since / 60.0);
        asks.push_back(shown);
    }
    put(m_asks, asks, "chiefAsks");

    std::vector<ShownSaying> said;
    for (std::size_t i = now.log.size(); i-- > 0 && said.size() < 30;)
    {
        const FieldMessage& told = now.log[i];
        ShownSaying one;
        one.at = clock(told.seconds);
        one.who = spoken(m_text, told.who);
        one.text = spoken(m_text, told.says);
        one.tone = told.tone == "good" ? 2 : told.tone == "danger" ? 3 : 0;
        said.push_back(one);
    }
    put(m_more, !said.empty(), "chiefMore");
    put(m_said, said, "chiefSaid");
}

int AskColumn::pressed(int virtualKey) const
{
    const bool letter = (virtualKey >= 'A' && virtualKey <= 'Z') || (virtualKey >= '0' && virtualKey <= '9'), high = virtualKey >= 0x70 && virtualKey < 0x70 + 24;     // F1 to F24
    const Rml::String key = letter ? Rml::String(1, static_cast<char>(virtualKey)) : high ? "F" + std::to_string(virtualKey - 0x70 + 1) : Rml::String();
    for (const ShownAsk& one : m_asks)
        if (m_there && !key.empty() && one.key == key)
            return one.off ? -2 : one.id;       // it is his key all the same: it does nothing else
    return -1;
}

bool AskColumn::takes(const std::string& key) const
{
    return m_there && std::any_of(m_asks.begin(), m_asks.end(), [&key](const ShownAsk& one) { return !key.empty() && one.key == key; });
}

} // namespace modernmenu
#endif
