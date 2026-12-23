// [CHOSEN, not recovered] docs/weather.md. What a mod or a level says in weather/weather.txt: read without the engine.
#include "../BF2/Game/Weather/WeatherFile.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace dice::hfe::weather;

static int s_failed = 0;
#define CHECK(what) do { if (!(what)) { std::printf("FAILED line %d: %s\n", __LINE__, #what); ++s_failed; } } while (0)

static void ofAMod()
{
    const char* const text =
        "# my mod\r\n"
        "kind dustWall          # a new one\r\n"
        "    like sandstorm\r\n"
        "    wind 20\r\n"
        "    color 0.7 0.5 0.3\r\n"
        "    loop howl.ogg,howl2.ogg 0.8\r\n"
        "    loop common/sound/far.wav\r\n"
        "    effect e_my_dust 3\r\n"
        "    strike e_my_sparks\r\n"
        "kind ashes\r\n"
        "    like dustwall\r\n"
        "    sand 0.2\r\n"
        "kind mistral\r\n"
        "    like dustwall\r\n"
        "    loop mistral.ogg\r\n"
        "    loop shutters.ogg\r\n"
        "    effect none\r\n"
        "    strike none\r\n"
        "kind Storm\r\n"
        "    lightning 10\r\n"
        "climate wastes\r\n"
        "    clear 1\r\n"
        "    DUSTWALL 3\r\n"
        "map My_Map wastes\r\n"
        "sound thunder.near \"my thunder.ogg\",x.ogg\r\n"
        "sound rain.roof \"on the tin roof.ogg\" 0.5\r\n"
        "texture snow frost.dds\r\n"
        "material snow PR_snow_ground Snow\r\n"
        "material mud \"Wet mud\"\r\n";
    Kinds kinds;
    File file;
    std::vector<std::string> complaints;
    file.read(text, kinds, "weather/", &complaints);
    for (const std::string& one : complaints)
        std::printf("  %s\n", one.c_str());
    CHECK(complaints.size() == 1);                          // thunder.near: words, not one name
    Kind dust = Clear, ashes = Clear;
    CHECK(kinds.size() == KindCount + 3 && kinds.find("dustwall", dust) && dust == KindCount && std::string(kinds.nameOf(dust)) == "dustWall");
    CHECK(kinds.levelsOf(dust).sand == 1.0f && kinds.levelsOf(dust).wind == 20.0f && kinds.rankOf(dust) == 5);
    const Look* const look = file.lookOf(kinds, dust);
    CHECK(look && partOf(kinds.levelsOf(dust), "hazeColor") == "0.7/0.5/0.3" && look->loops.size() == 2 && look->loops[0].files == "weather/howl.ogg,weather/howl2.ogg"
          && look->loops[0].volume == 0.8f && look->loops[1].files == "common/sound/far.wav" && look->loops[1].volume == 1.0f);
    CHECK(look && look->effects.size() == 1 && look->effects[0].effect == "e_my_dust" && look->effects[0].height == 3.0f
          && look->strike == "e_my_sparks");
    CHECK(kinds.find("ashes", ashes) && kinds.levelsOf(ashes).sand == 0.2f && kinds.levelsOf(ashes).wind == 20.0f);
    CHECK(file.lookOf(kinds, ashes) && file.lookOf(kinds, ashes)->effects.size() == 1 && file.lookOf(kinds, ashes)->strike == "e_my_sparks");
    // What is said takes the place of what it had from `like`, all of it.
    Kind mistral = Clear;
    const Look* const windy = kinds.find("mistral", mistral) ? file.lookOf(kinds, mistral) : 0;
    CHECK(windy && partOf(kinds.levelsOf(mistral), "sandColor") == "0.7/0.5/0.3" && windy->loops.size() == 2 && windy->loops[0].files == "weather/mistral.ogg" && windy->loops[1].files == "weather/shutters.ogg"
          && windy->effects.empty() && windy->strike.empty() && file.lookOf(kinds, dust)->loops.size() == 2);
    // One of the engine's keeps what is not said.
    CHECK(kinds.levelsOf(Storm).lightning == 10.0f && kinds.levelsOf(Storm).rain == 1.0f && ownKinds().levelsOf(Storm).lightning == 3.5f);
    CHECK(!file.lookOf(kinds, Rain));

    Climate climate;
    CHECK(file.climateOf("my_map", climate) && climate.weight[dust] == 3.0f && climate.weight[Clear] == 1.0f && climate.known());
    CHECK(file.sound("rain.roof") && file.sound("rain.roof")->files == "weather/on the tin roof.ogg" && file.sound("rain.roof")->volume == 0.5f);
    CHECK(!file.sound("rain.light") && !file.sound("thunder.near"));
    CHECK(file.texture("snow") && file.texture("snow")->file == "weather/frost.dds" && !file.texture("drops"));
    CHECK(file.texture("snow")->metres == 0.0f && file.texture("snow")->strength == 1.0f);
    // Files that the mod has already, by their place in it; and a sound of the engine's that it does without.
    File other;
    complaints.clear();
    other.read("texture snow common/terrain/textures/detail/snow.dds 4.5 0.8\nsound wind.light none\nsound thunder.near common/a.ogg,common/b.ogg 1.5\n",
               kinds, "weather/", &complaints);
    CHECK(complaints.empty() && other.texture("snow") && other.texture("snow")->file == "common/terrain/textures/detail/snow.dds");
    CHECK(other.texture("snow")->metres == 4.5f && other.texture("snow")->strength == 0.8f);
    CHECK(other.sound("wind.light") && other.sound("wind.light")->files.empty() && other.sound("thunder.near")->files == "common/a.ogg,common/b.ogg");
    other.read("texture snow frost.dds wide\n", kinds, "weather/", &complaints);
    CHECK(complaints.size() == 1 && other.texture("snow")->metres == 4.5f);
    CHECK(file.material("snow") && file.material("snow")->size() == 2 && file.material("mud") && (*file.material("mud"))[0] == "Wet mud" && !file.material("puddle"));

    // A match has it: the climate brings the kind of the mod.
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

static void ofALevel()
{
    // Over the mod's: what it says itself counts, the rest stays. The first lines are its climate.
    Kinds kinds;
    File file;
    std::vector<std::string> complaints;
    file.read("climate mild\nclear 1\nmap here mild\nsound sand a.wav\nsound rain.roof b.wav\n", kinds, "weather/", &complaints);
    file.read("snow 2\nhold 1\nsound sand c.wav\nkind snow\nwind 9\n", kinds, "levels/here/weather/", &complaints, "level");
    Climate climate;
    CHECK(complaints.empty() && file.climateNamed("level", climate) && climate.weight[Snow] == 2.0f && climate.holdLow == 60.0f);
    CHECK(file.sound("sand")->files == "levels/here/weather/c.wav" && file.sound("rain.roof")->files == "weather/b.wav");
    CHECK(kinds.levelsOf(Snow).wind == 9.0f && kinds.levelsOf(Snow).snow == 0.75f && file.climateOf("here", climate) && climate.weight[Clear] == 1.0f);
    // A second file of the level leaves the climate of the first, unless it has one too.
    file.read("sound sand d.wav\nkind snow\nloop a.ogg\n", kinds, "", &complaints, "level");
    CHECK(complaints.empty() && file.climateNamed("level", climate) && climate.weight[Snow] == 2.0f && file.sound("sand")->files == "d.wav");
    file.read("kind snow\nloop b.ogg\nloop c.ogg\nclimate level\nrain 1\n", kinds, "", &complaints, "level");
    CHECK(file.climateNamed("level", climate) && climate.weight[Snow] == 0.0f && climate.weight[Rain] == 1.0f && file.lookOf(kinds, Snow)->loops.size() == 2);
    std::vector<std::string> wrong;
    file.read("rian 3\nsnow\nsound sand d.wav\n", kinds, "", &wrong, "level");
    CHECK(wrong.size() == 2 && file.climateNamed("level", climate) && climate.weight[Rain] == 1.0f);
    file.read("fog 3\n", kinds, "", &complaints, "level");
    CHECK(complaints.empty() && file.climateNamed("level", climate) && climate.weight[Rain] == 0.0f && climate.weight[Fog] == 3.0f);
    File none;
    none.read("sound sand c.wav\n", kinds, "", &complaints, "level");
    CHECK(complaints.empty() && !none.climateNamed("level", climate));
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

    Kinds kinds;
    File file;
    std::vector<std::string> complaints;
    file.read("kind rain\nhazeColor 90 100 120\nmapColor 0.5\nbrightness 1.2\nlightColor 1/0.9/0.8\n", kinds, "", &complaints);
    CHECK(complaints.empty() && partOf(kinds.levelsOf(Rain), "hazeColor") == "0.353/0.392/0.471" && kinds.levelsOf(Rain).mapColor == 0.5f
          && kinds.levelsOf(Rain).brightness == 1.2f && partOf(kinds.levelsOf(Rain), "lightColor") == "1/0.9/0.8" && kinds.levelsOf(Rain).rain == 0.75f);
}

static void mistakes()
{
    Kinds kinds;
    File file;
    std::vector<std::string> complaints;
    file.read("kind\nrain 1\nkind 7\nkind 9up\nkind good\nrain\nrain x\nrain 1 2\nlike nothing\nlike\ncolor 1 1\nloop\nloop a.ogg loud\neffect\nstrike\nfoo 1\n"
              "sound\nsound bang a.ogg\nsound sand\nsound sand a.ogg loud\ntexture snow\ntexture sky a.dds\ntexture snow a.dds,b.dds\n"
              "material snow\nmaterial lava Lava\nmap here\nclimate\nclear 1\n", kinds, "w/", &complaints);
    for (const std::string& one : complaints)
        std::printf("  %s\n", one.c_str());
    // Each of the lines but those that begin or say something good: "kind 7" is the engine's storm by its number.
    CHECK(complaints.size() == 25);
    Kind good = Clear;
    CHECK(kinds.find("good", good) && kinds.levelsOf(good).rain == 1.0f && kinds.size() == KindCount + 1);
    CHECK(!file.sound("sand") && !file.texture("snow") && !file.material("snow") && file.climates() == 0);

    // As many as there is room for.
    std::string many;
    for (int i = 0; i < 60; ++i)
        many += "kind k" + std::to_string(i) + "\ncloud 1\n";
    many += "kind more\nloop a\nloop b\nloop c\nloop d\nloop e\n";
    complaints.clear();
    Kinds full;
    File().read(many, full, "", &complaints);
    CHECK(full.size() == kMostKinds && complaints.size() == 2u * (60 - (kMostKinds - KindCount)) + 6u);

    // Anything at all: it must come back.
    std::srand(1);
    const char* const words[] = { "kind", "climate", "map", "sound", "texture", "material", "like", "rain", "storm", "wind", "hold", "loop", "effect", "strike",
                                  "color", "\"", "#", ",", "a", "1", "-1e30", "nan", "\n", "\r\n", "\t", " ", "snow", "thunder.near", "\xFF", "/", "\\" };
    for (int i = 0; i < 3000; ++i)
    {
        std::string text;
        for (int j = std::rand() % 200; j > 0; --j)
            text += std::string(words[std::rand() % (sizeof(words) / sizeof(words[0]))]) + (std::rand() % 3 ? " " : "\n");
        Kinds any;
        File here;
        here.read(text, any, "w/", &complaints);
        for (int kind = 0; kind < any.size(); ++kind)
        {
            const Levels& levels = any.levelsOf(kind);
            CHECK(levels.rain >= 0.0f && levels.rain <= 1.0f && levels.wind >= 0.0f && levels.wind <= 60.0f && any.nameOf(kind)[0]);
        }
    }
}

int main()
{
    ofAMod();
    ofALevel();
    parts();
    mistakes();
    std::printf(s_failed ? "%d FAILED\n" : "weather file: all passed\n", s_failed);
    return s_failed ? 1 : 0;
}
