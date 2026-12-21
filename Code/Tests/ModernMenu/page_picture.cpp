// [CHOSEN, not recovered] [TEMP] Test tool, not part of the game. Draws a page of Code/BF2/Menu/Modern with the real list
// of settings and an invented game behind it, writes a picture and says what the page costs. Actions, separated by
// commas: "corner", "confirm", "preset=High", "click=x:y", "move=x:y", "wheel=-3", "down", "right", "waits", "twenty".
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>

#include "../../BF2/Game/GraphicsSettings.h"
#include "../../BF2/Menu/Modern/ModernMenuUi.h"

#include <cstdio>
#include <cstdlib>
#include <map>

namespace graphics = dice::hfe::graphics;

namespace {

class Invented : public modernmenu::Backend
{
public:
    explicit Invented(const std::string& language) : m_language(language) {}

    graphics::Choices choices;
    bool  asking = false, opened = false, closed = false, everythingWaits = false;
    int   complaints = 0;

    void log(const std::string& line) override { std::printf("page: %s\n", line.c_str()); ++complaints; }
    std::string language() override { return m_language; }
    std::vector<modernmenu::SettingRow> settings() override
    {
        std::vector<modernmenu::SettingRow> rows;
        for (int i = 0; i < graphics::settingCount(); ++i)
        {
            const graphics::Setting& one = graphics::setting(i);
            modernmenu::SettingRow row;
            row.name = one.name;
            row.group = one.group;
            row.value = value(i);
            const std::vector<std::string> places = offered(i);
            row.places = static_cast<int>(places.size());
            for (int k = 0; k < row.places; ++k)
                if (graphics::sameValue(places[k], row.value))
                    row.place = k;
            row.when = static_cast<modernmenu::When>(one.when);
            row.cpu = one.cpu;
            row.gpu = one.gpu;
            row.memory = one.memory;
            row.waits = everythingWaits && one.when != graphics::AtOnce;
            row.lightened = everythingWaits && one.grows;
            rows.push_back(row);
        }
        return rows;
    }
    void step(const std::string& name, int direction) override
    {
        const int index = graphics::settingNamed(name);
        const std::vector<std::string> places = offered(index);
        for (size_t k = 0; k < places.size(); ++k)
            if (graphics::sameValue(places[k], value(index)))
            {
                const int next = static_cast<int>(k) + (direction ? direction : 1);
                if (next >= 0 && next < static_cast<int>(places.size()))
                    choices.setValue(index, places[next]);
                choices.setPreset(graphics::Custom);
                return;
            }
    }
    std::vector<std::string> presets() override { return { "Automatic", "Origin", "Low", "Medium", "High", "Ultra" }; }
    std::string preset() override { return choices.preset() == graphics::NoPreset ? "Automatic" : graphics::presetName(choices.preset()); }
    std::string automaticPreset() override { return "High"; }
    void choosePreset(const std::string& name) override
    {
        choices.forgetPresetValues();
        choices.setPreset(graphics::presetNamed(name));
    }
    void forgetAll() override { choices = graphics::Choices(); }
    modernmenu::Status status() override
    {
        modernmenu::Status status;
        status.framesPerSecond = 143.7f;
        status.videoMegabytesUsed = 2310;
        status.videoMegabytes = 12281;
        return status;
    }
    bool confirming(float& left) override { left = 11.4f; return asking; }
    void confirm(bool) override { asking = false; }
    std::string keyLabel() override { return "PAUSE"; }
    bool waitsForKey() override { return false; }
    void changeKey() override {}
    void open() override { opened = true; }
    void close() override { closed = true; }

private:
    std::vector<std::string> offered(int index)
    {
        const graphics::Setting& one = graphics::setting(index);
        if (*one.values)
            return graphics::words(one.values);
        if (std::string(one.name) == "video.antialiasing")
            return graphics::words("Off 2Samples 4Samples 8Samples");
        if (std::string(one.name) == "video.resolution")
            return graphics::words("1920x1080@165Hz 2560x1080@165Hz 3440x1440@165Hz");
        return std::vector<std::string>();
    }
    std::string value(int index)
    {
        graphics::Conditions conditions;
        const std::vector<std::string> places = offered(index);
        const std::string value = graphics::resolved(graphics::setting(index), index, choices, places.empty() ? "" : places.back(), false, conditions);
        return value.empty() ? "Pause" : value;
    }
    std::string m_language;
};

bool writeBitmap(IDirect3DDevice9* device, const char* path, int width, int height)
{
    IDirect3DSurface9* back = nullptr;
    IDirect3DSurface9* copy = nullptr;
    D3DLOCKED_RECT bits;
    if (FAILED(device->GetRenderTarget(0, &back))
        || FAILED(device->CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr))
        || FAILED(device->GetRenderTargetData(back, copy)) || FAILED(copy->LockRect(&bits, nullptr, D3DLOCK_READONLY)))
        return false;
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + width * height * 4;
    info.biSize = sizeof(info);
    info.biWidth = width;
    info.biHeight = -height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    FILE* out = std::fopen(path, "wb");
    if (!out)
        return false;
    std::fwrite(&file, sizeof(file), 1, out);
    std::fwrite(&info, sizeof(info), 1, out);
    for (int y = 0; y < height; ++y)
        std::fwrite(static_cast<char*>(bits.pBits) + y * bits.Pitch, 4, width, out);
    std::fclose(out);
    copy->UnlockRect();
    copy->Release();
    back->Release();
    return true;
}

} // anonymous namespace

int main(int argc, char** argv)
{
    if (argc < 5)
        return std::printf("page_picture <pages> <picture.bmp> <width> <height> [language] [background] [actions]\n"), 2;
    const int width = std::atoi(argv[3]), height = std::atoi(argv[4]);
    Invented game(argc > 5 ? argv[5] : "english");

    WNDCLASSA kind = {};
    kind.lpfnWndProc = DefWindowProcA;
    kind.lpszClassName = "page_picture";
    RegisterClassA(&kind);
    const HWND window = CreateWindowA("page_picture", "", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS present = {};
    present.BackBufferWidth = width;
    present.BackBufferHeight = height;
    present.BackBufferFormat = D3DFMT_X8R8G8B8;
    present.BackBufferCount = 1;
    present.SwapEffect = D3DSWAPEFFECT_DISCARD;
    present.hDeviceWindow = window;
    present.Windowed = TRUE;
    present.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    IDirect3DDevice9* device = nullptr;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &present, &device)))
        return std::printf("no Direct3D 9 device\n"), 1;

    typedef HRESULT (WINAPI *Load)(IDirect3DSurface9*, const PALETTEENTRY*, const RECT*, LPCSTR, const RECT*, DWORD, D3DCOLOR, void*);
    const HMODULE d3dx = LoadLibraryA("d3dx9_43.dll");
    const Load load = d3dx ? reinterpret_cast<Load>(GetProcAddress(d3dx, "D3DXLoadSurfaceFromFileA")) : nullptr;
    IDirect3DSurface9* background = nullptr;
    device->CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &background, nullptr);
    const bool pictured = argc > 6 && argv[6][0] && load && SUCCEEDED(load(background, nullptr, nullptr, argv[6], nullptr, 5, 0, nullptr));

    modernmenu::Page page = modernmenu::Page::Settings;
    LARGE_INTEGER before, after, second;
    QueryPerformanceFrequency(&second);
    QueryPerformanceCounter(&before);
    modernmenu::Ui* ui = modernmenu::createUi(game, device, { argv[1] });
    QueryPerformanceCounter(&after);
    if (!ui)
        return 1;
    std::printf("started in %.1f ms\n", 1000.0 * (after.QuadPart - before.QuadPart) / second.QuadPart);

    double spent = 0.0, longest = 0.0;
    int frames = 0;
    bool drawn = true;
    const auto draw = [&](int times) {
        for (int i = 0; i < times; ++i)
        {
            device->BeginScene();
            IDirect3DSurface9* back = nullptr;
            device->GetRenderTarget(0, &back);
            if (pictured)
                device->StretchRect(background, nullptr, back, nullptr, D3DTEXF_NONE);
            else
                device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF5A6A58, 1.0f, 0);
            back->Release();
            QueryPerformanceCounter(&before);
            drawn = ui->draw(page, device, width, height) && drawn;
            QueryPerformanceCounter(&after);
            const double ms = 1000.0 * (after.QuadPart - before.QuadPart) / second.QuadPart;
            spent += ms;
            longest = frames && ms > longest ? ms : longest;
            ++frames;
            device->EndScene();
        }
    };
    draw(2);
    const std::string actions = argc > 7 ? argv[7] : "";
    for (size_t at = 0; at < actions.size();)
    {
        size_t end = actions.find(',', at);
        end = end == std::string::npos ? actions.size() : end;
        const std::string action = actions.substr(at, end - at), with = action.substr(action.find('=') + 1);
        at = end + 1;
        int x = 0, y = 0;
        std::sscanf(with.c_str(), "%d:%d", &x, &y);
        if (action == "corner") page = modernmenu::Page::Corner;
        else if (action == "confirm") game.asking = true;
        else if (action == "waits") game.everythingWaits = true;
        else if (action.compare(0, 7, "preset=") == 0) game.choosePreset(with);
        else if (action.compare(0, 5, "move=") == 0) ui->mouseMove(x, y);
        else if (action.compare(0, 6, "click=") == 0) { ui->mouseMove(x, y); draw(1); ui->mouseButton(true); ui->mouseButton(false); }
        else if (action.compare(0, 6, "wheel=") == 0) ui->mouseWheel(static_cast<float>(std::atof(with.c_str())));
        else if (action == "down") ui->key(modernmenu::Key::Down);
        else if (action == "right") ui->key(modernmenu::Key::Right);
        else if (action == "twenty")
            for (int i = 0; i < 40; ++i)
            {
                page = page == modernmenu::Page::Corner ? modernmenu::Page::Settings : modernmenu::Page::Corner;
                draw(1);
            }
        else { std::printf("unknown action %s\n", action.c_str()); return 2; }
        Sleep(250);                                 // the page asks the game a few times a second
        draw(2);
    }
    Sleep(600);
    draw(200);
    const bool written = writeBitmap(device, argv[2], width, height);
    std::printf("%s, %.3f ms per frame, longest %.1f ms; preset %s%s%s%s\n", written && drawn ? "drawn" : "NOT DRAWN", spent / frames,
                longest, game.preset().c_str(), game.opened ? ", opened" : "", game.closed ? ", closed" : "",
                ui->pointerOnPage() ? ", pointer on the page" : "");
    delete ui;
    if (background)
        background->Release();
    const ULONG left = device->Release();
    d3d->Release();
    std::printf("%lu references to the device left, %d complaint(s)\n", left, game.complaints);
    return written && drawn && left == 0 && game.complaints == 0 ? 0 : 1;
}
