// [CHOSEN, not recovered] See CameraSound.h.
#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "CameraSound.h"
#include "SpawnCamera.h"
#include "../GraphicsSettingsEngine.h"
#include "../Main/ViewNow.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../../Core/FrameClock.h"
#include "../../Core/Ids.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Sound/NullSound.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace dice {
namespace hfe {
namespace camerasound {

namespace {

int   s_volume = 70;
float s_level = 1.0f;                       // of the whole, as it was set here last
bool  s_away = false;                       // the ear is on a camera

// FrameTime.log says where it is (BF2_FRAME_LOG).
void tell(bool away)
{
    if (away == s_away)
        return;
    s_away = away;
    const Mat4* const there = ear();
    world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    world::IObject* const body = self ? self->getVehicle() : 0;
    char text[120] = "the ear is his own again";
    if (there && body)
    {
        const Vec3& place = body->getAbsolutePosition();
        std::snprintf(text, sizeof text, "the ear is on a camera, %.0f m from him, whole %.2f, dull %.2f", std::hypot(there->m[12] - place.x, there->m[14] - place.z), 0.01f * s_volume, dull());
    }
    frameclock::mark(text);
}

} // anonymous namespace

const Mat4* ear() { return spawncamera::mate() >= 0 && viewnow::sight().known ? &viewnow::sight().camera : 0; }

world::IObject* aboard()
{
    world::IPlayer* const mate = ear() && world::playerManager ? world::playerManager->getPlayerFromId(spawncamera::mate()) : 0;
    world::IObject* const seat = mate ? mate->getVehicle() : 0;
    return seat && seat->getTemplate() && seat->getTemplate()->getClassID() != world::CID_SoldierTemplate ? world::getRootParent(seat) : 0;
}

// As much as the picture is one of a camera, so is the sound.
float dull()
{
    if (!ear())
        return 0.0f;
    static const int s_look = graphics::settingNamed("camera.look");
    const std::string look = graphics::value(s_look);
    return look == "none" ? 0.0f : look == "low" ? 0.25f : 0.5f;
}

// The game sets the whole to 1, and to 0 while its window is not in front: that is left alone.
void level(ISoundEngine& engine)
{
    tell(ear() != 0);
    const float wanted = ear() ? 0.01f * s_volume : 1.0f, now = engine.getMasterVolume();
    if (now != wanted && now != s_level && now != 1.0f)
        return;
    if (now != wanted)
        engine.setMasterVolume(wanted);
    s_level = wanted;
}

int  volume() { return s_volume; }
void setVolume(int percent) { s_volume = (std::max)(0, (std::min)(100, percent)); }

} // namespace camerasound
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
