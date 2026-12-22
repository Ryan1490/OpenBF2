// [CHOSEN, not recovered] docs/graphics-settings.md. The pages, on RmlUi. They are plain files (.rml, .rcss and texts)
// that a mod can replace and that are read again when they change on disk. The start of RmlUi, the file access and
// the fonts follow BF2CE's ModernMenuUi.cpp.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ModernMenuUi.h"
#include "ModernMenuGame.h"
#include "ModernMenuHome.h"
#include "ModernMenuRenderer.h"
#include "../MenuViewport.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <list>
#include <map>
#include <memory>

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
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_WARNING || type == Rml::Log::LT_ASSERT)
            m_backend.log(message);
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
    double   m_time = 0.0, m_last = seconds();
};

// "page:/<name>" in the first folder that has it, "game:<path>" a file of the game or its archives.
class PageFiles : public Rml::FileInterface
{
public:
    PageFiles(const std::vector<std::string>& folders, Game& game) : m_folders(folders), m_game(game) {}

    std::string find(const std::string& name) const
    {
        for (const std::string& folder : m_folders)
            if (GetFileAttributesA((folder + "/" + name).c_str()) != INVALID_FILE_ATTRIBUTES)
                return folder + "/" + name;
        return std::string();
    }
    Rml::FileHandle Open(const Rml::String& path) override
    {
        std::unique_ptr<Opened> opened(new Opened());
        if (path.compare(0, 5, "game:") == 0)
            return m_game.readFile(path.substr(5), opened->data) ? reinterpret_cast<Rml::FileHandle>(opened.release()) : 0;
        const std::string found = find(path.compare(0, 6, "page:/") == 0 ? path.substr(6) : path);
        FILE* file = nullptr;
        if (found.empty() || fopen_s(&file, found.c_str(), "rb") != 0)
            return 0;
        char piece[65536];
        for (size_t got; (got = std::fread(piece, 1, sizeof(piece), file)) != 0;)
            opened->data.append(piece, got);
        std::fclose(file);
        if (found.size() > 5 && found.compare(found.size() - 5, 5, ".rcss") == 0)
            dress(opened->data);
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

    void setLook(const Look& look) { m_look = look; }

private:
    // The sheets are written for the usual look; the player's is put in as they are read.
    void dress(std::string& sheet) const
    {
        static const struct { const char* name; int red, green, blue; } kAccents[] = {
            { "green", 0x5f, 0xd3, 0x8a }, { "orange", 0xff, 0xa0, 0x45 }, { "red", 0xff, 0x74, 0x6b },
            { "violet", 0xb4, 0x92, 0xff }, { "white", 0xdf, 0xe6, 0xee } };
        for (const auto& accent : kAccents)
            if (m_look.accent == accent.name)
                // Every blue of the sheets, and how far it is from the accent: towards white, or towards black.
                for (const auto& shade : { std::make_pair("#4da3ff", 0.0f), std::make_pair("#7fbcff", 0.28f), std::make_pair("#9bcbff", 0.44f),
                                           std::make_pair("#bfe0ff", 0.65f), std::make_pair("#2f6fb8", -0.32f) })
                {
                    const auto mixed = [&](int part) {
                        return static_cast<int>(shade.second >= 0.0f ? part + (255 - part) * shade.second : part * (1.0f + shade.second));
                    };
                    char text[16];
                    std::snprintf(text, sizeof(text), "#%02x%02x%02x", mixed(accent.red), mixed(accent.green), mixed(accent.blue));
                    exchange(sheet, shade.first, text);
                }
        char panel[16];
        std::snprintf(panel, sizeof(panel), "#0c1016%02x", static_cast<int>(m_look.panel * 255.0f + 0.5f));
        exchange(sheet, "#0c1016e4", panel);
        exchange(sheet, "#0c1016d8", panel);
        if (m_look.still)
            for (const char* moving : { "animation:", "transition:" })
                for (size_t at = 0; (at = sheet.find(moving, at)) != std::string::npos;)
                    sheet.erase(at, sheet.find(';', at) == std::string::npos ? std::string::npos : sheet.find(';', at) + 1 - at);
    }
    static void exchange(std::string& text, const std::string& what, const std::string& with)
    {
        for (size_t at = 0; (at = text.find(what, at)) != std::string::npos; at += with.size())
            text.replace(at, what.size(), with);
    }

    Look m_look;
    struct Opened
    {
        std::string data;
        size_t      at = 0;
    };
    std::vector<std::string> m_folders;
    Game&                    m_game;
};

// The newest write time below the folders, for reading the pages again while they are edited.
unsigned long long newestWriteTime(const std::vector<std::string>& folders)
{
    unsigned long long newest = 0;
    for (const std::string& folder : folders)
        for (const char* pattern : { "/*.r*", "/texts/*.txt" })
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
struct ShownRow
{
    Rml::String name, heading, label, value, help, when;
    Rml::String kind;                       // "choice", "switch", "slider", "button" or "keys"
    Rml::String first, second;              // the two keys of an action
    int  fill = 0;                          // of the bar under the value or of the slider, in percent
    int  cpu = 0, gpu = 0, memory = 0;
    bool atStart = false, atEnd = false;    // nothing further to the left or the right
    bool on = false;
    bool waits = false, lightened = false;
    int  waitsFor = 0;                      // 1 or 2: the key that is waited for
};

struct ShownName
{
    Rml::String name, label;
    bool chosen = false;
};

struct Shown
{
    std::vector<ShownRow>  rows;
    std::vector<ShownName> tabs, chips;
    ShownRow               selected;
    Rml::String            title, rate, memory, back, close, corner, question, keep, revert, notice, exchangeText;
    Rml::String            costCpu, costGpu, costMemory, lightened, waits, firstKey, secondKey;
    bool                   confirming = false, costs = false, exchange = false;
};

bool same(const ShownRow& a, const ShownRow& b)
{
    return a.name == b.name && a.heading == b.heading && a.label == b.label && a.value == b.value && a.help == b.help
        && a.when == b.when && a.kind == b.kind && a.first == b.first && a.second == b.second && a.fill == b.fill
        && a.atStart == b.atStart && a.atEnd == b.atEnd && a.on == b.on && a.waits == b.waits && a.lightened == b.lightened
        && a.waitsFor == b.waitsFor && a.cpu == b.cpu && a.gpu == b.gpu && a.memory == b.memory;
}

bool same(const ShownName& a, const ShownName& b) { return a.name == b.name && a.label == b.label && a.chosen == b.chosen; }

template <class T> bool same(const std::vector<T>& a, const std::vector<T>& b)
{
    bool all = a.size() == b.size();
    for (size_t i = 0; all && i < a.size(); ++i)
        all = same(a[i], b[i]);
    return all;
}

const char* const kTabs[] = { "graphics", "sound", "controls", "game", "menu" };

class UiImpl : public Ui
{
public:
    UiImpl(Backend& backend, Game& game, IDirect3DDevice9* device, const std::vector<std::string>& folders)
        : m_backend(backend), m_game(game), m_folders(folders), m_files(folders, game), m_system(backend), m_renderer(device)
    {
    }

    ~UiImpl() override
    {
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
        m_started = true;
        m_context = loadFonts() ? Rml::CreateContext("menu", Rml::Vector2i(1280, 720)) : nullptr;
        if (!m_context)
        {
            m_backend.log("no font to write with");
            return false;
        }
        bindModel();
        m_written = newestWriteTime(m_folders);
        loadTexts();
        m_home.reset(new Home(*m_context, m_game, [this](const std::string& name) { return text(name); },
                              [this] { m_backend.open(); }));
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
        readAgain();
        wearLook();
        Rml::ElementDocument* const before = m_document;
        Rml::ElementDocument* const document = show(page);
        if (!document)
            return false;
        const bool fresh = document != before;          // there is no picture of it yet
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
        const double laid = SystemInterface::seconds();
        const bool drawn = render(width, height);
        const double ended = SystemInterface::seconds();
        if (ended - begun > 0.25)
        {
            char line[160];
            std::snprintf(line, sizeof(line), "page %d took %.0f ms: %.0f to read, %.0f to lay out, %.0f to draw", static_cast<int>(page),
                          1000.0 * (ended - begun), 1000.0 * (told - begun), 1000.0 * (laid - told), 1000.0 * (ended - laid));
            m_backend.log(line);
        }
        return drawn;
    }

    bool turned() override { return m_turned; }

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
        m_context->ProcessMouseMove(x, y, 0);
    }
    void mouseButton(bool down) override
    {
        m_home->touched();
        const bool traced = std::getenv("OPENBF2_MENU_TRACE") != nullptr;
        const auto called = [](Rml::Element* element) { return element ? element->GetAddress(false, false) : Rml::String("-"); };
        if (traced)
            std::fprintf(stderr, "ModernMenu: button %s at %d %d on %s, focus %s\n", down ? "down" : "up", m_mouseX, m_mouseY,
                         called(m_context->GetHoverElement()).c_str(), called(m_context->GetFocusElement()).c_str());
        if (down)
            m_context->ProcessMouseButtonDown(0, 0);
        else
            m_context->ProcessMouseButtonUp(0, 0);
        if (traced)
            std::fprintf(stderr, "ModernMenu: then on %s, focus %s\n", called(m_context->GetHoverElement()).c_str(),
                         called(m_context->GetFocusElement()).c_str());
    }
    void mouseWheel(float notches) override { m_context->ProcessMouseWheel(Rml::Vector2f(0.0f, -notches), 0); }
    bool pointerOnPage() override { return m_context->IsMouseInteracting(); }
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
            const int count = static_cast<int>(sizeof(kTabs) / sizeof(kTabs[0]));
            int place = 0;
            while (place < count - 1 && m_tab != kTabs[place])
                ++place;
            return chooseTab(kTabs[(place + (key == Key::NextTab ? 1 : count - 1)) % count]);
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
        const bool keys = m_shown.rows[place].kind == "keys";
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
            break;
        default:
            break;
        }
        m_nextRefresh = 0;
    }

    bool keyDown(int virtualKey, bool shift, bool control) override
    {
        m_home->touched();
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
            const bool unused = m_context->ProcessKeyDown(one.name, modifiers);
            if (virtualKey == VK_RETURN && (field || unused))
                m_home->accept();
            return true;
        }
        return false;
    }
    void character(unsigned int unicode) override
    {
        if (unicode >= 32 && unicode != 127)
            m_context->ProcessTextInput(static_cast<Rml::Character>(unicode));
    }
    bool back() override
    {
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
        m_model.DirtyAllVariables();
        m_nextRefresh = 0;
    }

    // One text per line: "name | text", for a setting "name | label | help".
    void readTexts(const std::string& name)
    {
        Rml::String all;
        if (!m_files.LoadFile(name, all))
            return;
        size_t at = all.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
        while (at < all.size())
        {
            size_t end = all.find('\n', at);
            if (end == Rml::String::npos)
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

    // A value as the player reads it: its own text, or the number in the setting's unit.
    std::string shownValue(const SettingRow& row) const
    {
        if (row.name == "page.key")
            return m_backend.waitsForKey() ? text("ui.pressKey") : m_backend.keyLabel();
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
            row.RegisterMember("lightened", &ShownRow::lightened);
            row.RegisterMember("waitsFor", &ShownRow::waitsFor);
        }
        model.RegisterArray<std::vector<ShownRow>>();
        if (auto name = model.RegisterStruct<ShownName>())
        {
            name.RegisterMember("name", &ShownName::name);
            name.RegisterMember("label", &ShownName::label);
            name.RegisterMember("chosen", &ShownName::chosen);
        }
        model.RegisterArray<std::vector<ShownName>>();
        model.Bind("rows", &m_shown.rows);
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
            m_backend.slide(word(with, 0), std::max(0.0f, std::min(1.0f, x / width)), word(with, 1) == "1");
            m_nextRefresh = 0;
        });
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

    void step(const std::string& name, int direction)
    {
        select(name, false);
        if (name == "page.key")
            m_backend.changeKey();
        else
            m_backend.step(name, direction);
        m_nextRefresh = 0;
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
        const auto heading = [&](const std::string& of) {
            const bool first = of != group;
            group = of;
            return first ? text("group." + of) : std::string();
        };
        for (const SettingRow& setting : m_backend.settings(m_tab))
        {
            ShownRow row;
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
                     : setting.kind == Kind::Button ? "button" : "choice";
            row.on = setting.value != "0";
            row.atStart = setting.place <= 0;
            row.atEnd = setting.place >= setting.places - 1;
            row.fill = setting.kind == Kind::Slider ? static_cast<int>(setting.fraction * 100.0f + 0.5f)
                     : setting.places > 1 ? std::max(0, setting.place) * 100 / (setting.places - 1) : 0;
            row.cpu = setting.cpu;
            row.gpu = setting.gpu;
            row.memory = setting.memory;
            row.waits = setting.waits;
            row.lightened = setting.lightened;
            rows.push_back(row);
        }
        if (m_tab == "controls")
            for (const BindingRow& binding : m_backend.bindings())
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
        putAll(m_shown.rows, rows, "rows");

        std::vector<ShownName> tabs, chips;
        for (const char* name : kTabs)
            tabs.push_back({ name, text(std::string("tab.") + name), m_tab == name });
        putAll(m_shown.tabs, tabs, "tabs");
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
        put(m_shown.close, replaced(text("ui.close"), "#", m_backend.keyLabel()), "close");
        float left = 0.0f;
        const bool asks = m_backend.confirming(left);
        m_turns = m_turns || asks != m_shown.confirming;
        put(m_shown.confirming, asks, "confirming");
        put(m_shown.keep, replaced(text("ui.keep"), "#", std::to_string(static_cast<int>(left + 0.99f))), "keep");
    }

    // ---- documents ----

    bool render(int width, int height)
    {
        if (!m_renderer.beginFrame(0, 0, width, height, width, height, false))
            return false;
        m_context->Render();
        m_renderer.endFrame();
        return true;
    }

    Rml::ElementDocument* show(Page page)
    {
        if (m_document && page == m_page)
            return m_document;
        if (m_document)
        {
            m_document->Close();
            m_context->Update();
        }
        m_page = page;
        static const char* const kFiles[] = { "settings.rml", "corner.rml", "home.rml", "pause.rml", "loading.rml", "round.rml", "sheet.rml" };
        const std::string file = kFiles[static_cast<int>(page)];
        if (m_backend.language() != m_language)
            loadTexts();
        m_document = m_context->LoadDocument("page:/" + file);
        if (m_document)
        {
            m_document->Show();
            m_home->opened(page);
        }
        else if (!m_missing)
            m_backend.log(file + " cannot be read");
        m_missing = !m_document;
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

    void wearLook()
    {
        const Look wanted = m_backend.look();
        if (wanted == m_look)
            return;
        m_look = wanted;
        m_files.setLook(wanted);
        Rml::Factory::ClearStyleSheetCache();
        if (m_document)
            m_document->ReloadStyleSheet();     // the page stays where it was scrolled to
    }

    void readAgain()
    {
        const ULONGLONG now = GetTickCount64();
        if (now - m_lastLook < 1000)
            return;
        m_lastLook = now;
        const unsigned long long newest = newestWriteTime(m_folders);
        if (newest == m_written)
            return;
        m_written = newest;
        Rml::Factory::ClearStyleSheetCache();
        if (m_document)
            m_document->Close();
        m_document = nullptr;
        m_missing = false;
        m_context->Update();
        loadTexts();
    }

    // One family, "Interface": Segoe UI as Windows has it, else the free font that comes with the pages. Windows' font is
    // read where it is, never copied.
    bool loadFonts()
    {
        char windows[MAX_PATH] = "";
        GetWindowsDirectoryA(windows, MAX_PATH);
        const std::string system = std::string(windows) + "/Fonts/";
        loadFont(system + "seguisym.ttf", Rml::Style::FontWeight::Normal, "Symbols");      // the star of a favourite
        if (loadFont(system + "segoeui.ttf", Rml::Style::FontWeight::Normal)
            && loadFont(system + "seguisb.ttf", Rml::Style::FontWeight::Bold))
            return true;
        return loadFont(m_files.find("fonts/RobotoCondensed-Regular.ttf"), Rml::Style::FontWeight::Normal)
            && loadFont(m_files.find("fonts/RobotoCondensed-SemiBold.ttf"), Rml::Style::FontWeight::Bold);
    }

    bool loadFont(const std::string& path, Rml::Style::FontWeight weight, const char* family = "Interface")
    {
        FILE* file = nullptr;
        if (path.empty() || fopen_s(&file, path.c_str(), "rb") != 0)
            return false;
        m_fonts.emplace_back();
        std::vector<char>& font = m_fonts.back();
        char piece[65536];
        for (size_t got; (got = std::fread(piece, 1, sizeof(piece), file)) != 0;)
            font.insert(font.end(), piece, piece + got);
        std::fclose(file);
        return Rml::LoadFontFace(Rml::Span<const Rml::byte>(reinterpret_cast<const Rml::byte*>(font.data()), font.size()),
                                 family, Rml::Style::FontStyle::Normal, weight, true);
    }

    Backend&                           m_backend;
    Game&                              m_game;
    std::vector<std::string>           m_folders;
    PageFiles                          m_files;
    Look                               m_look;
    SystemInterface                    m_system;
    RendererD3D9                       m_renderer;
    std::list<std::vector<char>>       m_fonts;                 // RmlUi reads them until it stops
    bool                               m_started = false;
    Rml::Context*                      m_context = nullptr;
    Rml::ElementDocument*              m_document = nullptr;
    Page                               m_page = Page::Settings;
    bool                               m_missing = false;
    bool                               m_turns = false, m_turned = false;      // much of the page changes; the last picture is that before
    bool                               m_toTop = false;         // the list of the settings goes back to its beginning
    Rml::DataModelHandle               m_model;
    std::unique_ptr<Home>              m_home;
    Shown                              m_shown;
    Rml::String                        m_tab = kTabs[0];
    bool                               m_second = false;        // which of an action's two keys the keyboard aims at
    std::string                        m_selected, m_language;
    bool                               m_byMouse = false;
    int                                m_mouseX = -1, m_mouseY = -1;
    std::map<std::string, std::string> m_texts;
    ULONGLONG                          m_nextRefresh = 0, m_lastLook = 0;
    unsigned long long                 m_written = 0;
};

} // anonymous namespace

Ui* createUi(Backend& backend, Game& game, void* device, const std::vector<std::string>& folders)
{
    std::unique_ptr<UiImpl> ui(new UiImpl(backend, game, static_cast<IDirect3DDevice9*>(device), folders));
    return ui->start() ? ui.release() : nullptr;
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
