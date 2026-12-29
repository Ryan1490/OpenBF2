// [CHOSEN, not recovered] See ModernMenuHelp.h and docs/pages.md, "Help".
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#include "ModernMenuHelp.h"
#include "ModernMenuWords.h"

#include "../../Game/Pages/PageContents.h"

#include <algorithm>
#include <cstdio>

namespace modernmenu {

using dice::hfe::pages::contents;

namespace {

Rml::String clock(double seconds)
{
    char text[24];
    const int whole = static_cast<int>(seconds + 0.5);
    std::snprintf(text, sizeof(text), "%d:%02d", whole / 60, whole % 60);
    return text;
}

// "[[help.yourMap]]" in a drawing is a text of the pages, "[[]]" the name of what it is about.
std::string worded(std::string rml, const HelpSheet::Text& text, const std::string& name)
{
    for (std::size_t at = 0; (at = rml.find("[[", at)) != std::string::npos;)
    {
        const std::size_t end = rml.find("]]", at);
        if (end == std::string::npos)
            break;
        const std::string said = Rml::StringUtilities::EncodeRml(end == at + 2 ? name : text(rml.substr(at + 2, end - at - 2)));
        rml.replace(at, end + 2 - at, said);
        at += said.size();
    }
    return rml;
}

} // anonymous namespace

void HelpSheet::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<ShownHelpTopic>())
    {
        one.RegisterMember("icon", &ShownHelpTopic::icon);
        one.RegisterMember("name", &ShownHelpTopic::name);
        one.RegisterMember("head", &ShownHelpTopic::head);
        one.RegisterMember("on", &ShownHelpTopic::on);
    }
    model.RegisterArray<std::vector<ShownHelpTopic>>();
    if (auto one = model.RegisterStruct<ShownHelpLine>())
    {
        one.RegisterMember("name", &ShownHelpLine::name);
        one.RegisterMember("told", &ShownHelpLine::told);
    }
    model.RegisterArray<std::vector<ShownHelpLine>>();
    if (auto one = model.RegisterStruct<ShownHelpWay>())
    {
        one.RegisterMember("name", &ShownHelpWay::name);
        one.RegisterMember("on", &ShownHelpWay::on);
    }
    model.RegisterArray<std::vector<ShownHelpWay>>();
    model.Bind("helpTopics", &m_list);
    model.Bind("helpTitle", &m_title);
    model.Bind("helpTold", &m_told);
    model.Bind("helpOwn", &m_own);
    model.Bind("helpFacets", &m_facets);
    model.Bind("helpFacetTold", &m_facetTold);
    model.Bind("helpFacts", &m_facts);
    model.Bind("helpSets", &m_sets);
    model.BindEventCallback("helpClose", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { close(); });
    model.BindEventCallback("helpTopic", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { show(told.empty() ? -1 : told[0].Get<int>(-1), -1); });
    model.BindEventCallback("helpFacet", [this](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& told) { show(m_topic, told.empty() ? -1 : told[0].Get<int>(-1)); });
}

void HelpSheet::open(bool commands, const std::vector<CommandAsset>& assets, const std::string& first)
{
    close();
    m_assets = assets;
    m_topics.clear();
    const auto head = [this](const char* key) {
        Topic one;
        one.head = true;
        one.name = m_text(key);
        m_topics.push_back(one);
    };
    // The orders that the page has, for a mod may have left some of them out.
    const auto orders = [&] {
        const std::vector<std::string> names = contents().list(commands ? "command.orders" : "wheel.orders");
        if (!names.empty())
            head(commands ? "help.commands" : "help.orders");
        for (const std::string& name : names)
        {
            Topic one;
            one.name = m_text(!commands ? "order." + name : name == "repair" ? std::string("command.mend") : "command." + name);
            one.icon = "images/order_" + name + ".png";
            one.key = (commands ? "help.command." : "help.order.") + name;
            one.drawing = name;
            one.like = name == "defend" ? "cover" : std::string();
            m_topics.push_back(one);
        }
    };
    const auto means = [&] {
        if (!m_assets.empty())
            head(commands ? "help.means" : "help.asks");
        for (std::size_t i = 0; i < m_assets.size(); ++i)
        {
            const CommandAsset& asset = m_assets[i];
            Topic one;
            one.name = m_text(asset.title.empty() ? "order." + asset.name : asset.title);
            one.icon = asset.icon.empty() ? "images/order_" + asset.name + ".png" : asset.icon;
            // What a mod lets fall may be anything that comes down by parachute, and what strikes there need not come out of a gun.
            const bool own = asset.number > CommandAsset::Scan;
            one.key = "help.asset." + (own && asset.name == "crate" ? "drop" : own && asset.name == "artillery" ? "strike" : asset.name);
            one.drawing = own && asset.name == "crate" ? "drop" : asset.name;
            one.like = one.drawing == "drop" ? "vehicle" : std::string();
            one.asset = static_cast<int>(i);
            const std::vector<int> stand = m_dials.of(asset);
            for (std::size_t j = 0; j < asset.dials.size(); ++j)
                if ((asset.dials[j].name == "mode" || asset.dials[j].name == "effect") && !asset.dials[j].goes())
                {
                    one.facets = asset.dials[j].notches;
                    one.facet = stand[j];
                }
            if (asset.name == "drone" || asset.name == "jam")
            {
                if (one.facets.empty())
                    one.facets.push_back(asset.name == "drone" ? "sweep" : "blind");        // the server says no more of it
                if (asset.name == "drone" && asset.speed > 0.0)
                    one.facets.push_back("path");
                if (asset.name == "drone" && asset.follow > 0.0)
                    one.facets.push_back("follow");
            }
            m_topics.push_back(one);
        }
    };
    commands ? means() : orders();
    commands ? orders() : means();
    m_document = m_topics.empty() ? nullptr : m_context.LoadDocument("page:/help.rml");
    if (!m_document)
        return;
    m_there = m_document->GetObserverPtr();
    // What the page has by itself, to which the sheet of each drawing is added.
    const Rml::SharedPtr<Rml::StyleSheetContainer> nothing = Rml::Factory::InstanceStyleSheetString(".hNothing { left: 0; }");
    if (nothing && m_document->GetStyleSheetContainer())
        m_sheet = m_document->GetStyleSheetContainer()->CombineStyleSheetContainer(*nothing);
    int at = -1;
    for (std::size_t i = 0; i < m_topics.size(); ++i)
        if (!m_topics[i].head && (at < 0 || (!first.empty() && m_topics[i].drawing == first && m_topics[at].drawing != first)))
            at = static_cast<int>(i);
    show(at, -1);
    m_document->Show(Rml::ModalFlag::Modal, Rml::FocusFlag::Document);
}

bool HelpSheet::close()
{
    const bool was = isOpen();
    if (was)
        m_document->Close();
    m_document = nullptr;
    m_there = Rml::ObserverPtr<Rml::Element>();
    m_sheet.reset();
    return was;
}

// Its text, if there is one: a key without a text is given back as it is.
void HelpSheet::tell(std::vector<ShownHelpLine>& facts, const std::string& key, const char* part) const
{
    const std::string whole = key + "." + part, told = m_text(whole);
    if (told == whole || told.empty())
        return;
    ShownHelpLine one;
    one.name = m_text(std::string("help.") + part);
    one.told = told;
    facts.push_back(one);
}

void HelpSheet::show(int topic, int facet)
{
    if (!isOpen() || topic < 0 || topic >= static_cast<int>(m_topics.size()) || m_topics[topic].head)
        return;
    const auto said = [this](const std::string& key) {
        const std::string told = m_text(key);
        return told == key ? std::string() : told;
    };
    Topic& one = m_topics[topic];
    m_topic = topic;
    one.facet = facet >= 0 ? facet : one.facet;
    one.facet = one.facets.empty() ? -1 : std::max(0, std::min(static_cast<int>(one.facets.size()) - 1, one.facet));
    const std::string way = one.facet < 0 ? std::string() : one.facets[one.facet];
    m_list.clear();
    for (std::size_t i = 0; i < m_topics.size(); ++i)
    {
        ShownHelpTopic line;
        line.name = m_topics[i].name;
        line.head = m_topics[i].head;
        line.on = static_cast<int>(i) == topic;
        line.icon = line.head ? Rml::String("none") : "image( \"" + m_topics[i].icon + "\" contain center center )";
        m_list.push_back(line);
    }
    m_title = one.name;
    m_told = said(one.key);
    m_facets.clear();
    for (std::size_t i = 0; one.facets.size() > 1 && i < one.facets.size(); ++i)
    {
        const std::string name = said("help.facet." + one.facets[i]), dial = said("notch.mode." + one.facets[i]), notch = said("notch." + one.facets[i]);
        ShownHelpWay line;
        line.name = !name.empty() ? name : !dial.empty() ? dial : !notch.empty() ? notch : one.facets[i];
        line.on = static_cast<int>(i) == one.facet;
        m_facets.push_back(line);
    }
    m_facetTold = way.empty() ? std::string() : said(one.key + "." + way);
    m_facts.clear();
    m_sets.clear();
    m_own.clear();
    if (one.asset >= 0)
    {
        const CommandAsset& asset = m_assets[one.asset];
        // What the mod says of it goes before that. Our own hints only say what to press on the page.
        m_own = asset.hint.empty() || asset.hint.compare(0, 8, "command.") == 0 ? std::string() : m_text(asset.hint);
        bool lasts = asset.lasts <= 0.0;
        for (const std::pair<std::string, std::string>& set : m_dials.ranges(asset))
        {
            ShownHelpLine line;
            line.name = set.first;
            line.told = set.second;
            m_sets.push_back(line);
        }
        for (const CommandDial& dial : asset.dials)
            lasts = lasts || dial.name == "duration";
        if (!lasts)
            m_sets.push_back(ShownHelpLine{m_text("dial.duration"), clock(asset.lasts)});
        if (asset.wait > 0.0)
            m_sets.push_back(ShownHelpLine{m_text("help.reload"), clock(asset.wait)});
        tell(m_facts, one.key, "seen");
        tell(m_facts, one.key, "against");
    }
    else
    {
        tell(m_facts, one.key, "give");
        tell(m_facts, one.key, "ends");
    }
    tell(m_facts, one.key, "note");
    for (const char* name : {"helpTopics", "helpTitle", "helpTold", "helpOwn", "helpFacets", "helpFacetTold", "helpFacts", "helpSets"})
        m_model.DirtyVariable(name);
    draw(one, way);
}

// The drawing itself: what is in it, and how it moves. A mod has its own in Menu/Pages/help, of an order or an asset that is only there as well.
void HelpSheet::draw(const Topic& topic, const std::string& facet)
{
    Rml::Element* const stage = m_document->GetElementById("helpStage");
    Rml::FileInterface* const files = Rml::GetFileInterface();
    if (!stage || !files)
        return;
    std::string name, rml, rcss;
    for (const std::string& one : { facet.empty() ? std::string() : topic.drawing + "_" + facet, topic.drawing, topic.like })
        if (rml.empty() && !one.empty())
        {
            name = one;
            if (!files->LoadFile("page:/help/" + name + ".rml", rml))
                rml.clear();
        }
    if (!rml.empty())
        files->LoadFile("page:/help/" + name + ".rcss", rcss);
    const Rml::SharedPtr<Rml::StyleSheetContainer> moves = rcss.empty() ? nullptr : Rml::Factory::InstanceStyleSheetString(rcss);
    stage->SetInnerRML("");                     // the old one goes before its sheet does
    if (moves && m_sheet)
        m_document->SetStyleSheetContainer(m_sheet->CombineStyleSheetContainer(*moves));
    stage->SetClass("empty", rml.empty());
    stage->SetInnerRML(worded(rml, m_text, topic.name));
    if (Rml::Element* const icon = stage->QuerySelector(".hKey .hIcon"))         // a mod has a picture of its own for it
        icon->SetProperty("decorator", "image( \"" + topic.icon + "\" contain center center )");
}

} // namespace modernmenu
#endif
