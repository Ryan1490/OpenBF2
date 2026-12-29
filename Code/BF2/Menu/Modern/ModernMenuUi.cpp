// [CHOSEN, not recovered] docs/graphics-settings.md. The pages, on RmlUi. They are plain files (.rml, .rcss and texts)
// that a mod can replace and that are read again when they change on disk. The start of RmlUi, the file access and
// the fonts follow BF2CE's ModernMenuUi.cpp.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ModernMenuUi.h"
#include "ModernMenuGame.h"
#include "ModernMenuArrange.h"
#include "ModernMenuArc.h"
#include "ModernMenuField.h"
#include "ModernMenuHome.h"
#include "ModernMenuRenderer.h"
#include "ModernMenuSounds.h"
#include "ModernMenuStyle.h"
#include "../MenuViewport.h"
#include "../../Game/Pages/PageContents.h"
#include "../../Game/Pages/PageSheets.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <set>

namespace modernmenu {
namespace {

class SystemInterface : public Rml::SystemInterface
{
public:
    explicit SystemInterface(Backend& backend) : m_backend(backend) {}

    // Windows' tick count moves 64 times a second: what follows it jerks on every screen.
    double GetElapsedTime() override { return m_time; }
    // Before every picture. One that was long in coming, because files were read for it, takes at most `longest` seconds of
    // what moves: it goes on where it was, instead of being over before it was seen.
    void next(double longest)
    {
        const double now = seconds();
        m_time += std::min(now - m_last, longest);
        m_last = now;
    }
    static double seconds()
    {
        LARGE_INTEGER count, second;
        QueryPerformanceCounter(&count);
        QueryPerformanceFrequency(&second);
        return static_cast<double>(count.QuadPart) / static_cast<double>(second.QuadPart);
    }
    void JoinPath(Rml::String& translated, const Rml::String& document, const Rml::String& path) override
    {
        if (path.compare(0, 5, "game:") == 0)
            translated = path;                      // a file of the game, not one beside the page
        else
            Rml::SystemInterface::JoinPath(translated, document, path);
    }
    void SetClipboardText(const Rml::String& text) override
    {
        const std::wstring wide = widened(text);
        if (!OpenClipboard(nullptr))
            return;
        EmptyClipboard();
        if (const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (wide.size() + 1) * sizeof(wchar_t)))
        {
            std::memcpy(GlobalLock(memory), wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(memory);
            SetClipboardData(CF_UNICODETEXT, memory);
        }
        CloseClipboard();
    }
    void GetClipboardText(Rml::String& text) override
    {
        text.clear();
        if (!OpenClipboard(nullptr))
            return;
        const HANDLE memory = GetClipboardData(CF_UNICODETEXT);
        if (const wchar_t* const wide = memory ? static_cast<const wchar_t*>(GlobalLock(memory)) : nullptr)
        {
            const int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
            text.resize(size > 0 ? size : 0);
            if (size > 0)
                WideCharToMultiByte(CP_UTF8, 0, wide, -1, &text[0], size, nullptr, nullptr);
            while (!text.empty() && text.back() == '\0')
                text.pop_back();
            GlobalUnlock(memory);
        }
        CloseClipboard();
    }
    void SetMouseCursor(const Rml::String& name) override       // the property "cursor" of what is below the pointer
    {
        m_cursor = name == "pointer" ? Cursor::Hand : name == "text" ? Cursor::Text : name == "move" ? Cursor::Move : Cursor::Arrow;
    }
    Cursor cursor() const { return m_cursor; }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_WARNING || type == Rml::Log::LT_ASSERT)
            m_backend.wrong(message);
        return true;
    }

private:
    static std::wstring widened(const std::string& text)
    {
        const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
        std::wstring wide(size > 0 ? size : 0, L'\0');
        if (size > 0)
            MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), &wide[0], size);
        return wide;
    }

    Backend& m_backend;
    Cursor   m_cursor = Cursor::Arrow;
    double   m_time = 0.0, m_last = seconds();
};

const char kOfMod[] = "Menu/Pages/";                    // in the mod or its archives: a file there goes before ours of that name

// "page:/<name>" in Menu/Pages of the mod or else in the first folder that has it, "game:<path>" a file of the game or its archives. What the
// chosen style brings itself goes before that: its styles/<style>/home.rml is used in place of home.rml.
class PageFiles : public Rml::FileInterface
{
public:
    PageFiles(const std::vector<std::string>& folders, Game& game) : m_folders(folders), m_game(game) {}

    std::string find(const std::string& name) const
    {
        for (const std::string& within : { "styles/" + m_folder + "/", std::string() })
        {
            if (m_folder.empty() && !within.empty())
                continue;
            if (m_game.hasFile(kOfMod + within + name))
                return "game:" + (kOfMod + within + name);
            for (const std::string& folder : m_folders)
                if (GetFileAttributesA((folder + "/" + within + name).c_str()) != INVALID_FILE_ATTRIBUTES)
                    return folder + "/" + within + name;
        }
        return std::string();
    }
    // Each file of that name, ours first: of what adds up, as the texts and the names of the blocks.
    std::vector<std::string> each(const std::string& name) const
    {
        std::vector<std::string> all;
        for (std::size_t i = m_folders.size(); i-- > 0;)
            if (GetFileAttributesA((m_folders[i] + "/" + name).c_str()) != INVALID_FILE_ATTRIBUTES)
                all.push_back(m_folders[i] + "/" + name);
        if (m_game.hasFile(kOfMod + name))
            all.push_back("game:" + (kOfMod + name));
        return all;
    }
    // As find() has it.
    bool whole(const std::string& path, std::string& data) const
    {
        if (path.compare(0, 5, "game:") == 0)
            return m_game.readFile(path.substr(5), data);
        FILE* file = nullptr;
        if (path.empty() || fopen_s(&file, path.c_str(), "rb") != 0)
            return false;
        char piece[65536];
        for (size_t got; (got = std::fread(piece, 1, sizeof(piece), file)) != 0;)
            data.append(piece, got);
        std::fclose(file);
        return true;
    }
    Rml::FileHandle Open(const Rml::String& path) override
    {
        // A page has nothing from outside the folders of the pages, the mod and its archives. A drive in the name, and that way also another computer, comes from a server.
        if (path.find(':', path.compare(0, 5, "game:") == 0 || path.compare(0, 5, "page:") == 0 ? 5 : 0) != std::string::npos)
            return 0;
        std::unique_ptr<Opened> opened(new Opened());
        if (path.compare(0, 5, "game:") == 0)       // a mod names a picture as hudBuilder does, or with its whole path
            return m_game.readFile(path.substr(5), opened->data) || m_game.readFile("Menu/HUD/Texture/" + path.substr(5), opened->data)
                ? reinterpret_cast<Rml::FileHandle>(opened.release()) : 0;
        const std::string name = path.compare(0, 6, "page:/") == 0 ? path.substr(6) : path, found = find(name);
        if (!whole(found, opened->data))
            return 0;
        if (m_arrange && name.size() > 4 && name.compare(name.size() - 4, 4, ".rml") == 0)
            m_arrange(name.substr(0, name.size() - 4), opened->data);
        if (found.size() > 5 && found.compare(found.size() - 5, 5, ".rcss") == 0)
        {
            opened->data += '\n';
            whole(m_folder.empty() ? std::string() : find("style.rcss"), opened->data);        // what the style adds has the last word
            opened->data = m_style.dressed(opened->data, m_panel, m_still);
        }
        return reinterpret_cast<Rml::FileHandle>(opened.release());
    }
    void Close(Rml::FileHandle file) override { delete reinterpret_cast<Opened*>(file); }
    size_t Read(void* buffer, size_t size, Rml::FileHandle file) override
    {
        Opened& opened = *reinterpret_cast<Opened*>(file);
        size = std::min(size, opened.data.size() - opened.at);
        std::memcpy(buffer, opened.data.data() + opened.at, size);
        opened.at += size;
        return size;
    }
    bool Seek(Rml::FileHandle file, long offset, int origin) override
    {
        Opened& opened = *reinterpret_cast<Opened*>(file);
        const long long from = origin == SEEK_SET ? 0 : static_cast<long long>(origin == SEEK_CUR ? opened.at : opened.data.size());
        if (from + offset < 0 || from + offset > static_cast<long long>(opened.data.size()))
            return false;
        opened.at = static_cast<size_t>(from + offset);
        return true;
    }
    size_t Tell(Rml::FileHandle file) override { return reinterpret_cast<Opened*>(file)->at; }

    // Changes a page before it is read: what the mod says about it.
    void arrange(const std::function<void(const std::string& name, std::string& rml)>& arrange) { m_arrange = arrange; }

    // `folder` of the style, its lines and those of the player.
    void wear(const std::string& folder, const Style& style, float panel, bool still)
    {
        m_folder = folder;
        m_style = style;
        m_panel = panel;
        m_still = still;
    }

private:
    Style       m_style;
    std::string m_folder;
    float       m_panel = 0.87f;
    bool        m_still = false;
    struct Opened
    {
        std::string data;
        size_t      at = 0;
    };
    std::vector<std::string> m_folders;
    Game&                    m_game;
    std::function<void(const std::string& name, std::string& rml)> m_arrange;
};

// The names of the folders below styles/ that have a style.txt, those of the mod first.
std::vector<std::string> stylesIn(const std::vector<std::string>& folders, Game& game)
{
    std::vector<std::string> names;
    for (std::string file : game.filesIn(std::string(kOfMod) + "styles/"))
    {
        std::replace(file.begin(), file.end(), '\\', '/');
        const std::size_t slash = file.find('/');
        if (slash != std::string::npos && file.compare(slash, std::string::npos, "/style.txt") == 0 && std::find(names.begin(), names.end(), file.substr(0, slash)) == names.end())
            names.push_back(file.substr(0, slash));
    }
    for (const std::string& folder : folders)
    {
        WIN32_FIND_DATAA found;
        const HANDLE search = FindFirstFileA((folder + "/styles/*").c_str(), &found);
        if (search == INVALID_HANDLE_VALUE)
            continue;
        do
        {
            const std::string name = found.cFileName;
            const auto fits = [](char one) { return std::isalnum(static_cast<unsigned char>(one)) || one == '_' || one == '-'; };       // as the file of settings keeps it
            if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && std::all_of(name.begin(), name.end(), fits)
                && std::find(names.begin(), names.end(), name) == names.end()
                && GetFileAttributesA((folder + "/styles/" + name + "/style.txt").c_str()) != INVALID_FILE_ATTRIBUTES)
                names.push_back(name);
        }
        while (FindNextFileA(search, &found));
        FindClose(search);
    }
    return names;
}

// The newest write time below the folders, for reading the pages again while they are edited.
unsigned long long newestWriteTime(const std::vector<std::string>& folders, const std::string& style)
{
    unsigned long long newest = 0;
    for (const std::string& folder : folders)
        for (const std::string& pattern : { std::string("/*.r*"), std::string("/*.txt"), std::string("/*.con"), std::string("/texts/*.txt"), "/styles/" + style + "/*.*" })
        {
            WIN32_FIND_DATAA found;
            const HANDLE search = FindFirstFileA((folder + pattern).c_str(), &found);
            if (search == INVALID_HANDLE_VALUE)
                continue;
            do
                newest = std::max(newest, (static_cast<unsigned long long>(found.ftLastWriteTime.dwHighDateTime) << 32)
                                          | found.ftLastWriteTime.dwLowDateTime);
            while (FindNextFileA(search, &found));
            FindClose(search);
        }
    return newest;
}

// What the settings page shows. Everything is text or a small number; the page itself decides how it looks.
struct ShownName
{
    Rml::String name, label;
    bool chosen = false;
};

struct ShownRow
{
    Rml::String name, heading, label, value, help, when;
    Rml::String kind;                       // "choice", "switch", "slider", "button", "colour" or "keys"
    Rml::String first, second;              // the two keys of an action
    Rml::String why;                        // it cannot be changed, or is not what was chosen
    bool        off = false;
    int  fill = 0;                          // of the bar under the value or of the slider, in percent
    int  cpu = 0, gpu = 0, memory = 0;
    bool atStart = false, atEnd = false;    // nothing further to the left or the right
    bool on = false;
    bool waits = false, lightened = false;
    int  waitsFor = 0;                      // 1 or 2: the key that is waited for
    Rml::String colour = "transparent";     // of a colour, "#4da3ff"
    bool own = false, open = false;         // it is the player's and not the style's; its choices are open
    int  hue = 0, saturation = 0, lightness = 0;
    std::vector<ShownName> parts;           // of a choice of two or three: all of them beside each other
};

struct ShownGauge                           // of this computer
{
    Rml::String label, name, value;
    int         fill = -1;                  // percent; -1: no bar
};

struct ShownColumn
{
    std::vector<ShownRow> rows;
};

struct Shown
{
    std::vector<ShownRow>    rows;          // all of them, one below the other for the keyboard
    std::vector<ShownColumn> columns;       // the same, as the page has room for them
    std::vector<ShownName>   tabs, chips, swatches;
    Rml::String              tabName, tabHelp;
    ShownRow               selected;
    Rml::String            title, rate, memory, back, close, corner, question, keep, revert, notice, exchangeText;
    Rml::String            costCpu, costGpu, costMemory, lightened, waits, firstKey, secondKey;
    bool                   confirming = false, costs = false, exchange = false;
    std::vector<ShownGauge> gauges;
    Rml::String            picture = "none";    // what the chosen row does
    bool                   forgets = false;     // "back" has been pressed once
};

bool same(const ShownName& a, const ShownName& b) { return a.name == b.name && a.label == b.label && a.chosen == b.chosen; }
bool same(const ShownGauge& a, const ShownGauge& b) { return a.label == b.label && a.name == b.name && a.value == b.value && a.fill == b.fill; }

template <class T> bool same(const std::vector<T>& a, const std::vector<T>& b)
{
    bool all = a.size() == b.size();
    for (size_t i = 0; all && i < a.size(); ++i)
        all = same(a[i], b[i]);
    return all;
}

bool same(const ShownRow& a, const ShownRow& b)
{
    return a.name == b.name && a.heading == b.heading && a.label == b.label && a.value == b.value && a.help == b.help
        && a.when == b.when && a.kind == b.kind && a.first == b.first && a.second == b.second && a.fill == b.fill
        && a.atStart == b.atStart && a.atEnd == b.atEnd && a.on == b.on && a.waits == b.waits && a.lightened == b.lightened
        && a.waitsFor == b.waitsFor && a.cpu == b.cpu && a.gpu == b.gpu && a.memory == b.memory && a.colour == b.colour && a.own == b.own
        && a.off == b.off && a.why == b.why
        && a.open == b.open && a.hue == b.hue && a.saturation == b.saturation && a.lightness == b.lightness
        && same(a.parts, b.parts);
}

bool same(const ShownColumn& a, const ShownColumn& b) { return same(a.rows, b.rows); }

using dice::hfe::pages::contents;

class UiImpl : public Ui
{
public:
    UiImpl(Backend& backend, Game& game, IDirect3DDevice9* device, const std::vector<std::string>& folders)
        : m_backend(backend), m_game(game), m_folders(folders), m_files(folders, game), m_system(backend), m_renderer(device)
    {
    }

    ~UiImpl() override
    {
        m_arranger.reset();                     // its sheet goes with the context
        m_field.reset();                        // and this one has a context of its own
        if (m_started)
            Rml::Shutdown();
    }

    bool start()
    {
        if (m_files.find("settings.rml").empty())
        {
            m_backend.log("no page: settings.rml is in none of the folders");
            return false;
        }
        Rml::SetSystemInterface(&m_system);
        Rml::SetFileInterface(&m_files);
        Rml::SetRenderInterface(&m_renderer);
        if (!Rml::Initialise())
        {
            m_backend.log("RmlUi does not start");
            return false;
        }
        registerArc();
        m_started = true;
        m_context = loadFonts() ? Rml::CreateContext("menu", Rml::Vector2i(1280, 720)) : nullptr;
        if (!m_context)
        {
            m_backend.log("no font to write with");
            return false;
        }
        m_sounds.reset(new Sounds(m_game));
        m_sounds->listen(*m_context);
        m_files.arrange([this](const std::string& name, std::string& rml) { arrangePage(name, rml); });
        takeBook();
        readNames();
        bindModel();
        findStyles();
        wearLook();
        m_written = newestWriteTime(m_folders, m_style);
        loadTexts();
        if (m_book)
            loadOwnFonts();
        m_home.reset(new Home(*m_context, m_game, [this](const std::string& name) { return text(name); },
                              [this] { m_backend.open(); }, [this] { m_arrangeNext = true; }));
        return true;
    }

    bool draw(Page page, void* d3dDevice, int width, int height) override
    {
        if (width <= 0 || height <= 0)
            return false;
        const double begun = SystemInterface::seconds();
        m_system.next(page == Page::Loading ? 60.0 : 0.05);         // a load draws few pictures, and tells real seconds
        m_renderer.setDevice(static_cast<IDirect3DDevice9*>(d3dDevice));
        const Rml::Vector2i size(width, height);
        if (size != m_context->GetDimensions())
            m_context->SetDimensions(size);
        // The pages are written for a screen 1080 high; on a small window letters stop getting smaller.
        const float ratio = std::max(0.64f, std::min(height / 1080.0f, width / 1400.0f) * (page == Page::Sheet ? 1.0f : m_look.text));
        // Another size of the text moves the rows: the chosen one, which says that size, stays where it is, and in view.
        Rml::Element* const kept = page == Page::Settings && ratio != m_context->GetDensityIndependentPixelRatio() ? chosenRow() : nullptr;
        const float top = kept ? kept->GetAbsoluteTop() : 0.0f;
        m_context->SetDensityIndependentPixelRatio(ratio);
        m_game.at.clear();                              // of a button that kept the end of its press for itself
        readAgain();
        if (m_arranger && m_arranger->open())
            arranged();
        else if (m_arrangeNext && page == m_page)
            arrange();
        m_arrangeNext = false;
        m_home->mayArrange(m_backend.layout() != nullptr);
        const double shape = static_cast<double>(width) / height;
        if (takeBook())
        {
            wearLook(true);
            loadTexts();
            if (m_document)
                closeDocument();
        }
        else if (m_document && m_book && !dice::hfe::pages::alike(*m_book, nameOf(m_page), m_shape, shape, m_backend.layout()))
            closeDocument();                        // the mod has another page for a window of this shape
        m_shape = shape;
        wearLook();
        Rml::ElementDocument* const before = m_document;
        Rml::ElementDocument* const document = show(page);
        if (!document)
            return false;
        const bool fresh = document != before;          // there is no picture of it yet
        document->SetClass("wide", m_look.wide);
        document->SetClass("narrow", !m_look.wide);
        document->SetClass("tall", height / ratio >= 1000.0f && width / ratio >= 1700.0f);      // room for the large card of a map
        if (page == Page::Corner)
            placeCorner(document, width, height);
        if (page == Page::Settings || page == Page::Corner)
            refresh();
        else
            m_home->refresh(page, m_look.still);
        const bool turns = m_home->turns() || m_turns;
        m_turns = false;
        m_turned = turns && !fresh && !m_look.still && page != Page::Corner && page != Page::Sheet;
        const double told = SystemInterface::seconds();
        if (!m_turned)
        {
            Rml::Element* const list = m_toTop ? document->GetElementById("list") : nullptr;
            m_toTop = false;
            if (list)
                list->SetScrollTop(0.0f);
            m_context->Update();
            Rml::Element* const row = kept && !fresh && !list ? chosenRow() : nullptr;
            if (row)
            {
                Rml::Element* const rows = document->GetElementById("list");
                rows->SetScrollTop(rows->GetScrollTop() + row->GetAbsoluteTop() - top);
                m_context->Update();
                bringIntoView(*row);
                m_context->Update();
            }
        }
        if (m_arranger && m_arranger->open())
        {
            m_home->touched();                  // he is here, though no key says so
            m_arranger->update();
            m_context->Update();
        }
        const double laid = SystemInterface::seconds();
        const bool drawn = render(width, height);
        const double ended = SystemInterface::seconds();
        static const char* const s_trace = std::getenv("OPENBF2_MENU_TRACE");       // above 1: the milliseconds from which one is told
        static const double s_slow = !s_trace ? 0.25 : std::atof(s_trace) > 1.0 ? std::atof(s_trace) / 1000.0 : 0.02;
        if (s_trace)
            tracePace(static_cast<int>(page), begun, told, laid, ended);
        if (ended - begun > s_slow)
        {
            char line[160];
            std::snprintf(line, sizeof(line), "page %d took %.1f ms: %.1f to read, %.1f to lay out, %.1f to draw", static_cast<int>(page),
                          1000.0 * (ended - begun), 1000.0 * (told - begun), 1000.0 * (laid - told), 1000.0 * (ended - laid));
            m_backend.log(line);
        }
        if (page == Page::Loading)
            readAhead();
        return drawn;
    }

    // While a level loads, the pages of the match are read once, one with each picture, and closed again: their sheets are kept (External/rmlui, StyleSheetFactory).
    // The first page to open in the match waited for them, 40 ms more than when it opens again.
    void readAhead()
    {
        static const char* const files[] = { "spawn.rml", "squad.rml", "arsenal.rml", "command.rml", "pause.rml", "help.rml" };
        if (m_aheadOf != m_dressed)             // other colours, another size: they are read anew
        {
            m_aheadOf = m_dressed;
            m_ahead = -3;                       // the page of the load itself comes first
        }
        if (m_ahead >= static_cast<int>(sizeof(files) / sizeof(files[0])) || m_ahead++ < 0)
            return;
        const std::string file = files[m_ahead - 1];
        if (m_files.find(file).empty())
            return;
        m_home->opens();
        if (Rml::ElementDocument* const one = m_context->LoadDocument("page:/" + file))
            one->Close();
        m_context->Update();
    }

    // OPENBF2_MENU_TRACE: how evenly the pictures of a page follow each other, once a second.
    void tracePace(int page, double begun, double told, double laid, double ended)
    {
        if (page == m_pacePage && m_paceLast > 0.0)
        {
            m_paceLongest = std::max(m_paceLongest, begun - m_paceLast);
            m_paceDrawn = std::max(m_paceDrawn, ended - begun);
            m_paceParts[0] += told - begun;
            m_paceParts[1] += laid - told;
            m_paceParts[2] += ended - laid;
            ++m_paceCount;
        }
        m_paceLast = begun;
        if (page != m_pacePage || begun - m_paceSince > 1.0)
        {
            char line[240];
            const double each = 1000.0 / std::max(1, m_paceCount);
            std::snprintf(line, sizeof(line), "pace of page %d: %d pictures in %.2f s, %.1f ms between two at most, %.1f ms to draw at most; each %.2f ms to read, %.2f to lay out, %.2f to draw",
                          m_pacePage, m_paceCount, begun - m_paceSince, 1000.0 * m_paceLongest, 1000.0 * m_paceDrawn, each * m_paceParts[0], each * m_paceParts[1], each * m_paceParts[2]);
            if (m_paceCount)
                m_backend.log(line);
            m_pacePage = page;
            m_paceSince = begun;
            m_paceCount = 0;
            m_paceLongest = m_paceDrawn = m_paceParts[0] = m_paceParts[1] = m_paceParts[2] = 0.0;
        }
    }

    // ---- what the mod says about the pages: docs/pages.md
    // True when something of it has changed.
    bool takeBook()
    {
        unsigned said = 0;
        bool outlined = false;
        m_book = m_backend.book(said, outlined);
        const dice::hfe::pages::Layout* const layout = m_backend.layout();
        const unsigned laid = layout ? layout->version() : 0;
        if (said == m_said && outlined == m_outlined && laid == m_laid)
            return false;
        m_laid = laid;
        m_said = said;
        m_outlined = outlined;
        if (m_book && m_context)
            loadOwnFonts();
        return true;
    }

    static std::string nameOf(Page page)
    {
        static const char* const names[] = { "options", "corner", "main", "pause", "loading", "round", "sheet", "leaving", "spawn", "squad", "arsenal", "command" };
        return names[static_cast<int>(page)];
    }

    // blocks.txt of every folder: a mod with a page of its own names what is on it.
    void readNames()
    {
        m_names = dice::hfe::pages::Names();
        std::vector<std::string> files = m_files.each("blocks.txt");
        for (std::size_t i = files.size(); i-- > 0;)
        {
            std::string text;
            m_files.whole(files[i], text);
            m_names.read(text);
        }
    }

    std::string words(const std::string& text) { return m_game.gameText(text, text); }

    void arrangePage(const std::string& file, std::string& rml)
    {
        const std::string name = file == "home" ? "main" : file == "settings" ? "options" : file;
        if (!m_book || file == "card" || file == "arrange")
            return;
        const dice::hfe::pages::Page page = dice::hfe::pages::arranged(rml, name, m_shape, m_names, *m_book, [this](const std::string& text) { return words(text); }, m_outlined,
            [this](const std::string& node, double& wide, double& high) { return m_game.hudGroup(node, wide, high); }, m_backend.layout(), m_arranges);
        for (const std::string& complaint : page.complaints)
            m_backend.wrong("Menu/Pages: " + complaint);
        if (page.text == rml)
            return;
        // "$accent" in what the mod says is a colour of the style, as in our own sheets
        const std::string::size_type from = page.text.find("<style>"), to = page.text.find("</style>");
        rml = page.text.substr(0, from) + m_worn.coloured(page.text.substr(from, to - from), m_look.panel) + page.text.substr(to);
    }

    // ---- arranged by the player: docs/pages.md
    bool arrange() override
    {
        const bool can = m_page == Page::Home || m_page == Page::Pause || m_page == Page::Loading || m_page == Page::Round || m_page == Page::Spawn || m_page == Page::Squad || m_page == Page::Arsenal || m_page == Page::Command;
        if (arranging() || !m_document || !can || !m_backend.layout())
            return false;
        m_arranges = true;
        closeDocument();                        // the next one shows what he has hidden, too
        return true;
    }
    bool arranging() const override { return m_arranges || (m_arranger && m_arranger->open()); }

    void beginToArrange()
    {
        m_arranges = false;
        if (!m_arranger)
            m_arranger.reset(new Arranger(*m_context, [this](const std::string& name) { return text(name); }));
        if (!m_arranger->begin(*m_document, nameOf(m_page), m_shape, m_names, *m_book, *m_backend.layout()))
            m_backend.log("arrange.rml cannot be read");
    }

    void arranged()
    {
        const Arranger::Done done = m_arranger->done();
        if (done == Arranger::Done::No)
            return;
        const dice::hfe::pages::Layout layout = m_arranger->layout();
        if (done == Arranger::Done::Export)
            return m_arranger->tell(replaced(text("arrange.exported"), "#", m_backend.exported(nameOf(m_page), layout.forMod(nameOf(m_page), m_shape))));
        m_arranger->end();
        if (done == Arranger::Done::Keep)
            m_backend.keep(layout);
        closeDocument();
    }

    std::string blocks(const std::string& page) override
    {
        std::string text;
        for (const dice::hfe::pages::Name& name : m_names.all())
            if (page.empty() || name.page == page || name.page == "*")
                text += (page.empty() ? name.page + " " : std::string()) + name.name + (name.about.empty() ? "" : ": " + name.about) + "\n";
        return text;
    }

    bool turned() override { return m_turned; }
    Change change() override
    {
        Change change;
        change.way = m_look.still ? "none" : m_look.change.empty() ? m_worn.line("motion.page", "fade") : m_look.change;
        change.time = static_cast<float>(std::max(0.0, std::min(10.0, m_worn.number("motion.time", 1.0))));
        return change;
    }

    // Over the match, in a context of its own: docs/squads.md.
    bool field(void* d3dDevice, int width, int height) override
    {
        if (width <= 0 || height <= 0 || m_fieldFailed)
            return false;
        if (!m_field)
        {
            wearLook();
            m_field.reset(new Field(m_game, [this](const std::string& name) { return text(name); }));
            m_fieldFailed = !m_field->start();
            if (m_fieldFailed)
            {
                m_backend.log("field.rml cannot be read");
                return false;
            }
        }
        else if (m_fieldWears != m_dressed)
            m_field->dress();
        m_fieldWears = m_dressed;
        m_system.next(0.05);
        const float ratio = std::max(0.64f, std::min(height / 1080.0f, width / 1400.0f) * m_look.text);
        if (!m_field->update(width, height, ratio, SystemInterface::seconds()))
            return true;
        m_renderer.setDevice(static_cast<IDirect3DDevice9*>(d3dDevice));
        if (!m_renderer.beginFrame(0, 0, width, height, width, height, false))
            return false;
        m_field->render();
        m_renderer.endFrame();
        return true;
    }

    void comesBack() override
    {
        if (m_home)
            m_home->comesBack();
    }

    bool drawAgain(void* d3dDevice, int width, int height) override
    {
        if (!m_document || m_look.still || Rml::Vector2i(width, height) != m_context->GetDimensions())
            return false;
        m_renderer.setDevice(static_cast<IDirect3DDevice9*>(d3dDevice));
        return render(width, height);
    }

    void mouseMove(int x, int y) override
    {
        m_byMouse = m_byMouse || x != m_mouseX || y != m_mouseY;
        m_mouseX = x;
        m_mouseY = y;
        m_context->ProcessMouseMove(x, y, GetKeyState(VK_SHIFT) & 0x8000 ? Rml::Input::KM_SHIFT : 0);
    }
    void mouseButton(bool down, int which) override
    {
        if (which)
        {
            if (!arranging())
                down ? m_context->ProcessMouseButtonDown(which, 0) : m_context->ProcessMouseButtonUp(which, 0);
            return;
        }
        m_home->touched();
        m_byKeys = m_byKeys && !down;
        const bool traced = std::getenv("OPENBF2_MENU_TRACE") != nullptr;
        const auto called = [](Rml::Element* element) { return element ? element->GetAddress(false, false) : Rml::String("-"); };
        if (traced)
            std::fprintf(stderr, "ModernMenu: button %s at %d %d on %s, focus %s\n", down ? "down" : "up", m_mouseX, m_mouseY,
                         called(m_context->GetHoverElement()).c_str(), called(m_context->GetFocusElement()).c_str());
        if (!arranging())
            clickHudGroup(down);
        if (down)
            m_context->ProcessMouseButtonDown(0, 0);
        else
            m_context->ProcessMouseButtonUp(0, 0);
        if (traced)
            std::fprintf(stderr, "ModernMenu: then on %s, focus %s\n", called(m_context->GetHoverElement()).c_str(),
                         called(m_context->GetFocusElement()).c_str());
    }
    void mouseWheel(float notches, bool ctrl) override { m_context->ProcessMouseWheel(Rml::Vector2f(0.0f, -notches), ctrl ? Rml::Input::KM_CTRL : 0); }
    bool pointerOnPage() override { return m_context->IsMouseInteracting(); }
    Cursor cursor() override { return m_system.cursor(); }
    // docs/modern-menu.md: only what has changed is laid out, or gets its styles anew. This is the proof that nothing is forgotten.
    int layoutDiffers(std::string& first) override
    {
        struct Stand { Rml::Element* element; Rml::Vector2f at, size; Rml::Colourb text, ground, image; float opacity; };
        const auto stands = [this]() {
            std::vector<Stand> all;
            std::vector<Rml::Element*> next(1, m_context->GetRootElement());
            while (!next.empty())
            {
                Rml::Element* const one = next.back();
                next.pop_back();
                if (one != m_context->GetRootElement() && one->GetTagName() != "#text" && one->IsVisible(true) && one->GetDisplay() != Rml::Style::Display::None)
                {
                    const Rml::ComputedValues& worn = one->GetComputedValues();
                    all.push_back({ one, one->GetAbsoluteOffset(Rml::BoxArea::Border), one->GetBox().GetSize(Rml::BoxArea::Border), worn.color(), worn.background_color(), worn.image_color(),
                                    worn.opacity() });
                }
                for (int i = 0; i < one->GetNumChildren(true); ++i)
                    next.push_back(one->GetChild(i));
            }
            return all;
        };
        const auto anew = [this]() {
            std::vector<Rml::Element*> next(1, m_context->GetRootElement());
            while (!next.empty())
            {
                Rml::Element* const one = next.back();
                next.pop_back();
                one->SetLayoutStale(true);
                for (int i = 0; i < one->GetNumChildren(true); ++i)
                    next.push_back(one->GetChild(i));
            }
            for (int i = 0; i < m_context->GetNumDocuments(); ++i)
            {
                Rml::ElementDocument* const page = m_context->GetDocument(i);
                page->SetAttribute("id", page->GetId());        // the styles of all that is in it are looked up again
                page->GetLocalProperty(Rml::PropertyId::MinHeight) ? page->RemoveProperty(Rml::PropertyId::MinHeight)
                                                                   : static_cast<void>(page->SetProperty(Rml::PropertyId::MinHeight, Rml::Property(1.0f, Rml::Unit::PX)));
            }
            m_context->Update();
        };
        m_context->Update();
        const std::vector<Stand> quick = stands();
        anew();
        const std::vector<Stand> whole = stands();
        anew();
        const std::vector<Stand> again = stands();
        const auto apart = [](const Stand& a, const Stand& b) {
            return a.text != b.text || a.ground != b.ground || a.image != b.image || std::fabs(a.opacity - b.opacity) > 0.01f || std::fabs(a.at.x - b.at.x) > 0.05f || std::fabs(a.at.y - b.at.y) > 0.05f || std::fabs(a.size.x - b.size.x) > 0.05f || std::fabs(a.size.y - b.size.y) > 0.05f;
        };
        int count = 0;
        // On a map everything lies over the ground, each at its own place: what is in the flow there has no style on this page, and its words stand about.
        for (const Stand& one : quick)
            if (!count && one.element->GetParentNode() && one.element->GetParentNode()->IsClassSet("cardSheet") && one.size.y > 0.0f
                && one.element->GetPosition() == Rml::Style::Position::Static && one.element->HasChildNodes() && !one.element->GetClassNames().empty())
                first = one.element->GetAddress(false, false) + " lies on the map without a place", ++count;
        if (quick.size() != whole.size())
            first = std::to_string(quick.size()) + " things are seen, and " + std::to_string(whole.size()) + " should be", ++count;
        for (std::size_t i = 0; !count && i < quick.size() && whole.size() == again.size(); ++i)
            if (quick[i].element == whole[i].element && whole[i].element == again[i].element && apart(quick[i], whole[i]) && !apart(whole[i], again[i]) && ++count == 1)
            {
                char told[160];
                std::snprintf(told, sizeof(told), " at %.1f %.1f, %.1f x %.1f, and should be at %.1f %.1f, %.1f x %.1f", quick[i].at.x, quick[i].at.y, quick[i].size.x, quick[i].size.y,
                              whole[i].at.x, whole[i].at.y, whole[i].size.x, whole[i].size.y);
                first = quick[i].element->GetAddress(false, true) + told + (quick[i].text != whole[i].text || quick[i].ground != whole[i].ground || quick[i].image != whole[i].image
                                                                                || std::fabs(quick[i].opacity - whole[i].opacity) > 0.01f ? ", in other colours" : "");
            }
        return count;
    }
    bool find(const char* name, int* middle) override
    {
        Rml::ElementList all;
        if (Rml::Element* const one = m_document ? m_document->GetElementById(name) : nullptr)
            all.push_back(one);
        else if (m_document)
            m_document->GetElementsByClassName(all, name);
        for (Rml::Element* const one : all)
        {
            const Rml::Vector2f at = one->GetAbsoluteOffset(Rml::BoxArea::Border), size = one->GetBox().GetSize(Rml::BoxArea::Border);
            if (!one->IsVisible(true) || size.x <= 0.0f || size.y <= 0.0f)
                continue;
            middle[0] = static_cast<int>(at.x + size.x / 2.0f);
            middle[1] = static_cast<int>(at.y + size.y / 2.0f);
            return true;
        }
        return false;
    }

    bool sheet(float* area) override
    {
        Rml::Element* const panel = m_document && m_page == Page::Settings ? m_document->GetElementById("panel") : nullptr;
        if (!panel)
            return false;
        const Rml::Vector2f at = panel->GetAbsoluteOffset(Rml::BoxArea::Border), size = panel->GetBox().GetSize(Rml::BoxArea::Border);
        const float inside = 5.0f * m_context->GetDensityIndependentPixelRatio();      // of its round corners
        area[0] = at.x + inside;
        area[1] = at.y + inside;
        area[2] = at.x + size.x - inside;
        area[3] = at.y + size.y - inside;
        return true;
    }

    void key(Key key) override
    {
        m_byMouse = false;
        if (key == Key::NextTab || key == Key::PreviousTab)
        {
            const std::vector<std::string> tabs = contents().list("options.tabs");
            const int count = static_cast<int>(tabs.size()), place = static_cast<int>(std::find(tabs.begin(), tabs.end(), m_tab) - tabs.begin()) % std::max(1, count);
            if (count > 1)
                chooseTab(tabs[(place + (key == Key::NextTab ? 1 : count - 1)) % count]);
            return;
        }
        if (key == Key::Accept && m_shown.confirming)
            return m_backend.confirm(true);
        if (m_shown.rows.empty())
            return;
        int place = 0;
        for (size_t i = 0; i < m_shown.rows.size(); ++i)
            if (m_shown.rows[i].name == m_selected)
                place = static_cast<int>(i);
        const int last = static_cast<int>(m_shown.rows.size()) - 1;
        const std::string name = m_shown.rows[place].name;
        const bool keys = m_shown.rows[place].kind == "keys", colour = m_shown.rows[place].kind == "colour";
        switch (key)
        {
        case Key::Up:       select(m_shown.rows[std::max(0, place - 1)].name, true); break;
        case Key::Down:     select(m_shown.rows[std::min(last, place + 1)].name, true); break;
        case Key::PageUp:   select(m_shown.rows[std::max(0, place - 8)].name, true); break;
        case Key::PageDown: select(m_shown.rows[std::min(last, place + 8)].name, true); break;
        case Key::Left:
        case Key::Right:
            if (keys)
                put(m_second, key == Key::Right, "aimsSecond");
            else if (colour)                    // from one of those that are offered to the next
            {
                const int count = static_cast<int>(m_shown.swatches.size());
                int at = key == Key::Right ? -1 : count;
                for (int i = 0; i < count; ++i)
                    if (m_shown.swatches[i].name == m_shown.rows[place].colour)
                        at = i;
                at += key == Key::Right ? 1 : -1;
                if (at >= 0 && at < count)
                    paint(name, m_shown.swatches[at].name);
            }
            else
                step(name, key == Key::Left ? -1 : 1);
            break;
        case Key::Accept:
            if (keys)
                m_backend.bind(name, m_second);
            else
                step(name, 0);
            break;
        case Key::Clear:
            if (keys)
                m_backend.clear(name, m_second);
            if (colour)
                paint(name, std::string());
            break;
        default:
            break;
        }
        m_nextRefresh = 0;
    }

    bool keyDown(int virtualKey, bool shift, bool control) override
    {
        if (arranging())
            return m_arranger && m_arranger->key(virtualKey, shift, control);
        if (virtualKey == VK_F8 && m_backend.layout())
        {
            m_arrangeNext = true;
            return true;
        }
        m_home->touched();
        if (m_page == Page::Round && virtualKey == VK_SPACE)
        {
            m_home->accept();
            return true;
        }
        m_letterOfKey = !control && m_home->talkKey(virtualKey);
        if (m_letterOfKey)
            return true;
        static const struct { int key; Rml::Input::KeyIdentifier name; } kKeys[] = {
            { VK_UP, Rml::Input::KI_UP }, { VK_DOWN, Rml::Input::KI_DOWN }, { VK_LEFT, Rml::Input::KI_LEFT },
            { VK_RIGHT, Rml::Input::KI_RIGHT }, { VK_HOME, Rml::Input::KI_HOME }, { VK_END, Rml::Input::KI_END },
            { VK_PRIOR, Rml::Input::KI_PRIOR }, { VK_NEXT, Rml::Input::KI_NEXT }, { VK_BACK, Rml::Input::KI_BACK },
            { VK_DELETE, Rml::Input::KI_DELETE }, { VK_TAB, Rml::Input::KI_TAB }, { VK_RETURN, Rml::Input::KI_RETURN },
            { 'A', Rml::Input::KI_A }, { 'C', Rml::Input::KI_C }, { 'V', Rml::Input::KI_V }, { 'X', Rml::Input::KI_X } };
        const int modifiers = (shift ? Rml::Input::KM_SHIFT : 0) | (control ? Rml::Input::KM_CTRL : 0);
        for (const auto& one : kKeys)
        {
            if (one.key != virtualKey || (virtualKey >= 'A' && virtualKey <= 'Z' && !control))
                continue;
            // Enter in a field is meant for the page; on a button RmlUi clicks it.
            Rml::Element* const focus = m_context->GetFocusElement();
            const bool field = focus && focus->GetTagName() == "input";
            if ((virtualKey == VK_LEFT || virtualKey == VK_RIGHT) && !field && m_home->step(virtualKey == VK_LEFT ? -1 : 1))
                return true;
            // Enter is for the page itself, and not for what he has pressed last with the mouse: that would be pressed again, and he would not come in.
            // Whoever goes over the page with Tab presses what he is on.
            m_byKeys = m_byKeys || virtualKey == VK_TAB;
            if (virtualKey == VK_RETURN && !field && !m_byKeys && m_home->enters())
                return true;
            const bool unused = m_context->ProcessKeyDown(one.name, modifiers);
            if (virtualKey == VK_RETURN && (field || unused))
                m_home->accept();
            return true;
        }
        return false;
    }
    bool writes() const override
    {
        if (arranging())
            return false;
        Rml::Element* const focus = m_context->GetFocusElement();
        return focus && focus->GetTagName() == "input" && focus->IsVisible(true);
    }
    void character(unsigned int unicode) override
    {
        if (m_letterOfKey)                          // of the key that has just opened the field: it is not meant for it
        {
            m_letterOfKey = false;
            return;
        }
        if (unicode >= 32 && unicode != 127)
            m_context->ProcessTextInput(static_cast<Rml::Character>(unicode));
    }
    bool back() override
    {
        if (arranging())
        {
            if (m_arranger && m_arranger->open())
                m_arranger->back();
            return true;
        }
        m_home->touched();
        return m_home->back();
    }

private:
    // ---- texts ----

    void loadTexts()
    {
        m_texts.clear();
        m_language = m_backend.language();
        readTexts("texts/english.txt");             // for what a translation leaves out
        if (m_language != "english")
            readTexts("texts/" + m_language + ".txt");
        if (m_book)
            for (const auto& own : m_book->texts(m_language))
                m_texts[own.first] = words(own.second);
        m_shown.title = text("ui.title");
        m_shown.back = text("ui.back");
        m_shown.corner = text("ui.corner");
        m_shown.question = text("ui.question");
        m_shown.revert = text("ui.revert");
        m_shown.exchangeText = text("ui.exchange");
        m_shown.costCpu = text("ui.cpu");
        m_shown.costGpu = text("ui.gpu");
        m_shown.costMemory = text("ui.memory");
        m_shown.lightened = text("ui.lightened");
        m_shown.waits = text("ui.waits");
        m_shown.firstKey = text("ui.firstKey");
        m_shown.secondKey = text("ui.secondKey");
        ++m_dressed;
        m_model.DirtyAllVariables();
        m_nextRefresh = 0;
    }

    // One text per line: "name | text", for a setting "name | label | help".
    void readTexts(const std::string& name)
    {
        for (const std::string& file : m_files.each(name))      // those of the mod over ours: it need not have them all
        {
            std::string all;
            m_files.whole(file, all);
            takeTexts(all);
        }
    }

    void takeTexts(const std::string& all)
    {
        size_t at = all.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
        while (at < all.size())
        {
            size_t end = all.find('\n', at);
            if (end == std::string::npos)
                end = all.size();
            std::string line = all.substr(at, end - at);
            at = end + 1;
            while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.pop_back();
            const size_t first = line.find(" | ");
            if (line.empty() || line[0] == '#' || first == std::string::npos)
                continue;
            const std::string key = line.substr(0, first);
            const size_t second = line.find(" | ", first + 3);
            m_texts[key] = line.substr(first + 3, second == std::string::npos ? std::string::npos : second - first - 3);
            if (second != std::string::npos)
                m_texts[key + ".help"] = line.substr(second + 3);
        }
    }

    std::string text(const std::string& key) const
    {
        const auto found = m_texts.find(key);
        return found == m_texts.end() ? key : found->second;
    }

    std::string textOrNothing(const std::string& key) const
    {
        const auto found = m_texts.find(key);
        return found == m_texts.end() ? std::string() : found->second;
    }

    static std::string replaced(std::string text, const std::string& what, const std::string& with)
    {
        const size_t at = text.find(what);
        return at == std::string::npos ? text : text.replace(at, what.size(), with);
    }

    static bool isKey(const std::string& setting) { return setting == "page.key" || setting == "field.key" || setting == "field.killerKey" || setting.compare(0, 6, "radio.") == 0
                                                                     || setting.find(".key.") != std::string::npos; }      // hud.key.page, vision.key.next, command.key.go

    // A value as the player reads it: its own text, or the number in the setting's unit.
    std::string shownValue(const SettingRow& row) const
    {
        if (isKey(row.name))
        {
            const std::string label = m_backend.keyLabel(row.name);
            return m_backend.waitsForKey(row.name) ? text("ui.pressKey") : label.empty() ? text("ui.noKey") : label;
        }
        int width = 0, height = 0, rate = 0;
        if (row.name == "video.resolution" && std::sscanf(row.value.c_str(), "%dx%d@%d", &width, &height, &rate) == 3)
            return std::to_string(width) + " \xC3\x97 " + std::to_string(height) + ", " + std::to_string(rate) + " Hz";
        const auto own = m_texts.find(row.name + "=" + row.value);
        if (own != m_texts.end())
            return own->second;
        const auto unit = m_texts.find(row.name + ".unit");
        if (unit == m_texts.end())
            return row.value;
        if (unit->second.find("%%") != std::string::npos)
            return replaced(unit->second, "%%", std::to_string(static_cast<int>(std::atof(row.value.c_str()) * 100.0 + 0.5)) + " %");
        return replaced(unit->second, "#", replaced(row.value, ".", text("ui.decimal")));
    }

    std::string shownKey(const std::string& key, bool waited) const
    {
        return waited ? text("ui.pressKey") : !key.empty() && key[0] == '@' ? text(key.substr(1)) : key;
    }

    // ---- the model ----

    void bindModel()
    {
        Rml::DataModelConstructor model = m_context->CreateDataModel("settings");
        if (auto name = model.RegisterStruct<ShownName>())
        {
            name.RegisterMember("name", &ShownName::name);
            name.RegisterMember("label", &ShownName::label);
            name.RegisterMember("chosen", &ShownName::chosen);
        }
        model.RegisterArray<std::vector<ShownName>>();
        if (auto gauge = model.RegisterStruct<ShownGauge>())
        {
            gauge.RegisterMember("label", &ShownGauge::label);
            gauge.RegisterMember("name", &ShownGauge::name);
            gauge.RegisterMember("value", &ShownGauge::value);
            gauge.RegisterMember("fill", &ShownGauge::fill);
        }
        model.RegisterArray<std::vector<ShownGauge>>();
        if (auto row = model.RegisterStruct<ShownRow>())
        {
            row.RegisterMember("name", &ShownRow::name);
            row.RegisterMember("heading", &ShownRow::heading);
            row.RegisterMember("label", &ShownRow::label);
            row.RegisterMember("value", &ShownRow::value);
            row.RegisterMember("help", &ShownRow::help);
            row.RegisterMember("when", &ShownRow::when);
            row.RegisterMember("kind", &ShownRow::kind);
            row.RegisterMember("firstKey", &ShownRow::first);
            row.RegisterMember("secondKey", &ShownRow::second);
            row.RegisterMember("fill", &ShownRow::fill);
            row.RegisterMember("cpu", &ShownRow::cpu);
            row.RegisterMember("gpu", &ShownRow::gpu);
            row.RegisterMember("memory", &ShownRow::memory);
            row.RegisterMember("atStart", &ShownRow::atStart);
            row.RegisterMember("atEnd", &ShownRow::atEnd);
            row.RegisterMember("on", &ShownRow::on);
            row.RegisterMember("waits", &ShownRow::waits);
            row.RegisterMember("off", &ShownRow::off);
            row.RegisterMember("why", &ShownRow::why);
            row.RegisterMember("lightened", &ShownRow::lightened);
            row.RegisterMember("waitsFor", &ShownRow::waitsFor);
            row.RegisterMember("colour", &ShownRow::colour);
            row.RegisterMember("own", &ShownRow::own);
            row.RegisterMember("open", &ShownRow::open);
            row.RegisterMember("hue", &ShownRow::hue);
            row.RegisterMember("saturation", &ShownRow::saturation);
            row.RegisterMember("lightness", &ShownRow::lightness);
            row.RegisterMember("parts", &ShownRow::parts);
        }
        model.RegisterArray<std::vector<ShownRow>>();
        if (auto column = model.RegisterStruct<ShownColumn>())
            column.RegisterMember("rows", &ShownColumn::rows);
        model.RegisterArray<std::vector<ShownColumn>>();
        model.RegisterTransformFunc("s", [this](const Rml::VariantList& with) { return Rml::Variant(text(word(with, 0))); });
        model.Bind("gauges", &m_shown.gauges);
        model.Bind("picture", &m_shown.picture);
        model.Bind("columns", &m_shown.columns);
        model.Bind("swatches", &m_shown.swatches);
        model.Bind("tabName", &m_shown.tabName);
        model.Bind("tabHelp", &m_shown.tabHelp);
        model.Bind("tabs", &m_shown.tabs);
        model.Bind("chips", &m_shown.chips);
        model.Bind("selected", &m_shown.selected);
        model.Bind("title", &m_shown.title);
        model.Bind("tab", &m_tab);
        model.Bind("aimsSecond", &m_second);
        model.Bind("notice", &m_shown.notice);
        model.Bind("exchangeable", &m_shown.exchange);
        model.Bind("exchangeText", &m_shown.exchangeText);
        model.Bind("costs", &m_shown.costs);
        model.Bind("firstKey", &m_shown.firstKey);
        model.Bind("secondKey", &m_shown.secondKey);
        model.Bind("rate", &m_shown.rate);
        model.Bind("memory", &m_shown.memory);
        model.Bind("back", &m_shown.back);
        model.Bind("close", &m_shown.close);
        model.Bind("corner", &m_shown.corner);
        model.Bind("question", &m_shown.question);
        model.Bind("keep", &m_shown.keep);
        model.Bind("revert", &m_shown.revert);
        model.Bind("costCpu", &m_shown.costCpu);
        model.Bind("costGpu", &m_shown.costGpu);
        model.Bind("costMemory", &m_shown.costMemory);
        model.Bind("lightened", &m_shown.lightened);
        model.Bind("waits", &m_shown.waits);
        model.Bind("confirming", &m_shown.confirming);
        const auto on = [&](const char* name, std::function<void(const Rml::VariantList&)> action) {
            model.BindEventCallback(name, [this, action](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& with) {
                action(with);
                m_nextRefresh = 0;                  // the answer in this very frame
            });
        };
        on("select", [this](const Rml::VariantList& with) {
            if (m_byMouse)                          // not a row that the keyboard scrolled below a mouse at rest
                select(word(with, 0), false);
        });
        on("step", [this](const Rml::VariantList& with) { step(word(with, 0), std::atoi(word(with, 1).c_str())); });
        on("take", [this](const Rml::VariantList& with) {
            select(word(with, 0), false);
            if (!isOff(word(with, 0)))
                m_backend.set(word(with, 0), word(with, 1));
        });
        on("turnTo", [this](const Rml::VariantList& with) { chooseTab(word(with, 0)); });
        on("choose", [this](const Rml::VariantList& with) {
            m_turns = true;
            if (m_tab == "graphics")
                m_backend.choosePreset(word(with, 0));
            else
                m_backend.chooseMap(word(with, 0));
        });
        on("bind", [this](const Rml::VariantList& with) {
            select(word(with, 0), false);
            put(m_second, word(with, 1) == "1", "aimsSecond");
            m_backend.bind(word(with, 0), m_second);
        });
        on("forget", [this](const Rml::VariantList&) {
            const double now = SystemInterface::seconds();
            const bool sure = m_forgets == m_tab && now < m_forgetsUntil;       // all of the tab at once: pressed twice
            m_forgets = sure ? std::string() : m_tab;
            m_forgetsUntil = now + 4.0;
            if (!sure)
                return;
            m_turns = true;
            m_backend.forgetAll(m_tab);
        });
        // The rail of a slider: where the mouse stands on it. "1" when the button is up again.
        model.BindEventCallback("slide", [this](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& with) {
            Rml::Element* const rail = event.GetCurrentElement();
            const float width = rail ? rail->GetBox().GetSize().x : 0.0f;
            if (width <= 0.0f)
                return;
            const float x = event.GetParameter<float>("mouse_x", 0.0f) - rail->GetAbsoluteOffset(Rml::BoxArea::Content).x;
            const float fraction = std::max(0.0f, std::min(1.0f, x / width));
            const std::string name = word(with, 0);
            if (isOff(name))
                return;
            if (name.find(':') != std::string::npos)        // "colour.accent:hue"
                mix(name.substr(0, name.find(':')), name.substr(name.find(':') + 1), fraction);
            else
                m_backend.slide(name, fraction, word(with, 1) == "1");
            m_nextRefresh = 0;
        });
        on("paint", [this](const Rml::VariantList& with) { paint(word(with, 0), word(with, 1)); });
        on("exchange", [this](const Rml::VariantList&) { m_backend.exchange(); });
        on("confirm", [this](const Rml::VariantList& with) { m_backend.confirm(word(with, 0) == "1"); });
        on("open", [this](const Rml::VariantList&) { m_backend.open(); });
        on("shut", [this](const Rml::VariantList&) { m_backend.close(); });
        m_model = model.GetModelHandle();
    }

    static std::string word(const Rml::VariantList& with, size_t place)
    {
        return place < with.size() ? with[place].Get<Rml::String>() : std::string();
    }

    void chooseTab(const std::string& name)
    {
        if (name == m_tab)
            return;
        m_tab = name;
        m_turns = true;
        m_model.DirtyVariable("tab");
        m_selected.clear();
        m_nextRefresh = 0;
        m_toTop = true;
    }

    bool isOff(const std::string& name) const
    {
        for (const ShownRow& row : m_shown.rows)
            if (row.name == name)
                return row.off;
        return false;
    }

    void step(const std::string& name, int direction)
    {
        select(name, false);
        if (isOff(name))
            return;
        if (isKey(name))
            m_backend.changeKey(name);
        else if (name == "page.arrange")
            m_backend.arrange(std::string());
        else if (name.compare(0, 8, "arrange.") == 0)
            m_backend.arrange(name.substr(8));
        else if (name == "style.name")
            chooseStyle(direction);
        else if (name.compare(0, 7, "colour.") == 0 && name != "colour.palette")
        {
            m_open = m_open == name ? std::string() : name;
            m_mixed = shadeOf(shownColour(name));
        }
        else
            m_backend.step(name, direction);
        m_nextRefresh = 0;
    }

    // ---- style and colours ----

    // The default comes first: what the mod names, or this program.
    void chooseStyle(int direction)
    {
        int place = 0;
        for (size_t i = 0; i < m_styles.size(); ++i)
            if (m_styles[i].first == m_look.style)
                place = static_cast<int>(i) + 1;
        const int count = static_cast<int>(m_styles.size()) + 1;
        const int next = direction ? place + direction : (place + 1) % count;
        if (next < 0 || next >= count)
            return;
        m_turns = true;
        m_backend.set("style.name", next ? m_styles[next - 1].first : std::string());
    }

    Colour shownColour(const std::string& name) const { return m_worn.colour(name.substr(name.find('.') + 1)); }

    void paint(const std::string& name, const std::string& colour)
    {
        select(name, false);
        Colour wanted;
        const bool own = colourOf(colour, wanted);
        m_backend.set(name, own ? textOf(wanted) : std::string());
        wearLook();
        m_mixed = shadeOf(shownColour(name));
        m_nextRefresh = 0;
    }

    // One of the three, the other two as they were: a grey keeps the hue that it had.
    void mix(const std::string& name, const std::string& part, double fraction)
    {
        (part == "hue" ? m_mixed.hue : part == "saturation" ? m_mixed.saturation : m_mixed.lightness) = fraction;
        m_backend.set(name, textOf(colourOf(m_mixed)));
    }

    void findStyles()
    {
        m_styles.clear();
        for (const std::string& name : stylesIn(m_folders, m_game))
        {
            Style style;
            std::string lines;
            const std::vector<std::string> files = m_files.each("styles/" + name + "/style.txt");
            if (!files.empty())
                m_files.whole(files.back(), lines);
            style.read(lines);
            m_styles.emplace_back(name, style);
        }
    }

    const Style* styleNamed(const std::string& name) const
    {
        for (const auto& one : m_styles)
            if (one.first == name)
                return &one.second;
        return nullptr;
    }

    // Of a player who has chosen none: "style | name" in the style.txt beside the pages, that of the mod first. Its other lines
    // change that style, so that a mod can have its colours without a folder of its own.
    std::string defaultStyle(std::string& lines) const
    {
        const std::vector<std::string> files = m_files.each("style.txt");
        if (!files.empty())
            m_files.whole(files.back(), lines);
        Style named;
        named.read(lines);
        return named.line("style", "modern");
    }

    Rml::Element* chosenRow() const
    {
        Rml::ElementList rows;
        if (m_document)
            m_document->GetElementsByClassName(rows, "row");
        for (Rml::Element* row : rows)
            if (row->GetAttribute<Rml::String>("name", "") == m_selected)
                return row;
        return nullptr;
    }

    static void bringIntoView(Rml::Element& row)
    {
        row.ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest, Rml::ScrollAlignment::Nearest));
    }

    void select(const std::string& name, bool shows)
    {
        if (name.empty() || name == m_selected)
            return;
        m_selected = name;
        m_nextRefresh = 0;
        Rml::Element* const row = shows ? chosenRow() : nullptr;
        if (row)
            bringIntoView(*row);
    }

    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
        m_model.DirtyVariable(name);
    }

    template <class T> void putAll(std::vector<T>& where, std::vector<T>& value, const char* name)
    {
        if (same(where, value))
            return;
        where.swap(value);
        m_model.DirtyVariable(name);
    }

    // Asks the game and hands over what differs. A few times a second, and at once after the player did something.
    void refresh()
    {
        const ULONGLONG now = GetTickCount64();
        if (now < m_nextRefresh)
            return;
        m_nextRefresh = now + 200;
        if (m_backend.language() != m_language)
            loadTexts();

        std::vector<ShownRow> rows;
        std::string group;
        std::string nothing;
        const Style* const ofMod = styleNamed(defaultStyle(nothing));
        const auto heading = [&](const std::string& of) {
            const bool first = of != group;
            group = of;
            return first ? text("group." + of) : std::string();
        };
        for (const SettingRow& setting : m_backend.settings(m_tab))
        {
            ShownRow row;
            m_values[setting.name] = setting.value;
            row.name = setting.name;
            row.heading = heading(setting.group);
            row.label = text(setting.name);
            row.help = textOrNothing(setting.name + ".help");
            row.value = shownValue(setting);
            row.when = setting.when == Unsaid ? Rml::String()
                     : text(setting.when == NextLevel ? "ui.nextLevel" : setting.when == AtMenu ? "ui.atMenu"
                            : setting.when == NextStart ? "ui.nextStart" : "ui.atOnce");
            const std::string its = textOrNothing(setting.name + ".when");      // it waits for something of its own
            if (!its.empty())
                row.when = its;
            row.kind = setting.kind == Kind::Switch ? "switch" : setting.kind == Kind::Slider ? "slider"
                     : setting.kind == Kind::Button ? "button" : setting.kind == Kind::Colour ? "colour" : "choice";
            row.on = setting.value != "0";
            row.atStart = setting.place <= 0;
            row.atEnd = setting.place >= setting.places - 1;
            if (row.kind == "choice" && setting.all.size() > 1)         // all of them at once, where the words have room
            {
                std::size_t letters = 0;
                for (const std::string& value : setting.all)
                {
                    const std::string label = textOrNothing(setting.name + "=" + value);
                    letters += label.empty() ? 100 : label.size();
                    row.parts.push_back({ value, label, value == setting.value });
                }
                if (letters <= 38)
                    row.kind = "parts";
                else
                    row.parts.clear();
            }
            row.fill = setting.kind == Kind::Slider ? static_cast<int>(setting.fraction * 100.0f + 0.5f)
                     : setting.places > 1 ? std::max(0, setting.place) * 100 / (setting.places - 1) : 0;
            row.cpu = setting.cpu;
            row.gpu = setting.gpu;
            row.memory = setting.memory;
            row.waits = setting.waits;
            row.lightened = setting.lightened;
            row.off = setting.off;
            if (!setting.why.empty())
                row.why = replaced(text(setting.why), "#", setting.whyAbout.empty() ? std::string() : text(setting.whyAbout));
            if (setting.kind == Kind::Colour)
            {
                const Colour colour = shownColour(setting.name);
                row.colour = "#" + textOf(colour);
                row.own = !setting.value.empty();
                row.value = text(row.own ? "ui.ownColour" : "ui.ofStyle");
                row.open = setting.name == m_open;
                const Shade shade = row.open ? m_mixed : shadeOf(colour);
                row.hue = static_cast<int>(shade.hue * 100.0 + 0.5);
                row.saturation = static_cast<int>(shade.saturation * 100.0 + 0.5);
                row.lightness = static_cast<int>(shade.lightness * 100.0 + 0.5);
            }
            if (setting.name == "style.name")
            {
                int place = 0;
                for (size_t i = 0; i < m_styles.size(); ++i)
                    if (m_styles[i].first == setting.value)
                        place = static_cast<int>(i) + 1;
                row.kind = "choice";
                row.value = place ? m_styles[place - 1].second.title(m_language) : replaced(text("style.name=default"), "#", ofMod ? ofMod->title(m_language) : "");
                row.atStart = place == 0;
                row.atEnd = place == static_cast<int>(m_styles.size());
                row.fill = m_styles.empty() ? 0 : place * 100 / static_cast<int>(m_styles.size());
            }
            rows.push_back(row);
        }
        if (m_tab == "controls")
        {
            // How a key works stands below that key.
            static const std::map<std::string, std::string> kWays = { { "feet.holdToAim", "action.altFire" }, { "feet.aimSpeed", "action.altFire" },
                { "feet.crouchToggle", "action.crouch" }, { "feet.sprintToggle", "action.sprint" }, { "feet.parachuteOnJump", "action.jump" } };
            const std::vector<BindingRow> all = m_backend.bindings();
            std::set<std::string> actions;
            for (const BindingRow& binding : all)
                actions.insert(binding.action);
            std::vector<ShownRow> ways;
            for (std::size_t i = 0; i < rows.size();)
            {
                const auto way = kWays.find(rows[i].name);
                if (way == kWays.end() || !actions.count(way->second))
                {
                    ++i;
                    continue;
                }
                ways.push_back(rows[i]);
                ways.back().heading.clear();
                rows.erase(rows.begin() + i);
            }
            for (const BindingRow& binding : all)
            {
                ShownRow row;
                row.name = binding.name;
                row.kind = "keys";
                row.heading = heading(binding.group);
                row.label = text(binding.action);
                row.help = text("ui.bindHelp");
                row.first = shownKey(binding.first, binding.waits == 1);
                row.second = shownKey(binding.second, binding.waits == 2);
                row.waitsFor = binding.waits;
                rows.push_back(row);
                for (const ShownRow& way : ways)
                    if (kWays.at(way.name) == binding.action)
                        rows.push_back(way);
            }
        }
        const ShownRow* selected = nullptr;
        for (const ShownRow& row : rows)
            if (row.name == m_selected)
                selected = &row;
        if (!selected && !rows.empty())
        {
            selected = &rows[0];
            m_selected = selected->name;
        }
        if (selected && !same(*selected, m_shown.selected))
        {
            m_shown.selected = *selected;
            m_model.DirtyVariable("selected");
        }
        if (selected)
            put(m_shown.costs, selected->cpu + selected->gpu + selected->memory > 0, "costs");
        put(m_shown.picture, selected ? pictureOf(*selected) : Rml::String("none"), "picture");
        if (!m_forgets.empty() && (m_forgets != m_tab || SystemInterface::seconds() >= m_forgetsUntil))
            m_forgets.clear();
        put(m_shown.back, Rml::String(text(m_forgets.empty() ? "ui.back" : "ui.backSure")), "back");
        std::vector<ShownColumn> columns = inColumns(rows, columnCount());
        putAll(m_shown.columns, columns, "columns");
        m_shown.rows.swap(rows);

        std::vector<ShownName> tabs, chips, swatches;
        const std::vector<std::string>& there = contents().list("options.tabs");
        if (!there.empty() && std::find(there.begin(), there.end(), m_tab) == there.end())
            m_tab = there[0];                   // the mod has taken away the one that was open
        for (const std::string& name : there)
            tabs.push_back({ name, text("tab." + name), m_tab == name });
        putAll(m_shown.tabs, tabs, "tabs");
        put(m_shown.tabName, Rml::String(text("tab." + m_tab)), "tabName");
        put(m_shown.tabHelp, Rml::String(textOrNothing("tab." + m_tab + ".help")), "tabHelp");
        for (const std::string& colour : contents().list("options.colours"))
            swatches.push_back({ "#" + colour, "", false });
        putAll(m_shown.swatches, swatches, "swatches");
        if (m_tab == "graphics")
        {
            const std::string chosen = m_backend.preset();
            for (const std::string& name : m_backend.presets())
            {
                const std::string label = text("preset." + name);
                chips.push_back({ name, name == "Automatic" ? replaced(label, "#", text("preset." + m_backend.automaticPreset())) : label,
                                  name == chosen });
            }
            if (chosen == "Custom")
                chips.push_back({ chosen, text("preset.Custom"), true });
        }
        else if (m_tab == "controls")
            for (const std::string& name : m_backend.maps())
                chips.push_back({ name, text("map." + name), name == m_backend.map() });
        putAll(m_shown.chips, chips, "chips");

        std::string about;
        const std::string notice = m_backend.notice(about);
        m_turns = m_turns || notice.empty() != m_shown.notice.empty();
        put(m_shown.notice, notice.empty() ? notice : replaced(text(notice), "#", text(about)), "notice");
        put(m_shown.exchange, m_backend.canExchange(), "exchangeable");

        const Status status = m_backend.status();
        char line[96] = "";
        if (status.framesPerSecond > 0.0f)
            std::snprintf(line, sizeof(line), "%.0f", status.framesPerSecond);
        put(m_shown.rate, *line ? replaced(text("ui.rate"), "#", line) : std::string(), "rate");
        std::snprintf(line, sizeof(line), status.videoMegabytesUsed ? "%u / %u" : "- / %u",
                      status.videoMegabytesUsed ? status.videoMegabytesUsed : status.videoMegabytes, status.videoMegabytes);
        put(m_shown.memory, status.videoMegabytes ? replaced(text("ui.memoryUsed"), "#", line) : std::string(), "memory");
        std::vector<ShownGauge> gauges;
        if (m_tab == "graphics" || m_tab == "display")
        {
            const auto gigabytes = [this](unsigned int megabytes) {
                char number[24];
                std::snprintf(number, sizeof(number), "%.1f", megabytes / 1024.0);
                return replaced(number, ".", text("ui.decimal"));
            };
            const auto percent = [](unsigned int part, unsigned int whole) { return whole ? static_cast<int>(100.0 * part / whole + 0.5) : -1; };
            if (!status.processor.empty())
                gauges.push_back({ text("ui.cpu"), status.processor, status.processorUse < 0 ? Rml::String() : Rml::String(std::to_string(status.processorUse) + " %"), status.processorUse });
            if (!status.card.empty())
                gauges.push_back({ text("ui.gpu"), status.card, status.cardUse < 0 ? Rml::String() : Rml::String(std::to_string(status.cardUse) + " %"), status.cardUse });
            if (status.videoMegabytes)
                gauges.push_back({ text("ui.memory"), "", gigabytes(status.videoMegabytesUsed) + " / " + gigabytes(status.videoMegabytes) + " " + text("ui.gigabytes"),
                                   percent(status.videoMegabytesUsed, status.videoMegabytes) });
            if (status.memory)
                gauges.push_back({ text("ui.mainMemory"), replaced(text("ui.ofGame"), "#", gigabytes(status.memoryOfGame)),
                                   gigabytes(status.memoryUsed) + " / " + gigabytes(status.memory) + " " + text("ui.gigabytes"), percent(status.memoryUsed, status.memory) });
        }
        putAll(m_shown.gauges, gauges, "gauges");
        put(m_shown.close, replaced(text("ui.close"), "#", m_backend.keyLabel("page.key")), "close");
        float left = 0.0f;
        const bool asks = m_backend.confirming(left);
        m_turns = m_turns || asks != m_shown.confirming;
        put(m_shown.confirming, asks, "confirming");
        put(m_shown.keep, replaced(text("ui.keep"), "#", std::to_string(static_cast<int>(left + 0.99f))), "keep");
    }

    // previews/<setting>=<value>.jpg beside the pages, or previews/<setting>.jpg: what the row does, as it stands now. A mod can have its own.
    Rml::String pictureOf(const ShownRow& row)
    {
        for (const std::string& name : { std::string(row.name) + "=" + valueOf(row.name), std::string(row.name) })
        {
            auto known = m_previews.find(name);
            if (known == m_previews.end())
            {
                known = m_previews.emplace(name, !m_files.find("previews/" + name + ".jpg").empty()).first;
            }
            if (known->second)
                return "image( \"page:/previews/" + name + ".jpg\" contain center top )";
        }
        return "none";
    }
    std::string valueOf(const std::string& name) const
    {
        const auto value = m_values.find(name);
        return value == m_values.end() ? std::string() : value->second;
    }

    // As many as fit beside each other.
    int columnCount() const
    {
        const float width = m_context->GetDimensions().x / m_context->GetDensityIndependentPixelRatio();
        return m_look.wide ? std::max(1, std::min(3, static_cast<int>((width - 700.0f) / 540.0f))) : 1;
    }

    // Whole groups, one after the other, so that the longest column is as short as can be.
    static std::vector<ShownColumn> inColumns(const std::vector<ShownRow>& rows, int count)
    {
        std::vector<size_t> begins;
        for (size_t i = 0; i < rows.size(); ++i)
            if (i == 0 || !rows[i].heading.empty())
                begins.push_back(i);
        begins.push_back(rows.size());
        const int groups = static_cast<int>(begins.size()) - 1;
        const auto height = [&](int from, int to) { return static_cast<int>(begins[to] - begins[from]) + (to - from); };       // in rows, a heading is one
        std::vector<int> best(1, 0), now;
        int least = 1 << 30;
        const std::function<void(int, int)> tried = [&](int from, int highest) {
            const int left = count - static_cast<int>(now.size());
            if (highest >= least)
                return;
            if (from == groups || left == 1)
            {
                const int high = std::max(highest, height(from, groups));
                if (high < least)
                {
                    least = high;
                    best = now;
                    best.push_back(from);
                }
                return;
            }
            for (int to = from + 1; to <= groups; ++to)
            {
                now.push_back(from);
                tried(to, std::max(highest, height(from, to)));
                now.pop_back();
            }
        };
        if (groups > 0)
            tried(0, 0);
        std::vector<ShownColumn> columns;
        for (size_t c = 0; c < best.size() && groups > 0; ++c)
        {
            const size_t from = begins[best[c]], to = c + 1 < best.size() ? begins[best[c + 1]] : rows.size();
            ShownColumn column;
            column.rows.assign(rows.begin() + from, rows.begin() + to);
            columns.push_back(column);
        }
        return columns;
    }

    // ---- documents ----

    bool render(int width, int height)
    {
        if (!m_renderer.beginFrame(0, 0, width, height, width, height, false))
            return false;
        m_context->Render();
        m_renderer.endFrame();
        for (const HudGroup& group : hudGroups())           // the game draws them itself, over the page
        {
            m_game.pointAtHudGroup(group.node, group.area, static_cast<float>(m_mouseX), static_cast<float>(m_mouseY), 0);
            m_game.drawHudGroup(group.node, group.area);
        }
        return true;
    }

    // ---- groups of the mod's HUD on a page: addHudNode
    struct HudGroup
    {
        std::string node;
        float       area[4];                // left, top, width, height in pixels
    };

    std::vector<HudGroup> hudGroups()
    {
        std::vector<HudGroup> groups;
        Rml::ElementList elements;
        if (m_document && m_book)
            m_document->GetElementsByClassName(elements, "hudNode");
        for (Rml::Element* const element : elements)
        {
            if (!element->IsVisible(true))
                continue;
            const Rml::Vector2f at = element->GetAbsoluteOffset(Rml::BoxArea::Content), size = element->GetBox().GetSize(Rml::BoxArea::Content);
            groups.push_back({ element->GetAttribute<Rml::String>("node", ""), { at.x, at.y, size.x, size.y } });
        }
        return groups;
    }

    // A click on one of them is none of the page.
    void clickHudGroup(bool down)
    {
        const float x = static_cast<float>(m_mouseX), y = static_cast<float>(m_mouseY);
        for (const HudGroup& group : hudGroups())
            if (x >= group.area[0] && y >= group.area[1] && x < group.area[0] + group.area[2] && y < group.area[1] + group.area[3])
                m_game.pointAtHudGroup(group.node, group.area, x, y, down ? 1 : 2);
    }

    Rml::ElementDocument* show(Page page)
    {
        if (m_document && page == m_page)
            return m_document;
        if (m_document)
            closeDocument();
        m_page = page;
        static const char* const kFiles[] = { "settings.rml", "corner.rml", "home.rml", "pause.rml", "loading.rml", "round.rml", "sheet.rml", "leaving.rml", "spawn.rml", "squad.rml", "arsenal.rml", "command.rml" };
        const std::string file = kFiles[static_cast<int>(page)];
        if (m_backend.language() != m_language)
            loadTexts();
        m_home->opens();
        m_document = m_context->LoadDocument("page:/" + file);
        if (m_document)
        {
            m_document->Show();
            m_home->opened(page);
            if (m_arranges && m_book && m_backend.layout())
                beginToArrange();
        }
        else if (!m_missing)
            m_backend.wrong(file + " cannot be read");
        m_missing = !m_document;
        m_arranges = false;
        m_nextRefresh = 0;
        return m_document;
    }

    // Between the name of the profile and PLAY NOW, in the bar of the original menu, which keeps its 4:3 shape on every screen.
    void placeCorner(Rml::ElementDocument* document, int width, int height)
    {
        const auto view = dice::hfe::ui::MenuViewport::fit(width, height);
        const float unit = view.height / 600.0f;
        const auto pixels = [](float value) { return Rml::Property(value, Rml::Unit::PX); };
        document->SetProperty(Rml::PropertyId::Left, pixels(view.x + 506.0f * unit));
        document->SetProperty(Rml::PropertyId::Top, pixels(view.y + 572.0f * unit));
        document->SetProperty(Rml::PropertyId::Width, pixels(128.0f * unit));
        document->SetProperty(Rml::PropertyId::Height, pixels(26.0f * unit));
        document->SetProperty(Rml::PropertyId::FontSize, pixels(11.0f * unit));
        document->SetProperty(Rml::PropertyId::LineHeight, pixels(24.0f * unit));
    }

    void wearLook(bool again = false)
    {
        const Look wanted = m_backend.look();
        const bool sheets = again || m_style.empty() || !wanted.sameSheets(m_look);
        m_look = wanted;
        if (!sheets)
            return;
        std::string lines;
        const std::string own = defaultStyle(lines);
        const Style* const chosen = styleNamed(wanted.style);
        const std::string before = m_style;
        m_style = chosen ? wanted.style : styleNamed(own) ? own : "modern";
        m_worn = styleNamed(m_style) ? *styleNamed(m_style) : Style();
        if (!chosen)
            m_worn.read(lines + "\n" + (m_book ? m_book->look() : std::string()));
        for (const dice::hfe::pages::Line& line : m_book ? m_book->lines() : std::vector<dice::hfe::pages::Line>())
        {
            const std::string meant = line.command == "setColor" ? Style::nearColour(line.words[0]) : std::string();
            if (!meant.empty())                 // another name can be one of the mod's own, for its own sheets
                m_backend.wrong(line.where + ": pageBuilder.setColor: there is no " + line.words[0] + " in our pages; did you mean " + meant + "?");
        }
        m_worn.setPalette(wanted.palette);
        for (const auto& colour : wanted.colours)
            m_worn.setColour(colour.first, colour.second);
        m_files.wear(m_style, m_worn, wanted.panel, wanted.still);
        loadStyleFont();
        Rml::Factory::ClearStyleSheetCache();
        ++m_dressed;
        if (m_document && before != m_style)    // it may have pages of its own
            closeDocument();
        else if (m_document)
            m_document->ReloadStyleSheet();     // the page stays where it was scrolled to
    }

    void closeDocument()
    {
        if (m_arranger && m_arranger->open() && m_arranger->changed())
            m_backend.keep(m_arranger->layout());               // he has come in meanwhile, or the window is another: nothing of it is lost
        if (m_arranger)
            m_arranger->end();
        m_document->Close();
        m_document = nullptr;
        m_missing = false;
        m_context->Update();
    }

    // "font.regular | fonts/Mine.ttf" and "font.bold": beside the style or beside the pages. Letters that it lacks come from ours.
    void loadStyleFont()
    {
        const std::string regular = m_worn.line("font.regular"), bold = m_worn.line("font.bold", regular);
        if (regular.empty())
            return;
        const std::string family = "Style " + m_style + " " + regular;
        if (m_styleFonts.find(family) == m_styleFonts.end())
        {
            const auto place = [this](const std::string& file) { return file.compare(0, 5, "game:") == 0 ? file : m_files.find(file); };
            m_styleFonts[family] = loadFont(place(regular), Rml::Style::FontWeight::Normal, family.c_str(), false)
                                && loadFont(place(bold), Rml::Style::FontWeight::Bold, family.c_str(), false);
        }
        if (!m_styleFonts[family])
            return;
        m_worn.read("font.family | " + family);
        m_files.wear(m_style, m_worn, m_look.panel, m_look.still);
    }

    void readAgain()
    {
        const ULONGLONG now = GetTickCount64();
        if (now - m_lastLook < 1000)
            return;
        m_lastLook = now;
        const unsigned long long newest = newestWriteTime(m_folders, m_style);
        if (newest == m_written)
            return;
        m_written = newest;
        m_backend.readAgain();
        readNames();
        findStyles();
        wearLook(true);
        if (m_document)
            closeDocument();
        loadTexts();
    }

    // addFont of the mod. Each is read once.
    void loadOwnFonts()
    {
        for (const auto& font : m_book->fonts())
        {
            const std::string key = font.family + (font.bold ? " bold " : " ") + font.file;
            if (m_styleFonts.find(key) != m_styleFonts.end())
                continue;
            m_styleFonts[key] = loadFont("game:" + font.file, font.bold ? Rml::Style::FontWeight::Bold : Rml::Style::FontWeight::Normal, font.family.c_str(), false);
            if (!m_styleFonts[key])
                m_backend.wrong("Menu/Pages: no font can be read from " + font.file);
        }
    }

    // One family, "Interface": Segoe UI as Windows has it, else the free font that comes with the pages, as contents.con says. Windows' font
    // is read where it is, never copied.
    bool loadFonts()
    {
        const auto load = [this](const std::string& name, Rml::Style::FontWeight weight, const char* family = "Interface") {
            const std::string windows = "windows:";
            char folder[MAX_PATH] = "";
            GetWindowsDirectoryA(folder, MAX_PATH);
            return loadFont(name.compare(0, windows.size(), windows) == 0 ? std::string(folder) + "/Fonts/" + name.substr(windows.size()) : m_files.find(name), weight, family);
        };
        load(contents().word("page.fontSigns"), Rml::Style::FontWeight::Normal, "Symbols");        // the star of a favourite
        return (load(contents().word("page.font"), Rml::Style::FontWeight::Normal) && load(contents().word("page.fontBold"), Rml::Style::FontWeight::Bold))
            || (load(contents().word("page.fontElse"), Rml::Style::FontWeight::Normal) && load(contents().word("page.fontElseBold"), Rml::Style::FontWeight::Bold));
    }

    bool loadFont(const std::string& path, Rml::Style::FontWeight weight, const char* family = "Interface", bool forOthers = true)
    {
        std::string data;
        if (!m_files.whole(path, data))
            return false;
        m_fonts.emplace_back(data.begin(), data.end());
        const std::vector<char>& font = m_fonts.back();
        return Rml::LoadFontFace(Rml::Span<const Rml::byte>(reinterpret_cast<const Rml::byte*>(font.data()), font.size()),
                                 family, Rml::Style::FontStyle::Normal, weight, forOthers);
    }

    Backend&                           m_backend;
    Game&                              m_game;
    std::vector<std::string>           m_folders;
    PageFiles                          m_files;
    Look                               m_look;
    std::vector<std::pair<std::string, Style> > m_styles;       // by the names of their folders, those of the mod first
    std::string                        m_style;                 // the one that the pages have now
    Style                              m_worn;                  // the same, with what the player has changed
    std::map<std::string, bool>        m_styleFonts;            // families, and whether they could be read
    std::string                        m_open;                  // the colour that is being chosen
    Shade                              m_mixed = { 0.0, 0.0, 0.0 };
    SystemInterface                    m_system;
    RendererD3D9                       m_renderer;
    std::list<std::vector<char>>       m_fonts;                 // RmlUi reads them until it stops
    bool                               m_started = false;
    Rml::Context*                      m_context = nullptr;
    std::unique_ptr<Field>             m_field;             // over the match
    bool                               m_fieldFailed = false;
    unsigned                           m_dressed = 0, m_fieldWears = 0;      // how often the sheets or the words have changed
    unsigned                           m_aheadOf = 0;                        // readAhead()
    int                                m_ahead = 0;
    Rml::ElementDocument*              m_document = nullptr;
    Page                               m_page = Page::Settings;
    bool                               m_missing = false;
    bool                               m_turns = false, m_turned = false;      // much of the page changes; the last picture is that before
    bool                               m_toTop = false;         // the list of the settings goes back to its beginning
    int                                m_pacePage = -1, m_paceCount = 0;        // tracePace
    double                             m_paceSince = 0.0, m_paceLast = 0.0, m_paceLongest = 0.0, m_paceDrawn = 0.0, m_paceParts[3] = { 0.0, 0.0, 0.0 };
    Rml::DataModelHandle               m_model;
    std::unique_ptr<Home>              m_home;
    std::unique_ptr<Sounds>            m_sounds;
    std::unique_ptr<Arranger>          m_arranger;
    bool                               m_arranges = false;      // the page that is made next is arranged
    bool                               m_arrangeNext = false;   // he has pressed the button on it
    unsigned                           m_laid = 0;
    Shown                              m_shown;
    Rml::String                        m_tab = "display";
    std::string                        m_forgets;               // the tab whose "back" has been pressed once
    double                             m_forgetsUntil = 0.0;
    std::map<std::string, bool>        m_previews;              // the pictures that are there
    std::map<std::string, std::string> m_values;                // of the settings of the tab
    bool                               m_second = false;        // which of an action's two keys the keyboard aims at
    std::string                        m_selected, m_language;
    bool                               m_byMouse = false;
    bool                               m_byKeys = false;        // he goes over the page with Tab
    bool                               m_letterOfKey = false;   // the next letter is that of the key which has opened a field
    int                                m_mouseX = -1, m_mouseY = -1;
    std::map<std::string, std::string> m_texts;
    ULONGLONG                          m_nextRefresh = 0, m_lastLook = 0;
    unsigned long long                 m_written = 0;
    const dice::hfe::pages::Book*      m_book = nullptr;
    dice::hfe::pages::Names            m_names;
    unsigned                           m_said = 0;
    bool                               m_outlined = false;
    double                             m_shape = 16.0 / 9.0;
};

} // anonymous namespace

Ui* createUi(Backend& backend, Game& game, void* device, const std::vector<std::string>& folders)
{
    std::unique_ptr<UiImpl> ui(new UiImpl(backend, game, static_cast<IDirect3DDevice9*>(device), folders));
    return ui->start() ? ui.release() : nullptr;
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
