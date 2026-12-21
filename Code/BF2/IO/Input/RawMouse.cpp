// [CHOSEN, not recovered] See RawMouse.h. Client images only; the dedicated server compiles this file empty.

#include "../../Core/BuildConfig.h"

#if defined(_WIN32) && !DEDICATED
#include "MouseDevice.h"                 // DirectInput first: RawMouse.h then has the part for it
#endif
#include "RawMouse.h"

#if !DEDICATED

namespace dice {
namespace hfe {
namespace io {
namespace raw_mouse {

namespace { bool s_wanted = false; }

bool wanted() { return s_wanted; }
void want(bool on) { s_wanted = on; }

} // namespace raw_mouse
} // namespace io
} // namespace hfe
} // namespace dice

#if defined(_WIN32) && defined(DIRECTINPUT_VERSION)

#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Main/BF2Window.h"

namespace dice {
namespace hfe {
namespace io {
namespace raw_mouse {

namespace {

const std::size_t kMostReports = 4096;      // between two polls

struct State
{
    bool  registered, exclusive;            // exclusive: no window messages of the mouse, and the cursor confined
    bool  lost, refused, hidden, listening;
    HWND  window;
    DWORD sequence;
    std::list<DIDEVICEOBJECTDATA> waiting;
};
State s_mouse = { false, false, false, false, false, false, 0, 0, std::list<DIDEVICEOBJECTDATA>() };

// Hides and confines the cursor, as an exclusive DirectInput device does. ShowCursor counts: one call each way.
void confine(bool on)
{
    if (on != s_mouse.hidden)
    {
        ShowCursor(on ? FALSE : TRUE);
        s_mouse.hidden = on;
    }
    RECT inside;
    if (!on || !GetClientRect(s_mouse.window, &inside))
    {
        ClipCursor(0);
        return;
    }
    MapWindowPoints(s_mouse.window, 0, reinterpret_cast<POINT*>(&inside), 2);
    ClipCursor(&inside);
}

// GetTickCount moves in steps of 16 ms and would put a fast mouse's reports in one lump. This clock starts with it, so
// that a change of source in a game does not jump in time.
DWORD now()
{
    static LARGE_INTEGER frequency = {}, begun = {};
    static DWORD first = 0;
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    if (!frequency.QuadPart)
    {
        QueryPerformanceFrequency(&frequency);
        begun = counter;
        first = GetTickCount();
    }
    return first + static_cast<DWORD>((counter.QuadPart - begun.QuadPart) * 1000 / frequency.QuadPart);
}

// Movements of the same millisecond are added up: the queue stays short at any rate of the mouse.
void push(DWORD offset, DWORD data, DWORD time)
{
    if (offset == DIMOFS_X || offset == DIMOFS_Y || offset == DIMOFS_Z)
        for (std::list<DIDEVICEOBJECTDATA>::reverse_iterator one = s_mouse.waiting.rbegin();
             one != s_mouse.waiting.rend() && one->dwTimeStamp == time; ++one)
            if (one->dwOfs == offset)
            {
                one->dwData = static_cast<DWORD>(static_cast<LONG>(one->dwData) + static_cast<LONG>(data));
                return;
            }
    if (s_mouse.waiting.size() >= kMostReports)
        s_mouse.waiting.pop_front();
    DIDEVICEOBJECTDATA event = {};
    event.dwOfs = offset;
    event.dwData = data;
    event.dwTimeStamp = time;
    event.dwSequence = ++s_mouse.sequence;
    s_mouse.waiting.push_back(event);
}

void read(HRAWINPUT handle)
{
    RAWINPUT input;
    UINT size = sizeof(input);
    if (GetRawInputData(handle, RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)
        || input.header.dwType != RIM_TYPEMOUSE)
        return;
    const RAWMOUSE& mouse = input.data.mouse;
    const DWORD time = now();
    if (!(mouse.usFlags & MOUSE_MOVE_ABSOLUTE))     // a tablet or a remote desktop tells places, not movements
    {
        if (mouse.lLastX)
            push(DIMOFS_X, static_cast<DWORD>(mouse.lLastX), time);
        if (mouse.lLastY)
            push(DIMOFS_Y, static_cast<DWORD>(mouse.lLastY), time);
    }
    const USHORT flags = mouse.usButtonFlags;
    if (flags & RI_MOUSE_WHEEL)
        push(DIMOFS_Z, static_cast<DWORD>(static_cast<LONG>(static_cast<SHORT>(mouse.usButtonData))), time);
    static const USHORT kDown[5] = { RI_MOUSE_BUTTON_1_DOWN, RI_MOUSE_BUTTON_2_DOWN, RI_MOUSE_BUTTON_3_DOWN,
                                     RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_5_DOWN };
    static const USHORT kUp[5] = { RI_MOUSE_BUTTON_1_UP, RI_MOUSE_BUTTON_2_UP, RI_MOUSE_BUTTON_3_UP,
                                   RI_MOUSE_BUTTON_4_UP, RI_MOUSE_BUTTON_5_UP };
    for (DWORD i = 0; i < 5; ++i)
    {
        if (flags & kDown[i])
            push(DIMOFS_BUTTON0 + i, 0x80, time);
        if (flags & kUp[i])
            push(DIMOFS_BUTTON0 + i, 0, time);
    }
}

int onMessage(HWND, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (!s_mouse.registered)
        return 0;
    if (message == WM_INPUT)
        read(reinterpret_cast<HRAWINPUT>(lParam));
    else if (message == WM_ACTIVATEAPP)
    {
        confine(wParam && s_mouse.exclusive);
        s_mouse.lost = s_mouse.lost || !wParam;
    }
    return 0;
}

bool registerFor(HWND window, bool exclusive)
{
    RAWINPUTDEVICE device;
    device.usUsagePage = 0x01;              // generic desktop
    device.usUsage = 0x02;                  // mouse
    device.dwFlags = !window ? RIDEV_REMOVE : exclusive ? RIDEV_NOLEGACY | RIDEV_CAPTUREMOUSE : 0;
    device.hwndTarget = window;
    return RegisterRawInputDevices(&device, 1, sizeof(device)) != FALSE;
}

} // anonymous namespace

bool usable() { return s_wanted && !s_mouse.refused; }
bool active() { return s_mouse.registered; }

bool begin(bool exclusive)
{
    BF2Window* const window = g_bf2Render ? g_bf2Render->getWindow() : 0;
    if (!window || !window->getHwnd())
        return false;                       // too early; not a refusal
    if (!registerFor(window->getHwnd(), exclusive))
    {
        s_mouse.refused = true;
        return false;
    }
    if (!s_mouse.listening)
        window->addMessageHandler(onMessage);    // and left there: end() may be called from one of these handlers
    s_mouse.listening = true;
    s_mouse.window = window->getHwnd();
    s_mouse.registered = true;
    s_mouse.exclusive = exclusive;
    s_mouse.lost = false;
    s_mouse.waiting.clear();
    confine(exclusive && GetForegroundWindow() == s_mouse.window);
    return true;
}

void end()
{
    if (!s_mouse.registered)
        return;
    registerFor(0, false);
    confine(false);
    s_mouse.registered = s_mouse.exclusive = false;
    s_mouse.waiting.clear();
}

void setExclusive(bool exclusive)
{
    if (!s_mouse.registered || s_mouse.exclusive == exclusive || !registerFor(s_mouse.window, exclusive))
        return;
    s_mouse.exclusive = exclusive;
    confine(exclusive && GetForegroundWindow() == s_mouse.window);
}

bool take(std::list<DIDEVICEOBJECTDATA>& events, unsigned long& time)
{
    // The message that the window came forward may arrive before the mouse is registered again: look at each poll.
    const bool forward = s_mouse.exclusive && GetForegroundWindow() == s_mouse.window;
    if (forward != s_mouse.hidden)
        confine(forward);
    if (forward && GetCursor())
        SetCursor(0);                       // another program's shape; without window messages nothing else clears it
    time = now();
    const bool whole = !s_mouse.lost;
    s_mouse.lost = false;
    if (!whole)
        s_mouse.waiting.clear();
    events.swap(s_mouse.waiting);
    s_mouse.waiting.clear();
    return whole;
}

} // namespace raw_mouse
} // namespace io
} // namespace hfe
} // namespace dice

#endif

#endif // !DEDICATED
