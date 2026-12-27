// [CHOSEN, not recovered] See ModernMenuArrange.h.
#ifdef BF2_MODERN_MENU_UI

#include "ModernMenuArrange.h"

#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace modernmenu {

using dice::hfe::pages::Box;
using dice::hfe::pages::Guide;
using dice::hfe::pages::Moved;

namespace {

std::string shortly(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.4g", std::fabs(value) < 0.0005 ? 0.0 : value);
    return text;
}

// Where it would stand without what he has done to it: the other way round of pages::shown.
Box restOf(const Box& box, const Moved& moved, const std::string& from)
{
    Box rest = { box.left - moved.x, box.top - moved.y, box.width / moved.scale, box.height / moved.scale };
    const auto has = [&](const char* word) { return from.find(word) != std::string::npos; };
    rest.left += has("left") ? 0.0 : (box.width - rest.width) * (has("right") ? 1.0 : 0.5);
    rest.top += has("top") ? 0.0 : (box.height - rest.height) * (has("bottom") ? 1.0 : 0.5);
    return rest;
}

} // anonymous namespace

Arranger::Arranger(Rml::Context& context, Text text) : m_context(context), m_text(std::move(text)) {}

Arranger::~Arranger() { end(); }

double Arranger::line() const { return m_context.GetDensityIndependentPixelRatio(); }

Box Arranger::boxOf(Rml::Element* element) const
{
    Rml::Rectanglef area = {};
    Rml::ElementUtilities::GetBoundingBox(area, element, Rml::BoxArea::Border);
    const double one = line();
    return Box{ area.Left() / one, area.Top() / one, area.Width() / one, area.Height() / one };
}

bool Arranger::begin(Rml::ElementDocument& page, const std::string& name, double shape, const dice::hfe::pages::Names& names, const dice::hfe::pages::Book& book,
                     const dice::hfe::pages::Layout& now)
{
    end();
    m_sheet = m_context.LoadDocument("page:/arrange.rml");
    if (!m_sheet)
        return false;
    m_page = name;
    m_shape = shape;
    m_before = now;
    m_blocks.clear();
    m_held.clear();
    m_chosen = -1;
    m_drag = Drag::None;
    m_sure = false;
    m_done = Done::No;

    const auto add = [&](const std::string& block, const std::string& id, const std::string& from) {
        Rml::Element* const element = page.GetElementById(id);
        if (!element)
            return;
        const std::string known = m_text("arrange.block." + block);
        Block one = { block, known.compare(0, 8, "arrange.") == 0 ? block : known, from, element, dice::hfe::pages::limitsOf(book, name, shape, block),
                      std::string(), Moved(), Moved(), Box(), nullptr, true, Box(), Box(), 0 };
        one.now = one.loaded = dice::hfe::pages::allowed(now.of(name, shape, block), one.limits);
        const Rml::Property* const turned = element->GetProperty(Rml::PropertyId::Transform);
        one.rule = turned ? turned->ToString() : std::string();
        if (one.rule == "none")
            one.rule.clear();
        m_blocks.push_back(one);
    };
    for (const dice::hfe::pages::Name& block : names.all())
        if ((block.page == name || block.page == "*") && !block.from.empty() && !block.forMods && block.name.find('.') == std::string::npos && block.where.compare(0, 1, "#") == 0
            && block.where.find_first_of(" ,.:>") == std::string::npos)
            add(block.name, block.where.substr(1), dice::hfe::pages::growsFrom(names, book, name, shape, block.name));
    for (const dice::hfe::pages::Line& own : book.lines())      // what the mod has added
        if (own.command.compare(0, 3, "add") == 0 && own.command != "addFont" && !own.words.empty() && (own.page.empty() || own.page == name))
            add(dice::hfe::pages::lowered(own.words[0]), "added-" + own.words[0], dice::hfe::pages::growsFrom(names, book, name, shape, own.words[0]));

    std::string frames;
    for (std::size_t i = 0; i < m_blocks.size(); ++i)
        frames += "<div class=\"frame" + std::string(m_blocks[i].limits.fixed ? " fixed" : "") + (m_blocks[i].from.find("right") != std::string::npos ? " right" : "") + (m_blocks[i].from.find("bottom") != std::string::npos ? " bottom" : "") + "\" id=\"frame" + std::to_string(i) + "\" block=\"" + std::to_string(i) + "\"><div class=\"frameName\">"
                + m_blocks[i].title + (m_blocks[i].limits.fixed ? " - " + m_text("arrange.fixed") : std::string()) + "</div><div class=\"corner\" block=\"" + std::to_string(i) + "\"></div></div>";
    if (Rml::Element* const place = m_sheet->GetElementById("frames"))
        place->SetInnerRML(frames);
    for (std::size_t i = 0; i < m_blocks.size(); ++i)
        m_blocks[i].frame = m_sheet->GetElementById("frame" + std::to_string(i));
    for (const char* const event : { "mousedown", "mousemove", "mouseup", "click" })
        m_sheet->AddEventListener(event, this);
    m_sheet->Show(Rml::ModalFlag::Modal, Rml::FocusFlag::Document);
    for (Block& block : m_blocks)
        apply(block);
    m_context.Update();
    panel();
    update();
    return true;
}

void Arranger::end()
{
    if (!m_sheet)
        return;
    for (const char* const event : { "mousedown", "mousemove", "mouseup", "click" })
        m_sheet->RemoveEventListener(event, this);
    m_sheet->Close();
    m_sheet = nullptr;
    m_blocks.clear();
    m_context.Update();
}

Arranger::Done Arranger::done()
{
    const Done answer = m_done;
    m_done = Done::No;
    return answer;
}

dice::hfe::pages::Layout Arranger::layout() const
{
    dice::hfe::pages::Layout layout = m_before;
    for (const Block& block : m_blocks)
        if (!block.limits.fixed)                                // what he had stays, for when the mod lets it go
            layout.set(m_page, m_shape, block.name, block.now);
    return layout;
}

// His own, on top of what the sheets give it: they had what he had when the page was made.
void Arranger::apply(Block& block)
{
    const double x = block.now.x - block.loaded.x, y = block.now.y - block.loaded.y, larger = block.now.scale / block.loaded.scale;
    if (x == 0.0 && y == 0.0 && larger == 1.0)
    {
        block.element->RemoveProperty("transform");
        block.element->RemoveProperty("transform-origin");
    }
    else
    {
        std::string turns = "translate(" + shortly(x) + "dp, " + shortly(y) + "dp)" + (block.rule.empty() ? "" : " " + block.rule);
        if (larger != 1.0)
            turns += " scale(" + shortly(larger) + ")";
        block.element->SetProperty("transform", turns);
        block.element->SetProperty("transform-origin", block.from);
    }
    if (block.now.hidden || block.now.alpha != block.loaded.alpha || block.loaded.hidden)
        block.element->SetProperty("opacity", shortly(block.now.hidden ? 0.2 : block.now.alpha));
    else
        block.element->RemoveProperty("opacity");
    if (block.frame)
        block.frame->SetClass("gone", block.now.hidden);
}

void Arranger::update()
{
    if (!m_sheet)
        return;
    for (Block& block : m_blocks)
    {
        const Box box = boxOf(block.element);
        const bool there = block.element->IsVisible(true) && box.width > 2.0 && box.height > 2.0;
        if (block.frame && there != block.there)
            block.frame->SetProperty(Rml::PropertyId::Display, Rml::Property(there ? Rml::Style::Display::Block : Rml::Style::Display::None));
        block.there = there;
        if (!there)
            continue;
        block.rest = restOf(box, block.now, block.from);
        place(block.frame, box, block.drawn, true);
    }
    framed();
}

void Arranger::place(Rml::Element* element, const Box& box, Box& drawn, bool sized) const
{
    const auto same = [](double one, double other) { return std::fabs(one - other) < 0.05; };
    if (!element || (same(box.left, drawn.left) && same(box.top, drawn.top) && same(box.width, drawn.width) && same(box.height, drawn.height)))
        return;
    drawn = box;
    const auto pixels = [&](Rml::PropertyId id, double value) { element->SetProperty(id, Rml::Property(static_cast<float>(std::floor(value * line() + 0.5)), Rml::Unit::PX)); };
    pixels(Rml::PropertyId::Left, box.left);
    pixels(Rml::PropertyId::Top, box.top);
    if (!sized)
        return;
    pixels(Rml::PropertyId::Width, box.width);
    pixels(Rml::PropertyId::Height, box.height);
}

// A small block lies over a large one, so that he can take it, and a name that would lie on another one stands beside it.
void Arranger::framed()
{
    std::vector<Block*> all;
    for (Block& block : m_blocks)
        if (block.there && block.frame)
            all.push_back(&block);
    std::stable_sort(all.begin(), all.end(), [](const Block* one, const Block* other) { return one->drawn.width * one->drawn.height > other->drawn.width * other->drawn.height; });
    std::vector<Box> names;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        Block& block = *all[i];
        if (block.rank != static_cast<int>(i) + 1)
        {
            block.rank = static_cast<int>(i) + 1;
            block.frame->SetProperty(Rml::PropertyId::ZIndex, Rml::Property(static_cast<float>(block.rank), Rml::Unit::NUMBER));
        }
        Rml::Element* const name = block.frame->GetFirstChild();
        if (!name)
            continue;
        // At the side that it grows from, and never out of the window.
        const bool right = block.from.find("right") != std::string::npos;
        const double wide = name->GetOffsetWidth() / line(), begins = right ? block.drawn.left + block.drawn.width - wide - 10.0 : block.drawn.left + 10.0;
        Box at = { std::max(4.0, std::min(begins, m_context.GetDimensions().x / line() - wide - 4.0)), block.drawn.top > 12.0 ? block.drawn.top - 12.0 : block.drawn.top + 4.0, wide, 24.0 };
        const auto on = [&](const Box& other) {
            return at.left < other.left + other.width && other.left < at.left + at.width && at.top < other.top + other.height && other.top < at.top + at.height;
        };
        for (std::vector<Box>::const_iterator other = names.begin(); (other = std::find_if(names.begin(), names.end(), on)) != names.end();)
            at.left = right ? other->left - at.width - 6.0 : other->left + other->width + 6.0;
        names.push_back(at);
        const Box inside = { at.left - block.drawn.left, at.top - block.drawn.top, at.width, at.height };
        place(name, inside, block.named, false);
    }
}

void Arranger::hold()
{
    std::vector<Moved> all;
    for (const Block& block : m_blocks)
        all.push_back(block.now);
    if (m_held.empty() || m_held.back() != all)
        m_held.push_back(all);
    if (m_held.size() > 60)
        m_held.erase(m_held.begin());
}

void Arranger::change(Block& block, Moved wanted, bool snaps, bool step)
{
    if (block.limits.fixed)
        return;
    const double one = line(), width = m_context.GetDimensions().x / one, height = m_context.GetDimensions().y / one;
    std::vector<Guide> guides;
    if (snaps)
    {
        std::vector<Box> others;
        for (const Block& other : m_blocks)
            if (&other != &block && other.there && !other.now.hidden)
                others.push_back(dice::hfe::pages::shown(other.rest, other.now, other.from));
        guides = dice::hfe::pages::snapped(dice::hfe::pages::shown(block.rest, wanted, block.from), others, width, height, 8.0, wanted.x, wanted.y);
    }
    wanted = dice::hfe::pages::within(wanted, block.limits, block.rest, block.from, width, height);
    if (step && !(wanted == block.now))
        hold();
    if (!(wanted == block.now))
        m_sure = false;
    block.now = wanted;
    apply(block);
    guide(guides);
    panel();
}

void Arranger::guide(const std::vector<Guide>& guides)
{
    for (const bool upright : { true, false })
    {
        Rml::Element* const mark = m_sheet->GetElementById(upright ? "guideUp" : "guideAcross");
        if (!mark)
            continue;
        const auto one = std::find_if(guides.begin(), guides.end(), [&](const Guide& other) { return other.upright == upright; });
        mark->SetClass("on", one != guides.end());
        if (one != guides.end())
            mark->SetProperty(upright ? Rml::PropertyId::Left : Rml::PropertyId::Top, Rml::Property(static_cast<float>(std::floor(one->at * line() + 0.5)), Rml::Unit::PX));
    }
}

void Arranger::choose(int block)
{
    m_chosen = block >= 0 && block < static_cast<int>(m_blocks.size()) && !m_blocks[block].limits.fixed ? block : -1;
    for (std::size_t i = 0; i < m_blocks.size(); ++i)
        if (m_blocks[i].frame)
            m_blocks[i].frame->SetClass("chosen", static_cast<int>(i) == m_chosen);
    panel();
}

// What it says about the block that is chosen, and what of the page is hidden.
void Arranger::panel()
{
    const auto put = [this](const char* id, const std::string& words) {
        if (Rml::Element* const element = m_sheet->GetElementById(id))
            element->SetInnerRML(words);
    };
    const auto turn = [this](const char* id, const char* name, bool on) {
        if (Rml::Element* const element = m_sheet->GetElementById(id))
            element->SetClass(name, on);
    };
    const Block* const block = m_chosen >= 0 ? &m_blocks[m_chosen] : nullptr;
    turn("arrangePanel", "on", block != nullptr);
    if (block)
    {
        put("arrangeName", block->title);
        put("arrangeSize", std::to_string(static_cast<int>(std::floor(100.0 * block->now.scale + 0.5))) + " %");
        put("arrangePale", std::to_string(static_cast<int>(std::floor(100.0 * block->now.alpha + 0.5))) + " %");
        put("arrangeHide", m_text(block->now.hidden ? "arrange.show" : "arrange.hide"));
        turn("arrangeHide", "off", block->limits.stays);
        // Beside the block, not on it.
        const double one = line(), width = m_context.GetDimensions().x / one, height = m_context.GetDimensions().y / one;
        const Box box = dice::hfe::pages::shown(block->rest, block->now, block->from);
        const double wide = 300.0, high = 250.0;
        double left = box.left + box.width + 16.0, top = box.top;
        if (left + wide > width - 16.0)
            left = box.left - wide - 16.0;
        if (left < 16.0)
        {
            left = std::min(std::max(16.0, box.left), width - wide - 16.0);
            top = box.top > high + 32.0 ? box.top - high - 16.0 : box.top + box.height + 16.0;
        }
        if (Rml::Element* const panel = m_sheet->GetElementById("arrangePanel"))
        {
            panel->SetProperty("left", shortly(std::floor(left)) + "dp");
            panel->SetProperty("top", shortly(std::floor(std::max(16.0, std::min(top, height - high - 90.0)))) + "dp");
        }
    }
    turn("arrangeSnap", "chosen", m_snaps);
    turn("arrangeUndo", "off", m_held.empty());
    put("arrangeTold", m_sure ? m_text("arrange.sure") : m_text("arrange.hint"));
}

void Arranger::tell(const std::string& words)
{
    if (Rml::Element* const element = m_sheet ? m_sheet->GetElementById("arrangeTold") : nullptr)
        element->SetInnerRML(words);
}

void Arranger::act(const std::string& what)
{
    Block* const block = m_chosen >= 0 ? &m_blocks[m_chosen] : nullptr;
    if (what == "keep" || what == "leave" || what == "export")
        m_done = what == "keep" ? Done::Keep : what == "leave" ? Done::Leave : Done::Export;
    else if (what == "snap")
        m_snaps = !m_snaps;
    else if (what == "all")
    {
        hold();
        for (Block& one : m_blocks)
        {
            one.now = Moved();
            apply(one);
        }
    }
    else if (what == "undo" && !m_held.empty())
    {
        const std::vector<Moved> all = m_held.back();
        m_held.pop_back();
        for (std::size_t i = 0; i < m_blocks.size() && i < all.size(); ++i)
        {
            m_blocks[i].now = all[i];
            apply(m_blocks[i]);
        }
    }
    else if (block)
    {
        Moved wanted = block->now;
        if (what == "larger" || what == "smaller")
            wanted.scale += what == "larger" ? 0.05 : -0.05;
        else if (what == "paler" || what == "fuller")
            wanted.alpha += what == "fuller" ? 0.1 : -0.1;
        else if (what == "hide")
            wanted.hidden = !wanted.hidden;
        else if (what == "reset")
            wanted = Moved();
        change(*block, wanted, false, true);
    }
    panel();
}

bool Arranger::key(int virtualKey, bool shift, bool control)
{
    if (!m_sheet)
        return false;
    Block* const block = m_chosen >= 0 ? &m_blocks[m_chosen] : nullptr;
    const double step = shift ? 10.0 : 1.0;
    if (control && virtualKey == 'Z')
        act("undo");
    else if (control && virtualKey == 'S')
        act("keep");
    else if (virtualKey == VK_TAB && !m_blocks.empty())
        for (std::size_t i = 1; i <= m_blocks.size(); ++i)      // the next one that is there
        {
            const int next = static_cast<int>((m_chosen + static_cast<int>(m_blocks.size()) + (shift ? -static_cast<int>(i) : static_cast<int>(i))) % static_cast<int>(m_blocks.size()));
            if (!m_blocks[next].there || m_blocks[next].limits.fixed)
                continue;
            choose(next);
            break;
        }
    else if (block && (virtualKey == VK_LEFT || virtualKey == VK_RIGHT || virtualKey == VK_UP || virtualKey == VK_DOWN))
    {
        Moved wanted = block->now;
        wanted.x += virtualKey == VK_LEFT ? -step : virtualKey == VK_RIGHT ? step : 0.0;
        wanted.y += virtualKey == VK_UP ? -step : virtualKey == VK_DOWN ? step : 0.0;
        change(*block, wanted, false, true);
    }
    else if (block && virtualKey == VK_DELETE)
        act("hide");
    else if (block && (virtualKey == VK_ADD || virtualKey == VK_OEM_PLUS || virtualKey == VK_SUBTRACT || virtualKey == VK_OEM_MINUS))
        act(virtualKey == VK_ADD || virtualKey == VK_OEM_PLUS ? "larger" : "smaller");
    return true;                                                // the page below gets none of them
}

void Arranger::back()
{
    if (m_chosen >= 0)
        return choose(-1);
    if (m_sure || layout().text() == m_before.text())
        m_done = Done::Leave;
    m_sure = true;
    panel();
}

void Arranger::ProcessEvent(Rml::Event& event)
{
    Rml::Element* const target = event.GetTargetElement();
    const float x = event.GetParameter<float>("mouse_x", 0.0f), y = event.GetParameter<float>("mouse_y", 0.0f);
    const auto told = [&](const char* name) {                   // of the thing under the pointer, or of what it lies in
        for (Rml::Element* one = target; one; one = one->GetParentNode())
            if (one->HasAttribute(name))
                return one->GetAttribute<Rml::String>(name, "");
        return Rml::String();
    };
    switch (event.GetId())
    {
    case Rml::EventId::Click:
    {
        const Rml::String what = told("act");
        if (!what.empty())
            act(what);
        break;
    }
    case Rml::EventId::Mousedown:
    {
        if (!told("act").empty() || event.GetParameter<int>("button", 0) != 0)
            break;
        if (!told("grip").empty())                              // the bar goes where he wants it
        {
            const Box bar = boxOf(m_sheet->GetElementById("arrangeBar"));
            m_drag = Drag::Bar;
            m_startX = x - static_cast<float>(bar.left * line());
            m_startY = y - static_cast<float>(bar.top * line());
            break;
        }
        if (!told("panel").empty())
            break;
        const Rml::String name = told("block");
        choose(name.empty() ? -1 : std::atoi(name.c_str()));
        if (m_chosen < 0)
            break;
        m_drag = target->IsClassSet("corner") ? Drag::Size : Drag::Move;
        m_startX = x;
        m_startY = y;
        m_start = m_blocks[m_chosen].now;
        m_sheet->SetClass("busy", true);
        hold();
        break;
    }
    case Rml::EventId::Mousemove:
    {
        if (m_drag == Drag::Bar)
        {
            Rml::Element* const bar = m_sheet->GetElementById("arrangeBar");
            const Box box = boxOf(bar);
            const double width = m_context.GetDimensions().x / line(), height = m_context.GetDimensions().y / line();
            bar->SetProperty("margin-left", "0");
            bar->SetProperty("left", shortly(std::floor(std::max(0.0, std::min(width - box.width, (x - m_startX) / line())))) + "dp");
            bar->SetProperty("top", shortly(std::floor(std::max(0.0, std::min(height - box.height, (y - m_startY) / line())))) + "dp");
            break;
        }
        if (m_drag == Drag::None || m_chosen < 0)
            break;
        Block& block = m_blocks[m_chosen];
        const double across = (x - m_startX) / line(), down = (y - m_startY) / line();
        Moved wanted = m_start;
        if (m_drag == Drag::Move)
        {
            wanted.x += across;
            wanted.y += down;
            change(block, wanted, m_snaps && !event.GetParameter<int>("shift_key", 0), false);
            break;
        }
        // The corner across from the one that stays where it is.
        const bool right = block.from.find("right") != std::string::npos, left = block.from.find("left") != std::string::npos;
        const double wider = right ? -across : left ? across : 2.0 * across;
        if (block.rest.width > 1.0)
            wanted.scale = (block.rest.width * m_start.scale + wider) / block.rest.width;
        change(block, wanted, false, false);
        break;
    }
    case Rml::EventId::Mouseup:
        m_sheet->SetClass("busy", false);
        if (m_drag == Drag::Bar)
            m_drag = Drag::None;
        else if (m_drag != Drag::None)
        {
            m_drag = Drag::None;
            guide(std::vector<Guide>());
            if (!m_held.empty() && m_chosen >= 0 && m_held.back()[m_chosen] == m_blocks[m_chosen].now)
                m_held.pop_back();                              // only a click: nothing to undo
            panel();
        }
        break;
    default: break;
    }
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
