// [CHOSEN, not recovered] See CameraSound.h.
#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "CameraSound.h"
#include "SpawnCamera.h"
#include "../Command/CommandEngine.h"
#include "../Music/AmbienceEngine.h"
#include "../GraphicsSettingsEngine.h"
#include "../Main/ViewNow.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../../Core/FrameClock.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Sound/NullSound.h"
#include "../../Sound/SoundEngine/SoundCategory.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace dice {
namespace hfe {
namespace camerasound {

namespace {

int   s_volume = 70;
int   s_waitVolume = 15;
bool  s_waits = false;                      // he is dead, and before the page that asks where he comes in
float s_wait = 0.0f;                        // how far that has gone: it grows quiet in a moment, and comes back as he is in
double s_waitAt = 0.0;
float s_level = -1.0f;                      // as it was told to the engine last; -1: the ear is his own
int   s_told = 70;                          // the volume that FrameTime.log knows of
bool  s_away = false;                       // the ear is on a camera

// FrameTime.log says where it is (BF2_FRAME_LOG).
void tell(bool away)
{
    if (away == s_away)
        return;
    s_away = away;
    s_told = s_volume;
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

// Of the live view from above it is over the middle of the picture, and the lower the nearer he looks: from where the camera stands, 160 metres up, nothing would be heard.
const Mat4* ear()
{
    static Mat4 s_above;
    if (spawncamera::hearsBelow(s_above))
        return &s_above;
    return spawncamera::mate() >= 0 && viewnow::sight().known ? &viewnow::sight().camera : 0;
}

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
        return 0.45f * s_wait;
    static const int s_look = graphics::settingNamed("camera.look");
    const std::string look = graphics::value(s_look);
    return look == "none" ? 0.0f : look == "low" ? 0.25f : 0.5f;
}

// The engine asks for it with every sound (SoundCategory.h, throughCamera). Not the volume of the whole: the main loop sets that anew for every frame, to 1, or to 0
// while the window is not in front, and his radio goes by it too. Told again while the ear is away, for the engine may have been started anew since. The sound of a
// camera comes over the satellite dish as its picture does, and drops out where that is torn.
void level(ISoundEngine& engine)
{
    const bool away = ear() != 0;
    tell(away);
    const double time = g_system->getExactTime();
    const float step = static_cast<float>((std::max)(0.0, (std::min)(0.1, time - s_waitAt)));
    s_waitAt = time;
    s_wait = (std::max)(0.0f, (std::min)(1.0f, s_wait + (s_waits && !away ? step / 1.2f : -step / 0.5f)));
    const float still = 1.0f - s_wait * s_wait * (3.0f - 2.0f * s_wait) * (1.0f - 0.01f * s_waitVolume * (ambience::plays() ? ambience::battle() : 1.0f));
    const float wanted = away ? 0.01f * s_volume * soundmix::throughTorn(command::torn(command::state()), time) : s_wait > 0.0f ? still : -1.0f;
    if (!away && wanted == s_level)
        return;
    if (s_told != s_volume)
        frameclock::mark(("the camera is as loud as " + std::to_string(s_volume) + " %").c_str());
    s_told = s_volume;
    s_level = wanted;
    engine.setProperty("camera-level", wanted);
}

void waits(bool on) { s_waits = on; }
int  waitVolume() { return s_waitVolume; }
void setWaitVolume(int percent) { s_waitVolume = (std::max)(0, (std::min)(100, percent)); }

int  volume() { return s_volume; }
void setVolume(int percent) { s_volume = (std::max)(0, (std::min)(100, percent)); }

} // namespace camerasound
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
