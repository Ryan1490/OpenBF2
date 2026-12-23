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

#include <algorithm>

namespace dice {
namespace hfe {
namespace viewfield {

namespace {

float s_share[PlaceCount] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
float s_pace = 1.0f, s_look = 1.0f;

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
    if (std::all_of(s_share, s_share + PlaceCount, [](float part) { return part >= 1.0f; }) || player.getOverheadCameraEnabled())
        return now;                         // the commander's view has a height, not a field
    const world::ICameraObject* const camera = player.getCamera();
    return camera ? narrowed(now, camera->getActiveFOV(), s_share[placeOf(player)]) : now;
}

float pace() { return s_pace; }
void setPace(float value) { s_pace = within(value, 0.1f, 10.0f); }
float look() { return s_look; }
void setLook(float value) { s_look = within(value, 0.1f, 5.0f); }

} // namespace viewfield
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
