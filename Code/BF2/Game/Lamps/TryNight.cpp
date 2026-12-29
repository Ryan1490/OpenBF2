// [CHOSEN, not recovered] See TryNight.h.
#include "TryNight.h"

#if !DEDICATED

#include "../../Core/ConsoleObject.h"
#include "../../Core/ConsoleObjects.h"

#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace lamps {

namespace {

// The lines of a Sky.con, as somebody would write them for a clear night with a moon.
const char* const kNight[][2] = {
    { "LightManager.skyColor", "0.06/0.08/0.12" }, { "LightManager.ambientColor", "0.05/0.05/0.07" }, { "LightManager.sunColor", "0.05/0.06/0.09" }, { "LightManager.sunSpecColor", "0.05/0.06/0.08" },
    { "terrain.sunColor", "0.07/0.08/0.12" }, { "terrain.GIColor", "0.05/0.06/0.09" }, { "LightManager.staticSunColor", "0.05/0.065/0.10" }, { "LightManager.staticSpecularColor", "0.05/0.05/0.06" },
    { "LightManager.staticSkyColor", "0.05/0.06/0.085" }, { "LightManager.effectSunColor", "0.08/0.09/0.12" }, { "LightManager.effectShadowColor", "0.02/0.03/0.05" },
    { "LightManager.treeAmbientColor", "0.03/0.04/0.06" }, { "LightManager.treeSunColor", "0.05/0.05/0.07" }, { "LightManager.treeSkyColor", "0.05/0.06/0.085" }, { "renderer.fogColor", "6/8/13" },
    { "SkyDome.lightingColor", "1/0.97/0.88" }, { "SkyDome.lightingBlend", "-0.95" } };         // what a flash of lightning adds to the sky, taken from it instead

std::map<std::string, std::string> s_day;               // what the level said, as long as a night is tried

ConsoleObject* property(const char* target)
{
    const char* const dot = std::strchr(target, '.');
    return dot && mainConsoleObjects ? mainConsoleObjects->getConsoleObject(std::string(target, dot), std::string(dot + 1)) : 0;
}

void write(const char* target, const std::string& value)
{
    std::string argument = value;
    if (ConsoleObject* const object = value.empty() ? 0 : property(target))
        object->execute(&argument, 1);
}

} // namespace

std::string tryNight(bool on)
{
    if (on == nightIsTried())
        return std::string();
    if (!on)
    {
        for (const auto& line : kNight) write(line[0], s_day[line[0]]);
        s_day.clear();
        return std::string();
    }
    for (const auto& line : kNight)
        if (ConsoleObject* const object = property(line[0]))
            s_day[line[0]] = object->execute(0, 0);
    if (s_day.empty())
        return "there is no level";
    for (const auto& line : kNight) write(line[0], line[1]);
    return std::string();
}

bool nightIsTried() { return !s_day.empty(); }
void nightGone() { s_day.clear(); }

} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
