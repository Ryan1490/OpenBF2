// [CHOSEN, not recovered] See ViewField.h. Client images only; the dedicated server compiles this file empty.
#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "ViewField.h"

#include "../../Core/Ids.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IPlayerControlObjectTemplate.h"

#include "../../Core/System.h"

#include <algorithm>
#include <cmath>

namespace dice {
namespace hfe {

extern System* g_system;

namespace viewfield {

namespace {

float s_share[PlaceCount] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
float s_pace = 1.0f, s_look = 1.0f;
int   s_notches = 0;
float s_zoom = 1.0f, s_wanted = 1.0f, s_close = 0.4f;       // now, on the way to, and what the button is for
bool  s_glides = false;
double s_zoomedAt = 0.0;

float within(float value, float low, float high) { return value >= low && value <= high ? value : 1.0f; }

Place placeOf(world::IPlayer& player)
{
    world::IObject* const vehicle = player.getVehicle();
    if (!player.getIsAlive() || !vehicle)
        return FreeCamera;
    if (vehicle == player.getDefaultVehicle())
        return OnFoot;
    // A gunner's seat says nothing of what carries it.
    const world::IObject* const whole = world::getRootParent(vehicle);
    const world::IObjectTemplate* const made = whole ? whole->getTemplate() : 0;
    const world::IPlayerControlObjectTemplate* const seat = made ? static_cast<const world::IPlayerControlObjectTemplate*>(
        made->queryInterface(world::IID_IPlayerControlObjectTemplate)) : 0;
    const int kind = seat ? static_cast<int>(seat->getVehicleCategory()) : 0;
    return kind == 1 ? AtSea : kind == 2 ? InPlane : kind == 3 ? InHelicopter : OnLand;
}

} // anonymous namespace

float share(Place place) { return s_share[place]; }
void setShare(Place place, float value) { s_share[place] = within(value, kNarrowest, 1.0f); }

float seen(world::IPlayer& player, float now)
{
    const bool nothing = std::all_of(s_share, s_share + PlaceCount, [](float part) { return part >= 1.0f; }) && s_zoom >= 1.0f && s_wanted >= 1.0f;
    if (nothing || player.getOverheadCameraEnabled())
        return now;                         // the commander's view has a height, not a field
    const Place place = placeOf(player);
    const double time = g_system ? g_system->getWallClockTime() : 0.0;
    const float passed = static_cast<float>((std::max)(0.0, (std::min)(0.1, time - s_zoomedAt)));
    s_zoomedAt = time;
    s_zoom += (s_wanted - s_zoom) * (1.0f - std::exp(-9.0f * passed));
    if (std::fabs(s_zoom - s_wanted) < 0.002f)
        s_zoom = s_wanted;
    const world::ICameraObject* const camera = player.getCamera();
    return camera ? narrowed(now, camera->getActiveFOV(), s_share[place] * (place == FreeCamera ? s_zoom : 1.0f)) : now;
}

float pace() { return s_pace; }
void setPace(float value) { s_pace = within(value, 0.1f, 10.0f); }
float look() { return s_look; }
void setLook(float value) { s_look = within(value, 0.1f, 5.0f); }

void roll(int notches)
{
    s_notches += notches;
    while (s_notches > 0 && s_pace * std::pow(1.25f, static_cast<float>(s_notches)) > 12.0f)
        --s_notches;
    while (s_notches < 0 && s_pace * std::pow(1.25f, static_cast<float>(s_notches)) < 0.05f)
        ++s_notches;
}

float flown() { return (std::max)(0.05f, (std::min)(10.0f, s_pace * std::pow(1.25f, static_cast<float>(s_notches)))); }

void closer(bool held, int notches)
{
    if (held && notches)
        s_close = (std::max)(0.08f, (std::min)(0.9f, s_close * std::pow(0.85f, static_cast<float>(notches))));
    s_wanted = held ? s_close : 1.0f;
}

float zoomed() { return s_zoom; }
void  glide(bool on) { s_glides = on; }
bool  glides() { return s_glides; }

void begins()
{
    s_notches = 0;
    s_zoom = s_wanted = 1.0f;
}

} // namespace viewfield
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
