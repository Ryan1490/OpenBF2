// What a mod says about the pages in Menu/Pages/*.con, and what comes of it: docs/pages.md.
#include "../BF2/Game/Pages/PageBook.h"
#include "../BF2/Game/Pages/PageSheets.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace dice::hfe;

namespace {

int s_failed = 0;

void check(bool right, const char* what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("page book: %s\n", what);
}

typedef std::vector<std::string> Words;

const char* const kNames =
    "# page | block | where | what\n"
    "spawn | classes | #spawnClasses | the classes of his army | left top\n"
    "spawn | classes.item | .spawnClass | one of them\n"
    "spawn | classes.item.hover | .spawnClass:hover |\n"
    "spawn | classes.item.chosen | .spawnClass.chosen |\n"
    "spawn | squad | #spawnSquad | his squad | left top\n"
    "spawn | squad.title | #spawnSquad .caption, #spawnSquad .more |\n"
    "spawn | map | #spawnMap | | right top\n"
    "* | button | .button | every button\n"
    "* | page | #page | the whole of it\n";

const char* const kPage =
    "<rml>\n<head>\n<title>x</title>\n</head>\n<body class=\"page spawning\" data-model=\"menu\">\n"
    "<!-- <div id=\"spawnSquad\"> -->\n"
    "<div id=\"left\"><div id=\"spawnClasses\"><div class=\"spawnClass\" data-if=\"a > 0\"/></div>\n"
    "<div id=\"spawnSquad\"><div>one</div><img src=\"a>b\"/><div><div>two</div></div></div>\n</div>\n"
    "<div id=\"spawnMap\"><template src=\"card\"></template></div>\n</body>\n</rml>\n";

std::string same(const std::string& name) { return name == "HUD_TEXT_GO" ? "Au combat" : name; }

pages::Page made(const std::string& con, double shape = 16.0 / 9.0, const char* rml = kPage, std::vector<std::string>* wrong = 0)
{
    pages::Book book;
    std::vector<std::string> complaints;
    book.begin("spawn");
    book.read(con, wrong ? *wrong : complaints);
    pages::Names names;
    names.read(kNames);
    return pages::arranged(rml, "spawn", shape, names, book, same);
}

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::size_t count(const std::string& text, const std::string& part)
{
    std::size_t many = 0;
    for (std::size_t at = 0; (at = text.find(part, at)) != std::string::npos; at += part.size())
        ++many;
    return many;
}

void nothing()
{
    const pages::Page page = made("");
    check(page.text == kPage && page.complaints.empty(), "without a line the page is the one of OpenBF2, letter for letter");
    pages::Book book;
    check(book.feature("mateCamera"), "everything is on that no line turns off");
    check(book.version() == 0, "nothing has been said");
}

void lines()
{
    std::vector<std::string> wrong;
    pages::Book book;
    book.read("rem a remark\r\n\r\npageBuilder.showBlock classes 0\r\n  pageBuilder.setText spawn.go \"To the front\"\r\n", wrong);
    check(wrong.empty() && book.lines().size() == 2, "two lines, a remark and an empty one");
    check(book.lines()[1].words.size() == 2 && book.lines()[1].words[1] == "To the front", "words in quotes are one");
    std::string complaint;
    check(!book.say("showBlok", Words{ "classes", "0" }, complaint) && has(complaint, "showBlok"), "a command that is not there");
    check(!book.say("showBlock", Words{ "classes" }, complaint) && has(complaint, "block on"), "it tells what a command wants");
    check(!book.say("showBlock", Words{ "classes", "yes" }, complaint) && has(complaint, "0 or 1"), "0 or 1 and nothing else");
    check(!book.say("scaleBlock", Words{ "classes", "big" }, complaint) && has(complaint, "number"), "a number is a number");
    check(!book.say("placeBlock", Words{ "classes", "links", "top", "0", "0" }, complaint) && has(complaint, "left, center, right or wide"), "it tells what can be said");
    check(book.lines().size() == 2, "what is wrong changes nothing");
    const unsigned before = book.version();
    check(book.say("showBlock", Words{ "classes", "1" }, complaint) && book.lines().size() == 2 && book.version() != before, "the last word on a thing takes the place of the first");
    check(book.say("SHOWBLOCK", Words{ "map", "0" }, complaint) && book.lines().size() == 3, "capitals do not matter, as on the console");
    wrong.clear();
    book.read("ObjectTemplate.create Kit x\npageBuilder.foo\n", wrong);
    check(wrong.size() == 2 && has(wrong[0], "line 1"), "complaints with their line");
}

void again()
{
    pages::Book book;
    std::vector<std::string> wrong;
    const char* const con = "pageBuilder.showBlock classes 0\npageBuilder.page loading\npageBuilder.forWindow 2.1 0\npageBuilder.moveBlock map 10 -5.5\n"
                            "pageBuilder.forEveryWindow\npageBuilder.setText a.b \"say \"\npageBuilder.page all\npageBuilder.setFeature mateCamera 0\n";
    book.begin("spawn");
    book.read(con, wrong);
    check(wrong.empty(), "all of it is understood");
    pages::Book other;
    other.read(book.text(), wrong);
    check(wrong.empty() && other.text() == book.text() && other.lines().size() == book.lines().size(), "what is written out is read back the same");
    check(!other.feature("mateCamera") && !other.feature("MATECAMERA") && other.feature("weight"), "one feature is off, and that one alone");
    check(has(book.text(), "pageBuilder.page spawn") && has(book.text(), "pageBuilder.forWindow 2.1 0"), "with the page and the window it counts for");
    book.clear();
    check(book.lines().empty() && book.feature("mateCamera"), "forgotten");
}

void placed()
{
    const pages::Page page = made("pageBuilder.placeBlock squad right bottom 40 60 300 0\n");
    check(count(page.text, "id=\"spawnSquad\"") == 2, "the remark stays, and the block is there once");
    check(page.text.rfind("<div id=\"spawnSquad\"><div>one</div><img src=\"a>b\"/><div><div>two</div></div></div>") > page.text.find("spawnMap"), "it stands by itself at the end of the page, whole");
    check(has(page.text, "<div id=\"left\"><div id=\"spawnClasses\"><div class=\"spawnClass\" data-if=\"a > 0\"/></div>\n\n</div>"), "and no longer where it was");
    check(has(page.text, "right: 40dp;") && has(page.text, "bottom: 60dp;") && has(page.text, "width: 300dp;") && has(page.text, "left: auto;") && has(page.text, "height: auto;"), "at its corner");
    check(has(page.text, "<body id=\"page\"") && has(page.text, "</style>\n</head>"), "the rules are the last in the head");
    check(has(made("pageBuilder.placeBlock squad center middle 10 0 300 200\n").text, "margin-left: -140dp;"), "in the middle, and ten to the right of it");
    check(has(made("pageBuilder.placeBlock squad center top 0 0\n").text, "translateX(-50%)"), "in the middle without a width");
    const std::string wide = made("pageBuilder.placeBlock squad wide tall 10 20 30 40\n").text;
    check(has(wide, "left: 10dp;") && has(wide, "right: 30dp;") && has(wide, "top: 20dp;") && has(wide, "bottom: 40dp;") && has(wide, "width: auto;"), "between two edges");
    const pages::Page inside = made("pageBuilder.placeBlock classes.item left top 0 0\n");
    check(inside.complaints.size() == 1 && has(inside.complaints[0], "classes.item"), "a part of a block cannot stand by itself");
    const pages::Page hidden = made("pageBuilder.placeBlock squad left top 0 0\n", 1.7, "<rml><head></head><body class=\"x\"><div data-if=\"view == 'a'\"><div id=\"spawnSquad\">s</div></div><div id=\"b\"/></body></rml>");
    check(has(hidden.text, "<div data-if=\"view == 'a'\"><div id=\"spawnSquad\">s</div></div>\n</body>"), "it is still there only when what it lay in is");
    const pages::Page inner = made("pageBuilder.placeBlock squad left top 0 0\npageBuilder.placeBlock classes left top 1 1\n", 1.7,
        "<rml><head></head><body class=\"x\"><div id=\"spawnSquad\">s<div id=\"spawnClasses\">c</div></div></body></rml>");
    check(inner.complaints.empty() && has(inner.text, "<div id=\"spawnSquad\">s</div>") && has(inner.text, "<div id=\"spawnClasses\">c</div>\n</body>"), "a block out of one that has been placed itself");
    const std::string map = made("pageBuilder.placeBlock map left top 0 0 400\n").text;
    check(has(map, ".cardMap") && has(map, "width: 398dp; height: 398dp;") && has(map, "width: 364dp;"), "a map of another size");
    check(!has(made("pageBuilder.moveBlock map 4 4\n").text, ".cardMap"), "one that is only moved keeps its size");
    const pages::Page both = made("pageBuilder.placeBlock squad left top 1 2 3 4\npageBuilder.scaleBlock squad 0.9\npageBuilder.moveBlock squad 5 6\npageBuilder.sizeBlock squad 70 0\n");
    check(has(both.text, "scale(0.9)") && has(both.text, "translate(5dp, 6dp)") && has(both.text, "width: 70dp;") && has(both.text, "transform-origin: left top;"), "place, size and scale go together");
}

void looks()
{
    const std::string text = made("pageBuilder.setBlockColor classes.item 1 0.5 0 0.25\npageBuilder.setBlockTextSize classes.item 20\npageBuilder.setBlockColor classes.item.chosen 0 0 1 1\n").text;
    check(has(text, ".spawnClass:not(:hover):not(.chosen) { background-color: rgba( 255, 128, 0, 64 ); }"), "a colour of the thing leaves its states alone");
    check(has(text, ".spawnClass { font-size: 20dp;"), "its size counts for all of them");
    check(has(text, ".spawnClass.chosen { background-color: rgba( 0, 0, 255, 255 ); }"), "a state has its own");
    check(has(made("pageBuilder.setBlockColor squad.title 1 1 1 1\n").text, "#spawnSquad .caption, #page"), "of two places in one rule both are on the page");
    check(has(made("pageBuilder.setBlockColor squad.hover 1 1 1 1\n").text, "#spawnSquad:hover"), "the state that everything has");
    check(has(made("pageBuilder.setBlockTexture map Ingame/a.dds\n").text, "image( \"game:Ingame/a.dds\" fill )"), "a picture of the mod");
    check(has(made("pageBuilder.showBlock squad 0\n").text, "display: none;"), "gone");
    check(!has(made("pageBuilder.showBlock squad 0\npageBuilder.showBlock squad 1\n").text, "display: none;"), "and back");
    check(has(made("pageBuilder.setBlockStyle squad \"opacity: 0.5\"\n").text, "{ opacity: 0.5; }"), "whatever a sheet can say");
    check(has(made("pageBuilder.setStyle \".any .thing\" \"color: #fff;\"\n").text, ".any .thing { color: #fff; }"), "of whatever there is");
    const pages::Page wrong = made("pageBuilder.setBlockColor kitt 1 1 1 1\n");
    check(wrong.complaints.size() == 1 && has(wrong.complaints[0], "kitt") && has(wrong.complaints[0], "classes, squad, map"), "a block that is not there: which there are");
    check(has(made("pageBuilder.page all\npageBuilder.setBlockColor button 1 1 1 1\n").text, ".button"), "for every page");
    check(made("pageBuilder.page loading\npageBuilder.showBlock squad 0\n").text == kPage, "another page is none of ours");
    check(has(made("pageBuilder.setBlockStyle squad \"} body { display: none\"\n").text, "display") == false, "a style does not end its rule");
}

void windows()
{
    const char* const con = "pageBuilder.forWindow 2 0\npageBuilder.showBlock squad 0\npageBuilder.forEveryWindow\npageBuilder.showBlock classes 0\n";
    check(count(made(con, 21.0 / 9.0).text, "display: none;") == 2, "a wide window");
    check(count(made(con).text, "display: none;") == 1, "another one");
}

void added()
{
    const pages::Page page = made("pageBuilder.addPicture logo Ingame/logo.dds\npageBuilder.placeBlock logo right top 10 10 64 64\n"
                                  "pageBuilder.addText motto \"<HUD_TEXT_GO>\"\npageBuilder.addButton front HUD_TEXT_GO \"hudManager.setBool X 1\"\npageBuilder.setBlockColor front 1 0 0 1\n");
    check(has(page.text, "id=\"added-logo\"") && has(page.text, "id=\"added-motto\"") && has(page.text, "id=\"added-front\""), "three things of the mod");
    check(has(page.text, "&lt;HUD_TEXT_GO&gt;") && has(page.text, ">Au combat<"), "words are words, and those of the mod are translated");
    check(has(page.text, "data-event-click=\"pageAct('front')\"") && !has(page.text, "hudManager"), "a button says its name, not its command");
    check(page.complaints.empty() && has(page.text, "#added-logo") && has(page.text, "#added-front { background-color"), "they are blocks like the others");
    const auto sized = [](const std::string& node, double& width, double& height) { width = 300.0; height = 120.0; return node == "CwpPanel"; };
    pages::Book own;
    std::vector<std::string> complaints;
    own.begin("spawn");
    own.read("pageBuilder.addHudNode weapon CwpPanel\npageBuilder.addHudNode other Nothing\npageBuilder.placeBlock weapon left bottom 5 6 150\n", complaints);
    const pages::Page hud = pages::arranged(kPage, "spawn", 1.7, pages::Names(), own, same, false, sized);
    check(complaints.empty() && has(hud.text, "class=\"hudNode\" node=\"CwpPanel\"") && has(hud.text, "#added-weapon { position: absolute; width: 300dp; height: 120dp; }"), "a group of the HUD, as large as it is");
    check(hud.complaints.size() == 1 && has(hud.complaints[0], "Nothing") && has(hud.text, "width: 150dp;"), "one that is not there is told, and a block has its own size");
    pages::Book book;
    std::string complaint;
    book.begin("spawn");
    check(book.say("addButton", Words{ "front", "Go", "hudManager.setBool X 1" }, complaint) && book.commandOf("front") == "hudManager.setBool X 1" && book.commandOf("x").empty(), "what it does");
    check(!book.say("addText", Words{ "a b\"", "x" }, complaint), "a name is letters and figures");
}

void whole()
{
    pages::Book book;
    std::vector<std::string> wrong;
    book.read("pageBuilder.setColor accent 0.8 0.66 0.35\npageBuilder.setCorners 0.2\npageBuilder.setText spawn.go \"Go\"\npageBuilder.setText spawn.go \"Allez\" french\n", wrong);
    check(wrong.empty(), "the look of all pages");
    const std::string look = book.look();
    check(has(look, "colour.accent | #cca859\n") && has(look, "shape.round | 0.2\n"), "as a style.txt has it");
    check(book.texts("english").at("spawn.go") == "Go" && book.texts("french").at("spawn.go") == "Allez", "a word of its own for a language");
    check(!pages::help("placeBlock").empty() && has(pages::help(""), "setBlockColor"), "it can tell what there is");
}

} // anonymous namespace

int main()
{
    nothing();
    lines();
    again();
    placed();
    looks();
    windows();
    added();
    whole();
    std::printf(s_failed ? "page book: %d check(s) failed\n" : "page book: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
