// [CHOSEN, not recovered] docs/graphics-settings.md. The border between the engine and the pages drawn with RmlUi.
//
// The engine side (ModernMenuBridge.cpp) is C++14 and knows the game. The other side (ModernMenuUi.cpp,
// ModernMenuRenderer.cpp) is C++17, which RmlUi needs, and knows only this header. Keep engine types out of it.
//
// File names and division are those of BF2CE's menu (github.com/BF2CE, branch ce/feature/menu-rmlgui-rewrite), so
// that its other pages can join this one.
#ifndef MENU_MODERN_UI_H
#define MENU_MODERN_UI_H

#include "../../Game/Pages/PageBook.h"
#include "../../Game/Pages/PageLayout.h"

#include <string>
#include <utility>
#include <vector>

namespace modernmenu {

class Game;                                 // ModernMenuGame.h

enum When { AtOnce, NextLevel, AtMenu, NextStart, Unsaid };        // Unsaid: a button, which says it itself

enum class Kind { Choice, Switch, Slider, Button, Colour };     // a Switch has the values 0 and 1; a Colour "4da3ff" or ""

struct SettingRow
{
    std::string name;                       // "shadows.size", also the name of its texts
    std::string group;
    std::string value;
    Kind        kind = Kind::Choice;
    int         place = 0, places = 0;      // where the value stands among those offered
    std::vector<std::string> all;           // of a Choice with two or three of them: these
    float       fraction = 0.0f;            // of a Slider, 0 to 1
    When        when = AtOnce;
    int         cpu = 0, gpu = 0, memory = 0;   // 0 to 3
    bool        waits = false;              // chosen, not in force yet
    bool        lightened = false;          // by the level or the wanted frame rate
    bool        off = false;                // cannot be changed now
    std::string why, whyAbout;              // the names of a text that says so, or what else is to know, and of what "#" in it stands for
};

// An action and its two keys. A key is written as the keyboard calls it, or is the name of a text after "@".
struct BindingRow
{
    std::string name;
    std::string group;
    std::string action;                     // the name of its text
    std::string first, second;
    int         waits = 0;                  // 1 or 2: the key that is waited for
};

struct Status
{
    float        framesPerSecond = 0.0f;
    unsigned int videoMegabytesUsed = 0, videoMegabytes = 0;    // 0 unknown
    std::string  processor, card;                               // their names; empty: not known
    int          processorUse = -1, cardUse = -1;               // percent; -1 unknown
    unsigned int memoryUsed = 0, memory = 0, memoryOfGame = 0;
};

// How the player wants all pages to look.
struct Look
{
    std::string style;                      // a folder of styles/; empty: the one that the mod names, or ours
    std::string palette;                    // Style::setPalette
    std::vector<std::pair<std::string, std::string> > colours;     // his own: "accent", "4da3ff"
    std::string change;                     // how one page gives way to the next: "fade", "slide", "zoom", "none"; empty: the style says it
    float       panel = 0.87f;              // how much of what is behind a panel it covers
    float       text = 1.0f;                // of the usual size, letters and all
    bool        still = false;              // nothing moves or fades
    bool        wide = true;                // the pages use the whole width of the screen

    bool sameSheets(const Look& other) const        // the pages are drawn with the same style sheets
    {
        return style == other.style && palette == other.palette && colours == other.colours && panel == other.panel && still == other.still;
    }
    bool operator==(const Look& other) const
    {
        return sameSheets(other) && change == other.change && text == other.text && wide == other.wide;
    }
};

struct Change                               // Look::change, with the style asked
{
    std::string way;
    float       time = 1.0f;                // of the usual
};

// What the pages ask of the game.
class Backend
{
public:
    virtual ~Backend() {}
    virtual void log(const std::string& line) = 0;
    virtual void wrong(const std::string& line) { log(line); }          // about a file of the mod, or of the pages
    virtual std::string language() = 0;                         // the name of a file in pages/texts

    // The tabs are options.tabs of contents.con.
    virtual std::vector<SettingRow> settings(const std::string& tab) = 0;       // those that exist, in order
    virtual void set(const std::string& name, const std::string& value) = 0;    // of a colour or the style; empty: the default
    virtual void step(const std::string& name, int direction) = 0;              // 0: the value itself was clicked
    virtual void slide(const std::string& name, float fraction, bool done) = 0;
    virtual void forgetAll(const std::string& tab) = 0;

    virtual std::vector<std::string> maps() = 0;                // on foot, in an aircraft: each has its own keys
    virtual std::string map() = 0;
    virtual void chooseMap(const std::string& name) = 0;
    virtual std::vector<BindingRow> bindings() = 0;
    virtual void bind(const std::string& name, bool second) = 0;    // the next key that is pressed
    virtual void clear(const std::string& name, bool second) = 0;
    virtual std::string notice(std::string& about) = 0;         // the names of a text and of what "#" in it stands for
    virtual bool canExchange() = 0;                             // two actions can change keys after that notice
    virtual void exchange() = 0;
    virtual Look look() = 0;

    virtual std::vector<std::string> presets() = 0;
    virtual std::string preset() = 0;                           // one of them, or "Custom"
    virtual std::string automaticPreset() = 0;
    virtual void choosePreset(const std::string& name) = 0;
    virtual Status status() = 0;

    virtual bool confirming(float& secondsLeft) = 0;            // a new resolution
    virtual void confirm(bool keep) = 0;

    virtual std::string keyLabel(const std::string& setting) = 0;                         // of the key that opens the page
    virtual bool waitsForKey(const std::string& setting) = 0;
    virtual void changeKey(const std::string& setting) = 0;

    virtual void open() = 0;
    virtual void close() = 0;

    // What the mod says about the pages: docs/pages.md. Null: nothing. `said` is another number after each change; `outlined`: every block
    // of a page has a frame with its name.
    virtual const dice::hfe::pages::Book* book(unsigned& said, bool& outlined) { said = 0; outlined = false; return nullptr; }
    // How the player has arranged the pages for himself: docs/pages.md. Null: he cannot.
    virtual const dice::hfe::pages::Layout* layout() { return nullptr; }
    virtual void readAgain() {}                                 // a file of the pages has been written: contents.con as well, for all we know
    virtual void keep(const dice::hfe::pages::Layout&) {}
    virtual std::string exported(const std::string& page, const std::string& lines) { (void)page; (void)lines; return std::string(); }     // as a file; its name
    virtual void arrange(const std::string&) {}                                   // the options go, and the page behind them is arranged
};

// The options, the button in the original main menu that opens them, and the pages of docs/modern-menu.md.
enum class Page { Settings, Corner, Home, Pause, Loading, Round, Sheet, Leaving, Spawn, Squad, Arsenal, Command };       // Sheet: a map card by itself, for a picture

enum class Cursor { Arrow, Hand, Text, Move };

enum class Key { Up, Down, Left, Right, PageUp, PageDown, Accept, Clear, NextTab, PreviousTab };

class Ui
{
public:
    virtual ~Ui() {}
    // Draws into the current render target of an IDirect3DDevice9, `width` by `height`. False when it cannot.
    virtual bool draw(Page page, void* device, int width, int height) = 0;
    // What our pages show over the match while he plays and none of them has the screen. False when it cannot.
    virtual bool field(void* device, int width, int height) = 0;
    // Much of the page changes at one stroke with the next draw(): another view, another tab. This one showed it as it was;
    // the picture is to be kept and faded over what comes. Never for a player who wants no movement.
    virtual bool turned() = 0;
    virtual Change change() = 0;
    // The page as it was drawn last, because another one takes its place.
    virtual bool drawAgain(void* device, int width, int height) = 0;
    virtual void comesBack() = 0;                               // the page that was closed is opened once more
    virtual void mouseMove(int x, int y) = 0;                   // pixels of the render target
    virtual void mouseButton(bool down, int which = 0) = 0;      // 0: the left one, 1: the right one
    virtual void mouseWheel(float notches, bool ctrl = false) = 0;                 // away from the player is positive
    virtual void key(Key key) = 0;                              // on the options
    // On the other pages: a key of Windows, and what it writes. False when the page has no use for the key.
    virtual bool keyDown(int virtualKey, bool shift, bool control) = 0;
    virtual void character(unsigned int unicode) = 0;
    virtual bool writes() const = 0;                            // a field of the page has the keyboard
    virtual bool back() = 0;                                    // Escape; false when there is nothing to go back from
    virtual bool pointerOnPage() = 0;                           // over something that is drawn
    virtual Cursor cursor() = 0;                                // what the page wants the pointer to look like there
    virtual bool find(const char* name, int* middle) = 0;       // where the first thing of that id or class is, in pixels: for Code/Tests/ModernMenu
    // How many things would stand elsewhere, or be larger or smaller, if every page was laid out from scratch, and which one is the first: likewise.
    virtual int layoutDiffers(std::string& first) = 0;
    virtual bool sheet(float* area) = 0;                        // left, top, right, bottom in pixels, a little inside its edge
    // The page that was drawn last gets a sheet over it, on which the player arranges it, until he is done. False: there is nothing to arrange.
    virtual bool arrange() = 0;
    virtual bool arranging() const = 0;
    virtual std::string blocks(const std::string& page) = 0;    // what a mod can name on a page, one in a line; of all pages for an empty name
};

// `folders` are searched in order for the pages, their style sheets, texts and fonts. Null when the pages or a font
// are missing or RmlUi does not start; the reason goes to the log.
Ui* createUi(Backend& backend, Game& game, void* device, const std::vector<std::string>& folders);
typedef Ui* (*UiFactory)(Backend& backend, Game& game, void* device, const std::vector<std::string>& folders);

} // namespace modernmenu

#endif // MENU_MODERN_UI_H
