// [CHOSEN, not recovered] The list of graphics settings, the player's file and what decides a value, without the
// engine (docs/graphics-settings.md). Build and run: Code\Tests\graphics_settings.cmd
#include "../BF2/Game/GraphicsSettings.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>

using namespace dice::hfe::graphics;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what)
{
    if (!ok)
    {
        ++g_failures;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

void checkEqual(const std::string& found, const std::string& expected, const std::string& what)
{
    check(found == expected, what + ": \"" + found + "\" instead of \"" + expected + "\"");
}

std::string resolvedValue(const char* name, const Choices& choices, const std::string& base, bool fromMod,
                          const Conditions& conditions = Conditions())
{
    const int index = settingNamed(name);
    return resolved(setting(index), index, choices, base, fromMod, conditions);
}

void theList()
{
    std::set<std::string> names;
    for (int i = 0; i < settingCount(); ++i)
    {
        const Setting& one = setting(i);
        const std::string name = one.name;
        check(names.insert(name).second, name + " is there twice");
        check(settingNamed(name) == i, name + " is found by its name");
        const std::string group = one.group;                // the others are on tabs of their own, with their own way back
        check(ofPicture(one) == (group == "screen" || group == "rate" || group == "edges" || group == "distance" || group == "shadows" || group == "light"
                                 || group == "weather" || group == "pictures"),
              name + " is on the page of the picture, or not");
        const std::vector<std::string> presets = words(one.presets);
        check(presets.size() == 5 || (presets.size() == 1 && presets[0] == "-"), name + " has a value for each preset");
        const std::vector<std::string> places = words(one.values);
        for (int preset = Origin; preset <= Ultra; ++preset)
        {
            const std::string value = presetValue(one, static_cast<Preset>(preset));
            check(value.empty() || validValue(one, value), name + ": a preset gives " + value);
            bool offered = value.empty() || places.empty();
            for (std::size_t k = 0; k < places.size(); ++k)
                offered = offered || sameValue(places[k], value);
            check(offered, name + ": the page can show the preset's " + value);
        }
        for (int preset = Low; preset < Ultra && !places.empty(); ++preset)
        {
            const std::string here = presetValue(one, static_cast<Preset>(preset));
            const std::string next = presetValue(one, static_cast<Preset>(preset + 1));
            check(here.empty() || sameValue(lighter(one, next, here), here), name + " never gets lighter from a preset to the next");
        }
        check(!one.grows || places.size() > 2, name + " grows, so it needs places to step through");
        check(!(one.grows && one.when != AtOnce), name + " grows, so it must change at once");
    }
}

// Which renderer is wanted, which one the game was started with and which one draws.
void theRenderer()
{
    const int index = settingNamed("screen.renderer");
    check(index >= 0, "there is a choice of the renderer");
    if (index < 0)
        return;
    const Setting& one = setting(index);
    checkEqual(words(one.values).front(), "d3d9", "Direct3D 9 is the default");
    check(one.when == AtStart, "another renderer waits for the next start");
    check(!ofPicture(one), "no preset and no \"Reset all\" of the picture touches the renderer");
    for (int preset = Origin; preset <= Ultra; ++preset)
        check(presetValue(one, static_cast<Preset>(preset)).empty(), "no preset chooses a renderer");

    check(rendererState("d3d9", "d3d9", "d3d9") == RendererAsWanted, "nothing was changed");
    check(rendererState("dx12", "dx12", "dx12") == RendererAsWanted, "Direct3D 12 draws as wanted");
    check(rendererState("dx12", "d3d9", "d3d9") == RendererAtNextStart, "just chosen");
    check(rendererState("d3d9", "dx12", "dx12") == RendererAtNextStart, "just given up");
    check(rendererState("d3d9", "dx12", "dx11") == RendererAtNextStart, "given up after it fell back");
    check(rendererState("dx12", "dx12", "dx11") == RendererFellBack, "another start would not help");
    check(rendererState("dx12", "dx12", "d3d9") == RendererFellBack, "nor here");
    check(rendererState("dx12", "dx12", "") == RendererAsWanted, "an engine that does not say it");
    check(rendererState("d3d9", "d3d9", "dx12") == RendererAsWanted && rendererState("d3d9", "d3d9", "dx11") == RendererAsWanted, "asked for on the command line: nothing has failed");
}

// Each setting has its words in every language: "name | label | help".

void theTexts(const char* directory)
{
    static const char* const kLanguages[] = { "english", "french" };
    for (int k = 0; k < 2; ++k)
    {
        const std::string path = std::string(directory) + "/" + kLanguages[k] + ".txt";
        std::ifstream file(path.c_str(), std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        check(!text.empty(), path + " can be read");
        for (int i = 0; i < settingCount(); ++i)
        {
            if (std::string(setting(i).group) == "hidden")      // on no page
                continue;
            const std::string start = std::string("\n") + setting(i).name + " | ";
            const std::size_t at = text.find(start);
            check(at != std::string::npos, path + " names " + setting(i).name);
            const std::size_t bar = at == std::string::npos ? at : text.find(" | ", at + start.size());
            check(bar != std::string::npos && bar < text.find('\n', at + 1), path + " explains " + setting(i).name);
        }
    }
}

void theFile()
{
    Choices written;
    std::string complaint;
    written.setPreset(Custom);
    written.setValue(settingNamed("shadows.size"), "2048");
    written.setValue(settingNamed("image.detailDistance"), "1.25");
    written.setValue(settingNamed("page.key"), "Pause");
    written.wait(settingNamed("video.textures"), "2");
    written.wait(settingNamed("video.resolution"), "3440x1440@165Hz");
    Choices read;
    check(read.read(written.write(), complaint) && complaint.empty(), "a file is read back: " + complaint);
    checkEqual(read.write(), written.write(), "what is read back");
    check(read.preset() == Custom, "the preset is read back");
    checkEqual(read.value(settingNamed("SHADOWS.SIZE")), "2048", "names in any case");
    check(read.waiting().size() == 2, "what waits is read back");

    check(read.read("OpenBF2 graphics 1\r\n\r\n# mine\r\npreset Low\r\nend\r\n", complaint) && complaint.empty(), "line ends of Windows");
    check(read.preset() == Low, "the preset with line ends of Windows");

    check(!read.read("", complaint) && !complaint.empty(), "an empty file");
    check(!read.read("VideoSettings.setTerrainQuality 3\n", complaint) && !complaint.empty(), "another file");
    check(!read.read("OpenBF2 graphics 2\npreset Low\nend\n", complaint) && !complaint.empty(), "another version");
    check(read.preset() == NoPreset && read.value(settingNamed("shadows.size")).empty(), "a refused file leaves nothing");
    check(!read.read("OpenBF2 graphics 1\npreset Low\nshadows.si", complaint) && !complaint.empty(), "a file cut short");
    std::string noise = "OpenBF2 graphics 1\n";
    for (int i = 1; i < 4000; ++i)
        noise += static_cast<char>(i * 37 + (i >> 3));
    read.read(noise + "\nend\n", complaint);
    bool printable = !complaint.empty();
    for (std::size_t i = 0; i < complaint.size(); ++i)
        printable = printable && complaint[i] >= ' ' && complaint[i] <= '~';
    check(printable, "noise gives one plain line of complaint");

    // One bad line costs that line alone.
    check(read.read("OpenBF2 graphics 1\npreset Best\nshadows.size 99999\nshadows.farRange nan\nshadows.level 0.5\n"
                    "shadows.nearRange 80 90\nunknown.thing 1\nvideo.textures 1\nlater shadows.size 1024\n"
                    "image.softCutouts 0\nend\n", complaint), "bad lines do not refuse the file");
    check(complaint.find("8 line(s)") == 0, "they are counted: " + complaint);
    check(read.preset() == NoPreset && read.value(settingNamed("shadows.size")).empty(), "a bad value is left out");
    checkEqual(read.value(settingNamed("image.softCutouts")), "0", "the good line is kept");

    Choices refused;
    refused.setValue(settingNamed("shadows.size"), "4096; quit");
    refused.setValue(settingNamed("page.key"), "F5\nend");
    check(refused.value(settingNamed("shadows.size")).empty() && refused.value(settingNamed("page.key")).empty(), "a value is one word");
}

// [CHOSEN, not recovered] #15. The modern menu and audio implementation can land separately.
void radioSettings()
{
    const int first = settingNamed("sound.spotted"), repeat = settingNamed("sound.spottedRepeat");
    if (first < 0 && repeat < 0) {
        std::puts("radio settings: menu extension absent, skipped");
        return;
    }
    check(first >= 0 && repeat >= 0, "both radio settings are present");
    if (first < 0 || repeat < 0) return;
    Choices written, read;
    std::string complaint;
    written.setValue(first, "65");
    written.setValue(repeat, "0");
    check(read.read(written.write(), complaint) && complaint.empty(), "read the radio settings");
    read.setPreset(Ultra);
    read.forgetPresetValues();
    checkEqual(read.value(first), "65", "reports survive profile reload and preset");
    checkEqual(read.value(repeat), "0", "muted repeats survive profile reload and preset");
    for (int i : {first, repeat}) {
        const Setting& row = setting(i);
        const auto steps = words(row.values);
        check(row.place == ConsoleProperty && row.when == AtOnce && !ofPicture(row) &&
              std::string(row.group) == "volume" && steps.size() == 21, "live radio slider");
        checkEqual(row.target, i == first ? "openbf2.audio.spottedVolume" : "openbf2.audio.spottedRepeat", "property");
        for (size_t j=0; j<steps.size(); ++j) checkEqual(steps[j], std::to_string(j*5), row.name);
        read.forget(i);
        checkEqual(resolvedValue(row.name, read, "100", false), "100", "radio reset");
    }
    std::puts("radio settings: both sliders tested");
}

void whatDecides()
{
    Choices none;
    Conditions strong, weak;
    strong.machine = High;
    weak.machine = Low;
    checkEqual(resolvedValue("shadows.farRange", none, "300", false, weak), "300", "nothing chosen, and the mod says nothing: the game as it is");
    checkEqual(resolvedValue("shadows.level", none, "0", false, strong), "0", "whatever the computer can do");
    checkEqual(resolvedValue("shadows.level", none, "1", true, weak), "1", "what the mod says is taken as it is");
    Choices automatic;
    automatic.setPreset(Automatic);
    checkEqual(resolvedValue("shadows.farRange", automatic, "300", false, weak), "100", "a player who chooses Automatic has it everywhere");
    strong.presets = weak.presets = true;
    checkEqual(resolvedValue("pointer.speed", none, "1", false), "1", "the engine's default");
    checkEqual(resolvedValue("pointer.speed", none, "1.4", true), "1.4", "the mod's value before the default");
    checkEqual(resolvedValue("shadows.farRange", none, "300", false, weak), "100", "nothing chosen is Automatic");
    checkEqual(resolvedValue("shadows.farRange", none, "250", true, strong), "250", "Automatic keeps a mod's lighter value");
    checkEqual(resolvedValue("shadows.farRange", none, "800", true, strong), "300", "but not a heavier one");
    checkEqual(resolvedValue("shadows.farInterval", none, "1", true, strong), "3", "the same when a smaller number is heavier");
    checkEqual(resolvedValue("shadows.farInterval", none, "8", true, strong), "8", "and when it is lighter than any place");

    Choices ultra;
    ultra.setPreset(Ultra);
    checkEqual(resolvedValue("shadows.farRange", ultra, "200", true, weak), "600", "a preset comes before the mod and the machine");
    checkEqual(resolvedValue("pointer.speed", ultra, "1.4", true), "1.4", "a preset leaves the pointer alone");
    ultra.setValue(settingNamed("shadows.farRange"), "150");
    checkEqual(resolvedValue("shadows.farRange", ultra, "200", true), "150", "the player's value comes first");
    ultra.setValue(settingNamed("pointer.speed"), "2");
    ultra.forgetPresetValues();
    checkEqual(resolvedValue("shadows.farRange", ultra, "200", true), "600", "a preset chosen again");
    checkEqual(resolvedValue("pointer.speed", ultra, "1", false), "2", "does not touch what no preset decides");

    Conditions heavy = strong;
    heavy.levelSteps = 2;
    checkEqual(resolvedValue("shadows.farRange", none, "300", false, heavy), "150", "a large level lightens Automatic");
    checkEqual(resolvedValue("shadows.farInterval", none, "3", false, heavy), "5", "in the direction of the setting");
    checkEqual(resolvedValue("shadows.size", none, "4096", false, heavy), "4096", "only what grows with the level");
    checkEqual(resolvedValue("shadows.farRange", ultra, "300", false, heavy), "600", "and not a preset the player chose");
    heavy.rateSteps = 1;
    checkEqual(resolvedValue("shadows.farRange", ultra, "300", false, heavy), "400", "the wanted rate lightens a chosen preset");
    heavy.rateSteps = 40;
    checkEqual(resolvedValue("shadows.farRange", ultra, "300", false, heavy), "100", "down to the light end");
    checkEqual(resolvedValue("video.viewDistance", ultra, "1", false, heavy), "1", "never the view distance");
    checkEqual(lightened(setting(settingNamed("shadows.farRange")), "250", 1), "150", "a value between two places is the lighter one");
    checkEqual(lightened(setting(settingNamed("shadows.farRange")), "50", 1), "50", "below the light end nothing gets heavier");
}

void theMachine()
{
    Machine machine;
    check(machinePreset(machine) == Medium, "an unknown machine");
    machine.videoMegabytes = 24000;
    machine.threads = 24;
    machine.card = "NVIDIA GeForce RTX 4090";
    check(machinePreset(machine) == Ultra, "a strong machine");
    machine.threads = 4;
    check(machinePreset(machine) == Medium, "a strong card with four threads");
    machine.threads = 16;
    machine.videoMegabytes = 6000;
    machine.card = "NVIDIA GeForce GTX 1060 6GB";
    check(machinePreset(machine) == High, "six gigabytes");
    machine.card = "NVIDIA GeForce GTX 780 Ti";
    check(machinePreset(machine) == Medium, "an old card with enough memory");
    machine.card = "Intel(R) UHD Graphics 770";
    machine.videoMegabytes = 128;
    check(machinePreset(machine) == Low, "a card of the processor");
    machine.card = "AMD Radeon(TM) Graphics";
    machine.videoMegabytes = 4096;
    machine.sharedMemory = true;
    check(machinePreset(machine) == Low, "a card without memory of its own");

    checkEqual(screenFormat(1024, 768) + screenFormat(1280, 1024) + screenFormat(1920, 1200), "4:34:316:10", "narrow screens");
    checkEqual(screenFormat(1366, 768) + screenFormat(3840, 2160), "16:916:9", "wide screens");
    checkEqual(screenFormat(2560, 1080) + screenFormat(3440, 1440) + screenFormat(3840, 1600) + screenFormat(5120, 1440), "21:921:921:932:9", "very wide screens");
    check(validValue(setting(settingNamed("screen.format")), "21:9") && !validValue(setting(settingNamed("screen.format")), "17:9"), "formats by name");

    Level level;
    level.objects = 1800;
    level.trees = 1900;
    level.viewDistance = 780.0f;
    check(levelSteps(level) == 0, "a level of the game");
    level.objects = 12071;
    check(levelSteps(level) == 1, "a large level");
    level.objects = 43658;
    check(levelSteps(level) == 2, "a level with very many objects");
}

int play(RateKeeper& keeper, float seconds, float rate, int wanted)
{
    int changes = 0;
    for (int i = 0; i < static_cast<int>(seconds * rate); ++i)
        changes += keeper.frame(1.0f / rate, wanted) ? 1 : 0;
    return changes;
}

void theRate()
{
    RateKeeper keeper;
    check(play(keeper, 60, 100, 0) == 0 && keeper.steps() == 0, "nothing without a wanted rate");
    check(play(keeper, 60, 144, 144) == 0, "nothing while the rate is met");
    play(keeper, 3, 60, 144);
    check(keeper.steps() == 1, "a step after two seconds below");
    play(keeper, 60, 60, 144);
    check(keeper.steps() == RateKeeper::kMostSteps, "no further than the last step");
    play(keeper, 60, 160, 144);
    check(keeper.steps() == RateKeeper::kMostSteps, "just enough does not bring a step back");
    play(keeper, 12, 300, 144);
    check(keeper.steps() == RateKeeper::kMostSteps - 1, "ten seconds well above bring one back");
    keeper.reset();
    int changes = 0;                                // the simulation makes one frame in five long
    for (int i = 0; i < 144 * 60; ++i)
        changes += keeper.frame(i % 5 == 0 ? 0.012f : 0.0055f, 144) ? 1 : 0;
    check(changes == 0, "single long frames do not count");
    check(!keeper.frame(3.0f, 144), "a pause is no frame");
    play(keeper, 3, 60, 144);
    check(keeper.steps() == 1 && keeper.frame(0.01f, 0) && keeper.steps() == 0, "switched off, everything comes back");
}

} // anonymous namespace

static void windows()
{
    const std::vector<std::string> modes = { "800x600@60Hz", "1920x1080@60Hz", "2560x1080@60Hz", "2560x1080@144Hz", "2560x1440@144Hz", "3440x1440@165Hz" };
    check(sizeForWindow(modes, 3424, 1360, 3440, 1440) == "2560x1080@144Hz", "a window on a wide screen: smaller, and as wide for its height");
    check(sizeForWindow(modes, 1904, 1000, 1920, 1080) == "800x600@60Hz", "without one of its shape the largest that there is room for");
    check(sizeForWindow(modes, 640, 480, 640, 480).empty() && sizeForWindow({ "x" }, 3000, 2000, 1920, 1080).empty(), "none fits, none can be read");
}

// What a mod chooses for its players: openbf2.options.start and openbf2.options.presets.
void theMod()
{
    const int grid = settingNamed("card.grid"), shadows = settingNamed("shadows.size");
    check(startValue(grid) == words(setting(grid).values).front(), "without a mod the first value counts");
    check(startOfMod("card.grid", "1").empty() && startValue(grid) == "1", "a mod chooses another one");
    check(!startOfMod("card.grid", "7").empty() && startValue(grid) == "1", "but none that there is not");
    check(startOfMod("shadows.size", "4096").find("openbf2.sunShadows.size") != std::string::npos, "one with a line of its own names it");
    check(!startOfMod("video.textures", "1").empty() && !startOfMod("screen.mode", "window").empty() && !startOfMod("screen.renderer", "dx12").empty()
          && !startOfMod("last.match", "1").empty(), "and there are some that a mod does not choose");
    check(startOfMod("card.gird", "1").find("card.grid") != std::string::npos, "a name that there is not, and those like it");
    const std::string before = presetValue(setting(shadows), High);
    check(presetsOfMod("shadows.size", words("1024 1024 1024 2048 4096")).empty() && presetValue(setting(shadows), High) == "2048" && presetValue(setting(shadows), Ultra) == "4096",
          "the presets of a mod");
    check(!presetsOfMod("shadows.size", words("1024 2048")).empty() && !presetsOfMod("shadows.size", words("1024 1024 1024 2048 100000")).empty()
          && !presetsOfMod("shadows.size", words("1024 1024 - 2048 4096")).empty() && presetValue(setting(shadows), High) == "2048", "five values, and only what there is");
    check(!presetsOfMod("card.grid", words("0 0 0 0 1")).empty(), "a preset is about the picture");
    check(presetsOfMod("shadows.size", words("-")).empty() && presetValue(setting(shadows), High).empty(), "a setting that the presets of a mod leave alone");
    forgetMod();
    check(presetValue(setting(shadows), High) == before && startValue(grid) == words(setting(grid).values).front(), "another mod begins anew");
}

int main(int argc, char** argv)
{
    theMod();
    windows();
    theList();
    theRenderer();
    if (argc > 1)
        theTexts(argv[1]);
    theFile();
    radioSettings();
    whatDecides();
    theMachine();
    theRate();
    if (g_failures)
        std::printf("%d FAILED\n", g_failures);
    else
        std::printf("graphics settings: all checks passed\n");
    return g_failures ? 1 : 0;
}
