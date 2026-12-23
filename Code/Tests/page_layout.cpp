// The player's own arrangement of the pages: docs/pages.md.
#include "../BF2/Game/Pages/PageLayout.h"
#include "../BF2/Game/Pages/PageSheets.h"

#include <cmath>
#include <cstdio>

using namespace dice::hfe::pages;

namespace {

int s_failed = 0;

void check(bool right, const char* what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("page layout: %s\n", what);
}

bool near(double a, double b) { return std::fabs(a - b) < 1e-6; }

const double kWide = 16.0 / 9.0, kWider = 43.0 / 18.0;

void files()
{
    Layout layout;
    Moved moved;
    moved.x = -100.0;
    moved.y = 40.0;
    moved.scale = 1.2;
    layout.set("spawn", kWide, "map", moved);
    Moved gone;
    gone.hidden = true;
    layout.set("spawn", kWide, "chat", gone);
    Moved pale;
    pale.alpha = 0.8;
    layout.set("spawn", kWider, "squad", pale);
    check(layout.of("spawn", 1.78, "map") == moved && !layout.of("spawn", kWider, "map").any(), "each kind of window has its own");
    check(layout.of("spawn", 1366.0 / 768.0, "map") == moved, "another resolution of the same kind has the same");

    Layout again;
    again.read(layout.text());
    check(again.of("spawn", kWide, "map") == moved && again.of("spawn", kWide, "chat").hidden && near(again.of("spawn", kWider, "squad").alpha, 0.8), "it is written and read");
    check(again.text() == layout.text(), "and written again as it was");
    check(layout.forMod("spawn", kWide) == "pageBuilder.page spawn\npageBuilder.moveBlock map -100 40\npageBuilder.scaleBlock map 1.2\npageBuilder.showBlock chat 0\n", "a mod can take it over");

    again.read("pageBuilder.page spawn\npageBuilder.addButton x y \"quit\"\npageBuilder.setBlockTexture map a.dds\npageBuilder.setFeature mateCamera 1\npageBuilder.scaleBlock map 40\n"
               "pageBuilder.page all\npageBuilder.moveBlock map 5 5\n");
    check(again.blocks("spawn", 0.5).size() + again.blocks("spawn", kWide).size() + again.blocks("spawn", kWider).size() <= 1 && again.text().find("addButton") == std::string::npos
              && again.text().find("Texture") == std::string::npos && again.text().find("Feature") == std::string::npos, "his file cannot do anything else");

    const unsigned before = layout.version();
    layout.set("spawn", kWide, "map", moved);
    check(layout.version() == before, "nothing has changed");
    layout.set("spawn", kWide, "map", Moved());
    check(layout.version() != before && layout.blocks("spawn", kWide).size() == 1, "back where it was: nothing is kept of it");
    layout.forget("spawn", kWide);
    check(layout.blocks("spawn", kWide).empty() && layout.blocks("spawn", kWider).size() == 1, "all of one window");
}

void limits()
{
    Book book;
    std::vector<std::string> complaints;
    book.read("pageBuilder.page spawn\npageBuilder.lockBlock squad 1\npageBuilder.limitBlock map 0.9 1.1 0.75\n", complaints);
    check(complaints.empty(), "the lines of the mod are understood");
    check(limitsOf(book, "spawn", kWide, "squad").fixed && !limitsOf(book, "main", kWide, "squad").fixed, "it is fixed on that page");
    check(near(limitsOf(book, "spawn", kWide, "map").most, 1.1) && near(limitsOf(book, "spawn", kWide, "map").alpha, 0.75), "the mod has other limits");
    check(limitsOf(book, "spawn", kWide, "go").stays && !limitsOf(book, "spawn", kWide, "kit").stays, "the button to come in stays");

    const Box rest = { 1322.0, 28.0, 542.0, 714.0 };
    Moved wanted;
    wanted.scale = 3.0;
    wanted.alpha = 0.0;
    wanted.hidden = true;
    Moved moved = within(wanted, Limits(), rest, "right top", 1920.0, 1080.0);
    check(near(moved.scale, 1.3) && near(moved.alpha, 0.4) && moved.hidden, "not larger, not paler");
    Box box = shown(rest, moved, "right top");
    check(near(box.left + box.width, 1864.0) && near(box.top, 28.0), "it grows from its corner");
    wanted = Moved();
    wanted.x = 5000.0;
    wanted.y = -5000.0;
    moved = within(wanted, Limits(), rest, "right top", 1920.0, 1080.0);
    box = shown(rest, moved, "right top");
    check(near(box.left, 1920.0 - 48.0) && near(box.top + box.height, 48.0), "some of it stays on the screen");
    const Box button = { 1322.0, 988.0, 542.0, 52.0 };
    moved = within(wanted, limitsOf(Book(), "spawn", kWide, "go"), button, "right bottom", 1920.0, 1080.0);
    box = shown(button, moved, "right bottom");
    check(near(box.left + box.width, 1920.0) && near(box.top, 0.0), "the button to come in does so as a whole");
    wanted.hidden = true;
    check(!within(wanted, limitsOf(Book(), "spawn", kWide, "go"), button, "right bottom", 1920.0, 1080.0).hidden, "and cannot be hidden");
    check(!within(wanted, limitsOf(book, "spawn", kWide, "squad"), rest, "left top", 1920.0, 1080.0).any(), "what the mod holds stays where it is");
    book.read("pageBuilder.setFeature arrangePages 0\n", complaints);
    check(limitsOf(book, "spawn", kWide, "kit").fixed, "a mod can hold everything");
}

void snaps()
{
    const std::vector<Box> others(1, Box{ 56.0, 84.0, 890.0, 50.0 });
    double x = 10.0, y = 10.0;
    std::vector<Guide> guides = snapped(Box{ 61.0, 400.0, 254.0, 408.0 }, others, 1920.0, 1080.0, 8.0, x, y);
    check(near(x, 5.0) && near(y, 10.0) && guides.size() == 1 && guides[0].upright && near(guides[0].at, 56.0), "its left edge lies on that of the other one");
    x = y = 0.0;
    guides = snapped(Box{ 700.0, 138.0, 510.0, 60.0 }, others, 1920.0, 1080.0, 8.0, x, y);
    check(near(x, 5.0) && near(y, -4.0) && guides.size() == 2, "its middle on that of the window, and its top below the other one");
    x = y = 0.0;
    guides = snapped(Box{ 300.0, 300.0, 100.0, 100.0 }, std::vector<Box>(), 1920.0, 1080.0, 8.0, x, y);
    check(x == 0.0 && y == 0.0 && guides.empty(), "nothing is near");
}

// What he has moved comes on top of what the mod says.
void pages()
{
    Names names;
    names.read("spawn | map | #spawnMap | the map | right top\nspawn | squad | #spawnSquad | his squad | left top\n");
    const std::string rml = "<rml><head></head><body class=\"page\"><div id=\"spawnMap\"></div><div id=\"spawnSquad\"></div></body></rml>";
    Book book;
    std::vector<std::string> complaints;
    book.read("pageBuilder.page spawn\npageBuilder.moveBlock map 10 0\npageBuilder.scaleBlock map 1.1\n", complaints);
    Layout layout;
    Moved moved;
    moved.x = -100.0;
    moved.scale = 1.2;
    moved.alpha = 0.8;
    layout.set("spawn", kWide, "map", moved);
    const Worded same = [](const std::string& text) { return text; };
    std::string text = arranged(rml, "spawn", kWide, names, book, same, false, Sized(), &layout).text;
    check(text.find("translate(10dp, 0dp) translate(-100dp, 0dp) scale(1.32)") != std::string::npos, "his way on top of that of the mod");
    check(text.find("opacity: 0.8;") != std::string::npos, "and how much one sees of it");
    text = arranged(rml, "spawn", kWider, names, book, same, false, Sized(), &layout).text;
    check(text.find("-100dp") == std::string::npos, "not in another kind of window");
    Moved gone;
    gone.hidden = true;
    layout.set("spawn", kWide, "squad", gone);
    check(arranged(rml, "spawn", kWide, names, Book(), same, false, Sized(), &layout).text.find("display: none;") != std::string::npos, "hidden, and the mod has said nothing");
    check(arranged(rml, "spawn", kWide, names, Book(), same, false, Sized(), &layout, true).text.find("display: none;") == std::string::npos, "but there while he arranges the page");
    book.read("pageBuilder.page spawn\npageBuilder.lockBlock map 1\n", complaints);
    check(arranged(rml, "spawn", kWide, names, book, same, false, Sized(), &layout).text.find("-100dp") == std::string::npos, "the mod holds it now: what he had is not used");
}

} // anonymous namespace

int main()
{
    files();
    limits();
    snaps();
    pages();
    std::printf(s_failed ? "page layout: %d check(s) failed\n" : "page layout: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
