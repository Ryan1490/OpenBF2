// What bad weather leaves of the sounds of the land, docs/weather.md: SoundCategory.h, inWeather and underWeather. No engine. The names are those of the game and of mods.
#include "../BF2/Sound/SoundEngine/SoundMix.h"
#include <cstdio>
#include <string>

using namespace dice::hfe;
using namespace dice::hfe::soundmix;

namespace {
int s_failed = 0;
void check(bool right, const std::string& what)
{
    if (right)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what.c_str());
}
}

int main()
{
    struct Row { const char* name; bool zone; InWeather does; };
    const Row kRows[] = {
        { "common/levelambients/dalian/dalian_coastal_ambience.ogg", true, StepsBack },
        { "common/levelambients/dalian/dalian_in_forest.ogg", true, StepsBack },
        { "common/levelambients/wake_island/wake_global_ambiance.ogg", true, StepsBack },
        { "common/levelambients/wake_island/wake_global_ambiance_storm.ogg", true, Stays },
        { "common/levelambients/dalian/dalian_open_sea.ogg", true, Stays },
        { "common/levelambients/dalian/dalian_tunnel_sewer.ogg", true, Stays },
        { "common/levelambients/dalian/daliant_carrier_int.ogg", true, Stays },
        { "common/sound/levelambients/kubra_dam/dambuildinginside.ogg", true, Stays },
        { "common/sound/levelambients/jalalabad/crickets.ogg", true, FallsSilent },
        { "common/effects/animals/birds_escape_1.ogg,common/effects/animals/birds_escape_2.ogg", false, FallsSilent },
        { "common/effects/ambient/firesmoke_01.ogg", false, Stays },
        { "objects/weapons/handheld/usrif_m4/sounds/m4_fire.wav", false, Stays },
        { "", true, StepsBack }, { "", false, Stays },
    };
    for (const Row& row : kRows)
        check(inWeather(row.name, row.zone) == row.does, std::string("in bad weather ") + row.name);

    for (int does = Stays; does <= FallsSilent; ++does)
    {
        const InWeather one = static_cast<InWeather>(does);
        check(underWeather(one, 0.0f, 1.0f) == 1.0f, "fair weather leaves everything");
        check(underWeather(one, 1.0f, 0.0f) == 1.0f, "a mod that does not want it has everything as it was");
        float before = 1.0f;
        for (int step = 1; step <= 10; ++step)
        {
            const float left = underWeather(one, 0.1f * step, 1.0f);
            check(left <= before && left >= 0.0f, "the worse the weather, the less is left");
            before = left;
        }
    }
    check(underWeather(Stays, 1.0f, 1.0f) == 1.0f, "what is inside goes on in a storm");
    check(underWeather(FallsSilent, 1.0f, 1.0f) == 0.0f, "no bird sings in a storm");
    check(underWeather(StepsBack, 1.0f, 1.0f) > 0.05f && underWeather(StepsBack, 1.0f, 1.0f) < 0.15f, "a place is hardly heard in a storm");
    check(underWeather(StepsBack, 1.0f, 3.0f) >= 0.0f, "a strength out of range does not turn a sound over");

    int hush = -1, loud = -1;
    for (int i = 0; i < CategoryBase - SoundProperties::RetailCount; ++i)
    {
        const std::string name = propertyDefaults()[i].name ? propertyDefaults()[i].name : "";
        if (name == "weather-hush") hush = i + SoundProperties::RetailCount;
        if (name == "weather-loud") loud = i + SoundProperties::RetailCount;
        if (name == "camera-level") check(i + SoundProperties::RetailCount == CameraLevel, "the names stand in the order of the properties");
    }
    check(hush == WeatherHush && loud == WeatherLoud, "both properties have their names");

    std::printf(s_failed ? "%d failed\n" : "weather hush: all right\n", s_failed);
    return s_failed != 0;
}
