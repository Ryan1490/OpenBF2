// [CHOSEN, not recovered] docs/mod-functions.md. See FunctionEngine.h. Not recovered Battlefield 2 1.50 commands.
#include "../../Core/ConsoleObjectMacro.h"

#include "FunctionEngine.h"

#include "../GraphicsSettings.h"
#include "../IGameLogic.h"
#include "../Kits/KitEngine.h"
#include "../Main/Game.h"
#include "../../Core/ConsoleObjects.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <memory>
#include <sstream>
#include <vector>

namespace dice {
namespace hfe {
namespace functions {

namespace {

const char kFile[] = "openbf2.con";

struct State
{
    Book  book;
    bool  files = false;                    // a script of the mod or of a level runs
    bool  quiet = false;                    // it is read again later, and what is wrong with it is told then
    Voice voice = OfMod;                    // of which it is
} s;

void tell(const std::string& where, const std::string& what)
{
    std::fprintf(stderr, "Functions: %s%s%s\n", where.c_str(), where.empty() ? "" : ": ", what.c_str());
}

bool tries()
{
    static const bool s_tries = std::getenv("OPENBF2_CONSOLE_LINES") != 0;
    return s_tries;
}

std::string placeNow()
{
    return s.files && io::mainConsole ? io::mainConsole->getWorkingFileAndLine() : std::string(isDedicated() ? "the server" : "the console");
}

std::string answer(int id, const std::vector<std::string>& words)
{
    std::ostringstream now;
    now << s.book.value(static_cast<Id>(id));
    if (words.empty())
        return now.str();
    const std::string where = placeNow();
    if (!listens())
    {
        const std::string why = "this is for openbf2.con of a mod or the Init.con of a level";
        tell(where, std::string("openbf2.") + all()[id].name + ": " + why);
        return why;
    }
    const Voice voice = s.files ? s.voice : isDedicated() ? OfHost : OfMod;
    const unsigned before = s.book.version();
    std::string complaint;
    s.book.say(voice, all()[id].name, words[0], where, complaint);
    if (!complaint.empty() && !s.quiet)
        tell(where, std::string("openbf2.") + all()[id].name + ": " + complaint);
    if (!s.files && s.book.version() != before && gameLogic && gameLogic->isServer())
        kits::tellRules();                  // in the middle of a match: the clients know some of them
    return complaint;
}

// One object for each function. They are not made by the macros: the book has their names.
class Line : public ConsoleObjectBaseImpl
{
public:
    explicit Line(int id) : m_id(id)        // -1: openbf2.functions, all that is there
    {
        m_objectName = "openbf2";
        m_functionName = id < 0 ? "functions" : all()[id].name;
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = 0;
        m_maxNoArgs = id < 0 ? 0 : 1;
        m_returnType = "std::string";
        m_hasReturnValue = true;
        m_isDynamic = false;
        m_argCount = 0;
        for (int i = 0; i < 10; ++i)
        {
            m_args[i] = 0;
            m_argTypes[i] = "std::string";
            m_argNeedsConversion[i] = 0;
        }
    }
    bool isObjectActive() const override { return true; }
    void executeObjectMethod() override
    {
        std::vector<std::string> words;
        for (int i = 0; i < m_argCount && i < 1; ++i)
            words.push_back(*m_args[i]);
        m_told = m_id < 0 ? s.book.text() : answer(m_id, words);
    }
    std::string getReturnValueAsString() const override { return m_told; }
    BF2_CC_COMMON_HOOKS

private:
    int         m_id;
    std::string m_told;
};

std::string textOf(const std::string& path)
{
    io::IStream* const file = io::fileManager->open(path.c_str(), io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0);
    if (!file)
        return std::string();
    std::string text(static_cast<std::size_t>((std::min)(262144, (std::max)(0, static_cast<int>(file->getAvailableBytes())))), '\0');
    if (!text.empty())
        text.resize(file->read(&text[0], static_cast<unsigned int>(text.size())));
    file->release();
    return text;
}

// The console of the game says nothing about a line that it does not know. Here a letter too many would leave somebody without what he has asked for.
void lookForUnknown(const std::string& path)
{
    std::istringstream lines(textOf(path));
    int number = 0;
    bool out = false;
    for (std::string line; std::getline(lines, line);)
    {
        ++number;
        std::istringstream words(line);
        std::string word;
        words >> word;
        for (char& one : word)
            one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
        out = word == "beginrem" || (out && word != "endrem");
        const std::string ours = "openbf2.";
        if (out || word.compare(0, ours.size(), ours) != 0 || (mainConsoleObjects && mainConsoleObjects->getConsoleObject("openbf2", word.substr(ours.size()))))
            continue;
        bool ofPlayers = false;                     // an option of the players, which a server does not have
        for (int i = 0; isDedicated() && i < graphics::settingCount(); ++i)
        {
            std::string target = graphics::setting(i).target;
            for (char& one : target)
                one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
            ofPlayers = ofPlayers || target == word;
        }
        if (ofPlayers || (isDedicated() && word.compare(0, 16, "openbf2.options.") == 0))
            continue;
#if !DEDICATED
        if (word == "openbf2.addmoddll")            // for a server alone
            continue;
#endif
        const std::string meant = nearest(word.substr(ours.size()));
        tell(path + ":" + std::to_string(number), "there is no " + word + (meant.empty() ? std::string() : "; did you mean openbf2." + meant + "?"));
    }
}

// The lines of GameLogicInit.con count with each level that is loaded, and the menu wants to know of them before the first one.
void readAhead(const std::string& path)
{
    std::istringstream lines(textOf(path));
    int number = 0;
    bool out = false;
    for (std::string line; std::getline(lines, line);)
    {
        ++number;
        std::istringstream words(line);
        std::string word, value, complaint;
        words >> word >> value;
        for (char& one : word)
            one = one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
        out = word == "beginrem" || (out && word != "endrem");
        const int id = !out && word.compare(0, 8, "openbf2.") == 0 ? named(word.substr(8)) : -1;
        if (id >= 0 && !value.empty())
            s.book.say(OfMod, all()[id].name, value, path + ":" + std::to_string(number), complaint);
    }
}

std::string firstIn(const std::string& folder)
{
    std::list<io::FileInfo> files;
    io::fileManager->findFiles(folder, false, files);
    std::string first;
    for (const io::FileInfo& file : files)
    {
        const std::string::size_type slash = file.name.find_last_of("/\\");
        const std::string name = slash == std::string::npos ? file.name : file.name.substr(slash + 1);
        if (!file.isDirectory && name.size() > 4 && (name.compare(name.size() - 4, 4, ".con") == 0 || name.compare(name.size() - 4, 4, ".CON") == 0)
            && (first.empty() || name < first))
            first = name;
    }
    return first.empty() ? first : folder + "/" + first;
}

} // anonymous namespace

const Book& book() { return s.book; }

bool listens() { return s.files || isDedicated() || tries(); }

bool readsMod() { return (s.files && s.voice == OfMod) || tries(); }

void complain(const std::string& line, const std::string& what)
{
    if (!s.quiet)
        tell(placeNow(), "openbf2." + line + ": " + what);
}

void readMod(const std::string& path, bool last)
{
    if (!io::fileManager || !io::mainConsole)
        return;
    s.book.forget(OfMod);
    graphics::forgetMod();
    if (io::fileManager->fileExists(path))
    {
        s.files = true;
        s.quiet = !last;
        s.voice = OfMod;
        std::string out;
        io::mainConsole->runFullAccess(path, "", "", "", "", "", "", "", "", out);
        s.files = s.quiet = false;
        if (last)
            lookForUnknown(path);
    }
    readAhead("GameLogicInit.con");
    // What stands there can mean nothing else. A line has the last word.
    const std::string rack = firstIn("Menu/Accessories"), kits = firstIn("Menu/KitBuilder");
    if (!rack.empty())
        s.book.declare(KitsAccessories, 1.0, rack);
    if (!kits.empty())
        s.book.declare(KitsMixing, 0.0, kits);
    const std::string text = s.book.text();
    if (last)
        tell(std::string(), text.empty() ? "none; the mod has no line for them in " + std::string(kFile) : std::to_string(std::count(text.begin(), text.end(), '\n')) + " are there");
}

void modScripts(bool run)
{
    s.files = run;
    s.voice = OfMod;
}

void levelBegins()
{
    s.book.forget(OfLevel);
    s.files = true;
    s.voice = OfLevel;
}

void levelScriptsRan()
{
    s.files = false;
    for (const std::string& line : s.book.ignored())
        tell("the server", line + " changes nothing: neither the mod nor this level has a line for it");
}

void levelEnds()
{
    s.files = false;
    s.book.forget(OfLevel);
}

void host(Id id, double value)
{
    std::ostringstream word;
    word << value;
    std::string complaint;
    s.book.say(OfHost, all()[id].name, word.str(), "the match", complaint);
}

void hostIsGone() { s.book.forget(OfHost); }

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    static ConsoleObjectList list;
    static std::vector<std::unique_ptr<Line> > made;
    if (made.empty())
        for (int i = -1; i < kFunctions; ++i)
        {
            made.push_back(std::unique_ptr<Line>(new Line(i)));
            list.push_back(made.back().get());
        }
    return list;
}

} // namespace functions
} // namespace hfe
} // namespace dice
