// [CHOSEN, not recovered] See MapDescription.h.

#include "MapDescription.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

namespace dice {
namespace hfe {
namespace mapinfo {

namespace {

bool isSpace(char letter) { return letter == ' ' || letter == '\t' || letter == '\r'; }

std::string trimmed(const std::string& text)
{
    std::size_t begin = 0, end = text.size();
    while (begin < end && isSpace(text[begin]))
        ++begin;
    while (end > begin && isSpace(text[end - 1]))
        --end;
    return text.substr(begin, end - begin);
}

std::vector<std::string> linesOf(const std::string& raw)
{
    const std::string text = utf8Of(raw.compare(0, 3, "\xEF\xBB\xBF") == 0 ? raw.substr(3) : raw);
    std::vector<std::string> lines(1);
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] == '\n')
            lines.push_back(std::string());
        else
            lines.back() += text[i];
    return lines;
}

// Words, and texts between quotation marks. False when a mark is not closed.
bool wordsOf(const std::string& line, std::vector<std::string>& words)
{
    for (std::size_t at = 0; at < line.size();)
    {
        if (isSpace(line[at]))
        {
            ++at;
            continue;
        }
        const bool quoted = line[at] == '"';
        std::size_t end = quoted ? line.find('"', at + 1) : at;
        if (quoted && end == std::string::npos)
            return false;
        while (!quoted && end < line.size() && !isSpace(line[end]))
            ++end;
        words.push_back(line.substr(at + (quoted ? 1 : 0), end - at - (quoted ? 1 : 0)));
        at = end + (quoted ? 1 : 0);
    }
    return true;
}

bool numberOf(const std::string& text, int& number)
{
    if (text.empty() || text.size() > 4 || text.find_first_not_of("0123456789") != std::string::npos)
        return false;
    number = std::atoi(text.c_str());
    return true;
}

bool use(const std::vector<std::string>& words, Description& map)
{
    const std::string what = lower(words[0]);
    const std::size_t count = words.size();
    int number = 0;
    if (what == "map.name" && count == 2)
        map.name = words[1];
    else if (what == "map.text" && count == 2)
        map.text = words[1];
    else if (what == "map.music" && count == 2)
        map.music = words[1];
    else if (what == "map.goal" && count == 3)
        map.goals[lower(words[1])] = words[2];
    else if (what == "map.night" && count == 2 && numberOf(words[1], number) && number <= 1)
    {
        map.night = number == 1;
        map.nightTold = true;
    }
    else if (what == "map.hide" && (count == 2 || (count == 3 && numberOf(words[2], number) && number > 0)))
    {
        const Hidden one = { lower(words[1]), number };
        map.hides.push_back(one);
    }
    else if (what == "map.route" && count > 3)
        map.routes[lower(words[1])].assign(words.begin() + 2, words.end());
    else if (what == "map.hidevehicle" && count == 2)
        map.noVehicles.push_back(lower(words[1]));
    else
        return false;
    return true;
}

// The translatable texts of a level: the name of the line, and where the text is.
std::vector<std::pair<std::string, std::string*> > textsOf(const std::string& level, Description& map)
{
    const std::string start = lower(level) + ".";
    std::vector<std::pair<std::string, std::string*> > all;
    all.push_back(std::make_pair(start + "name", &map.name));
    all.push_back(std::make_pair(start + "text", &map.text));
    for (std::map<std::string, std::string>::iterator goal = map.goals.begin(); goal != map.goals.end(); ++goal)
        all.push_back(std::make_pair(start + "goal." + goal->first, &goal->second));
    return all;
}

// Battlefield 2 does not know &amp; and the like.
std::string plainXml(const std::string& text)
{
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] == '&')
            result += "and";
        else if (text[i] == '"')
            result += '\'';
        else if (text[i] == '\r' || text[i] == '\n')
            result += ' ';
        else if (text[i] != '<' && text[i] != '>')
            result += text[i];
    return trimmed(result);
}

bool earlier(const Layout& a, const Layout& b) { return a.mode != b.mode ? a.mode < b.mode : a.size < b.size; }

} // anonymous namespace

std::string lower(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] >= 'A' && text[i] <= 'Z')
            text[i] = static_cast<char>(text[i] - 'A' + 'a');
    return text;
}

std::string utf8Of(const std::string& text)
{
    bool good = true;
    for (std::size_t i = 0; good && i < text.size();)
    {
        const unsigned char first = static_cast<unsigned char>(text[i]);
        const int more = first < 0x80 ? 0 : first >= 0xC2 && first < 0xE0 ? 1 : (first & 0xF0) == 0xE0 ? 2 : first >= 0xF0 && first < 0xF5 ? 3 : -1;
        good = more >= 0 && i + more < text.size();
        for (int k = 1; good && k <= more; ++k)
            good = (static_cast<unsigned char>(text[i + k]) & 0xC0) == 0x80;
        i += more + 1;
    }
    if (good)
        return text;
    // Windows-1252. 0x80 to 0x9F are signs of their own there; five of them stand for nothing.
    static const unsigned short kSigns[32] = {
        0x20AC, 0x81, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x8D, 0x17D, 0x8F,
        0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x9D, 0x17E, 0x178 };
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const unsigned char letter = static_cast<unsigned char>(text[i]);
        const unsigned int code = letter >= 0x80 && letter < 0xA0 ? kSigns[letter - 0x80] : letter;
        if (code < 0x80)
            result += static_cast<char>(code);
        else if (code < 0x800)
        {
            result += static_cast<char>(0xC0 | (code >> 6));
            result += static_cast<char>(0x80 | (code & 0x3F));
        }
        else
        {
            result += static_cast<char>(0xE0 | (code >> 12));
            result += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            result += static_cast<char>(0x80 | (code & 0x3F));
        }
    }
    return result;
}

void read(const std::string& text, Description& map, std::vector<std::string>& complaints)
{
    const std::vector<std::string> lines = linesOf(text);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const std::string line = trimmed(lines[i]);
        if (line.empty() || line[0] == '#' || lower(line.substr(0, 4)) == "rem " || lower(line) == "rem")
            continue;
        std::vector<std::string> words;
        if (!wordsOf(line, words) || words.empty() || !use(words, map))
            complaints.push_back("line " + std::to_string(i + 1) + ": " + line);
    }
}

bool hidden(const Description& map, const std::string& mode, int size)
{
    for (std::size_t i = 0; i < map.hides.size(); ++i)
        if (map.hides[i].mode == lower(mode) && (map.hides[i].size == 0 || map.hides[i].size == size))
            return true;
    return false;
}

void readTexts(const std::string& text, Texts& texts, std::vector<std::string>& complaints)
{
    const std::vector<std::string> lines = linesOf(text);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const std::string line = trimmed(lines[i]);
        if (line.empty() || line[0] == '#')
            continue;
        const std::size_t bar = line.find('|');
        if (bar == std::string::npos)
            complaints.push_back("line " + std::to_string(i + 1) + ": " + line);
        else if (!trimmed(line.substr(bar + 1)).empty())
            texts[lower(trimmed(line.substr(0, bar)))] = trimmed(line.substr(bar + 1));
    }
}

void translate(const std::string& level, const Texts& texts, Description& map)
{
    std::vector<std::pair<std::string, std::string*> > all = textsOf(level, map);
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const Texts::const_iterator found = texts.find(all[i].first);
        if (found != texts.end())
            *all[i].second = found->second;
    }
}

std::string missingTexts(const std::string& level, const Description& map, const Texts& texts)
{
    Description copy = map;
    const std::vector<std::pair<std::string, std::string*> > all = textsOf(level, copy);
    std::string lines;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (!all[i].second->empty() && texts.find(all[i].first) == texts.end())
            lines += "# " + *all[i].second + "\n" + all[i].first + " | \n";
    return lines;
}

std::vector<Layout> layoutsOf(const std::vector<std::string>& names)
{
    std::set<std::string> all;
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        std::string name = lower(names[i]);
        std::replace(name.begin(), name.end(), '\\', '/');
        all.insert(name);
    }
    std::set<std::pair<std::string, int> > seen;
    std::vector<Layout> layouts;
    for (std::set<std::string>::const_iterator i = all.begin(); i != all.end(); ++i)
    {
        const std::string& name = *i;
        const std::string start = "gamemodes/", end = "/gameplayobjects.con";
        if (name.compare(0, start.size(), start) != 0 || name.size() <= start.size() + end.size()
            || name.compare(name.size() - end.size(), end.size(), end) != 0)
            continue;
        const std::string middle = name.substr(start.size(), name.size() - start.size() - end.size());      // "gpm_cq/64"
        const std::size_t slash = middle.find('/');
        Layout layout = { slash == std::string::npos ? std::string() : middle.substr(0, slash), 0,
                          all.count("ai/ai.ai") != 0 && all.count(start + middle + "/ai/strategicareas.ai") != 0 };
        if (!layout.mode.empty() && numberOf(middle.substr(slash + 1), layout.size) && layout.size > 0
            && seen.insert(std::make_pair(layout.mode, layout.size)).second)
            layouts.push_back(layout);
    }
    std::sort(layouts.begin(), layouts.end(), earlier);
    return layouts;
}

std::string descFileOf(const Desc& desc)
{
    const std::string end = "\r\n", in = "\t";
    std::string text = desc.gameSpyId >= 0 ? "<map gsid=\"" + std::to_string(desc.gameSpyId) + "\">" + end : "<map>" + end;
    text += in + "<name> " + plainXml(desc.name) + " </name>" + end;
    text += in + "<briefing locid=\"" + plainXml(desc.briefingLocId) + "\">" + plainXml(desc.briefing) + "</briefing>" + end;
    if (!desc.music.empty())
        text += in + "<music> " + plainXml(desc.music) + " </music>" + end;
    if (desc.night)
        text += in + "<isnightmap>1</isnightmap>" + end;
    text += in + "<modes>" + end;
    for (std::size_t i = 0; i < desc.sizes.size(); ++i)
    {
        const DescSize& one = desc.sizes[i];
        if (i == 0 || desc.sizes[i - 1].mode != one.mode)
            text += in + in + "<mode type=\"" + plainXml(one.mode) + "\">" + end;
        text += in + in + in + "<maptype" + (one.bots ? " ai=\"1\"" : "") + " players=\"" + std::to_string(one.size) + "\" type=\""
              + plainXml(one.kind.empty() ? "headon" : one.kind) + "\" locid=\"" + plainXml(one.locId) + "\">" + plainXml(one.text) + "</maptype>" + end;
        if (i + 1 == desc.sizes.size() || desc.sizes[i + 1].mode != one.mode)
            text += in + in + "</mode>" + end;
    }
    return text + in + "</modes>" + end + "</map>" + end;
}

std::string titleOf(const std::string& level)
{
    std::string title = level;
    bool begins = true;
    for (std::size_t i = 0; i < title.size(); ++i)
    {
        if (title[i] == '_')
            title[i] = ' ';
        else if (begins && title[i] >= 'a' && title[i] <= 'z')
            title[i] = static_cast<char>(title[i] - 'a' + 'A');
        begins = title[i] == ' ';
    }
    return title;
}

} // namespace mapinfo
} // namespace hfe
} // namespace dice
