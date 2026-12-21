// [CHOSEN, not recovered] docs/graphics-settings.md. The pages, on RmlUi. They are plain files (.rml, .rcss and texts)
// that a mod can replace and that are read again when they change on disk. The start of RmlUi, the file access and
// the fonts follow BF2CE's ModernMenuUi.cpp.
#if defined(BF2_MODERN_MENU_UI)              // Menu/Modern/ModernMenu.cmake; nothing in the engine's own objects
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ModernMenuUi.h"
#include "ModernMenuRenderer.h"
#include "../MenuViewport.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>

namespace modernmenu {
namespace {

class SystemInterface : public Rml::SystemInterface
{
public:
    explicit SystemInterface(Backend& backend) : m_backend(backend) {}

    double GetElapsedTime() override
    {
        static const ULONGLONG start = GetTickCount64();
        return static_cast<double>(GetTickCount64() - start) / 1000.0;
    }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_WARNING || type == Rml::Log::LT_ASSERT)
            m_backend.log(message);
        return true;
    }

private:
    Backend& m_backend;
};

// "page:/<name>" in the first folder that has it.
class PageFiles : public Rml::FileInterface
{
public:
    explicit PageFiles(const std::vector<std::string>& folders) : m_folders(folders) {}

    std::string find(const std::string& name) const
    {
        for (const std::string& folder : m_folders)
            if (GetFileAttributesA((folder + "/" + name).c_str()) != INVALID_FILE_ATTRIBUTES)
                return folder + "/" + name;
        return std::string();
    }
    Rml::FileHandle Open(const Rml::String& path) override
    {
        const std::string found = find(path.compare(0, 6, "page:/") == 0 ? path.substr(6) : path);
        FILE* file = nullptr;
        if (found.empty() || fopen_s(&file, found.c_str(), "rb") != 0)
            return 0;
        return reinterpret_cast<Rml::FileHandle>(file);
    }
    void Close(Rml::FileHandle file) override { std::fclose(reinterpret_cast<FILE*>(file)); }
    size_t Read(void* buffer, size_t size, Rml::FileHandle file) override
    {
        return std::fread(buffer, 1, size, reinterpret_cast<FILE*>(file));
    }
    bool Seek(Rml::FileHandle file, long offset, int origin) override
    {
        return std::fseek(reinterpret_cast<FILE*>(file), offset, origin) == 0;
    }
    size_t Tell(Rml::FileHandle file) override
    {
        return static_cast<size_t>(std::ftell(reinterpret_cast<FILE*>(file)));
    }

private:
    std::vector<std::string> m_folders;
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
    int  fill = 0;                          // of the bar under the value, in percent
    int  cpu = 0, gpu = 0, memory = 0;
    bool first = false, last = false;       // nothing further to the left or the right
    bool list = true;                       // stepped through; otherwise the value is a button
    bool waits = false, lightened = false;
};

struct ShownPreset
{
    Rml::String name, label;
    bool chosen = false;
};

struct Shown
{
    std::vector<ShownRow>    rows;
    std::vector<ShownPreset> presets;
    ShownRow                 selected;
    Rml::String              title, hint, custom, rate, memory, back, close, corner, question, keep, revert;
    Rml::String              costCpu, costGpu, costMemory, lightened, waits;
    bool                     confirming = false;
};

bool same(const ShownRow& a, const ShownRow& b)
{
    return a.name == b.name && a.heading == b.heading && a.label == b.label && a.value == b.value && a.help == b.help
        && a.when == b.when && a.fill == b.fill && a.first == b.first && a.last == b.last && a.list == b.list
        && a.waits == b.waits && a.lightened == b.lightened && a.cpu == b.cpu && a.gpu == b.gpu && a.memory == b.memory;
}

class UiImpl : public Ui
{
public:
    UiImpl(Backend& backend, IDirect3DDevice9* device, const std::vector<std::string>& folders)
        : m_backend(backend), m_folders(folders), m_files(folders), m_system(backend), m_renderer(device)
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
        return true;
    }

    bool draw(Page page, void* d3dDevice, int width, int height) override
    {
        if (width <= 0 || height <= 0)
            return false;
        m_renderer.setDevice(static_cast<IDirect3DDevice9*>(d3dDevice));
        const Rml::Vector2i size(width, height);
        if (size != m_context->GetDimensions())
            m_context->SetDimensions(size);
        // The pages are written for a screen 1080 high; on a small window letters stop getting smaller.
        m_context->SetDensityIndependentPixelRatio(std::max(0.64f, std::min(height / 1080.0f, width / 1400.0f)));
        readAgain();
        Rml::ElementDocument* const document = show(page);
        if (!document)
            return false;
        if (page == Page::Corner)
            placeCorner(document, width, height);
        refresh();
        m_context->Update();
        if (!m_renderer.beginFrame(0, 0, width, height, width, height, false))
            return false;
        m_context->Render();
        m_renderer.endFrame();
        return true;
    }

    void mouseMove(int x, int y) override { m_context->ProcessMouseMove(x, y, 0); }
    void mouseButton(bool down) override
    {
        if (down)
            m_context->ProcessMouseButtonDown(0, 0);
        else
            m_context->ProcessMouseButtonUp(0, 0);
    }
    void mouseWheel(float notches) override { m_context->ProcessMouseWheel(Rml::Vector2f(0.0f, -notches), 0); }
    bool pointerOnPage() override { return m_context->IsMouseInteracting(); }

    void key(Key key) override
    {
        if (m_shown.rows.empty())
            return;
        int place = 0;
        for (size_t i = 0; i < m_shown.rows.size(); ++i)
            if (m_shown.rows[i].name == m_selected)
                place = static_cast<int>(i);
        const int last = static_cast<int>(m_shown.rows.size()) - 1;
        switch (key)
        {
        case Key::Up:       select(m_shown.rows[std::max(0, place - 1)].name, true); break;
        case Key::Down:     select(m_shown.rows[std::min(last, place + 1)].name, true); break;
        case Key::PageUp:   select(m_shown.rows[std::max(0, place - 8)].name, true); break;
        case Key::PageDown: select(m_shown.rows[std::min(last, place + 8)].name, true); break;
        case Key::Left:     step(m_shown.rows[place].name, -1); break;
        case Key::Right:    step(m_shown.rows[place].name, 1); break;
        case Key::Accept:
            if (m_shown.confirming)
                m_backend.confirm(true);
            else
                step(m_shown.rows[place].name, 0);
            break;
        }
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
        m_shown.hint = text("ui.hint");
        m_shown.custom = text("preset.Custom");
        m_shown.back = text("ui.back");
        m_shown.corner = text("ui.corner");
        m_shown.question = text("ui.question");
        m_shown.revert = text("ui.revert");
        m_shown.costCpu = text("ui.cpu");
        m_shown.costGpu = text("ui.gpu");
        m_shown.costMemory = text("ui.memory");
        m_shown.lightened = text("ui.lightened");
        m_shown.waits = text("ui.waits");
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
            row.RegisterMember("fill", &ShownRow::fill);
            row.RegisterMember("cpu", &ShownRow::cpu);
            row.RegisterMember("gpu", &ShownRow::gpu);
            row.RegisterMember("memory", &ShownRow::memory);
            row.RegisterMember("first", &ShownRow::first);
            row.RegisterMember("last", &ShownRow::last);
            row.RegisterMember("list", &ShownRow::list);
            row.RegisterMember("waits", &ShownRow::waits);
            row.RegisterMember("lightened", &ShownRow::lightened);
        }
        model.RegisterArray<std::vector<ShownRow>>();
        if (auto preset = model.RegisterStruct<ShownPreset>())
        {
            preset.RegisterMember("name", &ShownPreset::name);
            preset.RegisterMember("label", &ShownPreset::label);
            preset.RegisterMember("chosen", &ShownPreset::chosen);
        }
        model.RegisterArray<std::vector<ShownPreset>>();
        model.Bind("rows", &m_shown.rows);
        model.Bind("presets", &m_shown.presets);
        model.Bind("selected", &m_shown.selected);
        model.Bind("title", &m_shown.title);
        model.Bind("hint", &m_shown.hint);
        model.Bind("custom", &m_shown.custom);
        model.Bind("isCustom", &m_isCustom);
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
        on("select", [this](const Rml::VariantList& with) { select(word(with, 0), false); });
        on("step", [this](const Rml::VariantList& with) { step(word(with, 0), std::atoi(word(with, 1).c_str())); });
        on("choose", [this](const Rml::VariantList& with) { m_backend.choosePreset(word(with, 0)); });
        on("forget", [this](const Rml::VariantList&) { m_backend.forgetAll(); });
        on("confirm", [this](const Rml::VariantList& with) { m_backend.confirm(word(with, 0) == "1"); });
        on("open", [this](const Rml::VariantList&) { m_backend.open(); });
        on("shut", [this](const Rml::VariantList&) { m_backend.close(); });
        m_model = model.GetModelHandle();
    }

    static std::string word(const Rml::VariantList& with, size_t place)
    {
        return place < with.size() ? with[place].Get<Rml::String>() : std::string();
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

    void select(const std::string& name, bool bringIntoView)
    {
        if (name.empty() || name == m_selected)
            return;
        m_selected = name;
        m_nextRefresh = 0;
        if (!bringIntoView || !m_document)
            return;
        Rml::ElementList rows;
        m_document->GetElementsByClassName(rows, "row");
        for (Rml::Element* row : rows)
            if (row->GetAttribute<Rml::String>("name", "") == name)
                row->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest, Rml::ScrollAlignment::Nearest));
    }

    template <class T> void put(T& where, const T& value, const char* name)
    {
        if (where == value)
            return;
        where = value;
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
        for (const SettingRow& setting : m_backend.settings())
        {
            ShownRow row;
            row.name = setting.name;
            row.heading = setting.group == group ? std::string() : text("group." + setting.group);
            group = setting.group;
            row.label = text(setting.name);
            row.help = text(setting.name + ".help");
            row.value = shownValue(setting);
            row.when = setting.when == NextLevel ? text("ui.nextLevel") : setting.when == AtMenu ? text("ui.atMenu") : text("ui.atOnce");
            row.list = setting.places > 0;
            row.first = setting.place <= 0;
            row.last = setting.place >= setting.places - 1;
            row.fill = setting.places > 1 ? std::max(0, setting.place) * 100 / (setting.places - 1) : 0;
            row.cpu = setting.cpu;
            row.gpu = setting.gpu;
            row.memory = setting.memory;
            row.waits = setting.waits;
            row.lightened = setting.lightened;
            rows.push_back(row);
        }
        if (m_selected.empty() && !rows.empty())
            m_selected = rows[0].name;
        for (const ShownRow& row : rows)
            if (row.name == m_selected && !same(row, m_shown.selected))
            {
                m_shown.selected = row;
                m_model.DirtyVariable("selected");
            }
        bool differ = rows.size() != m_shown.rows.size();
        for (size_t i = 0; !differ && i < rows.size(); ++i)
            differ = !same(rows[i], m_shown.rows[i]);
        if (differ)
        {
            m_shown.rows.swap(rows);
            m_model.DirtyVariable("rows");
        }

        const std::string chosen = m_backend.preset();
        std::vector<ShownPreset> presets;
        differ = false;
        for (const std::string& name : m_backend.presets())
        {
            ShownPreset preset;
            preset.name = name;
            preset.label = text("preset." + name);
            if (name == "Automatic")
                preset.label = replaced(preset.label, "#", text("preset." + m_backend.automaticPreset()));
            preset.chosen = name == chosen;
            const size_t place = presets.size();
            differ = differ || place >= m_shown.presets.size() || m_shown.presets[place].label != preset.label
                  || m_shown.presets[place].chosen != preset.chosen;
            presets.push_back(preset);
        }
        if (differ)
        {
            m_shown.presets.swap(presets);
            m_model.DirtyVariable("presets");
        }
        put(m_isCustom, chosen == "Custom", "isCustom");

        const Status status = m_backend.status();
        char line[96] = "";
        if (status.framesPerSecond > 0.0f)
            std::snprintf(line, sizeof(line), "%.0f", status.framesPerSecond);
        put(m_shown.rate, replaced(text("ui.rate"), "#", line), "rate");
        std::snprintf(line, sizeof(line), status.videoMegabytesUsed ? "%u / %u" : "- / %u",
                      status.videoMegabytesUsed ? status.videoMegabytesUsed : status.videoMegabytes, status.videoMegabytes);
        put(m_shown.memory, status.videoMegabytes ? replaced(text("ui.memoryUsed"), "#", line) : std::string(), "memory");
        put(m_shown.close, replaced(text("ui.close"), "#", m_backend.keyLabel()), "close");
        float left = 0.0f;
        put(m_shown.confirming, m_backend.confirming(left), "confirming");
        put(m_shown.keep, replaced(text("ui.keep"), "#", std::to_string(static_cast<int>(left + 0.99f))), "keep");
    }

    // ---- documents ----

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
        m_document = m_context->LoadDocument(page == Page::Corner ? "page:/corner.rml" : "page:/settings.rml");
        if (m_document)
            m_document->Show();
        else if (!m_missing)
            m_backend.log(page == Page::Corner ? "corner.rml cannot be read" : "settings.rml cannot be read");
        m_missing = !m_document;
        m_nextRefresh = 0;
        return m_document;
    }

    // In the bar at the bottom of the original menu, which keeps its 4:3 shape on every screen.
    void placeCorner(Rml::ElementDocument* document, int width, int height)
    {
        const auto view = dice::hfe::ui::MenuViewport::fit(width, height);
        const float unit = view.height / 600.0f;
        const auto pixels = [](float value) { return Rml::Property(value, Rml::Unit::PX); };
        document->SetProperty(Rml::PropertyId::Left, pixels(view.x + 534.0f * unit));
        document->SetProperty(Rml::PropertyId::Top, pixels(view.y + 572.0f * unit));
        document->SetProperty(Rml::PropertyId::Width, pixels(128.0f * unit));
        document->SetProperty(Rml::PropertyId::Height, pixels(26.0f * unit));
        document->SetProperty(Rml::PropertyId::FontSize, pixels(11.0f * unit));
        document->SetProperty(Rml::PropertyId::LineHeight, pixels(24.0f * unit));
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

    bool loadFonts()
    {
        // The free ones that come with the pages, else those of Windows.
        bool any = false;
        for (const std::string& folder : m_folders)
        {
            WIN32_FIND_DATAA found;
            const HANDLE search = FindFirstFileA((folder + "/fonts/*.ttf").c_str(), &found);
            if (search == INVALID_HANDLE_VALUE)
                continue;
            do
                any |= Rml::LoadFontFace(std::string("page:/fonts/") + found.cFileName, true);
            while (FindNextFileA(search, &found));
            FindClose(search);
        }
        if (any)
            return true;
        char windows[MAX_PATH] = "";
        GetWindowsDirectoryA(windows, MAX_PATH);
        FILE* file = nullptr;
        if (fopen_s(&file, (std::string(windows) + "/Fonts/segoeui.ttf").c_str(), "rb") != 0
            && fopen_s(&file, (std::string(windows) + "/Fonts/arial.ttf").c_str(), "rb") != 0)
            return false;
        char piece[65536];
        for (size_t got; (got = std::fread(piece, 1, sizeof(piece), file)) != 0;)
            m_font.insert(m_font.end(), piece, piece + got);
        std::fclose(file);
        m_backend.log("no font beside the pages: one of Windows is used");
        return Rml::LoadFontFace(Rml::Span<const Rml::byte>(reinterpret_cast<const Rml::byte*>(m_font.data()), m_font.size()),
                                 "Roboto Condensed", Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Auto, true);
    }

    Backend&                           m_backend;
    std::vector<std::string>           m_folders;
    PageFiles                          m_files;
    SystemInterface                    m_system;
    RendererD3D9                       m_renderer;
    std::vector<char>                  m_font;                  // RmlUi reads it until it stops
    bool                               m_started = false;
    Rml::Context*                      m_context = nullptr;
    Rml::ElementDocument*              m_document = nullptr;
    Page                               m_page = Page::Settings;
    bool                               m_missing = false;
    Rml::DataModelHandle               m_model;
    Shown                              m_shown;
    bool                               m_isCustom = false;
    std::string                        m_selected, m_language;
    std::map<std::string, std::string> m_texts;
    ULONGLONG                          m_nextRefresh = 0, m_lastLook = 0;
    unsigned long long                 m_written = 0;
};

} // anonymous namespace

Ui* createUi(Backend& backend, void* device, const std::vector<std::string>& folders)
{
    std::unique_ptr<UiImpl> ui(new UiImpl(backend, static_cast<IDirect3DDevice9*>(device), folders));
    return ui->start() ? ui.release() : nullptr;
}

} // namespace modernmenu

#endif // BF2_MODERN_MENU_UI
