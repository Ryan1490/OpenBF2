// [CHOSEN, not recovered] docs/pages.md. What a mod says about the pages of OpenBF2, line by line, in Menu/Pages/*.con or on the
// console: "pageBuilder.placeBlock map right top 56 28 542 714". Without a line the pages are ours. No engine here: Code/Tests/page_book.cpp
#ifndef GAME_PAGES_PAGEBOOK_H
#define GAME_PAGES_PAGEBOOK_H

#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace pages {

struct Line
{
    std::string              command;       // "placeBlock"
    std::vector<std::string> words;
    std::string              page;          // it counts for that one; empty: for every page
    double                   from = 0.0, to = 0.0;      // and for windows of that shape, width by height; to 0: and wider
    std::string              where;         // "Menu/Pages/mine.con(12)"; empty: on the console, or in a text
};

class Book
{
public:
    // The lines that follow are of another file: about `page` until one of them says else, and for every window.
    void begin(const std::string& page);
    // "pageBuilder.<command> <words>". False: `complaint` says what is wrong, and nothing has changed. The last line about a thing counts.
    bool say(const std::string& command, const std::vector<std::string>& words, std::string& complaint, const std::string& where = std::string());
    // A whole text, for tests and tools. The console of the game, which reads the files of a mod, knows more: if, include, var.
    void read(const std::string& text, std::vector<std::string>& complaints);
    std::string text() const;               // all of it, as a file that says the same
    void        clear();

    const std::vector<Line>& lines() const { return m_lines; }
    unsigned version() const { return m_version; }      // another one after each change

    std::string look() const;                                   // colours, corners, times: lines of a style.txt
    std::map<std::string, std::string> texts(const std::string& language) const;
    std::string commandOf(const std::string& button) const;     // of addButton
    struct Font
    {
        std::string family, file;
        bool        bold;
    };
    std::vector<Font> fonts() const;                            // of addFont

private:
    std::vector<Line> m_lines;
    std::string       m_page;
    double            m_from = 0.0, m_to = 0.0;
    unsigned          m_version = 0;
};

// The pages that can be named. Which of them a mod has at all: Game/Functions.
struct Known
{
    const char* name;
    const char* about;
};
const std::vector<Known>& knownPages();

// What a command wants and does; of all commands for an empty name.
std::string help(const std::string& command);
std::vector<std::string> commands();

std::string lowered(std::string text);
bool        isContent(const std::string& command);      // a line about what the pages list and count with: PageContents.h

} // namespace pages
} // namespace hfe
} // namespace dice

#endif // GAME_PAGES_PAGEBOOK_H
