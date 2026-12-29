#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// [INFERRED] split in the attested BF2HudManager.cpp family. Complete653-byte
// PE752B00 and its helpers read. Filters stay separate.
#include "BF2HudManager.h"
#include "OwnWheel.h"
#include "../Game/Vision/VisionEngine.h"
#include "HudWidescreen.h"
#if !defined(_MSC_VER) || !defined(_M_IX86)
#include "../Math/PortableX87.h"
#endif
#if !DEDICATED
#include "Ref2System.h"
#include "../External/BFMeme/Pointer.h"
#include "../External/BFMeme/Style.h"
#include "../IO/Input/Input.h"
#include "../IO/Input/MouseFrameCounts.h"      // [CHOSEN, not recovered]
#include "HudPointerSettings.h"
#include <chrono>
namespace dice { namespace hfe { namespace io { extern IBase* inputDeviceManager; extern IBase* controlMapManager; } } }
namespace dice { namespace hfe { namespace hud {
namespace {
float centeredInputOrigin(float origin, float dimension)
{
#if defined(_WIN32) && (!defined(_MSC_VER) || !defined(BF2X87_CLIENT_FLOAT))
    const float half = 0.5f;
#if defined(_M_IX86)
    float result;
    __asm {
        fld dimension
        fmul half
        fsubr origin
        fstp result
    }
    return result;
#else
    // [CHOSEN, not recovered] Legacy Windows fallback (MinGW, and MSVC native clients with explicit extended opt-in).
    return static_cast<float>(origin - static_cast<double>(dimension) * half);
#endif
#else
// [CHOSEN, not recovered] Apply the shared client numeric policy (docs/macos-port.md).
    const float half = 0.5f;
    float result;
    // [CHOSEN, not recovered] Preserve x87 extended centering before float store.
    result = bf2x87::center(origin, dimension);
    return result;
#endif
}

void moveInputPointer(float* position, float x, float y, int sensitivity,
                      bool absolute, float width, float height)
{
#if defined(_WIN32) && (!defined(_MSC_VER) || !defined(BF2X87_CLIENT_FLOAT))
    const float half = 0.5f;
    if (absolute) {
#if defined(_M_IX86)
        __asm {
            mov eax, position
            fld x
            fmul width
            fmul half
            fstp dword ptr [eax]
            fld y
            fmul height
            fmul half
            fstp dword ptr [eax+4]
        }
#else
        // [CHOSEN, not recovered] Legacy Windows fallback (MinGW, and MSVC native clients with explicit extended opt-in).
        position[0] = static_cast<float>(static_cast<double>(x) * width * half);
        position[1] = static_cast<float>(static_cast<double>(y) * height * half);
#endif
    } else {
        // fild preserves all bits of the signed sensitivity until multiplication.
#if defined(_M_IX86)
        __asm {
            mov eax, position
            fild sensitivity
            fld x
            fmul st(0), st(1)
            fadd dword ptr [eax]
            fstp dword ptr [eax]
            fmul y
            fadd dword ptr [eax+4]
            fstp dword ptr [eax+4]
        }
#else
        // [CHOSEN, not recovered] Legacy Windows fallback (MinGW, and MSVC native clients with explicit extended opt-in); the int is
        // exact in double, its product with a float is rounded to 53 bits.
        const double scale = sensitivity;
        position[0] = static_cast<float>(x * scale + position[0]);
        position[1] = static_cast<float>(scale * y + position[1]);
#endif
    }
#else
// [CHOSEN, not recovered] Apply the shared client numeric policy (docs/macos-port.md).
    const float half = 0.5f;
    if (absolute) {
        // [CHOSEN, not recovered] Preserve x87 absolute scaled float stores.
        bf2x87::movePointer(position, x, y, sensitivity, true, width, height);
    } else {
        // fild preserves all bits of the signed sensitivity until multiplication.
        // [CHOSEN, not recovered] Preserve x87 signed integer sensitivity before multiply/add.
        bf2x87::movePointer(position, x, y, sensitivity, false, width, height);
    }
#endif
}

void clampInputCoordinate(float& value, float origin, float extent)
{
#if defined(_WIN32) && (!defined(_MSC_VER) || !defined(BF2X87_CLIENT_FLOAT))
    // Keep the unrounded upper-bound sum and the shipped unordered comparisons.
#if defined(_M_IX86)
    __asm {
        mov edx, value
        fld dword ptr [edx]
        fcomp origin
        fnstsw ax
        test ah, 5
        jp upper_bound
        mov eax, origin
        mov [edx], eax
        jmp clamp_done
    upper_bound:
        fld extent
        fadd origin
        fcom dword ptr [edx]
        fnstsw ax
        test ah, 5
        jp upper_unchanged
        fstp dword ptr [edx]
        jmp clamp_done
    upper_unchanged:
        fstp st(0)
    clamp_done:
    }
#else
    // [CHOSEN, not recovered] Legacy Windows fallback (MinGW, and MSVC native clients with explicit extended opt-in).
    // Only an ordered value below the origin is raised (raw copy); otherwise only an ordered
    // unrounded upper bound below the value lowers it. Unordered compares change nothing.
    if (value < origin) {
        value = origin;
    } else {
        const double upper = static_cast<double>(extent) + origin;
        if (upper < value) value = static_cast<float>(upper);
    }
#endif
#else
// [CHOSEN, not recovered] Apply the shared client numeric policy (docs/macos-port.md).
    // Keep the unrounded upper-bound sum and the shipped unordered comparisons.
    // [CHOSEN, not recovered] Preserve x87 ordered clamps with retained upper sum.
    bf2x87::clampCoordinate(value, origin, extent);
#endif
}

// An active Falcon gives absolute pointer positions.
bool absolutePointerDevice()
{
    return static_cast<io::IInputDeviceManager*>(io::inputDeviceManager)
            ->getInputDevice(io::IDFFalcon)
        && static_cast<io::IInputDeviceManager*>(io::inputDeviceManager)
            ->getInputDevice(io::IDFFalcon)->isActive();
}

// [CHOSEN, not recovered] True while movePointerForFrame applies the mouse movement instead of the tick.
bool frameOwnsPointer()
{
    return hud_pointer::settings().perFrame && io::mouseframe::hasSource() && !absolutePointerDevice();
}

// [CHOSEN, not recovered] The tick input does not say which device moved the look axes. It is taken
// to be the mouse while mouse counts wait for this frame or arrived shortly before. Otherwise it is
// another mapping (game controller, keys), which the tick keeps applying.
std::chrono::steady_clock::time_point lastMouseCounts;

bool tickMovementIsMouse()
{
    const io::mouseframe::State& frame = io::mouseframe::state();
    return frame.x != 0 || frame.y != 0
        || std::chrono::steady_clock::now() - lastMouseCounts < std::chrono::milliseconds(250);
}
}

// BF2.exe 0x00752B00
void BF2HudManager::handleGameInput(float /*delta*/, io::GameInput& input)
{
    if (!ref2System) return;
    ref2System->refreshHudLayout();
    ref2System->setInput(input, 0);
    if (!m_field258) return;
    float y = (input.mappingFlags & 0x200000u) ? input.inputs[21] : 0.0f;
    float x = (input.mappingFlags & 0x100000u) ? input.inputs[20] : 0.0f;
    // [CHOSEN, not recovered] The tick still clamps and publishes the pointer, without applying the
    // mouse a second time.
    if (frameOwnsPointer() && tickMovementIsMouse()) {
        x = 0.0f;
        y = 0.0f;
    }
    movePointer(x, y);
}

// [CHOSEN, not recovered] Converts the frame's mouse counts the way the tick path does: the active
// map's axis scale (MouseDevice::updateSamples), then the game map's inversion, sensitivity and
// yaw/pitch ratio (ControlMap::axisToAxis). With openbf2.hud.pointer.screenPixels the axis scale is
// replaced by the value that makes the pointer sensitivity move one screen pixel per count.
void BF2HudManager::movePointerForFrame(bool inputOpen)
{
    long countX = 0, countY = 0;
    io::mouseframe::take(countX, countY);          // always taken, so nothing piles up while closed
    if (countX != 0 || countY != 0)
        lastMouseCounts = std::chrono::steady_clock::now();
    if (inputOpen && ownWheel().moves) ownWheel().moves(countX, countY);        // docs/orders.md
    if (inputOpen) vision::moves(countX, countY);                               // docs/visions.md
    if (!inputOpen || !ref2System || !m_field258 || !frameOwnsPointer()) return;
    if (countX == 0 && countY == 0) return;
    io::IControlMapManager* const maps = static_cast<io::IControlMapManager*>(io::controlMapManager);
    io::IControlMap* const active = maps->getActive();
    io::IControlMap* const game = maps->getControlMap("defaultGameControlMap");
    if (!active || !game) return;
    float scaleX = active->getAxisScale(io::IDAxis_0);
    float scaleY = active->getAxisScale(io::IDAxis_1);
    if (hud_pointer::settings().screenPixels && m_field180 != 0) {
        const float unitsPerPixel = ref2System->hudUnitsPerScreenPixel();
        if (unitsPerPixel > 0.0f)       // unknown sizes keep the retail travel
            scaleX = scaleY = unitsPerPixel / static_cast<float>(m_field180);
    }
    float x = scaleX * static_cast<float>(countX);
    float y = scaleY * static_cast<float>(countY);
    x *= game->getMouseSensitivity();
    y *= game->getMouseSensitivity();
    const float yaw = game->getYawFactor(), pitch = game->getPitchFactor();
    if (yaw > pitch) x *= yaw / pitch;
    if (pitch > yaw) y *= pitch / yaw;
    if (game->getInvertMouse()) y = -y;
    if (!game->axisExists(io::GIMouseLookX)) x = 0.0f;
    if (!game->axisExists(io::GIMouseLookY)) y = 0.0f;
    x *= hud_pointer::settings().speed;            // openbf2.hud.pointer.speed
    y *= hud_pointer::settings().speed;
    movePointer(x, y);
}

void BF2HudManager::movePointer(float x, float y)
{
    int sensitivity = m_field180;
    meme::Rect bounds = {-400.0f, -300.0f, 800.0f, 600.0f, 0.0f};
    // [CHOSEN, not recovered] Issue #33: the pointer may reach both widened screen edges.
    bounds.width = widescreen::width(ref2System);
    bounds.x = -0.5f * bounds.width;
    // Do not cache getMode: every comparison is a separate retail virtual call.
    if (getMode() == 3 || getMode() == 4 || getMode() == 5 || getMode() == 7
            || getMode() == 8 || getMode() == 30 || getMode() == 31) {
        bounds.width = m_field200;
        bounds.height = m_field204;
        bounds.x = centeredInputOrigin(m_field208, ref2System->getWidth());
        bounds.y = centeredInputOrigin(m_field20c, ref2System->getHeight());
        sensitivity = m_field17c;
    } else if (getMode() == 6) {
        bounds.width = m_field218;
        bounds.height = m_field21c;
        bounds.x = centeredInputOrigin(m_field220, ref2System->getWidth());
        bounds.y = centeredInputOrigin(m_field224, ref2System->getHeight());
        sensitivity = m_field17c;
    }
    float* position = ref2System->getPointerPosition();
    const bool absolute = absolutePointerDevice();
    moveInputPointer(position, x, y, sensitivity, absolute, bounds.width, bounds.height);
    clampInputCoordinate(position[0], bounds.x, bounds.width);
    clampInputCoordinate(position[1], bounds.y, bounds.height);
    const float pointerX = position[0], pointerY = position[1];
    auto* pointer = static_cast<meme::Pointer*>(ref2System->getPointerObject());
    meme::positionPointer(ref2System, pointer, pointerX, pointerY);
}
} } }
#endif
