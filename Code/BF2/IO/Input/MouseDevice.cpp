// DirectInput mouse initialization, sampling and state accumulation.

#include "MouseDevice.h"
#if !DEDICATED
#include "MouseFrameCounts.h"          // [CHOSEN, not recovered] per-frame counts
#include "RawMouse.h"                  // [CHOSEN, not recovered] raw input instead of DirectInput
#include "../../Core/Debug.h"
#include "../../Core/Ids.h"
#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Main/BF2Window.h"
#include "../../Platform/Windows/WinInputScript.h"   // [TEMP] BF2_INPUT_SCRIPT feed
#include <cmath>
#include <cstddef>

namespace dice { namespace hfe { namespace io {
extern IBase* inputDeviceManager;
extern IBase* controlMapManager;

namespace {
// The retail polling scratch buffer is global (0xA054E0), shared by instances.
DIDEVICEOBJECTDATA mouseEvents[128];

// [CHOSEN, not recovered] Adds the X/Y counts that one poll appended to the sample queue to the
// per-frame counts (MouseFrameCounts.h). Runs at scope exit, so every poll path is covered. Reports
// of one poll may share a sequence number, so all are compared with the previous poll's newest.
class FramePollCollector
{
public:
    explicit FramePollCollector(const std::list<DIDEVICEOBJECTDATA>& samples) : m_samples(samples) {}
    ~FramePollCollector()
    {
        mouseframe::State& frame = mouseframe::state();
        frame.haveSource = true;
        const bool first = !frame.haveSequence;
        const DWORD previous = static_cast<DWORD>(frame.lastSequence);
        DWORD newest = previous;
        for (std::list<DIDEVICEOBJECTDATA>::const_iterator it = m_samples.begin();
             it != m_samples.end(); ++it) {
            if (!first && static_cast<LONG>(it->dwSequence - previous) <= 0)
                continue;
            if (it->dwOfs == offsetof(DIMOUSESTATE, lX))
                frame.x += static_cast<LONG>(it->dwData);
            else if (it->dwOfs == offsetof(DIMOUSESTATE, lY))
                frame.y += static_cast<LONG>(it->dwData);
            if (!frame.haveSequence || static_cast<LONG>(it->dwSequence - newest) > 0) {
                newest = it->dwSequence;
                frame.haveSequence = true;
            }
        }
        frame.lastSequence = newest;
    }
private:
    FramePollCollector(const FramePollCollector&);
    FramePollCollector& operator=(const FramePollCollector&);
    const std::list<DIDEVICEOBJECTDATA>& m_samples;
};
const char mouseSource[] = "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\IO\\Input\\MouseDevice.cpp";
}

// BF2.exe 0x006D8160
MouseDevice::MouseDevice()
    : m_refCount(1), m_buttons(0), m_previousButtons(0), m_active(false),
      m_pollTime(0), m_device(0), m_samples(), m_peakSamples(),
      m_field0f0(0), m_field0f4(0), m_field0f8(0), m_field0fc(false), m_lastSequence(0)
{
    for (int i = 0; i < 4; ++i) {
        m_axes[i] = 0.0f;
        m_axisScale[i] = 0.03f;
        m_invertAxis[i] = false;
        m_axisArmed[i] = false;
    }
    // Preserve the retail uninitialized mode/counts/latencies/sample-time and
    // DirectInput pointer. In particular, destruction before init is not safe.
}

// BF2.exe 0x006D80E0
MouseDevice::~MouseDevice()
{
    raw_mouse::end();                                   // [CHOSEN, not recovered]
    if (m_device) {
        m_device->Unacquire();
        m_device->Release();
        m_device = 0;
    }
    if (m_directInput) {
        m_directInput->Release();
        m_directInput = 0;
    }
    // Native list destruction: peak queue first, then sample queue.
}

void MouseDevice::addRef() { ++m_refCount; }
int MouseDevice::getRef() { return m_refCount; }
// BF2.exe 0x006D86F0
int MouseDevice::release()
{
    const int count = --m_refCount;
    if (count == 0)
        delete this;
    return count;
}
// BF2.exe 0x006D6A40
void* MouseDevice::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase || iid == IID_IInputDevice || iid == IID_IAdvancedInputDevice)
        return const_cast<MouseDevice*>(this);
    return 0;
}
InputDeviceTypes MouseDevice::getType() const { return static_cast<InputDeviceTypes>(1); }
InputDeviceMode MouseDevice::getCooperativeMode() const { return m_mode; }

// BF2.exe 0x006D78C0
bool MouseDevice::setCooperativeMode(InputDeviceMode mode)
{
    const DWORD flags = mode ? DISCL_NONEXCLUSIVE | DISCL_BACKGROUND
                             : DISCL_EXCLUSIVE | DISCL_FOREGROUND;
    if (m_device->SetCooperativeLevel(GetFocus(), flags) != DI_OK)
        return setCooperativeModeForWindow(g_bf2Render->getWindow()->getHwnd(), mode);
    m_mode = mode;
    raw_mouse::setExclusive(mode == 0);                 // [CHOSEN, not recovered]
    return true;
}

// BF2.exe 0x006D7940
bool MouseDevice::setCooperativeModeForWindow(HWND window, InputDeviceMode mode)
{
    const DWORD flags = mode ? DISCL_NONEXCLUSIVE | DISCL_FOREGROUND
                             : DISCL_EXCLUSIVE | DISCL_FOREGROUND;
    if (m_device->SetCooperativeLevel(window, flags) != DI_OK)
        return false;
    m_mode = mode;
    return true;
}

// BF2.exe 0x006D7980
bool MouseDevice::activate()
{
    if (!m_device)
        return false;
    // [CHOSEN, not recovered] Raw input takes the place of the acquisition. A script of keys has neither.
    if (!m_active && raw_mouse::usable() && !inputscript::winInputScriptActive()
        && (raw_mouse::active() || raw_mouse::begin(m_mode == 0))) {
        m_active = true;
        return true;
    }
    if (!m_active) {
        m_active = m_device->Acquire() == DI_OK;
        // [TEMP] [CHOSEN, not recovered] BF2_INPUT_SCRIPT (Platform/Windows/WinInputScript.h): the
        // scripted feed counts as acquired without focus. [RETIRE-WHEN: client-test-automation-replaced]
        if (inputscript::winInputScriptActive()) {
            m_active = true;
            inputscript::winInputScriptClearMouseData();
        }
    }
    return true;                                        // also when Acquire fails
}

// BF2.exe 0x006D8090
bool MouseDevice::deActivate()
{
    if (!m_device)
        return false;
    if (m_active) {
        raw_mouse::end();                               // [CHOSEN, not recovered]
        m_device->Unacquire();
        m_active = false;
        m_samples.clear();                              // peak queue is retained
        m_buttons = m_previousButtons = 0;
        m_axes[0] = m_axes[1] = m_axes[2] = m_axes[3] = 0.0f;
    }
    return true;
}

// BF2.exe 0x006D8140
bool MouseDevice::isActive() const { return m_device && m_active; }
int MouseDevice::getNumAxes() const { return m_numAxes; }
int MouseDevice::getNumButtons() const { return m_numButtons; }
// BF2.exe 0x006D7A90
float MouseDevice::readAxis(InputDeviceAxes axis, bool) const
{
    return m_invertAxis[axis] ? -m_axes[axis] : m_axes[axis];
}
// BF2.exe 0x006D7A10
void MouseDevice::setInvertAxis(InputDeviceAxes axis, bool invert)
{
    if (axis <= m_numAxes) m_invertAxis[axis] = invert;
}
// BF2.exe 0x006D7A30
bool MouseDevice::getInvertAxis(InputDeviceAxes axis) const
{
    return axis <= m_numAxes ? m_invertAxis[axis] : false;
}
// BF2.exe 0x006D7A50
void MouseDevice::setAxisScale(InputDeviceAxes axis, float scale)
{
    if (axis <= m_numAxes) m_axisScale[axis] = scale;
}
// BF2.exe 0x006D7A70
float MouseDevice::getAxisScale(InputDeviceAxes axis) const
{
    return axis <= m_numAxes ? m_axisScale[axis] : 0.0f;
}
// These two entire shipped bodies are a ret8 and an x87 constant-zero return.
void MouseDevice::setAxisAdd(InputDeviceAxes, float) {}
float MouseDevice::getAxisAdd(InputDeviceAxes) const { return 0.0f; }

// BF2.exe 0x006D79B0
bool MouseDevice::buttonDown(InputDeviceButtons button) const
{
    return (m_buttons & button) != 0;
}
// BF2.exe 0x006D6B60
bool MouseDevice::buttonPressed(InputDeviceButtons button) const
{
    return (m_previousButtons & button) == 0 && (m_buttons & button) != 0;
}
// BF2.exe 0x006D6B80
bool MouseDevice::buttonReleased(InputDeviceButtons button) const
{
    return (m_previousButtons & button) != 0 && (m_buttons & button) == 0;
}
// BF2.exe 0x006D79D0
float MouseDevice::buttonPressedSampleLatency(InputDeviceButtons button) const
{
    for (unsigned int i = 0; i < 32; ++i)
        if ((1u << i) & button)
            return m_buttonLatency[i];
    return 0.0f;
}

// BF2.exe 0x006D7AB0
bool MouseDevice::getNextInput(InputDeviceAxes& axis, InputDeviceButtons& button,
                               InputDeviceKeys& key, bool& negative)
{
    for (unsigned int i = 0; i < m_numButtons; ++i) {
        const InputDeviceButtons candidate = static_cast<InputDeviceButtons>(1u << (i & 31));
        if (buttonPressed(candidate)) {
            axis = static_cast<InputDeviceAxes>(15);
            button = candidate;
            key = static_cast<InputDeviceKeys>(0);
            return true;                               // negative remains untouched
        }
    }
    for (int i = 0; i < m_numAxes; ++i) {
        const float magnitude = std::fabs(m_axes[i]);
        if (magnitude < 0.1f) {
            m_axisArmed[i] = true;
        } else if (m_axisArmed[i] && magnitude >= 0.45f) {
            m_axisArmed[i] = false;
            axis = static_cast<InputDeviceAxes>(i);
            button = static_cast<InputDeviceButtons>(0);
            key = static_cast<InputDeviceKeys>(0);
            negative = m_axes[i] < 0.0f;
            return true;
        }
    }
    return false;
}

// BF2.exe 0x006D8200
void MouseDevice::peakXYAxis(float& x, float& y)
{
    y = 0.0f;
    x = 0.0f;
    while (!m_peakSamples.empty()) {
        const DIDEVICEOBJECTDATA& event = m_peakSamples.front();
        if (event.dwSequence > m_lastSequence) {
            if (event.dwOfs == DIMOFS_X)
                x += static_cast<LONG>(event.dwData);
            else if (event.dwOfs == DIMOFS_Y)
                y += static_cast<LONG>(event.dwData);
        }
        m_peakSamples.pop_front();
    }
    IControlMap* map = static_cast<IControlMapManager*>(controlMapManager)->getActive();
    x = map->getAxisScale(static_cast<InputDeviceAxes>(0)) * x;
    x = map->getMouseSensitivity() * x;
    y = map->getAxisScale(static_cast<InputDeviceAxes>(1)) * y;
    y = map->getMouseSensitivity() * y;
    if (map->getInvertMouse())
        y = -y;
}

// BF2.exe 0x006D8300
void MouseDevice::updateSamples(float deltaTime)
{
    IControlMap* map = static_cast<IControlMapManager*>(controlMapManager)->getActive();
    m_axes[0] = m_axes[1] = m_axes[2] = 0.0f;             // fourth axis retained
    m_previousButtons = m_buttons;
    // PE retains the x87 product until fistp truncation. A float temporary
    // would round 0.01f * 1000 up to 10; the shipped result truncates to 9.
    m_sampleTime += static_cast<int>(static_cast<double>(deltaTime) * 1000.0);
    while (!m_samples.empty()) {
        const DIDEVICEOBJECTDATA& event = m_samples.front();
        if (event.dwTimeStamp >= m_sampleTime)
            break;                                     // equality waits for next sample
        const float age = static_cast<float>(m_pollTime - event.dwTimeStamp) * 0.001f;
        const float latency = age <= 0.033333335f ? age : 0.033333335f;
        // DIMOFS_X/Y/Z are FIELD_OFFSET(DIMOUSESTATE, lX/lY/lZ); offsetof gives the same
        // constants without the x64 C4644 macro-offsetof warning.
        switch (event.dwOfs) {
        case offsetof(DIMOUSESTATE, lX): m_axes[0] += static_cast<LONG>(event.dwData); break;
        case offsetof(DIMOUSESTATE, lY): m_axes[1] += static_cast<LONG>(event.dwData); break;
        case offsetof(DIMOUSESTATE, lZ): m_axes[2] += static_cast<LONG>(event.dwData); break;
        case DIMOFS_BUTTON0: case DIMOFS_BUTTON1: case DIMOFS_BUTTON2: case DIMOFS_BUTTON3:
        case DIMOFS_BUTTON4: case DIMOFS_BUTTON5: case DIMOFS_BUTTON6: case DIMOFS_BUTTON7: {
            const unsigned int index = event.dwOfs - DIMOFS_BUTTON0;
            const unsigned int mask = 1u << index;
            if (event.dwData & 0x80) {
                m_buttons |= mask;
                m_buttonLatency[index] = latency;
            } else {
                m_buttons &= ~mask;
            }
            break;
        }
        default: break;
        }
        m_lastSequence = event.dwSequence;              // including ignored offsets
        m_samples.pop_front();
    }
    for (int i = 0; i < 4; ++i)
        m_axes[i] = map->getAxisScale(static_cast<InputDeviceAxes>(i)) * m_axes[i];
}

// BF2.exe 0x006D8570
void MouseDevice::update(float deltaTime)
{
    if (!m_active || !m_device)
        return;
    if (deltaTime > 0.0f) {
        updateSamples(deltaTime);
        return;
    }
    const FramePollCollector frameCounts(m_samples);    // [CHOSEN, not recovered]
    if (m_peakSamples.size() > 256)
        m_peakSamples.clear();
    if (m_samples.size() > 256) {
        m_samples.clear();
        m_peakSamples.clear();
    }
    // [CHOSEN, not recovered] The player may change the source in a game.
    if (raw_mouse::usable() != raw_mouse::active() && !inputscript::winInputScriptActive()) {
        deActivate();
        activate();
    }
    if (raw_mouse::active()) {
        std::list<DIDEVICEOBJECTDATA> events;
        unsigned long polled = 0;
        if (!raw_mouse::take(events, polled)) {         // as DIERR_INPUTLOST below
            m_samples.clear();
            m_peakSamples.clear();
            m_buttons = m_previousButtons = 0;
            m_axes[0] = m_axes[1] = m_axes[2] = m_axes[3] = 0.0f;
        }
        m_sampleTime = m_pollTime;
        m_pollTime = polled;
        m_samples.insert(m_samples.end(), events.begin(), events.end());
        m_peakSamples.insert(m_peakSamples.end(), events.begin(), events.end());
        return;
    }
    DWORD count;
    HRESULT result;
    // [TEMP] [CHOSEN, not recovered] BF2_INPUT_SCRIPT: scripted device data replaces the real
    // device's. [RETIRE-WHEN: client-test-automation-replaced]
    if (inputscript::winInputScriptActive()) {
        count = inputscript::winInputScriptTakeMouseData(mouseEvents, 128);
        result = DI_OK;
    } else
    for (;;) {
        count = 128;
        result = m_device->GetDeviceData(sizeof(DIDEVICEOBJECTDATA), mouseEvents, &count, 0);
        if (result != DIERR_INPUTLOST)
            break;
        m_samples.clear();
        m_peakSamples.clear();
        m_buttons = m_previousButtons = 0;
        m_axes[0] = m_axes[1] = m_axes[2] = m_axes[3] = 0.0f;
        if (m_device->Acquire() != DI_OK)
            return;
    }
    if (result != DI_OK) {                              // buffer overflow also clears
        m_samples.clear();
        m_peakSamples.clear();
        m_buttons = m_previousButtons = 0;
        m_axes[0] = m_axes[1] = m_axes[2] = m_axes[3] = 0.0f;
    } else {
        m_sampleTime = m_pollTime;
        m_pollTime = GetTickCount();
        for (DWORD i = 0; i < count; ++i) {
            m_samples.push_back(mouseEvents[i]);
            m_peakSamples.push_back(mouseEvents[i]);
        }
    }
}

// BF2.exe 0x006D7BA0
bool MouseDevice::initDirectInput()
{
    const HRESULT result = DirectInput8Create(GetModuleHandleA(0), 0x800,
        IID_IDirectInput8A, reinterpret_cast<void**>(&m_directInput), 0);
    if (result == DI_OK)
        return true;
    switch (result) {
    case DIERR_BETADIRECTINPUTVERSION:
        Debug(DebugTypeError, mouseSource, 46, "") << "InputDeviceBase error betaversion";
        break;
    case DIERR_INVALIDPARAM:
        Debug(DebugTypeError, mouseSource, 49, "") << "InputDeviceBase error invalid param";
        break;
    case DIERR_OLDDIRECTINPUTVERSION:
        Debug(DebugTypeError, mouseSource, 52, "") << "InputDeviceBase error oldversion";
        break;
    case DIERR_OUTOFMEMORY:
        Debug(DebugTypeError, mouseSource, 55, "") << "InputDeviceBase error out of memory";
        break;
    default:
        Debug(DebugTypeError, mouseSource, 59, "") << "InputDeviceBase error other error " << result;
        break;
    }
    return false;
}

// BF2.exe 0x006D7EE0
bool MouseDevice::init()
{
    if (!inputDeviceManager)
        return false;
    if (!initDirectInput()) {
        Debug(DebugTypeError, mouseSource, 127, "") << "init failed";
        return false;
    }
    if (m_directInput->CreateDevice(GUID_SysMouse, &m_device, 0) != DI_OK)
        return false;
    DIDEVCAPS capabilities;
    capabilities.dwSize = sizeof(capabilities);
    m_device->GetCapabilities(&capabilities);            // return deliberately ignored
    m_numButtons = capabilities.dwButtons;
    m_numAxes = capabilities.dwAxes;
    if (m_device->SetDataFormat(&c_dfDIMouse2) != DI_OK)
        return false;
    DIPROPDWORD bufferSize;
    bufferSize.diph.dwSize = sizeof(bufferSize);
    bufferSize.diph.dwHeaderSize = sizeof(bufferSize.diph);
    bufferSize.diph.dwObj = 0;
    bufferSize.diph.dwHow = DIPH_DEVICE;
    bufferSize.dwData = 128;
    if (m_device->SetProperty(DIPROP_BUFFERSIZE, &bufferSize.diph) < 0)
        Debug(DebugTypeError, mouseSource, 172, "") << "Failed to init buffered mode";
    return setCooperativeMode(static_cast<InputDeviceMode>(0)) != false;
}

} } }
#endif
