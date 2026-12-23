// [CHOSEN, not recovered] docs/weather.md. The snow of a mod is found whatever number and name it has there.
#include "../BF2/Game/Weather/WeatherNames.h"

#include <cstdio>

using namespace dice::hfe::weather;

static int g_failed = 0;

static void check(int found, int wanted, const char* what)
{
    if (found == wanted)
        return;
    ++g_failed;
    std::printf("FAILED: %s, %d and not %d\n", what, found, wanted);
}

int main()
{
    typedef std::vector<NamedMaterial> Mod;
    const std::vector<std::string> none, usual = { "snow", "pr_snow_ground" };

    // What the mods have, by the numbers and names of their files.
    const Mod aix = { { "snow", 114, 290, true }, { "mud_wet", 58, 200, true }, { "grass", 23, 200, true } };
    const Mod fh2 = { { "snow", 116, 268, true }, { "ice", 117, 229, true } };
    const Mod pr = { { "pr_snow_ground", 187, 228, true }, { "pr_ice_ground", 188, 228, true } };
    const Mod bf2 = { { "mud_wet", 58, 200, true }, { "sand", 25, 200, true } };
    check(materialCalled(aix, none, usual, "snow"), 114, "Aix_Extended");
    check(materialCalled(fh2, none, usual, "snow"), 116, "Forgotten Hope 2");
    check(materialCalled(pr, none, usual, "snow"), 187, "Project Reality");
    check(materialCalled(bf2, none, usual, "snow"), -1, "Battlefield 2 has none");

    // Names that nobody told us.
    const Mod other = { { "terrain_snow_thin", 90, 12, true }, { "terrain_snow_deep", 91, 180, true }, { "snow_drift", 92, 260, false } };
    check(materialCalled(other, none, usual, "snow"), 91, "the one with steps that the mod has done most for");
    const Mod things = { { "snowmobile_armor", 70, 300, true }, { "snowball", 71, 40, false }, { "armor_snow_tank", 72, 300, true } };
    check(materialCalled(things, none, usual, "snow"), -1, "a vehicle is no snow");
    const Mod silent = { { "snow_ground", 80, 60, false } };
    check(materialCalled(silent, none, usual, "snow"), 80, "one without steps, if there is no other: it may have explosions");

    // What the mod says in weather/weather.txt goes before all of it; a name that it does not have says nothing.
    const std::vector<std::string> said = { "Missing", "Terrain_Snow_Thin" };
    check(materialCalled(other, said, usual, "snow"), 90, "what the mod says");
    const std::vector<std::string> wrong = { "missing" };
    check(materialCalled(aix, wrong, usual, "snow"), 114, "a name that the mod does not have");
    check(materialCalled(bf2, none, { "mud_wet", "mud" }, ""), 58, "no word, no guess");
    check(materialCalled(aix, none, { "puddle" }, ""), -1, "nor here");
    if (!g_failed)
        std::printf("weather names: all passed\n");
    return g_failed ? 1 : 0;
}
