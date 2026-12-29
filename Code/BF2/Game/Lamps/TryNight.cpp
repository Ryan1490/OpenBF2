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
    { "LightManager.skyColor", "0.12/0.15/0.23" }, { "LightManager.ambientColor", "0.09/0.10/0.14" }, { "LightManager.sunColor", "0.11/0.14/0.21" }, { "LightManager.sunSpecColor", "0.10/0.12/0.17" },
    { "terrain.sunColor", "0.15/0.18/0.27" }, { "terrain.GIColor", "0.11/0.13/0.20" }, { "LightManager.staticSunColor", "0.11/0.14/0.22" }, { "LightManager.staticSpecularColor", "0.10/0.11/0.14" },
    { "LightManager.staticSkyColor", "0.10/0.12/0.18" }, { "LightManager.effectSunColor", "0.14/0.16/0.22" }, { "LightManager.effectShadowColor", "0.05/0.06/0.09" },
    { "LightManager.treeAmbientColor", "0.06/0.08/0.12" }, { "LightManager.treeSunColor", "0.11/0.12/0.17" }, { "LightManager.treeSkyColor", "0.10/0.12/0.18" }, { "renderer.fogColor", "11/14/22" },
    { "SkyDome.lightingColor", "1/0.97/0.88" }, { "SkyDome.lightingBlend", "-0.9" } };          // what a flash of lightning adds to the sky, taken from it instead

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
