// attested: BF2.exe 0x912388 names IO/Input/KeyboardDevice.cpp.
// Complete 18-slot client device, primary table 0x912408.
#include "KeyboardDevice.h"
#if !DEDICATED
#include "../../Core/Debug.h"
#include "../../Core/Ids.h"
#include "../../Game/GameClient/InputComfort.h"      // [CHOSEN, not recovered] docs/controls.md
#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Main/BF2Window.h"
#include "../../Platform/Windows/WinInputScript.h"   // [TEMP] BF2_INPUT_SCRIPT feed
#include <cstring>

namespace dice { namespace hfe { namespace io {
extern IBase* inputDeviceManager;
namespace {
const char* const sourcePath = "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\IO\\Input\\KeyboardDevice.cpp";
DIDEVICEOBJECTDATA bufferedEvents[100]; // PE 0xA03E90, shared by all KeyboardDevice instances

// [CHOSEN, not recovered] docs/controls.md. Retail takes the Windows key away in every mode of the screen: 22 has
// DISCL_NOWINKEY. In a window, and in one that covers the monitor, that key is the way to the desktop.
DWORD levelOf(InputDeviceMode mode)
{
    const BF2Window* const window = mode && g_bf2Render ? g_bf2Render->getWindow() : 0;
    return !mode ? 21 : window && !window->getFullscreen() && input_comfort::settings().windowsKey ? 6 : 22;
}
DWORD levelNow = 0;     // that of the device; one keyboard is read
}

// BF2.exe 0x006AE500.
KeyboardDevice::KeyboardDevice() : m_refCount(1), m_device(0), m_active(false) {}

// BF2.exe 0x006AE400.
KeyboardDevice::~KeyboardDevice()
{
    if (m_device) {
        m_device->Unacquire();
        m_device->Release();
        m_device = 0;
    }
    // Retail reads this even when init has never run; retain the constructor's
    // untouched pointer rather than silently repairing its lifetime defect.
    if (m_directInput) {
        m_directInput->Release();
        m_directInput = 0;
    }
}

void KeyboardDevice::addRef() { ++m_refCount; }
int KeyboardDevice::getRef() { return m_refCount; }
// BF2.exe 0x006AE6E0.
int KeyboardDevice::release()
{
    const int count = --m_refCount;
    if (count == 0) delete this;
    return count;
}
// BF2.exe 0x006AE460.
void* KeyboardDevice::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase || iid == IID_IInputDevice || iid == IID_IKeyboardDevice)
        return const_cast<KeyboardDevice*>(this);
    return 0;
}
InputDeviceTypes KeyboardDevice::getType() const { return IDTKeyboard; }
InputDeviceMode KeyboardDevice::getCooperativeMode() const { return m_mode; }

bool KeyboardDevice::setCooperativeMode(InputDeviceMode mode)
{
    const DWORD flags = levelOf(mode);
    if (m_device->SetCooperativeLevel(GetFocus(), flags) != DI_OK)
        return setCooperativeModeForWindow(g_bf2Render->getWindow()->getHwnd(), mode);
    levelNow = flags;
    m_mode = mode;
    return true;
}
// BF2.exe 0x006ADB00.
bool KeyboardDevice::setCooperativeModeForWindow(HWND window, InputDeviceMode mode)
{
    const DWORD flags = levelOf(mode);
    if (m_device->SetCooperativeLevel(window, flags) != DI_OK)
        return false;
    levelNow = flags;
    m_mode = mode;
    return true;
}
// BF2.exe 0x006ADB40.
bool KeyboardDevice::activate()
{
    if (!m_device) return false;
    // [CHOSEN, not recovered] The mode of the screen, or the option, has changed since. A device that is read keeps its level.
    if (levelNow && levelNow != levelOf(m_mode) && !inputscript::winInputScriptActive()) {
        deActivate();
        if (!setCooperativeModeForWindow(g_bf2Render->getWindow()->getHwnd(), m_mode))
            levelNow = levelOf(m_mode);             // refused: not asked again at every frame
    }
    if (!m_active) {
        m_active = m_device->Acquire() == DI_OK;
        // [TEMP] [CHOSEN, not recovered] BF2_INPUT_SCRIPT (Platform/Windows/WinInputScript.h): the
        // scripted feed counts as acquired without focus. [RETIRE-WHEN: client-test-automation-replaced]
        if (inputscript::winInputScriptActive()) {
            m_active = true;
            inputscript::winInputScriptClearKeyboardData();
        }
    }
    return true; // Retail reports success even if Acquire failed.
}
// BF2.exe 0x006AE3B0.
bool KeyboardDevice::deActivate()
{
    if (!m_device) return false;
    if (m_active) {
        m_device->Unacquire();
        m_active = false;
        m_events.clear();
        std::memset(m_keys, 0, sizeof(m_keys));
    }
    return true;
}
// BF2.exe 0x006AE4A0.
bool KeyboardDevice::isActive() const { return m_device && m_active; }

// BF2.exe 0x006ADBE0.
bool KeyboardDevice::getNextInput(InputDeviceAxes& axis, InputDeviceButtons& button,
                                  InputDeviceKeys& key, bool&)
{
    for (int i = 0; i < 255; ++i) {
        if (keyPressed(static_cast<InputDeviceKeys>(i))) {
            axis = static_cast<InputDeviceAxes>(15);
            button = static_cast<InputDeviceButtons>(0);
            key = static_cast<InputDeviceKeys>(i);
            return true;
        }
    }
    return false;
}
// BF2.exe 0x006ADB70.
bool KeyboardDevice::keyDown(InputDeviceKeys key) const
{ return m_keys[static_cast<unsigned char>(key)] != 0; }
// BF2.exe 0x006ADB80.
bool KeyboardDevice::keyPressed(InputDeviceKeys key) const
{
    const unsigned char k = static_cast<unsigned char>(key);
    return !m_previousKeys[k] && m_keys[k];
}
// BF2.exe 0x006ADBB0.
bool KeyboardDevice::keyReleased(InputDeviceKeys key) const
{
    const unsigned char k = static_cast<unsigned char>(key);
    return m_previousKeys[k] && !m_keys[k];
}
// BF2.exe 0x006ADCA0.
std::wstring KeyboardDevice::getKeyName(InputDeviceKeys key) const
{
    DIPROPSTRING property; // Retail leaves its output string uninitialized on error.
    property.diph.dwSize = sizeof(property);
    property.diph.dwHeaderSize = sizeof(property.diph);
    property.diph.dwObj = static_cast<DWORD>(key);
    property.diph.dwHow = DIPH_BYOFFSET;
    m_device->GetProperty(DIPROP_KEYNAME, &property.diph);
    return std::wstring(property.wsz);
}

// BF2.exe 0x006ADD50.
bool KeyboardDevice::initDirectInput()
{
    const HRESULT hr = DirectInput8Create(GetModuleHandleA(0), 0x800,
        IID_IDirectInput8A, reinterpret_cast<void**>(&m_directInput), 0);
    if (hr == DI_OK) return true;
    switch (hr) {
    case DIERR_BETADIRECTINPUTVERSION:
        Debug(DEBUGTYPE_6, sourcePath, 56, "") << "InputDeviceBase error betaversion"; break;
    case DIERR_INVALIDPARAM:
        Debug(DEBUGTYPE_6, sourcePath, 59, "") << "InputDeviceBase error invalid param"; break;
    case DIERR_OLDDIRECTINPUTVERSION:
        Debug(DEBUGTYPE_6, sourcePath, 62, "") << "InputDeviceBase error oldversion"; break;
    case DIERR_OUTOFMEMORY:
        Debug(DEBUGTYPE_6, sourcePath, 65, "") << "InputDeviceBase error out of memory"; break;
    default:
        Debug(DEBUGTYPE_6, sourcePath, 69, "") << "InputDeviceBase error other error " << hr; break;
    }
    return false;
}

// BF2.exe 0x006AE090.
bool KeyboardDevice::init()
{
    if (!inputDeviceManager) return false;
    if (!initDirectInput()) {
        Debug(DEBUGTYPE_6, sourcePath, 122, "") << "init failed";
        return false;
    }
    if (m_directInput->CreateDevice(GUID_SysKeyboard, &m_device, 0) != DI_OK)
        return false;
    if (m_device->SetDataFormat(&c_dfDIKeyboard) != DI_OK) return false;
    DIPROPDWORD property = { { sizeof(property), sizeof(property.diph), 0, 0 }, 100 };
    if (m_device->SetProperty(DIPROP_BUFFERSIZE, &property.diph) < 0)
        Debug(DEBUGTYPE_6, sourcePath, 156, "") << "Failed to init buffered mode";
    if (!setCooperativeMode(IDM_NONEXCLUSIVE)) return false;
    std::memset(m_keys, 0, sizeof(m_keys));
    return true;
}

// BF2.exe 0x006AE540.
void KeyboardDevice::updateCurrentState(float dt)
{
    std::memcpy(m_previousKeys, m_keys, sizeof(m_keys));
    DWORD firstTimestamp = 0, boundary = 0;
    while (!m_events.empty()) {
        const DIDEVICEOBJECTDATA& event = m_events.front();
        if (!firstTimestamp) {
            firstTimestamp = event.dwTimeStamp;
            // PE multiplies by negative 1000, truncates to signed int, then
            // subtracts with unsigned dword arithmetic (including wraparound).
            boundary = firstTimestamp - static_cast<int>(static_cast<double>(dt) * -1000.0);
        }
        if (event.dwTimeStamp >= boundary) break;
        m_keys[event.dwOfs] = static_cast<unsigned char>((event.dwData >> 7) & 1);
        m_events.pop_front();
    }
}

// BF2.exe 0x006AE5F0.
void KeyboardDevice::update(float dt)
{
    if (!m_active || !m_device) return;
    if (dt > 0.0f) { // unordered NaN takes the device-data arm, as in PE fnstsw/test.
        updateCurrentState(dt);
        return;
    }
    DWORD count;
    HRESULT hr;
    // [TEMP] [CHOSEN, not recovered] BF2_INPUT_SCRIPT: scripted device data replaces the real
    // device's. [RETIRE-WHEN: client-test-automation-replaced]
    if (inputscript::winInputScriptActive()) {
        count = inputscript::winInputScriptTakeKeyboardData(bufferedEvents, 100);
        hr = DI_OK;
    } else
    for (;;) {
        count = 100;
        hr = m_device->GetDeviceData(sizeof(DIDEVICEOBJECTDATA), bufferedEvents, &count, 0);
        if (hr != DIERR_INPUTLOST) break;
        m_events.clear();
        std::memset(m_keys, 0, sizeof(m_keys));
        if (m_device->Acquire() != DI_OK) return;
    }
    if (hr == DI_BUFFEROVERFLOW) {
        m_events.clear();
        std::memset(m_keys, 0, sizeof(m_keys));
        return;
    }
    if (hr == DI_OK)
        for (DWORD i = 0; i < count; ++i)
            if (bufferedEvents[i].dwOfs < 255)
                m_events.push_back(bufferedEvents[i]);
}
} } }
#endif
