// What the pages list and count with (ModernMenu/contents.con), and what a mod makes of it: docs/pages.md. And whether the code asks for what is there:
// every name in Code/BF2 that contents() is asked for is in the file, and every name of the file is asked for.
#include "../BF2/Game/Pages/PageContents.h"

#include <cstdio>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <windows.h>

using namespace dice::hfe;

namespace {

int s_failed = 0;

void check(bool right, const std::string& what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("page contents: %s\n", what.c_str());
}

typedef std::vector<std::string> Words;

pages::Contents made(const std::string& shipped, const std::string& ofMod, Words* wrong = 0)
{
    pages::Book book;
    Words unread, complaints;
    book.read(ofMod, unread);
    check(unread.empty(), unread.empty() ? "" : "a line of the test itself: " + unread[0]);
    pages::Contents contents;
    contents.take(shipped, book.lines(), complaints);
    if (wrong)
        wrong->swap(complaints);
    else
        check(complaints.empty(), complaints.empty() ? "" : "told without a reason: " + complaints[0]);
    return contents;
}

const char* const kShipped =
    "rem a comment\n"
    "pageBuilder.setList tabs one two three\n"
    "pageBuilder.addToList tabs four\n"
    "pageBuilder.allowInList tabs five\n"
    "pageBuilder.setList files a.png\n"
    "pageBuilder.allowInList files *\n"
    "pageBuilder.setList none\n"
    "pageBuilder.allowInList none x y\n"
    "pageBuilder.setValue wait.seconds 3\n"
    "pageBuilder.limitValue wait.seconds 0 60\n"
    "pageBuilder.setValue spot.optic.up 0.86\n"
    "pageBuilder.setValue rides.icons Ingame/mini_\n"
    "pageBuilder.setList rule.wait.values 5 10\n"
    "pageBuilder.allowInList rule.*.values *\n"
    "pageBuilder.setValue rule.*.line \"\"\n";

void lists()
{
    check(made(kShipped, "").list("tabs") == Words({ "one", "two", "three", "four" }), "the list as the file has it");
    check(made(kShipped, "").list("none").empty(), "an empty list");
    check(made(kShipped, "pageBuilder.setList tabs three one").list("tabs") == Words({ "three", "one" }), "a list of the mod's own");
    check(made(kShipped, "pageBuilder.addToList tabs five two").list("tabs") == Words({ "one", "five", "two", "three", "four" }), "one more, before another");
    check(made(kShipped, "pageBuilder.addToList tabs five").list("tabs").back() == "five", "one more, at the end");
    check(made(kShipped, "pageBuilder.addToList tabs four one").list("tabs") == Words({ "four", "one", "two", "three" }), "one that is there already moves");
    check(made(kShipped, "pageBuilder.removeFromList tabs two").list("tabs") == Words({ "one", "three", "four" }), "one less");
    check(made(kShipped, "pageBuilder.removeFromList tabs two\npageBuilder.setList tabs two").list("tabs") == Words({ "two" }), "a later list counts alone");
    check(made(kShipped, "pageBuilder.setList TABS One").list("tabs") == Words({ "one" }), "capitals do not matter");
    check(made(kShipped, "pageBuilder.addToList files b.png a.png").list("files") == Words({ "b.png", "a.png" }), "anything in an open list");
    const pages::Contents mine = made(kShipped, "pageBuilder.setList rule.night.values 0 1 2\npageBuilder.setValue rule.night.line \"run night.con #\"");
    check(mine.list("rule.night.values") == Words({ "0", "1", "2" }) && mine.word("rule.night.line") == "run night.con #" && mine.list("rule.*.values").empty()
          && mine.text("rule.").find('*') == std::string::npos, "a list and a value of the mod's own, where contents.con has room for them");
    check(made(kShipped, "pageBuilder.addToList rule.wait.values 3 5").list("rule.wait.values") == Words({ "3", "5", "10" }), "and anything in one of that form that is there already");
    Words wrong;
    made(kShipped, "pageBuilder.setList rule.night.value 0", &wrong);
    check(wrong.size() == 1, "and nowhere else");
    check(made(kShipped, "pageBuilder.addToList tabs fife", &wrong).list("tabs").size() == 4 && wrong.size() == 1 && wrong[0].find("one, two, three, four or five") != std::string::npos,
          "an item that there cannot be");
    made(kShipped, "pageBuilder.setList taps one", &wrong);
    check(wrong.size() == 1 && wrong[0].find("is it \"tabs\"") != std::string::npos, "a list that there is not, and the one that is meant");
    made(kShipped, "pageBuilder.allowInList tabs nine", &wrong);
    check(wrong.size() == 1, "allowInList is for the file alone");
}

void values()
{
    check(made(kShipped, "").number("wait.seconds") == 3.0 && made(kShipped, "").whole("wait.seconds") == 3, "a number as the file has it");
    check(made(kShipped, "pageBuilder.setValue wait.seconds 10").number("wait.seconds") == 10.0, "a number of the mod's");
    check(made(kShipped, "pageBuilder.setValue wait.seconds 10\npageBuilder.setValue wait.seconds 12").number("wait.seconds") == 12.0, "the last one counts");
    check(made(kShipped, "pageBuilder.setValue rides.icons Mine/").word("rides.icons") == "Mine/", "a word of the mod's");
    check(made(kShipped, "pageBuilder.setValue spot.drum.up 0.3").number("spot.drum.up") == 0.3, "a kind of the mod's own");
    check(made(kShipped, "pageBuilder.setValue spot.drum.up 0.3").between("spot.", ".up") == Words({ "optic", "drum" }), "all kinds");
    Words wrong;
    check(made(kShipped, "pageBuilder.setValue wait.seconds 61", &wrong).number("wait.seconds") == 3.0 && wrong.size() == 1, "out of its limits");
    check(made(kShipped, "pageBuilder.setValue wait.seconds soon", &wrong).number("wait.seconds") == 3.0 && wrong.size() == 1, "no number at all");
    made(kShipped, "pageBuilder.setValue wait.second 5", &wrong);
    check(wrong.size() == 1 && wrong[0].find("is it \"wait.seconds\"") != std::string::npos, "a value that there is not, and the one that is meant");
    check(made(kShipped, "").number("no.such") == 0.0 && made(kShipped, "").word("no.such").empty() && made(kShipped, "").list("no.such").empty(), "what there is not");
}

void told()
{
    const pages::Contents contents = made(kShipped, "pageBuilder.addToList tabs five");
    check(contents.text("tabs") == "pageBuilder.setList tabs one two three four five\n", "a list as lines: " + contents.text("tabs"));
    check(made(contents.text(""), "").text("") == contents.text(""), "the lines say the same again");
    std::string many = "pageBuilder.setList long";
    for (int i = 0; i < 9; ++i)
        many += " i" + std::to_string(i);
    many += "\npageBuilder.addToList long i9\npageBuilder.addToList long i10\n";
    check(made(many, "").text("long") == many, "a long list, ten words on a line at most");
}

std::string whole(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

void sources(const std::string& folder, Words& files)
{
    WIN32_FIND_DATAA found;
    const HANDLE search = FindFirstFileA((folder + "/*").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do
    {
        const std::string name = found.cFileName, path = folder + "/" + name;
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            if (name[0] != '.')
                sources(path, files);
        }
        else if (name.size() > 2 && (name.substr(name.size() - 2) == ".h" || (name.size() > 4 && name.substr(name.size() - 4) == ".cpp")) && name.compare(0, 12, "PageContents") != 0)
            files.push_back(path);
    }
    while (FindNextFileA(search, &found));
    FindClose(search);
}

// `root`: the folder Code/BF2.
void asked(const std::string& root)
{
    const std::string shipped = whole(root + "/Menu/Modern/pages/contents.con");
    check(!shipped.empty(), "contents.con is not there: " + root);
    const pages::Contents contents = made(shipped, "");

    // contents().number("a.b"), contents().list("a") and, for a kind, contents().word("vehicle." + kind + ".icon").
    Words files;
    sources(root + "/Menu/Modern", files);
    sources(root + "/Game", files);
    const std::regex call("contents\\(\\)\\.(number|whole|word|list|lists|between)\\(\\s*(?:std::string\\(\"([^\"]+)\"\\)|\"([^\"]+)\")(\\s*\\+[^\",;){]*(?:\"([^\"]*)\")?)?");
    std::set<std::string> names;
    std::vector<std::pair<std::string, std::string>> kinds;     // what is before and after the kind
    std::string every;
    for (const std::string& path : files)
    {
        const std::string text = whole(path);
        every += text;
        for (std::sregex_iterator one(text.begin(), text.end(), call), end; one != end; ++one)
        {
            const std::string name = (*one)[2].str() + (*one)[3].str();
            if ((*one)[4].matched || (*one)[1].str() == "between")
                kinds.push_back(std::make_pair(name, (*one)[5].str()));
            else
            {
                names.insert(name);
                check(contents.has(name), path.substr(path.find_last_of('/') + 1) + " asks for " + name + ", which contents.con does not have");
            }
        }
    }
    std::vector<bool> met(kinds.size());
    std::istringstream lines(contents.text(""));
    std::set<std::string> there;
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream words(line);
        std::string command, name;
        words >> command >> name;
        there.insert(name);
    }
    for (const std::string& name : there)
    {
        bool wanted = names.count(name) != 0 || every.find('"' + name + '"') != std::string::npos;        // seconds(over ? "round.a" : "round.b")
        for (std::size_t i = 0; i < kinds.size(); ++i)
            if (name.size() >= kinds[i].first.size() + kinds[i].second.size() && name.compare(0, kinds[i].first.size(), kinds[i].first) == 0
                && name.compare(name.size() - kinds[i].second.size(), kinds[i].second.size(), kinds[i].second) == 0)
                wanted = met[i] = true;
        check(wanted, "nobody asks for " + name);
    }
    for (std::size_t i = 0; i < kinds.size(); ++i)
        check(met[i] || contents.has(kinds[i].first + "*" + kinds[i].second), "contents.con has nothing of the form " + kinds[i].first + "..." + kinds[i].second);
    std::printf("page contents: %u names in contents.con, %u asked for by name and %u by kind\n", static_cast<unsigned>(there.size()), static_cast<unsigned>(names.size()),
                static_cast<unsigned>(kinds.size()));
}

} // anonymous namespace

int main(int count, char** words)
{
    lists();
    values();
    told();
    std::string here = __FILE__;
    for (char& letter : here)
        letter = letter == '\\' ? '/' : letter;
    asked(count > 1 ? words[1] : here.substr(0, here.find_last_of('/')) + "/../BF2");
    std::printf(s_failed ? "page contents: %d failed\n" : "page contents: all right\n", s_failed);
    return s_failed ? 1 : 0;
}
