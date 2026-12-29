// [CHOSEN, not recovered] Console commands openbf2.weather.* (docs/weather.md). Not recovered Battlefield 2 1.50 commands.
// Both images: a dedicated server takes them from its settings, its own console, Python and remote administration. On somebody
// else's server they change nothing, whoever types them.

#include "../../Core/ConsoleObjectMacro.h"

#include "WeatherEngine.h"
#include "WeatherGround.h"
#include "../../IO/Console/Console.h"

#include <cstdlib>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace weather {

namespace {

const char* const kTag = "openbf2.weather.console";

void toMode(const std::string& value)       { tell(setMode(value)); }
void toKind(const std::string& value)       { tell(setKind(value)); }
void toClimate(const std::string& value)    { tell(setClimate(value)); }
void toSeed(int value)                      { tell(setSeed(value)); }
void toChangeTime(float value)              { tell(setChangeTime(value)); }
void toLight(int value)                     { tell(setLight(value)); }
void toRestarts(bool value)                 { tell(setRestarts(value)); }
void toMaps(bool value)                     { tell(setMaps(value)); }
void toFrom(float value)                    { tell(setFrom(value)); }

struct Call
{
    std::string operator()(const std::string& kind) const { return call(kind, kUsual); }
    std::string operator()(const std::string& kind, float seconds) const { return call(kind, seconds); }
};
const Call kCall;
std::string stopIn(float seconds) { return stop(seconds); }
std::string oftenOf(const std::string& kind, float often) { return setOften(kind, often); }
// 3, 3 9, or 3/9.
struct Hold
{
    std::string operator()(const std::string& minutes) const
    {
        const size_t slash = minutes.find('/');
        return (*this)(minutes.substr(0, slash), slash == std::string::npos ? minutes : minutes.substr(slash + 1));
    }
    std::string operator()(const std::string& least, const std::string& most) const
    {
        return setHold(static_cast<float>(std::atof(least.c_str())), static_cast<float>(std::atof(most.c_str())));
    }
};
const Hold kHold;

// Without a value it answers what there is, of a weather that it is given or of the one that is there. A value is for that one too; before it
// stands the name of another, or all. (A number alone is a value, not the number of a weather.)
std::string partIs(const char* part, int count, std::string* const* words)
{
    Kind kind;
    if (count == 0 || (count == 1 && words[0]->find_first_not_of("0123456789.") != std::string::npos && kinds().find(*words[0], kind)))
        return onMap(part, count ? *words[0] : std::string());
    return setOnMap(part, count == 2 ? *words[0] : std::string(), *words[count - 1]);
}

std::string wordsAre(const char* what, int count, std::string* const* words)
{
    std::vector<std::string> given;
    for (int i = 0; i < count; ++i)
        given.push_back(*words[i]);
    return define(what, given);
}

std::string thenIs(const char*, int count, std::string* const* words)
{
    std::vector<std::string> given;
    for (int i = 0; i < count; ++i)
        given.push_back(*words[i]);
    return setThen(given);
}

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
// openbf2.weather.maps 0|1: what a map asks for in its scripts and in openbf2_weather.con counts (1, the default). From the next map on.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.maps", bool, true, settings().maps, toMaps, kTag)
// openbf2.weather.from <degrees>: where the wind and the weather come from, 0 north, 90 east; -1 (the default): as the climate has it.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.from", float, true, settings().from, toFrom, kTag)
// openbf2.weather.log <seconds>: a line of this program's weather on stderr, that often; 0 (the default): none.
BF2_CONSOLE_PROPERTY_FN_NAMED("weather.log", float, true, settings().log, setLog, kTag)

// openbf2.weather.call <kind> [seconds]: this weather comes, and stays until another order. 0: at once, the ground with it.
BF2_CONSOLE_METHOD_1_2_RET_ACTIVE(weather.call, kCall, std::string, true, std::string, float, kTag)
// openbf2.weather.stop [seconds]: the order ends, and the weather goes back to what the mode says.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(weather.stop, stopIn, std::string, true, float, kUsual, kTag)
// openbf2.weather.often <kind> <number>: in the mode "dynamic", how often it comes on this map; the first of these begins a climate of its own.
BF2_CONSOLE_METHOD_2_RET_ACTIVE(weather.often, oftenOf, std::string, true, std::string, float, kTag)
// openbf2.weather.hold <minutes> [<minutes at most>]: how long one stays there.
BF2_CONSOLE_METHOD_1_2_RET_ACTIVE(weather.hold, kHold, std::string, true, std::string, std::string, kTag)
// openbf2.weather.save: what is set now, as a file for this map.
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(weather.save, save, std::string, true, kTag)

// Up to MOST words, and an answer.
#define WEATHER_WORDS(NAME, MOST, ANSWER)                                                          \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD_NAMED("weather." NAME, 0, 0, MOST, "std::string", true)                            \
            for (int i = 0; i < MOST; ++i)                                                         \
                m_argTypes[i] = "std::string";                                                     \
    BF2_CC_TAIL(MOST, kTag)                                                                        \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        m_returnValue = ANSWER(NAME, m_argCount, m_args);                                          \
        m_hasReturnValue = true;                                                                   \
    }                                                                                              \
    virtual void setArgFromString(int, const std::string&) {}                                      \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    std::string m_returnValue;                                                                     \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}
// openbf2.weather.<part> [<kind>|all] [<value>]: how much of it a weather has on this map, and its colours (kParts of WeatherFile.cpp).
#define WEATHER_PART(NAME) WEATHER_WORDS(NAME, 2, partIs)
WEATHER_PART("cloud")
WEATHER_PART("rain")
WEATHER_PART("snow")
WEATHER_PART("storm")
WEATHER_PART("fog")
WEATHER_PART("sand")
WEATHER_PART("lightning")
WEATHER_PART("wind")
WEATHER_PART("mapColor")
WEATHER_PART("brightness")
WEATHER_PART("color")
WEATHER_PART("hazeColor")
WEATHER_PART("cloudColor")
WEATHER_PART("lightColor")
WEATHER_PART("snowColor")
WEATHER_PART("sandColor")
#undef WEATHER_PART
// What a weather is made of: kWords of WeatherFile.cpp, for all maps in the script of a mod and for one in that of a map.
WEATHER_WORDS("addKind", 2, wordsAre)
WEATHER_WORDS("loop", 3, wordsAre)
WEATHER_WORDS("effect", 3, wordsAre)
WEATHER_WORDS("strike", 2, wordsAre)
WEATHER_WORDS("sound", 3, wordsAre)
WEATHER_WORDS("snowTexture", 1, wordsAre)
WEATHER_WORDS("snowSize", 1, wordsAre)
WEATHER_WORDS("snowRelief", 1, wordsAre)
WEATHER_WORDS("flakeTexture", 1, wordsAre)
WEATHER_WORDS("dropTexture", 1, wordsAre)
WEATHER_WORDS("sandTexture", 1, wordsAre)
WEATHER_WORDS("wetTexture", 1, wordsAre)
WEATHER_WORDS("snowMaterial", 1, wordsAre)
WEATHER_WORDS("mudMaterial", 1, wordsAre)
WEATHER_WORDS("puddleMaterial", 1, wordsAre)
WEATHER_WORDS("softMaterials", 1, wordsAre)
WEATHER_WORDS("hardMaterials", 1, wordsAre)
WEATHER_WORDS("neverMaterials", 1, wordsAre)
WEATHER_WORDS("addClimate", 1, wordsAre)
WEATHER_WORDS("mapClimate", 2, wordsAre)
// openbf2.weather.then <kind> <minutes>|<percent>% [<minutes> [again]]: what comes in the course of each round; "none": nothing any more.
WEATHER_WORDS("then", 4, thenIs)
#undef WEATHER_WORDS

// openbf2.weather.status: what it is now, and which materials of the mod it takes for snow, mud and puddles.
static std::string statusAndGround()
{
    const std::string names = groundNames();
    return status() + (names.empty() ? "" : "; " + names) + (canBeDrawn() ? "" : "; not shown on this computer");
}
BF2_CONSOLE_PROPERTY_READONLY(weather.status, std::string, true, statusAndGround(), kTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& consoleObjects()
{
    return consoleBindingList(kTag);
}

} // namespace weather
} // namespace hfe
} // namespace dice
