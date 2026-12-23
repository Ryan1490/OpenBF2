// [CHOSEN, not recovered] docs/weather.md. What a mod or a map says with the commands of openbf2.weather and among the sounds of the
// game, and openbf2_climates.txt: read without the engine.
#include "../BF2/Game/Weather/WeatherFile.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace dice::hfe::weather;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { std::printf("FAILED line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)

typedef std::vector<std::string> Words;

// One command: "" if it is good, or what is wrong with it.
static std::string say(File& file, Kinds& kinds, const std::string& what, const Words& words)
{
    std::string trouble;
    const bool good = file.say(what, words, kinds, trouble);
    CHECK(good == trouble.empty());
    return trouble;
}

static void ofAMod()
{
    Kinds kinds;
    File file;
    // Its sounds stand among those of the game: Common/Sound/ModGameSounds.con.
    file.readSounds("rem the sounds of my mod\r\n"
                    "Sound.addSound S_Soldier_Revive\r\n"
                    "ObjectTemplate.soundFilename \"common/soldier/revive.wav\"\r\n"
                    "\r\n"
                    "Sound.addSound S_Weather_Thunder_Near\r\n"
                    "ObjectTemplate.soundFilename \"common/my thunder.ogg,common\\sound\\ThunderClap.ogg\"\r\n"
                    "ObjectTemplate.loopCount 1\r\n"
                    "ObjectTemplate.volume 0.9\r\n"
                    "ObjectTemplate.pitch 1.1\r\n"
                    "rem ObjectTemplate.volume 0.1\r\n"
                    "\tsound.addsound s_weather_RAIN_heavy\r\n"
                    "\tobjectTemplate.volume 0.5\r\n"
                    "beginrem\r\n"
                    "Sound.addSound S_Weather_Sand\r\n"
                    "ObjectTemplate.volume 0\r\n"
                    "endrem\r\n"
                    "Sound.addSound S_Weather_Ashes\r\n"
                    "ObjectTemplate.soundFilename common/ashes.ogg\r\n"
                    "ObjectTemplate.create Sound S_Else\r\n"
                    "ObjectTemplate.volume 0.2\r\n");
    const Recording* const near = file.sound(ThunderNear), *const heavy = file.sound(HeavyRainLoop);
    CHECK(near && near->files == "common/my thunder.ogg,common/sound/ThunderClap.ogg" && near->volume == 0.9f && near->pitch == 1.1f);
    // Without a file it is the engine's own, as loud as the mod wants it.
    CHECK(heavy && heavy->files.empty() && heavy->volume == 0.5f && heavy->pitch == 1.0f);
    CHECK(!file.sound(SandLoop) && !file.sound(RoofRainLoop));

    Kind dust = Clear, ashes = Clear;
    CHECK(say(file, kinds, "addKind", { "dustWall", "sandstorm" }).empty() && kinds.size() == KindCount + 1 && kinds.find("dustwall", dust) && dust == KindCount);
    CHECK(std::string(kinds.nameOf(dust)) == "dustWall" && kinds.levelsOf(dust).sand == 1.0f && kinds.rankOf(dust) == 5);
    CHECK(say(file, kinds, "loop", { "dustwall", "common/howl.ogg,common/howl2.ogg", "0.8" }).empty() && say(file, kinds, "LOOP", { "dustWall", "S_Weather_Ashes" }).empty());
    CHECK(say(file, kinds, "effect", { "dustWall", "e_my_dust", "3" }).empty() && say(file, kinds, "strike", { "dustWall", "e_my_sparks" }).empty());
    const Look* const look = file.lookOf(kinds, dust);
    CHECK(look && look->loops.size() == 2 && look->loops[0].files == "common/howl.ogg,common/howl2.ogg" && look->loops[0].volume == 0.8f
          && look->loops[1].files == "common/ashes.ogg" && look->loops[1].volume == 1.0f);
    CHECK(look && look->effects.size() == 1 && look->effects[0].effect == "e_my_dust" && look->effects[0].height == 3.0f && look->strike == "e_my_sparks");
    // Like another one it has its sounds and effects too, until it is told not to.
    CHECK(say(file, kinds, "addKind", { "ashes", "dustWall" }).empty() && kinds.find("ashes", ashes) && file.lookOf(kinds, ashes)->loops.size() == 2);
    CHECK(say(file, kinds, "loop", { "ashes", "none" }).empty() && say(file, kinds, "effect", { "ashes", "NONE" }).empty() && say(file, kinds, "strike", { "ashes", "none" }).empty());
    CHECK(file.lookOf(kinds, ashes)->loops.empty() && file.lookOf(kinds, ashes)->effects.empty() && file.lookOf(kinds, ashes)->strike.empty()
          && file.lookOf(kinds, dust)->loops.size() == 2 && file.lookOf(kinds, dust)->strike == "e_my_sparks");
    CHECK(!file.lookOf(kinds, Rain));

    // The snow: its texture, the metres that it covers and its relief, each by itself.
    CHECK(file.texture(SnowTexture).file.empty() && file.texture(SnowTexture).metres == 0.0f && file.texture(SnowTexture).strength == 1.0f);
    CHECK(say(file, kinds, "snowSize", { "4.5" }).empty() && say(file, kinds, "snowRelief", { "0.8" }).empty());
    CHECK(say(file, kinds, "snowTexture", { "common\\terrain/textures/detail/snow.dds" }).empty());
    CHECK(file.texture(SnowTexture).file == "common/terrain/textures/detail/snow.dds" && file.texture(SnowTexture).metres == 4.5f && file.texture(SnowTexture).strength == 0.8f);
    CHECK(say(file, kinds, "wetTexture", { "common/drops.dds" }).empty() && file.texture(DropsTexture).file == "common/drops.dds" && file.texture(FlakeTexture).file.empty());
    CHECK(file.said("snowTexture", kinds) == "common/terrain/textures/detail/snow.dds" && file.said("snowsize", kinds) == "4.5" && file.said("flakeTexture", kinds) == "none");
    CHECK(say(file, kinds, "snowTexture", { "none" }).empty() && file.texture(SnowTexture).file.empty() && file.texture(SnowTexture).metres == 4.5f);
    CHECK(say(file, kinds, "snowSize", { "0.1" }).empty() && file.texture(SnowTexture).metres == 0.25f && say(file, kinds, "snowSize", { "0" }).empty()
          && file.texture(SnowTexture).metres == 0.0f && file.said("snowSize", kinds) == File().said("snowSize", kinds));
    CHECK(say(file, kinds, "snowMaterial", { "PR_snow_ground, Snow" }).empty() && say(file, kinds, "mudMaterial", { "Wet mud" }).empty());
    CHECK(file.material("snow") && file.material("snow")->size() == 2 && (*file.material("snow"))[1] == "Snow" && file.material("mud") && (*file.material("mud"))[0] == "Wet mud"
          && !file.material("puddle"));

    // A sound for one map alone, or for who types it.
    CHECK(say(file, kinds, "sound", { "s_weather_wind_light", "common/a.ogg,common/b.ogg", "1.5" }).empty() && file.sound(LightWindLoop)->files == "common/a.ogg,common/b.ogg"
          && file.sound(LightWindLoop)->volume == 1.5f);
    CHECK(say(file, kinds, "sound", { "S_Weather_Wind_Strong", "none" }).empty() && file.sound(StrongWindLoop)->volume == 0.0f);

    // A climate of its own, and the maps that have it.
    Climate climate;
    file.read("climate wastes\n    clear 1\n    DUSTWALL 3\nmap My_Map wastes\n", kinds);
    CHECK(file.climateOf("my_map", climate) && climate.weight[dust] == 3.0f && climate.weight[Clear] == 1.0f && climate.known());
    CHECK(say(file, kinds, "addClimate", { "Winter" }).empty() && file.climateNamed("winter", climate) && !climate.known() && file.active() == "winter");
    CHECK(say(file, kinds, "mapClimate", { "Other_Map", "winter" }).empty() && file.climateOf("other_map", climate) && climate.name == "winter");

    // A match has it: the climate brings the kind of the mod.
    CHECK(file.climateNamed("wastes", climate));
    Weather weather;
    weather.setKinds(kinds);
    weather.begin(Dynamic, Clear, climate, 3);
    bool seen = false;
    for (int i = 0; i < 7200 && !seen; ++i)
    {
        weather.advance(1.0);
        seen = weather.state().kind == dust && weather.levels().sand == 1.0f;
    }
    CHECK(seen);
    // A client that lacks the file: the same weather, without a name.
    State told;
    const std::vector<unsigned char> bytes = pack(weather.state(), weather.kinds());
    Weather client;
    CHECK(unpack(&bytes[0], bytes.size(), client.kinds(), told));
    client.follow(told);
    CHECK(client.levels().sand == weather.levels().sand && std::string(client.kinds().nameOf(client.state().kind)) == "?");
    // One whose file has them in another order: by name.
    Kinds other;
    Kind kind = Clear;
    CHECK(other.set("ashes", Levels(), kind) && other.set("DustWall", Levels(), kind) && kind == dust + 1);
    CHECK(unpack(&bytes[0], bytes.size(), other, told) && told.kind == kind);
    client.forget();
    CHECK(!client.active());
    weather.forget();
    CHECK(weather.kinds().size() == kinds.size());
}

// Each part of a weather by its name, from a file, a command or the editor, and back.
static void parts()
{
    Levels levels;
    std::string trouble;
    int count = 0;
    for (const char* const* part = kParts; *part; ++part, ++count)
        CHECK(setPart(levels, *part, partOf(levels, *part), trouble) && trouble.empty());
    CHECK(count == 10 + PaintCount);
    CHECK(setPart(levels, "RAIN", "0.6", trouble) && levels.rain == 0.6f && partOf(levels, "rain") == "0.6");
    CHECK(setPart(levels, "wind", "99", trouble) && levels.wind == 60.0f && setPart(levels, "brightness", "0", trouble) && levels.brightness == kDarkest);
    // As the scripts of a map have the colours of its fog.
    CHECK(setPart(levels, "hazeColor", "165/158/145", trouble) && partOf(levels, "hazeColor") == "0.647/0.62/0.569" && levels.paints[OfClouds].share == 0.0f);
    CHECK(setPart(levels, "snowcolor", "1/0.5/0", trouble) && partOf(levels, "snowColor") == "1/0.5/0");
    CHECK(setPart(levels, "color", "0.5/0.4/0.3", trouble) && partOf(levels, "sandColor") == "0.5/0.4/0.3" && partOf(levels, "cloudColor") == "0.5/0.4/0.3"
          && levels.paints[OfLight].share == 0.0f && partOf(levels, "color").empty());
    CHECK(setPart(levels, "hazeColor", "None", trouble) && partOf(levels, "hazeColor") == "none");
    for (const char* wrong : { "", "1", "1/1", "1/1/1/1", "a/b/c", "1//1", "0/x/0", "1/1/nan" })
        CHECK(!setPart(levels, "cloudColor", wrong, trouble) && !trouble.empty() && partOf(levels, "cloudColor") == "0.5/0.4/0.3");
    CHECK(!setPart(levels, "rain", "much", trouble) && !setPart(levels, "snows", "1", trouble) && levels.rain == 0.6f);

}

static void mistakes()
{
    Kinds kinds;
    File file;
    const struct { const char* what; Words words; } all[] = {
        { "addKind", {} }, { "addKind", { "9up" } }, { "addKind", { "good", "nothing" } }, { "loop", { "storm" } }, { "loop", { "nothing", "common/a.ogg" } },
        { "loop", { "storm", "common/a.ogg", "loud" } }, { "loop", { "storm", "S_Weather_Missing" } }, { "effect", { "storm" } }, { "effect", { "storm", "e_dust", "high" } },
        { "strike", { "storm" } }, { "sound", { "S_Weather_Bang", "common/a.ogg" } }, { "sound", { "S_Weather_Sand" } }, { "sound", { "S_Weather_Sand", "common/a.ogg", "loud" } },
        { "snowTexture", {} }, { "snowTexture", { "common/a.dds,common/b.dds" } }, { "snowSize", { "wide" } }, { "snowRelief", { "" } }, { "snowMaterial", { " , " } },
        { "addClimate", {} }, { "mapClimate", { "here" } }, { "skyTexture", { "common/a.dds" } },
    };
    for (const auto& one : all)
    {
        const std::string trouble = say(file, kinds, one.what, one.words);
        std::printf("  %s: %s\n", one.what, trouble.c_str());
        CHECK(!trouble.empty());
    }
    CHECK(kinds.size() == KindCount && !file.sound(SandLoop) && file.texture(SnowTexture).file.empty() && file.texture(SnowTexture).metres == 0.0f && !file.material("snow")
          && file.climates() == 0 && !file.lookOf(kinds, Storm));

    std::vector<std::string> complaints;
    file.read("clear 1\nclimate\nmap here\nclimate good\nrain x\nfoo 1\nrain\nrain 1 # good\n", kinds, &complaints);
    for (const std::string& one : complaints)
        std::printf("  %s\n", one.c_str());
    CHECK(complaints.size() == 6 && file.climates() == 1);

    // As many as there is room for.
    Kinds full;
    File large;
    int refused = 0;
    for (int i = 0; i < 60; ++i)
        refused += !say(large, full, "addKind", { "k" + std::to_string(i) }).empty();
    CHECK(full.size() == kMostKinds && refused == 60 - (kMostKinds - KindCount));
    for (int i = 0; i < 6; ++i)
        CHECK(say(large, full, "loop", { "storm", "common/a.ogg" }).empty() == (i < 4));

    // Anything at all: it must come back.
    std::srand(1);
    const char* const words[] = { "climate", "map", "rain", "storm", "hold", "\"", "#", ",", "a", "1", "-1e30", "nan", "\n", "\r\n", "\t", " ", "snow", "S_Weather_Sand", "Sound.addSound",
                                  "ObjectTemplate.volume", "ObjectTemplate.soundFilename", "beginrem", "endrem", "rem", "none", "\xFF", "/", "\\", "" };
    const size_t most = sizeof(words) / sizeof(words[0]);
    for (int i = 0; i < 3000; ++i)
    {
        std::string text;
        for (int j = std::rand() % 200; j > 0; --j)
            text += std::string(words[std::rand() % most]) + (std::rand() % 3 ? " " : "\n");
        Kinds any;
        File here;
        here.read(text, any, &complaints);
        here.readSounds(text);
        for (const Word* word = kWords; word->name; ++word)
        {
            Words given;
            for (int j = std::rand() % 4; j > 0; --j)
                given.push_back(words[std::rand() % most]);
            std::string trouble;
            here.say(word->name, given, any, trouble);
        }
        for (int kind = 0; kind < any.size(); ++kind)
            CHECK(any.nameOf(kind)[0]);
        CHECK(here.texture(SnowTexture).metres == 0.0f || (here.texture(SnowTexture).metres >= 0.25f && here.texture(SnowTexture).metres <= 64.0f));
    }
}

// The lines of a script that say something.
static void scripts()
{
    const std::vector<Line> lines = linesOf("\xEF\xBB\xBFrem one\r\n  a.b 1  \r\n\r\nREM\r\nbeginRem x\r\n c\r\nendrem\r\n\td \"e  f\"\r\nremember 1");
    CHECK(lines.size() == 3 && lines[0].number == 2 && lines[0].text == "a.b 1" && lines[1].number == 8 && lines[1].text == "d \"e  f\"" && lines[2].text == "remember 1");
    CHECK(linesOf("").empty() && linesOf("beginrem\nnever ended").empty());
}

int main()
{
    ofAMod();
    scripts();
    parts();
    mistakes();
    std::printf(s_failed ? "%d FAILED\n" : "weather file: all passed\n", s_failed);
    return s_failed ? 1 : 0;
}
