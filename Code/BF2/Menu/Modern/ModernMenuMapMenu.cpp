// [CHOSEN, not recovered] See ModernMenuMapMenu.h and docs/commander.md.
#if defined(BF2_MODERN_MENU_UI)
#include "ModernMenuMapMenu.h"

#include <algorithm>

namespace modernmenu {

namespace {

bool same(const MenuWho& a, const MenuWho& b) { return a.name == b.name && a.colour == b.colour && a.id == b.id && a.on == b.on; }
bool same(const MenuDeed& a, const MenuDeed& b) { return a.icon == b.icon && a.name == b.name && a.told == b.told && a.id == b.id && a.off == b.off && a.waits == b.waits && a.on == b.on; }

template <class T> bool sameAs(const std::vector<T>& a, const std::vector<T>& b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const T& x, const T& y) { return same(x, y); });
}

} // anonymous namespace

bool same(const std::vector<MenuWho>& a, const std::vector<MenuWho>& b) { return sameAs(a, b); }
bool same(const std::vector<MenuDeed>& a, const std::vector<MenuDeed>& b) { return sameAs(a, b); }

void MapMenu::bind(Rml::DataModelConstructor& model)
{
    if (auto one = model.RegisterStruct<MenuWho>())
    {
        one.RegisterMember("name", &MenuWho::name);
        one.RegisterMember("colour", &MenuWho::colour);
        one.RegisterMember("on", &MenuWho::on);
    }
    model.RegisterArray<std::vector<MenuWho>>();
    if (auto one = model.RegisterStruct<MenuDeed>())
    {
        one.RegisterMember("icon", &MenuDeed::icon);
        one.RegisterMember("name", &MenuDeed::name);
        one.RegisterMember("told", &MenuDeed::told);
        one.RegisterMember("off", &MenuDeed::off);
        one.RegisterMember("waits", &MenuDeed::waits);
        one.RegisterMember("on", &MenuDeed::on);
    }
    model.RegisterArray<std::vector<MenuDeed>>();
    model.Bind("menuOpen", &m_open);
    model.Bind("menuTitle", &m_title);
    model.Bind("menuHint", &m_hint);
    model.Bind("menuWho", &m_who);
    model.Bind("menuDeeds", &m_deeds);
    model.Bind("menuMeansOf", &m_meansOf);
    model.Bind("menuMeans", &m_means);
    model.Bind("menuMarksOf", &m_marksOf);
    model.Bind("menuMarks", &m_marks);
    model.Bind("menuWordsOf", &m_wordsOf);
    model.Bind("menuWords", &m_words);
    const auto place = [](const Rml::VariantList& told) { return told.empty() ? -1 : told[0].Get<int>(); };
    model.BindEventCallback("menuWhom", [this, place](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) { event.StopPropagation(); press(Who, place(told)); });
    model.BindEventCallback("menuDeed", [this, place](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) { event.StopPropagation(); press(Order, place(told)); });
    model.BindEventCallback("menuUse", [this, place](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) { event.StopPropagation(); press(Means, place(told)); });
    model.BindEventCallback("menuMark", [this, place](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) { event.StopPropagation(); press(Mark, place(told)); });
    model.BindEventCallback("menuWord", [this, place](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& told) { event.StopPropagation(); press(Word, place(told)); });
    model.BindEventCallback("menuAway", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&) { event.StopPropagation(); close(); });
}

void MapMenu::press(Press what, int at)
{
    const int count = static_cast<int>(what == Who ? m_who.size() : listOf(what).size());
    if (!m_open || at < 0 || at >= count || (what != Who && listOf(what)[at].off))
        return;
    const int id = what == Who ? m_who[at].id : listOf(what)[at].id;
    if (what != Who)
        close();
    if (m_pressed)
        m_pressed(what, id);
}

void MapMenu::open(double left, double top, const std::string& title, const std::function<void(Press, int)>& pressed)
{
    m_at[0] = left;
    m_at[1] = top;
    m_pressed = pressed;
    m_title = title;
    m_open = true;
    m_model.DirtyVariable("menuTitle");
    m_model.DirtyVariable("menuOpen");
}

void MapMenu::fill(const std::string& hint, const std::vector<MenuWho>& who, const std::vector<MenuDeed>& deeds, const std::string& meansOf, const std::vector<MenuDeed>& means)
{
    if (m_hint != hint)
        m_hint = hint, m_model.DirtyVariable("menuHint");
    if (m_meansOf != meansOf)
        m_meansOf = meansOf, m_model.DirtyVariable("menuMeansOf");
    if (!sameAs(m_who, who))
        m_who = who, m_model.DirtyVariable("menuWho");
    if (!sameAs(m_deeds, deeds))
        m_deeds = deeds, m_model.DirtyVariable("menuDeeds");
    if (!sameAs(m_means, means))
        m_means = means, m_model.DirtyVariable("menuMeans");
}

void MapMenu::also(const std::string& marksOf, const std::vector<MenuDeed>& marks, const std::string& wordsOf, const std::vector<MenuDeed>& words)
{
    if (m_marksOf != marksOf)
        m_marksOf = marksOf, m_model.DirtyVariable("menuMarksOf");
    if (m_wordsOf != wordsOf)
        m_wordsOf = wordsOf, m_model.DirtyVariable("menuWordsOf");
    if (!sameAs(m_marks, marks))
        m_marks = marks, m_model.DirtyVariable("menuMarks");
    if (!sameAs(m_words, words))
        m_words = words, m_model.DirtyVariable("menuWords");
}

bool MapMenu::close()
{
    if (!m_open)
        return false;
    m_open = false;
    m_model.DirtyVariable("menuOpen");
    return true;
}

// Below and to the right of the pointer, and on its other side where there is no room.
void MapMenu::place(Rml::Vector2i size)
{
    Rml::Element* const box = m_open ? m_find("mapMenu") : nullptr;
    const Rml::Vector2f own = box ? box->GetBox().GetSize(Rml::BoxArea::Border) : Rml::Vector2f();
    if (!box || own.x < 2.0f || own.y < 2.0f)
        return;
    const double gap = 12.0, edge = 8.0;
    double left = m_at[0] + gap + own.x + edge > size.x ? m_at[0] - gap - own.x : m_at[0] + gap, top = m_at[1] - 20.0;
    left = std::max(edge, std::min(left, size.x - own.x - edge));
    top = std::max(edge, std::min(top, size.y - own.y - edge));
    const Rml::String wanted[2] = { std::to_string(static_cast<int>(left)) + "px", std::to_string(static_cast<int>(top)) + "px" };
    const Rml::Property* const now[2] = { box->GetLocalProperty(Rml::PropertyId::Left), box->GetLocalProperty(Rml::PropertyId::Top) };
    if (!now[0] || now[0]->ToString() != wanted[0])
        box->SetProperty(Rml::PropertyId::Left, Rml::Property(static_cast<float>(static_cast<int>(left)), Rml::Unit::PX));
    if (!now[1] || now[1]->ToString() != wanted[1])
        box->SetProperty(Rml::PropertyId::Top, Rml::Property(static_cast<float>(static_cast<int>(top)), Rml::Unit::PX));
}

} // namespace modernmenu
#endif
