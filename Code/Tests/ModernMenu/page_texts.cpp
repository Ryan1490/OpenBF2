// [CHOSEN, not recovered] [TEMP] Test tool, not part of the game: page_texts.h.
#include "page_texts.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace pagetexts {
namespace {

struct Area
{
    float x0 = -1e6f, y0 = -1e6f, x1 = 1e6f, y1 = 1e6f;
    bool  rolls = false;                    // up and down: words come in by its edges
};

std::string nameOf(const Rml::Element* element)
{
    std::string name = element->GetTagName();
    if (!element->GetId().empty())
        name += "#" + element->GetId();
    const std::string classes = element->GetClassNames();
    if (!classes.empty())
        name += "." + classes;
    std::replace(name.begin(), name.end(), ' ', '.');
    return name;
}

// Where it is drawn: the ground of a map, and all that stands on it, is laid out at the corner and moved from there by a transform.
Rml::Vector2f drawnAt(Rml::Element* element, Rml::BoxArea area)
{
    const Rml::Vector2f at = element->GetAbsoluteOffset(area);
    Rml::Vector2f laid = at;                    // the place in the layout of what is seen there
    Rml::Vector2f beside = at + Rml::Vector2f(100.0f, 100.0f);
    if (!element->Project(laid) || !element->Project(beside) || std::fabs(beside.x - laid.x) < 0.01f || std::fabs(beside.y - laid.y) < 0.01f)
        return at;
    const Rml::Vector2f larger(100.0f / (beside.x - laid.x), 100.0f / (beside.y - laid.y));       // it may be larger or smaller than it is laid out, as something pressed is
    return at + Rml::Vector2f(larger.x * (at.x - laid.x), larger.y * (at.y - laid.y));
}

// The parts of the ancestors that the words may be drawn in, and of the window.
Area areaOf(Rml::Element* element, bool window = true)
{
    Area area;
    if (Rml::Context* const context = window ? element->GetContext() : nullptr)
    {
        area.x0 = area.y0 = 0.0f;
        area.x1 = static_cast<float>(context->GetDimensions().x);
        area.y1 = static_cast<float>(context->GetDimensions().y);
    }
    for (Rml::Element* one = element; one; one = one->GetParentNode())
    {
        const auto& look = one->GetComputedValues();
        const bool across = look.overflow_x() != Rml::Style::Overflow::Visible, down = look.overflow_y() != Rml::Style::Overflow::Visible;
        if (!across && !down)
            continue;
        const Rml::Vector2f from = drawnAt(one, Rml::BoxArea::Padding);
        area.x0 = std::max(area.x0, from.x);
        area.x1 = std::min(area.x1, from.x + one->GetClientWidth());
        const bool rolls = look.overflow_y() == Rml::Style::Overflow::Auto || look.overflow_y() == Rml::Style::Overflow::Scroll;
        area.y0 = std::max(area.y0, from.y);
        area.y1 = std::min(area.y1, from.y + one->GetClientHeight());
        area.rolls = area.rolls || rolls;
    }
    return area;
}

struct Name { float x0, y0, x1, y1; std::string words, of; };

// "order.spot": what a text is called, and not what it says. The texts have none of that name.
bool isKey(const std::string& words)
{
    const std::size_t from = words.find_first_not_of(" \t\r\n"), to = words.find_last_not_of(" \t\r\n");
    if (from == std::string::npos || words[from] < 'a' || words[from] > 'z')
        return false;
    int points = 0;
    for (std::size_t i = from; i <= to; ++i)
    {
        const char c = words[i];
        if (c == '.' && i > from && i < to && words[i - 1] != '.')
            ++points;
        else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
            return false;
    }
    return points > 0;
}

void look(Rml::Element* element, std::vector<std::string>& found, std::vector<Name>& names)
{
    if (!element->IsVisible() || element->GetComputedValues().opacity() < 0.05f)
        return;
    if (element->IsClassSet("cardPerson") || element->IsClassSet("cardAir"))        // a transform puts them where they are on the map, and what is asked here knows none
        return;
    if (Rml::ElementText* const text = rmlui_dynamic_cast<Rml::ElementText*>(element))
    {
        Rml::Element* const parent = element->GetParentNode();
        if (!parent)
            return;
        if (text->GetLines().empty())
        {
            if (text->GetText().find_first_not_of(" \t\r\n") != std::string::npos)
                found.push_back("not drawn at all: \"" + text->GetText() + "\" " + nameOf(parent));
            return;
        }
        if (isKey(text->GetText()))
            found.push_back("a key without a text: \"" + text->GetText() + "\" " + nameOf(parent));
        const Area area = areaOf(parent), page = areaOf(parent, false);
        const Rml::Vector2f from = drawnAt(element, Rml::BoxArea::Content);
        const float size = parent->GetComputedValues().font_size(), room = parent->GetBox().GetSize(Rml::BoxArea::Content).x;
        int lines = 0, words = 0;
        float last = 0.0f;
        for (const Rml::ElementText::Line& line : text->GetLines())
        {
            if (line.text.find_first_not_of(" \t\r\n") == std::string::npos)
                continue;
            ++lines;
            words += 1 + static_cast<int>(std::count(line.text.begin(), line.text.end(), ' '));
            const float x0 = from.x + line.position.x, x1 = x0 + line.width, foot = from.y + line.position.y;
            const float y0 = foot - 0.72f * size, y1 = foot + 0.2f * size;
            last = std::max(last, foot);
            char where[160];
            std::snprintf(where, sizeof where, " (%.0f-%.0f, %.0f-%.0f in %.0f-%.0f, %.0f-%.0f) ", x0, x1, y0, y1, area.x0, area.x1, area.y0, area.y1);
            const bool seen = x1 > area.x0 + 1.0f && x0 < area.x1 - 1.0f && y1 > area.y0 + 1.0f && y0 < area.y1 - 1.0f;
            const std::string told = "\"" + line.text + "\"" + where + nameOf(parent) + " in " + (parent->GetParentNode() ? nameOf(parent->GetParentNode()) : "");
            if (!seen && x1 > page.x0 + 1.0f && x0 < page.x1 - 1.0f && y1 > page.y0 + 1.0f && y0 < page.y1 - 1.0f)
                found.push_back("out of the window: " + told);          // nothing of the page hides it there, or could bring it in
            else if (seen && (x0 < area.x0 - 1.5f || x1 > area.x1 + 1.5f))
                found.push_back("cut across: " + told);
            else if (seen && !area.rolls && (y0 < area.y0 - 1.5f || y1 > area.y1 + 1.5f))
                found.push_back("cut down: " + told);
            else if (seen && parent->IsClassSet("cardName") && parent->GetComputedValues().opacity() > 0.5f
                     && !parent->GetParentNode()->IsClassSet("crowded"))        // one without room comes over the others, with the mouse
            {
                // two of the same kind, one over the other: the names on the map
                for (const Name& other : names)
                    if (other.of == nameOf(parent) && x0 < other.x1 - 2.0f && other.x0 < x1 - 2.0f && y0 < other.y1 - 2.0f && other.y0 < y1 - 2.0f)
                        found.push_back("over \"" + other.words + "\": " + told);
                names.push_back({ x0, y0, x1, y1, line.text, nameOf(parent) });
            }
            // one that ends in three points has lost what came after them
            if (seen && parent->GetComputedValues().text_overflow() != Rml::Style::TextOverflow::Clip
                && Rml::ElementUtilities::GetStringWidth(text, line.text) > room + 1.5f)
                found.push_back("ends in points: " + told);
            if (seen && room > 0.0f && line.width > room + 1.5f)
                found.push_back("wider than its place of " + std::to_string(static_cast<int>(room)) + ": " + told);
        }
        // a second line where there is room for one lies on what comes below
        const float under = drawnAt(parent, Rml::BoxArea::Border).y + parent->GetBox().GetSize(Rml::BoxArea::Border).y;
        if (lines > 1 && parent->GetBox().GetSize(Rml::BoxArea::Border).y > 1.0f && last > under + 1.0f)
            found.push_back("runs out of its box below: \"" + text->GetText() + "\" " + nameOf(parent));
        if (lines > 2 && words * 10 < lines * 17)
            found.push_back("one word to a line: \"" + text->GetText() + "\" " + nameOf(parent));
        return;
    }
    for (int i = 0; i < element->GetNumChildren(); ++i)
        look(element->GetChild(i), found, names);
}

void point(Rml::Element* element, bool already, std::vector<Place>& places)
{
    if (!element->IsVisible() || element->GetComputedValues().opacity() < 0.05f)
        return;
    const bool hand = element->GetComputedValues().cursor() == "pointer";
    if (hand && !already)
    {
        const Rml::Vector2f from = drawnAt(element, Rml::BoxArea::Border), size = element->GetBox().GetSize(Rml::BoxArea::Border);
        const Area area = areaOf(element->GetParentNode() ? element->GetParentNode() : element);
        const float x = from.x + size.x / 2.0f, y = from.y + size.y / 2.0f;
        if (size.x > 2.0f && size.y > 2.0f && x > area.x0 && x < area.x1 && y > area.y0 && y < area.y1)
            places.push_back({ static_cast<int>(x), static_cast<int>(y), nameOf(element) });
    }
    for (int i = 0; i < element->GetNumChildren(); ++i)
        point(element->GetChild(i), hand, places);
}

// The element that a click there goes to is the thing itself, a part of it, or what holds it.
bool own(Rml::Element* thing, Rml::Element* there)
{
    for (Rml::Element* one = there; one; one = one->GetParentNode())
        if (one == thing)
            return true;
    for (Rml::Element* one = thing; one; one = one->GetParentNode())
        if (one == there)
            return true;
    return false;
}

// What lies over it takes nearly the whole window, as a map does that he has made as large as that, or it is a frame of the page where he arranges the others.
bool sheet(Rml::Element* thing, Rml::Element* over, Rml::Vector2i window)
{
    for (Rml::Element* one = over; one; one = one->GetParentNode())
    {
        for (Rml::Element* holds = thing; holds; holds = holds->GetParentNode())
            if (holds == one)
                return false;
        const Rml::Vector2f size = one->GetBox().GetSize(Rml::BoxArea::Border);
        if (one->IsClassSet("frame") || (size.x > 0.85f * window.x && size.y > 0.8f * window.y))
            return true;
    }
    return false;
}

void below(Rml::Element* element, bool already, std::vector<std::string>& found)
{
    if (!element->IsVisible() || element->GetComputedValues().opacity() < 0.05f || element->GetId() == "cardMap" || element->IsClassSet("cardMap"))
        return;
    const bool hand = element->GetComputedValues().cursor() == "pointer";
    Rml::Context* const context = element->GetContext();
    if (hand && !already && context)
    {
        const Rml::Vector2f from = drawnAt(element, Rml::BoxArea::Border), size = element->GetBox().GetSize(Rml::BoxArea::Border);
        const Area area = areaOf(element->GetParentNode() ? element->GetParentNode() : element);
        if (size.x > 2.0f && size.y > 2.0f)
            for (const float part : { 0.5f, 0.12f, 0.88f })
            {
                const Rml::Vector2f at(from.x + part * size.x, from.y + size.y / 2.0f);
                if (at.x <= area.x0 || at.x >= area.x1 || at.y <= area.y0 || at.y >= area.y1)
                    continue;
                Rml::Element* const there = context->GetElementAtPoint(at);
                if (!there || own(element, there))
                    continue;
                if (sheet(element, there, context->GetDimensions()))
                    break;
                char where[80];
                std::snprintf(where, sizeof where, " at %.0f, %.0f below ", at.x, at.y);
                found.push_back("not to be clicked: " + nameOf(element) + where + nameOf(there));
                break;
            }
    }
    for (int i = 0; i < element->GetNumChildren(); ++i)
        below(element->GetChild(i), hand, found);
}

// Words that something else of the page lies on, as a map that has grown over the line below it. 
void hidden(Rml::Element* element, std::vector<std::string>& found)
{
    if (!element->IsVisible() || element->GetComputedValues().opacity() < 0.05f || element->IsClassSet("cardPerson") || element->IsClassSet("cardAir"))
        return;
    Rml::Element* const parent = element->GetParentNode();
    Rml::Context* const context = element->GetContext();
    const Rml::ElementText* const text = rmlui_dynamic_cast<Rml::ElementText*>(element);
    if (text && parent && context && parent->GetComputedValues().pointer_events() != Rml::Style::PointerEvents::None)
    {
        const Area area = areaOf(parent);
        const Rml::Vector2f from = drawnAt(element, Rml::BoxArea::Content);
        const float size = parent->GetComputedValues().font_size();
        for (const Rml::ElementText::Line& line : text->GetLines())
        {
            const Rml::Vector2f at(from.x + line.position.x + line.width / 2.0f, from.y + line.position.y - 0.3f * size);
            if (line.text.find_first_not_of(" \t\r\n") == std::string::npos || at.x <= area.x0 || at.x >= area.x1 || at.y <= area.y0 || at.y >= area.y1)
                continue;
            Rml::Element* const there = context->GetElementAtPoint(at);
            if (!there || own(parent, there) || sheet(parent, there, context->GetDimensions())
                || (there->GetComputedValues().background_color().alpha == 0 && !there->GetComputedValues().has_decorator()))          // it takes clicks, and hides nothing
                continue;
            // Two parts of the page, one over the other: a list or a menu that has been opened belongs to one, or is one that comes over all of it.
            // The column of the spawn holds two of them, its map and the places to come in: the vehicles of the one ran on below the other (29 December 2026).
            const auto holds = [element](const Rml::Element* one) { return one == element->GetOwnerDocument() || one->GetId() == "spawnSide"; };
            Rml::Element* mine = parent;
            Rml::Element* other = there;
            while (mine->GetParentNode() && !holds(mine->GetParentNode()))
                mine = mine->GetParentNode();
            while (other->GetParentNode() && !holds(other->GetParentNode()))
                other = other->GetParentNode();
            const std::string id = other->GetId();
            const bool opened = mine == other || id.find("Menu") != std::string::npos || id.find("Question") != std::string::npos || id.find("arrange") == 0;
            char where[80];
            std::snprintf(where, sizeof where, " at %.0f, %.0f below ", at.x, at.y);
            if (!opened)
                found.push_back("something lies on \"" + line.text + "\" " + nameOf(parent) + where + nameOf(there));
        }
    }
    for (int i = 0; i < element->GetNumChildren(); ++i)
        hidden(element->GetChild(i), found);
}

std::string plain(const std::string& words)
{
    std::string kept;
    for (const char c : words)
        if (static_cast<unsigned char>(c) < 0x80)
            kept += c;
    return kept;
}

Rml::Element* saying(Rml::Element* element, const std::string& words)
{
    if (!element->IsVisible() || element->GetComputedValues().opacity() < 0.05f)
        return nullptr;
    if (const Rml::ElementText* const text = rmlui_dynamic_cast<Rml::ElementText*>(element))
        return plain(text->GetText()) == words ? element->GetParentNode() : nullptr;
    for (int i = 0; i < element->GetNumChildren(); ++i)
        if (Rml::Element* const found = saying(element->GetChild(i), words))
            return found;
    return nullptr;
}

template <typename Do>
void everyPage(const Do& doIt)
{
    for (int c = 0; c < Rml::GetNumContexts(); ++c)
        if (Rml::Context* const context = Rml::GetContext(c))
        {
            // The help lies over a page and has all of the mouse: what is below it is neither read nor clicked.
            int over = -1;
            for (int d = 0; d < context->GetNumDocuments(); ++d)
                if (context->GetDocument(d)->IsVisible() && context->GetDocument(d)->IsClassSet("helping"))
                    over = d;
            for (int d = 0; d < context->GetNumDocuments(); ++d)
                if (context->GetDocument(d)->IsVisible() && (over < 0 || over == d))
                    doIt(context->GetDocument(d));
        }
}

}

std::vector<std::string> lost()
{
    std::vector<std::string> found;
    everyPage([&](Rml::Element* page) {
        std::vector<Name> names;
        look(page, found, names);
    });
    return found;
}

std::vector<std::string> covered()
{
    std::vector<std::string> found;
    everyPage([&](Rml::Element* page) {
        below(page, false, found);
        hidden(page, found);
    });
    return found;
}

bool placeOf(const std::string& words, int at[2])
{
    bool found = false;
    everyPage([&](Rml::Element* page) {
        if (Rml::Element* const one = found ? nullptr : saying(page, plain(words)))
        {
            const Rml::Vector2f from = drawnAt(one, Rml::BoxArea::Border), size = one->GetBox().GetSize(Rml::BoxArea::Border);
            at[0] = static_cast<int>(from.x + size.x / 2.0f);
            at[1] = static_cast<int>(from.y + size.y / 2.0f);
            found = true;
        }
    });
    return found;
}

// Each element is drawn with an opacity of its own, which it has from its parent unless something else gives it one: an animation does.
std::vector<std::string> ghosts()
{
    std::vector<std::string> found;
    everyPage([&](Rml::Element* page) {
        Rml::ElementList all;
        page->QuerySelectorAll(all, ".cardAir.gone, .cardAir.gone div");
        for (Rml::Element* const one : all)
            if (one->IsVisible(true) && one->GetComputedValues().opacity() > 0.05f && one->GetBox().GetSize(Rml::BoxArea::Border).x > 0.0f
                && (one->GetComputedValues().background_color().alpha > 0 || one->GetComputedValues().border_top_width() > 0.0f))
                found.push_back(nameOf(one) + " in " + nameOf(one->GetParentNode()));
    });
    return found;
}

bool shown(const std::string& path)
{
    bool found = false;
    everyPage([&](Rml::Element* page) {
        Rml::ElementList all;
        page->QuerySelectorAll(all, path);
        for (Rml::Element* const one : all)
        {
            const Rml::Vector2f from = drawnAt(one, Rml::BoxArea::Border), size = one->GetBox().GetSize(Rml::BoxArea::Border);
            const float x = from.x + size.x / 2.0f, y = from.y + size.y / 2.0f;
            const Area in = areaOf(one);
            found = found || (one->IsVisible(true) && size.x > 0.0f && size.y > 0.0f && x > in.x0 && x < in.x1 && y > in.y0 && y < in.y1);
        }
    });
    return found;
}

std::vector<Place> toPoint()
{
    std::vector<Place> places;
    everyPage([&](Rml::Element* page) { point(page, false, places); });
    return places;
}

}
