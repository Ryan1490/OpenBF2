// [CHOSEN, not recovered] See PageBook.h.
#include "PageBook.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>

namespace dice {
namespace hfe {
namespace pages {

namespace {

// Its words in order; those in brackets can be left out. What a word can be follows from its name: see kindOf().
struct Form
{
    const char* name;
    const char* words;
    const char* about;
};

const Form kForms[] = {
    { "page", "page", "The lines below are about this page; all: about every page. A file is about the page it is named after" },
    { "forWindow", "from to", "The lines below count for windows of this shape alone, width by height: 2 0 is 21:9 and wider, 0 1.5 is 4:3" },
    { "forEveryWindow", "", "The lines below count for every window again" },

    { "placeBlock", "block across down x y [width height]",
      "Takes the block out of its place and puts it so far from that edge of the window. center and middle: so far from the middle. wide and tall: from "
      "edge to edge, and width and height are the distance from the other edge. Without a size, or 0: as large as what is in it" },
    { "moveBlock", "block x y", "So far to the right and down from where it is" },
    { "sizeBlock", "block width height", "Of a block, or of each thing in it; 0: as it is" },
    { "scaleBlock", "block factor", "All of it larger or smaller; letters stay sharp from 0.8 to 1.25" },
    { "layerBlock", "block layer", "The higher one lies on top" },
    { "showBlock", "block on", "0: it is not there" },
    { "lockBlock", "block on", "1: players cannot move, size or hide it when they arrange the page" },
    { "limitBlock", "block least most [alpha]", "How small and how large they may make it, and how pale; 0.7, 1.3 and 0.4 without this line" },

    { "setBlockColor", "block red green blue alpha", "What it lies on; colours from 0 to 1, as for hudBuilder.setNodeColor" },
    { "setBlockTexture", "block file [fit]", "A picture behind it, .dds, .tga or .png of the mod. fit: fill, contain, cover or tile" },
    { "setBlockBorder", "block width red green blue alpha", "A line around it" },
    { "setBlockCorner", "block radius", "How round its corners are" },
    { "setBlockAlpha", "block alpha", "0 to 1, with all that is in it" },
    { "setBlockPadding", "block left top right bottom", "Between its edge and what is in it" },
    { "setBlockGap", "block gap", "Between the things in it" },
    { "setBlockFlow", "block flow", "row: beside each other; rows: and on into another line; column: below each other" },

    { "setBlockFont", "block family [weight]", "Interface, or a family of addFont. weight: normal or bold" },
    { "setBlockTextSize", "block size", "Height of its letters" },
    { "setBlockTextColor", "block red green blue alpha", "" },
    { "setBlockTextAlign", "block align", "left, center or right" },
    { "setBlockTextCase", "block case", "asis, upper or lower" },
    { "setBlockTextSpacing", "block spacing", "Between letters" },
    { "setBlockTextEffect", "block effect size red green blue alpha", "none, shadow, outline or glow" },

    { "setBlockStyle", "block properties", "Whatever a sheet of the pages can say (RCSS): \"font-style: italic; margin-top: 4dp\"" },
    { "setStyle", "selector properties", "The same for things without a name: \"#spawnGo:hover\"" },

    { "addPicture", "name file", "Another block, a picture; placeBlock puts it somewhere" },
    { "addText", "name text", "Another block, words of your own or a name of the mod's translations (HUD_TEXT_...)" },
    { "addButton", "name text command", "Another block: a click runs this line of the console" },
    { "addHudNode", "name node", "Another block: a group that the mod has made with hudBuilder, with its variables, pictures and buttons. As large as it is in the HUD, or as the block" },

    { "setColor", "role red green blue", "A colour of all pages by the part it plays: accent, panel, text, ... as in a style.txt" },
    { "setFont", "file [file2]", "The letters of all pages, .ttf or .otf of the mod, and the bold ones" },
    { "addFont", "family file [weight]", "Letters under a name of their own, for setBlockFont" },
    { "setCorners", "factor", "How round everything is: 0 square, 1 as ours" },
    { "setMotion", "factor", "How long movements last: 0 none, 1 as ours" },
    { "setPageChange", "change", "How one page gives way to the next: fade, slide, zoom or none" },
    { "setText", "key text [language]", "Other words in place of ours: the names are in ModernMenu/texts/english.txt" },

    { "setFeature", "feature on", "What the pages can do, one by one; pageBuilder.help setFeature names them" },
};

const std::vector<Known>& pagesKnown()
{
    static const std::vector<Known> pages = {
        { "main", "the main menu, with Solo, Multiplayer and Create a match" }, { "options", "the options" }, { "pause", "the menu in a match" },
        { "loading", "while a level loads" }, { "spawn", "army, class, kit and place" }, { "squad", "his squad, or those that he can join" }, { "arsenal", "the weapons of his kit, one in large" }, { "field", "over the match while he plays: his squad" }, { "round", "the end of a round" },
        { "leaving", "on the way out of a match" }, { "sheet", "a map as it is written to a file" }, { "corner", "the button in the original menu" } };
    return pages;
}

std::vector<std::string> split(const std::string& text, char at)
{
    std::vector<std::string> parts;
    std::string part;
    for (const char one : text)
    {
        if (one != at)
            part += one;
        else if (!part.empty())
        {
            parts.push_back(part);
            part.clear();
        }
    }
    if (!part.empty())
        parts.push_back(part);
    return parts;
}

// What a word has to be one of, "" for a number, "*" for any text, "#" for a name.
std::string kindOf(const std::string& word)
{
    static const std::map<std::string, std::string> kinds = {
        { "across", "left center right wide" }, { "down", "top middle bottom tall" }, { "on", "0 1" }, { "flow", "row rows column" }, { "align", "left center right" },
        { "case", "asis upper lower" }, { "effect", "none shadow outline glow" }, { "fit", "fill contain cover tile" }, { "weight", "normal bold" },
        { "change", "fade slide zoom none" }, { "block", "*" }, { "file", "*" }, { "file2", "*" }, { "text", "*" }, { "command", "*" }, { "key", "*" }, { "selector", "*" },
        { "properties", "*" }, { "node", "*" }, { "family", "*" }, { "role", "*" }, { "language", "*" }, { "name", "#" }, { "page", "page" }, { "feature", "feature" } };
    const auto found = kinds.find(word);
    return found == kinds.end() ? std::string() : found->second;
}

std::string listed(const std::vector<std::string>& names)
{
    std::string text;
    for (std::size_t i = 0; i < names.size(); ++i)
        text += (i == 0 ? "" : i + 1 == names.size() ? " or " : ", ") + names[i];
    return text;
}

std::vector<std::string> namesOf(const std::vector<Known>& known)
{
    std::vector<std::string> names;
    for (const Known& one : known)
        names.push_back(one.name);
    return names;
}

bool numberOf(const std::string& text, double& number)
{
    char* end = nullptr;
    number = std::strtod(text.c_str(), &end);
    return !text.empty() && end == text.c_str() + text.size() && std::isfinite(number) && std::fabs(number) < 1.0e6;
}

// Empty when the word is right, else what it should have been. A word out of a list is written the way the list has it.
std::string wrong(const std::string& name, std::string& word)
{
    const std::string kind = kindOf(name);
    double number = 0.0;
    if (kind.empty())
        return numberOf(word, number) ? std::string() : "a number";
    if (kind == "*")
        return word.empty() ? "some text" : std::string();
    if (kind == "#")
        return !word.empty() && std::all_of(word.begin(), word.end(), [](char one) { return std::isalnum(static_cast<unsigned char>(one)) || one == '_'; })
            ? std::string() : "letters and figures";
    std::vector<std::string> choices = kind == "page" ? namesOf(knownPages()) : kind == "feature" ? namesOf(knownFeatures()) : split(kind, ' ');
    if (kind == "page")
        choices.push_back("all");
    for (const std::string& choice : choices)
        if (lowered(choice) == lowered(word))
        {
            word = choice;
            return std::string();
        }
    return listed(choices);
}

const Form* formOf(const std::string& command)
{
    for (const Form& form : kForms)
        if (lowered(form.name) == lowered(command))
            return &form;
    return nullptr;
}

// Two lines about the same thing: the later one counts alone. What a style says adds up, unless it is the very same.
bool sameThing(const Line& a, const Line& b)
{
    if (a.command != b.command || a.page != b.page || a.from != b.from || a.to != b.to)
        return false;
    if (a.words.empty() || b.words.empty() || lowered(a.words[0]) != lowered(b.words[0]))
        return a.words.empty() || b.words.empty() || a.command == "setCorners" || a.command == "setMotion" || a.command == "setPageChange" || a.command == "setFont";
    if (a.command == "setBlockStyle" || a.command == "setStyle")
        return a.words == b.words;
    if (a.command == "addFont")
        return (a.words.size() > 2 ? a.words[2] : "normal") == (b.words.size() > 2 ? b.words[2] : "normal");
    if (a.command == "setText")
        return (a.words.size() > 2 ? lowered(a.words[2]) : std::string()) == (b.words.size() > 2 ? lowered(b.words[2]) : std::string());
    return true;
}

// Said of all pages and every window, wherever the line stands.
bool isForAll(const std::string& command)
{
    static const char* const names[] = { "setColor", "setFont", "setCorners", "setMotion", "setPageChange", "setText", "setFeature", "addFont" };
    return std::find(std::begin(names), std::end(names), command) != std::end(names);
}

std::string shortly(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.6g", value);
    return text;
}

// A line as the console splits it: at blanks, and what is in quotes stays together.
std::vector<std::string> wordsOf(const std::string& line)
{
    std::vector<std::string> words;
    std::string word;
    bool quoted = false, any = false;
    for (const char one : line)
    {
        if (one == '"')
        {
            quoted = !quoted;
            any = true;
        }
        else if (!quoted && (one == ' ' || one == '\t' || one == '\r'))
        {
            if (any)
                words.push_back(word);
            word.clear();
            any = false;
        }
        else
        {
            word += one;
            any = true;
        }
    }
    if (any)
        words.push_back(word);
    return words;
}

std::string quoted(const std::string& word)
{
    return word.empty() || word.find_first_of(" \t") != std::string::npos ? '"' + word + '"' : word;
}

} // anonymous namespace

std::string lowered(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](char one) { return static_cast<char>(std::tolower(static_cast<unsigned char>(one))); });
    return text;
}

const std::vector<Known>& knownPages() { return pagesKnown(); }

const std::vector<Known>& knownFeatures()
{
    static const std::vector<Known> features = {
        { "menuPages", "our main menu, loading screen, pause and end of a round; 0: those of the mod" },
        { "spawnPage", "our page of the spawn; 0: the one of the mod" },
        { "squadPage", "beside that page, the one of his squad: who is in it and how they are" },
        { "arsenalPage", "beside that page, the one of the weapons: what goes on them and what it changes" },
        { "squadList", "while he plays, his squad at the side of the screen: who is hurt comes first" },
        { "downScreen", "who lies there sees how long a medic can still help him, and how to give up" },
        { "orderWheel", "a leader and a commander hold the key of the rose: our wheel of the orders opens; 0: the rose of the mod" },
        { "commandPage", "the tab of the commander, and our page in place of the screen that the mod has for him" },
        { "battlePlan", "a commander draws a plan of several steps, and the server sends each squad its part" },
        { "playerSheet", "what a man of his squad or of his side has done in this round, for the leader and the commander; the server counts it" },
        { "commandSky", "his map goes over into the level itself, seen from above, where the camera of the game is allowed to be" },
        { "radioList", "what waits for the answer of a leader or a commander is a list of ours, with two keys; 0: the lines of the game" },
        { "orderLine", "a leader and a commander can write an order: two letters of a squad and of a place" },
        { "damageNumbers", "over whom he hits, how much it was; the server has a rule of its own, openbf2.combat.damageNumbers" },
        { "healthLoss", "on the bar of his life in the HUD of the mod, what he has just lost of it" },
        { "killerView", "who has been killed may look at the one who did it; likewise, openbf2.combat.killerView" },
        { "music", "what the mod wants to be heard at its menu and on our pages, in Menu/Music.con; 0: as in the original game" },
        { "squadLead", "a leader names the next one, and members replace one who does nothing for minutes" },
        { "mateCamera", "the camera on the helmet of a mate: on the pages of the spawn and of the squad, and for the commander" },
        { "placeView", "behind that page, the place where he is going to come in; 0: what the game shows a player who waits" },
        { "flyIn", "from there into the soldier, when he comes in" },
        { "weaponView", "on that page, the thing of the kit that he has pressed stands before him in three dimensions" },
        { "kitChoice", "players put their kits together; 0: only what the mod unlocks, and the files of Menu/KitBuilder" },
        { "botKits", "bots choose among the guns of their kits" },
        { "accessories", "sights, silencers, ... of Menu/Accessories on the weapons, of bots too" },
        { "weight", "the weights of Menu/KitBuilder count" },
        { "arrangePages", "players arrange the pages for themselves: they move, size and hide blocks" },
        { "career", "the career of the player: ranks, weapons that open, badges and medals, and its page; 0: nothing is counted" },
        { "autoPictures", "photos of a level that has none are taken by the game" },
        { "autoMinimap", "and its minimap" },
    };
    return features;
}

std::vector<std::string> commands()
{
    std::vector<std::string> names;
    for (const Form& form : kForms)
        names.push_back(form.name);
    return names;
}

std::string help(const std::string& command)
{
    std::string text;
    const Form* const one = command.empty() ? nullptr : formOf(command);
    if (!command.empty() && !one)
        return text;
    for (const Form& form : kForms)
        if (!one || one == &form)
            text += std::string("pageBuilder.") + form.name + (*form.words ? " " : "") + form.words + (*form.about ? "\n    " : "") + form.about + "\n";
    if (one && (std::string(one->name) == "setFeature" || std::string(one->name) == "page"))
        for (const Known& known : std::string(one->name) == "page" ? knownPages() : knownFeatures())
            text += std::string("    ") + known.name + ": " + known.about + "\n";
    return text;
}

void Book::begin(const std::string& page)
{
    m_page.clear();
    m_from = m_to = 0.0;
    for (const Known& known : knownPages())
        if (known.name == lowered(page))
            m_page = known.name;
}

bool Book::say(const std::string& command, const std::vector<std::string>& given, std::string& complaint)
{
    const Form* const form = formOf(command);
    if (!form)
    {
        complaint = "there is no pageBuilder." + command + "; pageBuilder.help tells what there is";
        return false;
    }
    const std::string all = form->words;
    const std::size_t bracket = all.find('[');
    const std::vector<std::string> needed = split(all.substr(0, bracket), ' ');
    std::vector<std::string> wanted = needed;
    if (bracket != std::string::npos)
        for (const std::string& name : split(all.substr(bracket + 1, all.find(']') - bracket - 1), ' '))
            wanted.push_back(name);
    std::vector<std::string> words = given;
    if (words.size() < needed.size() || words.size() > wanted.size())
    {
        complaint = std::string("pageBuilder.") + form->name + " wants: " + (all.empty() ? "nothing more" : all);
        return false;
    }
    for (std::size_t i = 0; i < words.size(); ++i)
    {
        const std::string should = wrong(wanted[i], words[i]);
        if (should.empty())
            continue;
        complaint = std::string("pageBuilder.") + form->name + ": \"" + words[i] + "\" should be " + should + " (" + wanted[i] + ")";
        return false;
    }
    const std::string name = form->name;
    if (name == "page")
        m_page = words[0] == "all" ? std::string() : words[0];
    else if (name == "forWindow")
    {
        numberOf(words[0], m_from);
        numberOf(words[1], m_to);
    }
    else if (name == "forEveryWindow")
        m_from = m_to = 0.0;
    else
    {
        Line line;
        line.command = name;
        line.words = words;
        if (!isForAll(name))
        {
            line.page = m_page;
            line.from = m_from;
            line.to = m_to;
        }
        m_lines.erase(std::remove_if(m_lines.begin(), m_lines.end(), [&line](const Line& one) { return sameThing(one, line); }), m_lines.end());
        m_lines.push_back(line);
        ++m_version;
    }
    return true;
}

void Book::read(const std::string& text, std::vector<std::string>& complaints)
{
    int number = 0;
    for (std::size_t at = 0; at < text.size();)
    {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        std::vector<std::string> words = wordsOf(text.substr(at, end - at));
        at = end + 1;
        ++number;
        if (words.empty() || lowered(words[0]) == "rem")
            continue;
        const std::string first = words[0], object = "pagebuilder.";
        words.erase(words.begin());
        std::string complaint;
        if (lowered(first).compare(0, object.size(), object) != 0)
            complaint = first + " is no command of pageBuilder";
        else if (say(first.substr(object.size()), words, complaint))
            continue;
        complaints.push_back("line " + std::to_string(number) + ": " + complaint);
    }
}

std::string Book::text() const
{
    std::string text, page = "\n";              // of no page
    double from = 0.0, to = 0.0;
    for (const Line& line : m_lines)
    {
        if (line.page != page)
            text += "pageBuilder.page " + (line.page.empty() ? std::string("all") : line.page) + "\n";
        page = line.page;
        if (line.from != from || line.to != to)
            text += line.from == 0.0 && line.to == 0.0 ? "pageBuilder.forEveryWindow\n" : "pageBuilder.forWindow " + shortly(line.from) + " " + shortly(line.to) + "\n";
        from = line.from;
        to = line.to;
        text += "pageBuilder." + line.command;
        for (const std::string& word : line.words)
            text += " " + quoted(word);
        text += "\n";
    }
    return text;
}

void Book::clear()
{
    m_lines.clear();
    begin(std::string());
    ++m_version;
}

bool Book::feature(const std::string& name) const
{
    for (const Line& line : m_lines)
        if (line.command == "setFeature" && lowered(line.words[0]) == lowered(name))
            return line.words[1] != "0";
    return true;
}

std::string Book::look() const
{
    std::string text;
    for (const Line& line : m_lines)
    {
        double part[3] = {};
        if (line.command == "setColor")
        {
            for (int i = 0; i < 3; ++i)
            {
                numberOf(line.words[i + 1], part[i]);
                part[i] = 255.0 * std::max(0.0, std::min(1.0, part[i]));
            }
            char colour[16];
            std::snprintf(colour, sizeof(colour), "#%02x%02x%02x", static_cast<int>(part[0] + 0.5), static_cast<int>(part[1] + 0.5), static_cast<int>(part[2] + 0.5));
            text += "colour." + line.words[0] + " | " + colour + "\n";
        }
        else if (line.command == "setCorners")
            text += "shape.round | " + line.words[0] + "\n";
        else if (line.command == "setMotion")
            text += "motion.time | " + line.words[0] + "\n";
        else if (line.command == "setPageChange")
            text += "motion.page | " + line.words[0] + "\n";
        else if (line.command == "setFont")
            text += "font.regular | game:" + line.words[0] + "\nfont.bold | game:" + line.words.back() + "\n";
    }
    return text;
}

std::map<std::string, std::string> Book::texts(const std::string& language) const
{
    std::map<std::string, std::string> texts;
    for (const bool own : { false, true })      // what is said for this language has the last word
        for (const Line& line : m_lines)
            if (line.command == "setText" && (line.words.size() > 2) == own && (!own || lowered(line.words[2]) == lowered(language)))
                texts[line.words[0]] = line.words[1];
    return texts;
}

std::vector<Book::Font> Book::fonts() const
{
    std::vector<Font> fonts;
    for (const Line& line : m_lines)
        if (line.command == "addFont")
            fonts.push_back(Font{ line.words[0], line.words[1], line.words.size() > 2 && line.words[2] == "bold" });
    return fonts;
}

std::string Book::commandOf(const std::string& button) const
{
    for (const Line& line : m_lines)
        if (line.command == "addButton" && lowered(line.words[0]) == lowered(button))
            return line.words[2];
    return std::string();
}

} // namespace pages
} // namespace hfe
} // namespace dice
