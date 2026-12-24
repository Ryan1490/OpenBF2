// [CHOSEN, not recovered] The HUD is put out by our pages and by the pictures of a map, in any order (docs/kits.md, docs/maps.md).
// cl /std:c++14 /EHsc interface_light.cpp && interface_light
#include "../BF2/Menu/OwnSpawnPage.h"

#include <cstdio>
#include <map>

using namespace dice::hfe::hud;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

static std::map<std::string, std::string> s_stands;         // the console
static std::string ask(const std::string& line)
{
    const std::size_t at = line.find(' ');
    if (at != std::string::npos)
        s_stands[line.substr(0, at)] = line.substr(at + 1);
    return s_stands[line.substr(0, at)];
}
static bool drawn() { return s_stands["renderer.drawHud"] != "0"; }

int main()
{
    typedef InterfaceLight Light;
    const std::string names = "renderer.drawNametags", hud = "renderer.drawHud";
    for (const char* own : { "1", "0" })                    // as the player has it himself
    {
        // A map that is loaded for the first time: the pictures begin, the page of the spawn opens below the page of the load, the pictures end.
        Light light;
        s_stands[hud] = own;
        s_stands[names] = "1";
        light.putOut(Light::Pictures, true, ask);
        check(!drawn() && ownSpawnPage().hides, "out for the pictures");
        light.putOut(Light::Pages, true, ask);
        light.putOut(Light::Pictures, false, ask);
        check(!drawn() && ownSpawnPage().hides, "still out below the page once the pictures are there");
        light.putOut(Light::Pages, false, ask);
        check(s_stands[hud] == own && s_stands[names] == "1" && !ownSpawnPage().hides, "as he had it once the page has gone");

        light.putOut(Light::Pages, true, ask);              // the other way round
        light.putOut(Light::Pages, true, ask);              // twice is once
        light.putOut(Light::Pictures, true, ask);
        light.putOut(Light::Pages, false, ask);
        check(!drawn() && ownSpawnPage().hides, "the pictures go on without it");
        light.putOut(Light::Pictures, false, ask);
        light.putOut(Light::Pictures, false, ask);
        check(s_stands[hud] == own && !ownSpawnPage().hides, "as he had it");
    }
    std::printf(s_failed ? "%d failed\n" : "interface_light: all good\n", s_failed);
    return s_failed ? 1 : 0;
}
