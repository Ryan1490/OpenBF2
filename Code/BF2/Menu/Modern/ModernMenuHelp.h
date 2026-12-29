// [CHOSEN, not recovered] docs/pages.md, "Help". Over the pages of the squad and of the commander: what each order makes them do and what each asset of a commander does,
// with a drawing that moves. It is a page of its own, help.rml, read when he asks for it, so the two others are none the slower for it. Part of ModernMenuUi.cpp's side
// (C++17, RmlUi).
#ifndef MENU_MODERN_HELP_H
#define MENU_MODERN_HELP_H

#include "ModernMenuDials.h"
#include "ModernMenuGame.h"

#include <RmlUi/Core.h>

#include <functional>
#include <string>
#include <vector>

namespace modernmenu {

struct ShownHelpTopic                       // a line of its list; head: what the lines below it have in common
{
    Rml::String icon = "none", name;
    bool        head = false, on = false;
};
struct ShownHelpLine { Rml::String name, told; };
struct ShownHelpWay { Rml::String name; bool on = false; };     // one of the ways in which the same asset works

class HelpSheet
{
public:
    typedef std::function<std::string(const std::string&)> Text;

    HelpSheet(Rml::Context& context, Text text) : m_context(context), m_text(text), m_dials(text) {}

    void bind(Rml::DataModelConstructor& model);
    void use(Rml::DataModelHandle model) { m_model = model; }
    // Of a commander, or of a leader and his men. The assets as those pages have them; `first`: the order or the kind of the asset that he has in his hand.
    void open(bool commands, const std::vector<CommandAsset>& assets, const std::string& first);
    bool close();                           // Escape, and when the page below it goes. False: it was not there
    bool isOpen() const { return m_document && m_there; }

private:
    struct Topic
    {
        std::string name, icon, key, drawing, like;         // key: its texts, "help.order.attack"; drawing: help/<drawing>.rml, or help/<drawing>_<facet>.rml; like: one that says the same
        bool        head = false;
        std::vector<std::string> facets;            // "sweep", "cone" ...
        int         facet = -1, asset = -1;
    };
    void show(int topic, int facet);
    void draw(const Topic& topic, const std::string& facet);
    void tell(std::vector<ShownHelpLine>& facts, const std::string& key, const char* part) const;

    Rml::Context&             m_context;
    Text                      m_text;
    AssetDials                m_dials;
    Rml::DataModelHandle      m_model;
    Rml::ElementDocument*     m_document = nullptr;
    Rml::ObserverPtr<Rml::Element> m_there;                 // it may go together with all the others
    Rml::SharedPtr<Rml::StyleSheetContainer> m_sheet;       // of help.rml alone, without that of a drawing
    std::vector<Topic>        m_topics;
    std::vector<CommandAsset> m_assets;
    int                       m_topic = -1;
    Rml::String               m_title, m_told, m_own, m_facetTold;
    std::vector<ShownHelpTopic> m_list;
    std::vector<ShownHelpWay> m_facets;
    std::vector<ShownHelpLine> m_facts, m_sets;
};

} // namespace modernmenu

#endif // MENU_MODERN_HELP_H
