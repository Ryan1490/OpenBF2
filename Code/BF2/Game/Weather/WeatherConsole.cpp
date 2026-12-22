// [CHOSEN, not recovered] Console commands openbf2.weather.* (docs/weather.md). Not recovered Battlefield 2 1.50 commands.
// Both images: a dedicated server takes them from its settings, its own console, Python and remote administration. On somebody
// else's server they change nothing, whoever types them.

#include "../../Core/ConsoleObjectMacro.h"

#include "WeatherEngine.h"
#include "../../IO/Console/Console.h"

#include <string>

namespace dice {
namespace hfe {
namespace weather {

namespace {

const char* const kTag = "openbf2.weather.console";

void answer(const std::string& text)
{
    if (!text.empty() && io::mainConsole)
        io::mainConsole->output(text + "\n");
}

void toMode(const std::string& value)       { answer(setMode(value)); }
void toKind(const std::string& value)       { answer(setKind(value)); }
void toClimate(const std::string& value)    { answer(setClimate(value)); }
void toSeed(int value)                      { answer(setSeed(value)); }
void toChangeTime(float value)              { answer(setChangeTime(value)); }
void toLight(int value)                     { answer(setLight(value)); }
void toRestarts(bool value)                 { answer(setRestarts(value)); }

std::string callIn(const std::string& kind, float seconds) { return call(kind, seconds); }
std::string callNow(const std::string& kind)               { return call(kind, 0.0f); }
struct Call
{
    std::string operator()(const std::string& kind) const { return callNow(kind); }
    std::string operator()(const std::string& kind, float seconds) const { return callIn(kind, seconds); }
};
const Call kCall;
std::string stopIn(float seconds) { return stop(seconds); }

} // namespace

// Access 1, so the typed in-game console can use them too.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.weather.mode original|fixed|dynamic: the map's own weather (the default), one kind, or what the climate brings.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.mode", std::string, true, settings().mode, toMode, kTag)
// openbf2.weather.kind <kind>: that of the mode "fixed".
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.kind", std::string, true, settings().kind, toKind, kTag)
// openbf2.weather.climate <name>: another climate than that of the map; "map" is the map's.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.climate", std::string, true, settings().climate.empty() ? std::string("map") : settings().climate,
                              toClimate, kTag)
// openbf2.weather.seed <n>: always the same weather, from the next map on; 0 (the default): another one for each match.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.seed", int, true, settings().seed, toSeed, kTag)
// openbf2.weather.changeTime <seconds>: how long a change takes; 0 (the default): one to three minutes.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.changeTime", float, true, settings().changeTime, toChangeTime, kTag)
// openbf2.weather.light 0|1|2: only light rain and snow, never, while a client of the original game is here (the default), always.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.light", int, true, settings().light, toLight, kTag)
// openbf2.weather.restarts 0|1: the weather goes on from round to round (0, the default) or begins again.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.restarts", bool, true, settings().restarts, toRestarts, kTag)
// openbf2.weather.log <seconds>: a line of this program's weather on stderr, that often; 0 (the default): none.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.log", float, true, settings().log, setLog, kTag)

// openbf2.weather.call <kind> [seconds]: this weather comes, and stays until another order.
BF2_CONSOLE_METHOD_1_2_RET_ACTIVE(weather.call, kCall, std::string, true, std::string, float, kTag)
// openbf2.weather.stop [seconds]: the order ends, and the weather goes back to what the mode says.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(weather.stop, stopIn, std::string, true, float, 0.0f, kTag)
// openbf2.weather.status: what it is now.
BF2_CONSOLE_PROPERTY_READONLY(weather.status, std::string, true, status(), kTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    return consoleBindingList(kTag);
}

} // namespace weather
} // namespace hfe
} // namespace dice
