// [CHOSEN, not recovered] See PagesEngine.h. Not recovered Battlefield 2 1.50 commands.
#include "../../Core/ConsoleObjectMacro.h"

#include "PagesEngine.h"
#include "../Functions/ModLog.h"

#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <list>
#include <map>
#include <memory>
#include <vector>

namespace dice {
namespace hfe {
namespace pages {

namespace {

const char* const kTag = "openbf2.pages.console";

struct State
{
    Book        book;
    bool        read = false, outlined = false;
    unsigned    more = 0;                   // changes that are none of the book
    std::string file;                       // the one that is being read
    std::string (*lister)(const std::string& page) = 0;
    std::string (*teller)(const std::string& part) = 0;
} s;

// The files of the mod, in the order of their names. The console of the game reads them, so they can use if, include and var.
void readFiles()
{
    if (s.read || !io::fileManager || !io::mainConsole)
        return;
    s.read = true;
    std::list<io::FileInfo> files;
    io::fileManager->findFiles("Menu/Pages", false, files);
    std::vector<std::string> names;
    for (const io::FileInfo& file : files)
    {
        const std::string::size_type slash = file.name.find_last_of("/\\");
        const std::string name = lowered(slash == std::string::npos ? file.name : file.name.substr(slash + 1));
        if (!file.isDirectory && name.size() > 4 && name.compare(name.size() - 4, 4, ".con") == 0)
            names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    for (const std::string& name : names)
    {
        std::string out;
        s.file = "Menu/Pages/" + name;
        s.book.begin(name.substr(0, name.size() - 4));
        io::mainConsole->run(s.file, "", "", "", "", "", "", "", "", out);
    }
    s.file.clear();
    s.book.begin(std::string());
    if (!names.empty())
    {
        const std::string count = std::to_string(s.book.lines().size()) + " lines in " + std::to_string(names.size()) + " files of Menu/Pages";
        std::fprintf(stderr, "Pages: %s\n", count.c_str());
        modlog::note("Pages: " + count);
    }
}

std::string answer(const std::string& command, const std::vector<std::string>& words)
{
    const std::string first = words.empty() ? std::string() : words[0];
    if (command == "help")
    {
        const std::string text = help(first);
        return text.empty() ? "there is no pageBuilder." + first : text;
    }
    if (command == "list")
        return s.lister ? s.lister(lowered(first)) : std::string("there are no pages here");
    if (command == "contents")
        return s.teller ? s.teller(first) : std::string("there are no pages here");
    if (command == "outline")
    {
        s.outlined = first != "0";
        ++s.more;
        return std::string();
    }
    if (command == "reload")
    {
        s.read = false;
        s.book.clear();
        readFiles();
        return std::to_string(s.book.lines().size()) + " lines";
    }
    if (command == "said")                              // all that counts now, ready for a file
        return s.book.text();
    const std::string where = s.file.empty() || !io::mainConsole ? std::string() : io::mainConsole->getWorkingFileAndLine();
    std::string complaint;
    if (s.book.say(command, words, complaint, where))
        return std::string();
    if (!s.file.empty())
        modlog::wrong("Pages: %s: %s", where.c_str(), complaint.c_str());
    return complaint;
}

// One object for each command. They are not made by the macros: the number of words differs, and what is wrong with them is told by the book.
class Command : public ConsoleObjectBaseImpl
{
public:
    explicit Command(const std::string& name) : m_name(name)
    {
        m_objectName = "pageBuilder";
        m_functionName = m_name.c_str();
        m_access = 1;
        m_category = 0;
        m_type = 0;
        m_minNoArgs = 0;
        m_maxNoArgs = 10;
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
        for (int i = 0; i < m_argCount && i < 10; ++i)
            words.push_back(*m_args[i]);
        m_told = answer(m_name, words);
    }
    std::string getReturnValueAsString() const override { return m_told; }
    BF2_CC_COMMON_HOOKS

private:
    std::string m_name, m_told;
};

} // anonymous namespace

const Book& book()
{
    readFiles();
    return s.book;
}

bool outlined() { return s.outlined; }
unsigned said() { return book().version() + s.more; }
void setLister(std::string (*lister)(const std::string& page)) { s.lister = lister; }
void setTeller(std::string (*teller)(const std::string& part)) { s.teller = teller; }
void changed() { ++s.more; }

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    static ConsoleObjectList list;
    static std::vector<std::unique_ptr<Command>> made;
    if (made.empty())
    {
        std::vector<std::string> names = commands();
        for (const char* const more : { "help", "list", "contents", "outline", "reload", "said" })
            names.push_back(more);
        for (const std::string& name : names)
        {
            made.push_back(std::unique_ptr<Command>(new Command(name)));
            list.push_back(made.back().get());
        }
    }
    return list;
}

} // namespace pages
} // namespace hfe
} // namespace dice
