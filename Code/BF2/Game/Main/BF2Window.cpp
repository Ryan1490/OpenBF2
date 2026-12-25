// Dedicated window and Win32 client window. [INFERRED] source placement.

#include "BF2Window.h"

#if DEDICATED && !defined(_WIN32)
namespace dice { namespace hfe {
// ELF 0x081414C0/D0 and 0x081414E0/F0/1500: vptr only; deleting dtor frees this.
BF2Window::BF2Window() {}
BF2Window::~BF2Window() {}

// ELF 0x08141520 (BF2Window::open): dedicated opening returns true without using its arguments.
bool BF2Window::open(const std::string&, int, int, bool, bool, int)
{
    return true;
}

// ELF 0x08141530 (BF2Window::resize): dedicated resizing has no effects.
void BF2Window::resize(int, int)
{
}
// ELF 0x08141540: no state and no effects.
void BF2Window::toggleFullscreenStyle() {}
} }
#endif

// [CHOSEN, not recovered] The macOS client uses BF2Window_native.cpp instead.
#if !DEDICATED && defined(_WIN32)

#include "BF2Engine.h"                              // menuLogic - the active menu (Window::wndProc)
#include "../../Core/EventManager.h"                // eventManager->postEvent on WM_ACTIVATEAPP
#include "../IEventListener.h"                      // EventCategory
#include "../Utility/Vars.h"                        // opt-window-x / opt-window-y
#include "../../Menu/Modern/ModernMenuBridge.h"     // [CHOSEN, not recovered] docs/modern-menu.md
#include "../../Platform/Windows/WinInputScript.h"  // [TEMP] BF2_INPUT_SCRIPT focus
#include <cstring>

namespace dice {
namespace hfe {

Window* mainWindow = 0;                             // dword_9EB078

// Window - the base class. Bodies at 0x58DDC0..0x58E560 plus the four folded 4-byte getters.

// . Builds the handler list (0x58DE30, size 0), zeroes the handle, constructs the
// title, zeroes width/height and every flag except m_visible, and publishes `this`.
// BF2.exe 0x0058E4B0.
Window::Window()
    : m_hwnd(0)
    , m_width(0)
    , m_height(0)
    , m_fullscreen(false)                           // +0x38 = 0
    , m_hasFocus(false)                             // +0x39 = 0
    , m_visible(true)                               // +0x3A = 1
    , m_hideCursor(false)                           // +0x3B = 0
{
    mainWindow = this;
}

// . Resets the vptr (implicit here), hides and destroys the window if one exists -
// the handle is re-tested inside, as shipped - clears the global, destroys the title and the list.
// BF2.exe 0x0058E500.
Window::~Window()
{
    if (m_hwnd)
    {
        ShowWindow(m_hwnd, SW_HIDE);
        if (m_hwnd)
        {
            PostQuitMessage(0);
            DestroyWindow(m_hwnd);
            m_hwnd = 0;
        }
    }
    mainWindow = 0;
}

// . The title doubles as the window class name. x / y == -1 mean 50. The `this`
// passed as lpParam is never read back: the wndproc finds the window through `mainWindow`.
// BF2.exe 0x0058E270.
bool Window::create(const std::string& title, int width, int height, bool fullscreen,
                    bool hideCursor, int iconId, int x, int y)
{
    if (m_hwnd)
        destroy();                                  // through the vtable (+0x1C)

    // SPI_SETFOREGROUNDLOCKTIMEOUT = 0, so the SetForegroundWindow below is honoured.
    SystemParametersInfoA(0x2001, 0, 0, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);

    m_hideCursor = hideCursor;                      // +0x3B
    m_title      = title;                           // +0x14

    const int icon = (iconId != -1) ? iconId : 32512;       // IDI_APPLICATION

    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize        = sizeof(WNDCLASSEXA);         // 48
    wc.style         = CS_DBLCLKS;                  // 8
    wc.lpfnWndProc   = wndProc;
    wc.cbClsExtra    = 0;
    wc.cbWndExtra    = 0;
    wc.hInstance     = GetModuleHandleA(0);
    wc.hIcon         = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(icon));
    wc.hIconSm       = 0;
    wc.hCursor       = LoadCursorA(0, IDC_ARROW);   // 0x7F00
    wc.hbrBackground = CreateSolidBrush(0);         // black
    wc.lpszClassName = m_title.c_str();
    if (!RegisterClassExA(&wc))
        return false;

    const int posX = (x != -1) ? x : 50;
    const int posY = (y != -1) ? y : 50;

    HWND hwnd;
    if (fullscreen)
    {
        hwnd = CreateWindowExA(WS_EX_TOPMOST, m_title.c_str(), m_title.c_str(),
                               WS_POPUP | WS_VISIBLE,
                               0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                               0, 0, GetModuleHandleA(0), this);
    }
    else
    {
        const int outerWidth  = width + 2 * GetSystemMetrics(SM_CXFRAME);                               // 32
        const int cyFrame     = GetSystemMetrics(SM_CYFRAME);                                           // 33
        const int outerHeight = height + GetSystemMetrics(SM_CYCAPTION) + 2 * cyFrame;                  // 4
        hwnd = CreateWindowExA(0, m_title.c_str(), m_title.c_str(),
                               WS_OVERLAPPEDWINDOW,
                               posX, posY, outerWidth, outerHeight,
                               0, 0, GetModuleHandleA(0), this);
    }
    m_hwnd = hwnd;                                  // stored before the null test, as shipped
    if (!hwnd)
        return false;
    // [CHOSEN, not recovered] A load can go without messages for longer than five seconds. Windows would then put a frozen
    // picture with a title bar in the place of this window, and take the activation with it.
    DisableProcessWindowsGhosting();

    if (m_hideCursor)
    {
        SetCursor(0);
        ShowCursor(FALSE);
    }
    ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    UpdateWindow(m_hwnd);
    return true;
}

bool               Window::isCreated() const      { return m_hwnd != 0; }
// [TEMP] [CHOSEN, not recovered] A BF2_INPUT_SCRIPT run reports focus (WinInputScript.h).
// [RETIRE-WHEN: client-test-automation-replaced]
bool               Window::getHasFocus() const    { return m_hasFocus || inputscript::winInputScriptActive(); }
const std::string& Window::getTitle() const       { return m_title; }
int                Window::getWidth() const       { return m_width; }
int                Window::getHeight() const      { return m_height; }
bool               Window::unresolved18() const   { return true; }          //  (folded constant)
bool               Window::getVisible() const     { return m_visible; }
bool               Window::getFullscreen() const  { return m_fullscreen; }
HWND               Window::getHwnd() const        { return m_hwnd; }

// BF2.exe 0x0058DDC0.
void Window::destroy()
{
    if (m_hwnd)
    {
        PostQuitMessage(0);
        DestroyWindow(m_hwnd);
        m_hwnd = 0;
    }
}

// . The flag is written whether or not a window exists.
// BF2.exe 0x0058DDF0.
void Window::show(bool visible)
{
    m_visible = visible;
    if (m_hwnd)
    {
        ShowWindow(m_hwnd, visible ? SW_SHOW : SW_HIDE);
        if (m_visible)
            SetFocus(m_hwnd);
    }
}

// Adds a handler at the list's end and increments the size.
// Removal traverses the entire list, deleting every equal entry; duplicate handlers
// are removed together, matching std::list::remove.
// BF2.exe 0x0058E560.
void Window::addMessageHandler(MessageHandler handler)      { m_handlers.push_back(handler); }
// BF2.exe 0x0058E490.
void Window::removeMessageHandler(MessageHandler handler)   { m_handlers.remove(handler); }

// [CHOSEN, not recovered] The renderer and the options size the window as if it had a frame. One without a frame keeps
// the area of the monitor it is on, unless it is being minimised.
static RECT monitorArea(HWND hwnd)
{
    MONITORINFO info;
    info.cbSize = sizeof(info);
    const RECT primary = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    return GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &info) ? info.rcMonitor : primary;
}

// The box to minimise is what makes the taskbar and Windows+D able to put the window away.
static const LONG kBorderless = WS_POPUP | WS_VISIBLE | WS_MINIMIZEBOX;
static const LONG kFramed = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;      // the picture has one size: nothing to pull at

static void coverMonitor(HWND hwnd, WINDOWPOS& place)
{
    if ((place.flags & (SWP_NOSIZE | SWP_NOMOVE)) == (SWP_NOSIZE | SWP_NOMOVE) || IsIconic(hwnd) || place.x <= -32000)
        return;
    const RECT area = monitorArea(hwnd);
    place.x = area.left;
    place.y = area.top;
    place.cx = area.right - area.left;
    place.cy = area.bottom - area.top;
    place.flags &= ~(SWP_NOSIZE | SWP_NOMOVE);
}

// . `handled` starts true and is cleared on the fall-through path; only the messages
// that jump straight to the dispatch keep it. Every registered handler is called regardless of the
// message, and its return value is ignored (the call at 0x58E098 discards eax).
// BF2.exe 0x0058DF40.
LRESULT CALLBACK Window::wndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (!hwnd)
        return 0;

    Window* w = mainWindow;                         // dword_9EB078 - never GWL_USERDATA
    bool handled = true;

    if (message > WM_ACTIVATEAPP)                   // 0x1C
    {
        switch (message)
        {
        case WM_SETCURSOR:                          // 0x20
            if (!menuLogic && w->m_hideCursor && !modern::holdsPointer())       // [CHOSEN] or a page over the game
                SetCursor(0);
            goto dispatch;

        case WM_NCHITTEST:                          // 0x84 - the only message that skips the handlers
            // [CHOSEN, not recovered] docs/graphics-settings.md: with a page in front the window can be taken by its title bar. In a match the
            // hidden pointer may lie anywhere, and a shot must not press the cross.
            if (!w->m_borderless && !w->m_fullscreen && (menuLogic || modern::holdsPointer()))
                return DefWindowProcA(hwnd, message, wParam, lParam);
            return HTCLIENT;                        // 1

        case WM_SYSKEYDOWN:                         // 0x104
            if (wParam == VK_F10)                   // F10 would open the system menu; swallowed
                goto dispatch;
            break;

        case WM_WINDOWPOSCHANGING:                  // 0x46 - [CHOSEN, not recovered] docs/graphics-settings.md
            if (w->m_borderless && !w->m_fullscreen && w->m_hwnd)
                coverMonitor(hwnd, *reinterpret_cast<WINDOWPOS*>(lParam));
            break;

        case WM_COMMAND:                            // 0x111
            if (static_cast<unsigned short>(wParam) != 2) // BF2.exe 58E075: LOWORD, idcancel
                break;
            DestroyWindow(hwnd);
            goto dispatch;

        case WM_SYSCOMMAND:                         // 0x112
            if (wParam <= SC_MAXIMIZE)              // 0xF030
            {
                if (wParam != SC_MAXIMIZE && wParam != SC_SIZE)       // 0xF000
                {
                    if (wParam != SC_MOVE)                            // 0xF010
                        break;
                    if (!w->m_fullscreen)           // windowed: let Windows move it
                        return DefWindowProcA(hwnd, message, SC_MOVE, lParam);
                }
                goto dispatch;                      // maximize, size, and a fullscreen move: swallowed
            }
            if (wParam == SC_SCREENSAVE || wParam == SC_MONITORPOWER)     // 0xF140, 0xF170
                goto dispatch;                      // swallowed
            // [CHOSEN, not recovered] docs/retail-fixes.md: Alt by itself. Windows would wait for a choice from the menu of the window, and the game with it.
            if ((wParam & 0xFFF0) == SC_KEYMENU && lParam != ' ')
                goto dispatch;
            break;

        default:
            break;
        }
    }
    else if (message == WM_ACTIVATEAPP)             // 0x1C
    {
        w->m_hasFocus = (wParam != 0);
        if (w->m_fullscreen)
        {
            bool activated = (wParam != 0);         // hibyte(wParam) on the stack, passed by address
            eventManager->postEvent(ECCore, 15, &activated, 0.0f);   // PE +0x10: the id/data overload
        }
    }
    else
    {
        switch (message)
        {
        case WM_DESTROY:                            // 2
            PostQuitMessage(0);
            goto dispatch;

        case WM_SIZE:                               // 5
            w->m_width  = LOWORD(lParam);           //  `movzx edx, cx` then the +0x30 store
            w->m_height = HIWORD(lParam);           // `shr ecx, 10h` then the +0x34 store
            if (wParam == SIZE_MAXHIDE || wParam == SIZE_MINIMIZED)   // 4, 1
                break;
            w->m_hasFocus = true;
            break;

        case WM_ACTIVATE:                           // 6
            // The whole wParam is compared with WA_ACTIVE, so WA_CLICKACTIVE (2) reads as
            // "not focused" until the WM_SETFOCUS that follows it. Reproduced.
            w->m_hasFocus = (wParam == WA_ACTIVE);
            break;

        case WM_SETFOCUS:                           // 7
            w->m_hasFocus = true;
            break;

        case WM_KILLFOCUS:                          // 8
            w->m_hasFocus = false;
            break;

        default:
            break;
        }
    }
    handled = false;

dispatch:
    for (std::list<MessageHandler>::iterator it = w->m_handlers.begin(); it != w->m_handlers.end(); ++it)
        (*it)(hwnd, message, wParam, lParam);       // return value ignored, as shipped

    return handled ? 0 : DefWindowProcA(hwnd, message, wParam, lParam);
}

// [CHOSEN, not recovered] See the header. No window at all is in front for a moment while the activation changes hands.
void Window::settleFocus()
{
    const HWND front = GetForegroundWindow();
    if (m_hwnd && front)
        m_hasFocus = front == m_hwnd && !IsIconic(m_hwnd);
}

// BF2Window - the derived class. Bodies at 0x45D770..0x45D8B0.

// BF2.exe 0x0045D770.
BF2Window::BF2Window()                              // Window() then the vptr
    : Window()
{
}

BF2Window::~BF2Window()                             // vptr, Window::~Window, free if (flags & 1)
{
}

// . y is read before x, and create() is called directly (a non-virtual call to the
// base body), not through the vtable.
// BF2.exe 0x0045D7A0.
bool BF2Window::open(const std::string& title, int width, int height,
                                   bool fullscreen, bool hideCursor, int iconId)
{
    const int y = *Vars::getInt("opt-window-y", -1);
    const int x = *Vars::getInt("opt-window-x", -1);
    return Window::create(title, width, height, fullscreen, hideCursor, iconId, x, y);
}

void BF2Window::setHwnd(HWND hwnd)                  //  (folded)
{
    m_hwnd = hwnd;
}

// . Client size -> outer size with the frame metrics, keeping the position.
// BF2.exe 0x0045D7F0.
void BF2Window::resize(int width, int height)
{
    if (!m_fullscreen && !m_borderless && m_hwnd)   // [CHOSEN, not recovered] docs/graphics-settings.md
    {
        frame(width, height);
        return;
    }
    const int outerWidth  = width + 2 * GetSystemMetrics(SM_CXFRAME);           // 32
    const int cyFrame     = GetSystemMetrics(SM_CYFRAME);                       // 33
    const int outerHeight = height + GetSystemMetrics(SM_CYCAPTION) + 2 * cyFrame;   // 4
    SetWindowPos(m_hwnd, 0, 0, 0, outerWidth, outerHeight, SWP_NOMOVE);        // 2
}

// . Reads the current flag to pick the other style, then flips the flag last.
// BF2.exe 0x0045D840.
void BF2Window::toggleFullscreenStyle()
{
    if (m_fullscreen)
    {
        SetWindowLongA(m_hwnd, GWL_EXSTYLE, 0);
        SetWindowLongA(m_hwnd, GWL_STYLE, m_borderless ? kBorderless : WS_OVERLAPPEDWINDOW);   // [CHOSEN]
        // [CHOSEN, not recovered] WS_EX_TOPMOST does not go with the style: the window would stay above every other program.
        SetWindowPos(m_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    else
    {
        SetWindowLongA(m_hwnd, GWL_EXSTYLE, WS_EX_TOPMOST);                    // 8
        SetWindowLongA(m_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    }
    ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
    UpdateWindow(m_hwnd);
    m_fullscreen = !m_fullscreen;
}

// [CHOSEN, not recovered] See the header. In the full screen only the choice is kept; toggleFullscreenStyle uses it.
void BF2Window::setBorderless(bool borderless)
{
    m_borderless = borderless;
    m_hideCursor = borderless || m_fullscreen;      // as for the full screen: Windows' arrow is not part of the game
    if (!m_hwnd || m_fullscreen)
        return;
    SetWindowLongA(m_hwnd, GWL_EXSTYLE, 0);
    SetWindowLongA(m_hwnd, GWL_STYLE, borderless ? kBorderless : kFramed | WS_VISIBLE);
    const RECT area = monitorArea(m_hwnd);
    if (borderless)                                 // never above the other programs: Alt+Tab shows them
        SetWindowPos(m_hwnd, HWND_NOTOPMOST, area.left, area.top, area.right - area.left, area.bottom - area.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    else
        SetWindowPos(m_hwnd, HWND_NOTOPMOST, area.left + 50, area.top + 50, 0, 0, SWP_NOSIZE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

static RECT workArea(HWND window)
{
    MONITORINFO info;
    info.cbSize = sizeof(info);
    RECT area = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (GetMonitorInfoA(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info))
        area = info.rcWork;
    return area;
}

void BF2Window::roomInWindow(int& width, int& height) const
{
    const RECT area = workArea(m_hwnd);
    RECT frame = { 0, 0, 0, 0 };
    AdjustWindowRectEx(&frame, kFramed, FALSE, 0);
    width = (area.right - area.left) - (frame.right - frame.left);
    height = (area.bottom - area.top) - (frame.bottom - frame.top);
}

void BF2Window::frame(int width, int height)
{
    if (!m_hwnd || m_fullscreen || m_borderless)
        return;
    SetWindowLongA(m_hwnd, GWL_EXSTYLE, 0);
    SetWindowLongA(m_hwnd, GWL_STYLE, kFramed | WS_VISIBLE);
    const RECT area = workArea(m_hwnd);
    RECT whole = { 0, 0, width, height };
    AdjustWindowRectEx(&whole, kFramed, FALSE, 0);
    const int wide = whole.right - whole.left, high = whole.bottom - whole.top;
    // In the middle; one that is larger than the screen keeps its title bar on it.
    const int x = area.left + (std::max)(0, static_cast<int>(area.right - area.left) - wide) / 2, y = area.top + (std::max)(0, static_cast<int>(area.bottom - area.top) - high) / 2;
    SetWindowPos(m_hwnd, HWND_NOTOPMOST, x, y, wide, high, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

} // namespace hfe
} // namespace dice

#endif // !dedicated && _WIN32
