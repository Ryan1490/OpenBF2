// [CHOSEN, not recovered] docs/weather.md
#if !DEDICATED

#include "WeatherEffects.h"

#include "WeatherEngine.h"
#include "WeatherGround.h"

#include "../GameLogic/GameLogicCollision.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/Fx/EffectBundle.h"
#include "../../Core/Ids.h"
#include "../../Core/WeakPtr.h"
#include "../../Math/Mat4.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace weather {
namespace effects {

namespace {

struct Playing
{
    std::string name;
    float height;
    WeakPtr<world::IObject> object;     // the level, a restart or its own end may take it
    float wanted;
    bool  on, missing;

    Playing() : height(0.0f), wanted(0.0f), on(false), missing(false) {}
};
std::vector<Playing> s_playing;

void want(const Weather& weather, Kind kind, float share)
{
    const Look* const look = share > 0.02f ? file().lookOf(kinds(), kind) : 0;
    for (size_t i = 0; look && i < look->effects.size(); ++i)
    {
        std::vector<Playing>::iterator there = std::find_if(s_playing.begin(), s_playing.end(), [&](const Playing& one) {
            return one.name == look->effects[i].effect;
        });
        if (there == s_playing.end())
        {
            s_playing.push_back(Playing());
            there = s_playing.end() - 1;
            there->name = look->effects[i].effect;
            there->height = look->effects[i].height;
        }
        there->wanted = (std::min)(1.0f, there->wanted + share);
    }
}

world::EffectBundle* made(Playing& playing)
{
    if (playing.missing)
        return 0;
    if (world::IObject* const there = playing.object.get())
        return static_cast<world::EffectBundle*>(there);
    playing.on = false;
    world::IObjectTemplate* const objectTemplate = world::objectTemplateManager->getTemplate(playing.name);
    const int id = objectTemplate ? objectTemplate->getClassID() : 0;
    world::IObject* const object = id == world::CID_EffectBundleTemplate ? objectTemplate->createObject() : 0;
    if (!object)
    {
        playing.missing = true;
        std::fprintf(stderr, "Weather: weather.txt, this level has no EffectBundle %s\n", playing.name.c_str());
        std::fflush(stderr);
        return 0;
    }
    world::EffectBundle* const effect = static_cast<world::EffectBundle*>(object);
    effect->overRideTimeToLive(true);
    effect->init();
    playing.object = effect->getWeakPtr();
    return effect;
}

double s_until = -1.0;                  // the lightning up to then has been looked at

void struck(const Weather& weather, float half, float area)
{
    const double now = weather.now();
    if (s_until < 0.0 || now < s_until || now - s_until > 5.0)
        s_until = now;                  // the clock has been set
    static std::vector<Strike> strikes;
    strikes.clear();
    weather.strikes(s_until, now, strikes);
    s_until = now;
    for (const Strike& one : strikes)
    {
        const float x = one.x * area, z = one.z * area;
        const Kind kind = weather.changeAt(half > 0.0f ? x / half : 0.0f, half > 0.0f ? z / half : 0.0f) < 0.5f ? weather.state().last
                                                                                                               : weather.state().kind;
        const Look* const look = one.inside ? 0 : file().lookOf(kinds(), kind);
        if (!look || look->strike.empty())
            continue;
        world::IObjectTemplate* const objectTemplate = world::objectTemplateManager->getTemplate(look->strike);
        if (!objectTemplate || objectTemplate->getClassID() != world::CID_EffectBundleTemplate)
        {
            static std::string said;
            if (said != look->strike)
                std::fprintf(stderr, "Weather: weather.txt, this level has no EffectBundle %s\n", look->strike.c_str());
            std::fflush(stderr);
            said = look->strike;
            continue;
        }
        // On a roof, if there is one.
        const Vec3 from = { x, 2000.0f, z }, way = { 0.0f, -4000.0f, 0.0f };
        float down = 0.0f;
        bool metal = false;
        if (lineIsOpen(from, way, down, metal))
            continue;
        Mat4 place = Mat4::getIdentity();
        place.m[12] = x;
        place.m[13] = from.y - down;
        place.m[14] = z;
        world::GameLogicCollision::playCollisionEffect(objectTemplate, place);
    }
}

} // namespace

void step(const Weather& weather, float half, float area)
{
    for (Playing& one : s_playing)
        one.wanted = 0.0f;
    if (!world::objectManager || !world::objectTemplateManager)
        return;
    Mat4 camera = Mat4::getIdentity();
    world::objectManager->getCameraInfo(&camera, 0, 0);
    const Vec3 at = { camera.m[12], camera.m[13], camera.m[14] };
    if (weather.active())
    {
        const float share = half > 0.0f ? weather.changeAt(at.x / half, at.z / half) : weather.change();
        want(weather, weather.state().last, 1.0f - share);
        want(weather, weather.state().kind, share);
        if (area > 0.0f)
            struck(weather, half, area);
    }
    for (Playing& one : s_playing)
    {
        if (one.wanted <= 0.0f && !one.on)
            continue;
        world::EffectBundle* const effect = made(one);
        if (!effect)
            continue;
        const Vec3 place = { at.x, at.y + one.height, at.z };
        effect->setAbsolutePosition(place);
        const bool on = one.wanted > 0.0f && openAbove(at);     // not under a roof, as the rain
        if (on)
            effect->setAlphaIntensityForAllEffects(one.wanted);
        if (on != one.on)
        {
            one.on = on;
            effect->handleMessage(static_cast<world::TemplateMessage>(on ? 0 : 1), 0, false);
        }
    }
}

void levelEnds()                        // its objects go with it
{
    s_playing.clear();
    s_until = -1.0;
}

} // namespace effects
} // namespace weather
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
