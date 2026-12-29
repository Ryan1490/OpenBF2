// [CHOSEN, not recovered] See FilmTap.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "FilmTap.h"
#include "RendDX9Base.h"

#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"

#if defined(_WIN32)
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#endif

namespace dice {
namespace hfe {
namespace dx9rend {
namespace filmtap {

#if defined(_WIN32)
namespace {

const int kShots = 4;                   // read back three pictures later: waiting for the card would slow down what is filmed
const std::size_t kWaiting = 120;       // pictures for a reader that is slow; then the film ends

struct Line                             // from the game to the reader
{
    std::mutex                                      lock;
    std::condition_variable                         news;
    std::deque<std::pair<std::vector<char>, int>>   pictures;       // and how many of the film each stands for
    bool                                            ends = false, broken = false;
};

struct Film
{
    IDirect3DSurface9* full = 0;        // as large as the picture, without its samples
    IDirect3DSurface9* shown = 0;       // as large as the film
    IDirect3DSurface9* read[kShots] = {};
    int                times[kShots] = {};
    int                wide = 0, high = 0, rate = 60;
    long long          taken = 0, all = 0, first = 0, next = 0;     // pictures of the film; shots that are not read yet
    double             begun = 0.0;
    std::shared_ptr<Line> line;
};
Film* s_film = 0;

double seconds()
{
    LARGE_INTEGER now, each;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&each);
    return static_cast<double>(now.QuadPart) / static_cast<double>(each.QuadPart);
}

template <class T> void drop(T*& what)
{
    if (what)
        what->Release();
    what = 0;
}

void writes(std::shared_ptr<Line> line, std::string name, int bytes)
{
    const HANDLE pipe = CreateNamedPipeA(name.c_str(), PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_NOWAIT, 1, 8 * bytes, 0, 0, 0);
    bool good = pipe != INVALID_HANDLE_VALUE;
    for (int i = 0; good && !ConnectNamedPipe(pipe, 0) && GetLastError() != ERROR_PIPE_CONNECTED; ++i)
    {
        Sleep(10);
        good = i < 2000;                // nobody comes
    }
    DWORD waits = PIPE_READMODE_BYTE | PIPE_WAIT;
    good = good && SetNamedPipeHandleState(pipe, &waits, 0, 0);
    while (good)
    {
        std::unique_lock<std::mutex> held(line->lock);
        line->news.wait(held, [&] { return !line->pictures.empty() || line->ends; });
        if (line->pictures.empty())
            break;
        const std::pair<std::vector<char>, int> one = std::move(line->pictures.front());
        line->pictures.pop_front();
        held.unlock();
        for (int i = 0; good && i < one.second; ++i)
            for (std::size_t at = 0; good && at < one.first.size();)
            {
                DWORD done = 0;
                good = WriteFile(pipe, &one.first[at], static_cast<DWORD>(one.first.size() - at), &done, 0) != 0;
                at += done;
            }
    }
    if (pipe != INVALID_HANDLE_VALUE)
    {
        if (good)
            FlushFileBuffers(pipe);
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
    std::lock_guard<std::mutex> held(line->lock);
    line->broken = !good;
}

// The oldest shot, which is in the memory of the computer by now.
void readsOne(Film& film)
{
    const int slot = static_cast<int>(film.first++ % kShots);
    D3DLOCKED_RECT lock;
    if (FAILED(film.read[slot]->LockRect(&lock, 0, D3DLOCK_READONLY)))
        return;
    std::vector<char> picture(static_cast<std::size_t>(film.wide) * film.high * 4);
    for (int row = 0; row < film.high; ++row)
        std::memcpy(&picture[static_cast<std::size_t>(row) * film.wide * 4], static_cast<const char*>(lock.pBits) + row * lock.Pitch, static_cast<std::size_t>(film.wide) * 4);
    film.read[slot]->UnlockRect();
    std::lock_guard<std::mutex> held(film.line->lock);
    film.line->pictures.push_back(std::make_pair(std::move(picture), film.times[slot]));
    film.line->news.notify_one();
}

void ends(const char* why)
{
    if (!s_film)
        return;
    {
        std::lock_guard<std::mutex> held(s_film->line->lock);
        s_film->line->ends = true;
        s_film->line->news.notify_one();
    }
    ::renddx9abi::logf("FilmTap: %d pictures of %d, %s", static_cast<int>(s_film->taken), static_cast<int>(s_film->all), why);
    drop(s_film->full);
    drop(s_film->shown);
    for (IDirect3DSurface9*& one : s_film->read)
        drop(one);
    delete s_film;
    s_film = 0;
}

class DeviceListener : public DeviceLostResetListener
{
public:
    void onDeviceLost() override { ends("the device is lost"); }
    void onDeviceReset() override {}
    void onDeviceDestroy() override { ends("the device is gone"); }
};
DeviceListener s_listener;

// "<pipe> <wide> <high> <pictures a second> <seconds>"
void begins(const char* file, IDirect3DDevice9* device, IDirect3DSurface9* back)
{
    std::FILE* const asked = std::fopen(file, "r");
    if (!asked)
        return;
    char name[200] = "";
    int wide = 0, high = 0, rate = 0;
    float lasts = 0.0f;
    const int told = std::fscanf(asked, "%199s %d %d %d %f", name, &wide, &high, &rate, &lasts);
    std::fclose(asked);
    std::remove(file);
    D3DSURFACE_DESC desc;
    if (told != 5 || wide < 16 || high < 16 || wide > 4096 || high > 4096 || rate < 1 || rate > 240 || lasts <= 0.0f || lasts > 600.0f || FAILED(back->GetDesc(&desc)))
        return ::renddx9abi::logf("FilmTap: that is no film to make");
    s_film = new Film();
    s_film->line = std::make_shared<Line>();
    s_film->wide = wide;
    s_film->high = high;
    s_film->rate = rate;
    s_film->all = static_cast<long long>(lasts * rate);
    bool good = SUCCEEDED(device->CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &s_film->full, 0))
             && SUCCEEDED(device->CreateRenderTarget(wide, high, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &s_film->shown, 0));
    for (IDirect3DSurface9*& one : s_film->read)
        good = good && SUCCEEDED(device->CreateOffscreenPlainSurface(wide, high, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &one, 0));
    if (!good)
        return ends("no room for it");
    static bool s_listens = false;      // what is as large as the picture has to go before it can change
    if (!s_listens)
        registerDeviceLostResetListener(&s_listener, 3);
    s_listens = true;
    std::thread(writes, s_film->line, std::string(name), wide * high * 4).detach();
    s_film->begun = seconds();
}

} // anonymous namespace

void frame(RendDX9Base* base)
{
    static const char* const s_asked = std::getenv("OPENBF2_FILM");
    static int s_looks = 0;
    if (!s_asked || !*s_asked || !base->device || base->swapChains.empty() || (!s_film && ++s_looks % 10))
        return;
    IDirect3DSurface9* back = 0;
    if (FAILED(base->swapChains[0]->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back)))
        return;
    if (!s_film)
        begins(s_asked, base->device, back);
    else
    {
        Film& film = *s_film;
        // At a steady rate, however fast the game is: a picture stands for all that have become due.
        const long long due = (std::min)(film.all, static_cast<long long>((seconds() - film.begun) * film.rate) + 1);
        bool good = true;
        if (due > film.taken)
        {
            const int slot = static_cast<int>(film.next % kShots);
            good = SUCCEEDED(base->device->StretchRect(back, 0, film.full, 0, D3DTEXF_NONE))
                && SUCCEEDED(base->device->StretchRect(film.full, 0, film.shown, 0, D3DTEXF_LINEAR))
                && SUCCEEDED(base->device->GetRenderTargetData(film.shown, film.read[slot]));
            film.times[slot] = static_cast<int>(due - film.taken);
            film.taken = due;
            ++film.next;
        }
        while (good && film.first < film.next && (film.next - film.first >= kShots || film.taken >= film.all))
            readsOne(film);
        bool slow = false;
        {
            std::lock_guard<std::mutex> held(film.line->lock);
            slow = film.line->broken || film.line->pictures.size() > kWaiting;
        }
        if (!good || slow || film.taken >= film.all)
            ends(!good ? "the picture cannot be read" : slow ? "nobody reads them" : "done");
    }
    back->Release();
}

#else
void frame(RendDX9Base*) {}
#endif

} // namespace filmtap
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
