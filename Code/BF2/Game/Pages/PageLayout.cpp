// [CHOSEN, not recovered] See PageLayout.h.
#include "PageLayout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>

namespace dice {
namespace hfe {
namespace pages {

namespace {

const double kShapes[] = { 0.0, 1.5, 1.7, 2.0, 2.9, 0.0 };         // where one kind of window ends and the next begins
const int    kWindows = 5;
const double kStays = 48.0;                                         // of a block, on the screen
const double kMargin = 56.0;                                        // of our own pages

int windowAt(double shape)
{
    int window = 0;
    while (window + 1 < kWindows && shape >= kShapes[window + 1])
        ++window;
    return window;
}

std::string shortly(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.6g", std::fabs(value) < 0.0005 ? 0.0 : value);
    return text;
}

bool counts(const Line& line, const std::string& page, double shape)
{
    return (line.page.empty() || line.page == page) && shape >= line.from && (line.to <= 0.0 || shape < line.to);
}

double valueOf(const std::string& word) { return std::strtod(word.c_str(), nullptr); }

double between(double value, double least, double most) { return std::max(least, std::min(most, value)); }

std::string linesOf(const std::string& block, const Moved& moved)
{
    std::string text;
    if (moved.x != 0.0 || moved.y != 0.0)
        text += "pageBuilder.moveBlock " + block + " " + shortly(moved.x) + " " + shortly(moved.y) + "\n";
    if (moved.scale != 1.0)
        text += "pageBuilder.scaleBlock " + block + " " + shortly(moved.scale) + "\n";
    if (moved.alpha != 1.0)
        text += "pageBuilder.setBlockAlpha " + block + " " + shortly(moved.alpha) + "\n";
    if (moved.hidden)
        text += "pageBuilder.showBlock " + block + " 0\n";
    return text;
}

} // anonymous namespace

void windowOf(double shape, double& from, double& to)
{
    const int window = windowAt(shape);
    from = kShapes[window];
    to = kShapes[window + 1];
}

Limits limitsOf(const Book& book, const std::string& page, double shape, const std::string& block)
{
    Limits limits;
    limits.stays = block == "go" || block == "question" || block == "message" || block == "entries" || block == "login" || block == "foot" || block == "ready";
    limits.fixed = !book.feature("arrangePages");
    for (const Line& line : book.lines())
    {
        if (line.words.empty() || lowered(line.words[0]) != block || !counts(line, page, shape))
            continue;
        if (line.command == "lockBlock")
            limits.fixed = limits.fixed || line.words[1] == "1";
        else if (line.command == "limitBlock")
        {
            limits.least = between(valueOf(line.words[1]), 0.5, 1.0);
            limits.most = between(valueOf(line.words[2]), 1.0, 2.0);
            limits.alpha = line.words.size() > 3 ? between(valueOf(line.words[3]), 0.1, 1.0) : limits.alpha;
        }
    }
    return limits;
}

Box shown(const Box& rest, const Moved& moved, const std::string& from)
{
    const auto has = [&](const char* word) { return from.find(word) != std::string::npos; };
    Box box = { rest.left + moved.x, rest.top + moved.y, rest.width * moved.scale, rest.height * moved.scale };
    const double wider = box.width - rest.width, higher = box.height - rest.height;
    box.left -= has("left") ? 0.0 : has("right") ? wider : 0.5 * wider;
    box.top -= has("top") ? 0.0 : has("bottom") ? higher : 0.5 * higher;
    return box;
}

Moved allowed(const Moved& moved, const Limits& limits)
{
    if (limits.fixed)
        return Moved();
    Moved may = moved;
    may.scale = between(moved.scale, limits.least, limits.most);
    may.alpha = between(moved.alpha, limits.alpha, 1.0);
    may.hidden = moved.hidden && !limits.stays;
    return may;
}

Moved within(const Moved& wanted, const Limits& limits, const Box& rest, const std::string& from, double width, double height)
{
    if (limits.fixed)
        return Moved();
    Moved moved = allowed(wanted, limits);
    moved.scale = std::floor(moved.scale * 100.0 + 0.5) / 100.0;
    moved.alpha = std::floor(moved.alpha * 100.0 + 0.5) / 100.0;
    moved.x = std::floor(wanted.x + 0.5);
    moved.y = std::floor(wanted.y + 0.5);
    const Box box = shown(rest, moved, from);
    const double least = std::min(kStays, box.width), low = std::min(kStays, box.height);
    // What has to be pressed stays there as a whole.
    const double side = limits.stays ? box.width : least, over = limits.stays ? box.height : low;
    moved.x += between(box.left, side - box.width, std::max(side - box.width, width - side)) - box.left;
    moved.y += between(box.top, over - box.height, std::max(over - box.height, height - over)) - box.top;
    return moved;
}

std::vector<Guide> snapped(const Box& box, const std::vector<Box>& others, double width, double height, double reach, double& x, double& y)
{
    std::vector<Guide> guides;
    const auto along = [&](bool upright) {
        const double begin = upright ? box.left : box.top, size = upright ? box.width : box.height, whole = upright ? width : height;
        std::vector<double> marks = { kMargin, whole - kMargin, 0.5 * whole };
        if (!upright)
            marks[0] = 40.0, marks[1] = height - 40.0;
        for (const Box& other : others)
        {
            const double first = upright ? other.left : other.top, length = upright ? other.width : other.height;
            marks.push_back(first);
            marks.push_back(first + length);
            marks.push_back(first + 0.5 * length);
        }
        double best = reach, at = 0.0;
        bool found = false;
        for (const double mark : marks)
            for (const double part : { 0.0, 1.0, 0.5 })                     // its edges before its middle
                if (std::fabs(mark - begin - part * size) < std::fabs(best) - 1e-9 || (!found && std::fabs(mark - begin - part * size) <= reach))
                {
                    best = mark - begin - part * size;
                    at = mark;
                    found = true;
                }
        if (!found)
            return;
        (upright ? x : y) += best;
        const Guide guide = { upright, at };
        guides.push_back(guide);
    };
    along(true);
    along(false);
    return guides;
}

void Layout::read(const std::string& text)
{
    Book book;
    std::vector<std::string> complaints;
    book.read(text, complaints);
    m_entries.clear();
    ++m_version;
    for (const Line& line : book.lines())
    {
        if (line.page.empty() || line.words.empty())
            continue;
        const double shape = line.to > 0.0 ? 0.5 * (line.from + line.to) : line.from + 0.1;
        Moved moved = of(line.page, shape, lowered(line.words[0]));
        if (line.command == "moveBlock")
        {
            moved.x = valueOf(line.words[1]);
            moved.y = valueOf(line.words[2]);
        }
        else if (line.command == "scaleBlock")
            moved.scale = between(valueOf(line.words[1]), 0.5, 2.0);
        else if (line.command == "setBlockAlpha")
            moved.alpha = between(valueOf(line.words[1]), 0.1, 1.0);
        else if (line.command == "showBlock")
            moved.hidden = line.words[1] == "0";
        else
            continue;
        set(line.page, shape, lowered(line.words[0]), moved);
    }
}

std::string Layout::text() const
{
    std::string text = "rem OpenBF2: how the player has arranged the pages. The game writes this file; \"Arrange this page\" changes it.\n";
    std::vector<std::string> pages;
    for (const Entry& entry : m_entries)
        if (std::find(pages.begin(), pages.end(), entry.page) == pages.end())
            pages.push_back(entry.page);
    for (const std::string& page : pages)
        for (int window = 0; window < kWindows; ++window)
        {
            std::string lines;
            for (const Entry& entry : m_entries)
                if (entry.page == page && entry.window == window)
                    lines += linesOf(entry.block, entry.moved);
            if (!lines.empty())
                text += "\npageBuilder.page " + page + "\npageBuilder.forWindow " + shortly(kShapes[window]) + " " + shortly(kShapes[window + 1]) + "\n" + lines;
        }
    return text;
}

std::string Layout::forMod(const std::string& page, double shape) const
{
    std::string text = "pageBuilder.page " + page + "\n";
    for (const Entry& entry : m_entries)
        if (entry.page == page && entry.window == windowAt(shape))
            text += linesOf(entry.block, entry.moved);
    return text;
}

Moved Layout::of(const std::string& page, double shape, const std::string& block) const
{
    for (const Entry& entry : m_entries)
        if (entry.window == windowAt(shape) && entry.page == page && entry.block == block)
            return entry.moved;
    return Moved();
}

void Layout::set(const std::string& page, double shape, const std::string& block, const Moved& moved)
{
    const int window = windowAt(shape);
    const auto there = std::find_if(m_entries.begin(), m_entries.end(), [&](const Entry& entry) { return entry.window == window && entry.page == page && entry.block == block; });
    if (there == m_entries.end() ? !moved.any() : there->moved == moved)
        return;
    ++m_version;
    if (there == m_entries.end())
    {
        const Entry entry = { page, block, window, moved };
        m_entries.push_back(entry);
    }
    else if (moved.any())
        there->moved = moved;
    else
        m_entries.erase(there);
}

void Layout::forget(const std::string& page, double shape)
{
    const int window = windowAt(shape);
    const std::size_t before = m_entries.size();
    m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(), [&](const Entry& entry) { return entry.window == window && entry.page == page; }), m_entries.end());
    m_version += before != m_entries.size();
}

std::vector<std::string> Layout::blocks(const std::string& page, double shape) const
{
    std::vector<std::string> names;
    for (const Entry& entry : m_entries)
        if (entry.window == windowAt(shape) && entry.page == page)
            names.push_back(entry.block);
    return names;
}

} // namespace pages
} // namespace hfe
} // namespace dice
