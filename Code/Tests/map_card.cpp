// What the card of a level tells (Menu/Modern/ModernMenuCards.h).
// cl /std:c++14 /EHsc map_card.cpp ..\BF2\Menu\Modern\ModernMenuCards.cpp ..\BF2\Game\MapPlan.cpp ..\BF2\Game\MapHatching.cpp
//    ..\BF2\Game\MapDescription.cpp ..\BF2\Game\MatchRules.cpp ..\BF2\Game\Weather\Weather.cpp && map_card
#include "../BF2/Menu/Modern/ModernMenuCards.h"
#include "shipped_contents.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

using namespace modernmenu;

static int s_failed = 0;
static void check(bool good, const char* what)
{
    if (!good)
    {
        ++s_failed;
        std::printf("FAILED: %s\n", what);
    }
}

// A holds a tank of each side and a helicopter for the second one alone; B is nobody's, with a jeep for either; C is a base.
static const char kObjects[] =
    "ObjectTemplate.create ControlPoint A\nObjectTemplate.setControlPointName CPNAME_X_64_plant\nObjectTemplate.team 1\nObjectTemplate.controlPointId 1\nObjectTemplate.radius 50\n"
    "ObjectTemplate.create ControlPoint B\nObjectTemplate.controlPointId 2\n"
    "ObjectTemplate.create ControlPoint C\nObjectTemplate.team 2\nObjectTemplate.controlPointId 3\nObjectTemplate.unableToChangeTeam 1\n"
    "ObjectTemplate.create ObjectSpawner tank\nObjectTemplate.setObjectTemplate 1 ch_tnk_type98\nObjectTemplate.setObjectTemplate 2 ustnk_m1a2\n"
    "ObjectTemplate.create ObjectSpawner heli\nObjectTemplate.setObjectTemplate 2 us_ahe_ah1z\nObjectTemplate.minSpawnDelay 60\n"
    "ObjectTemplate.create ObjectSpawner jeep\nObjectTemplate.setObjectTemplate 1 ch_jeep_nanjing\nObjectTemplate.setObjectTemplate 2 us_jep_hmmwv\n"
    "ObjectTemplate.create ObjectSpawner jet\nObjectTemplate.setObjectTemplate 2 usair_f18\n"
    "ObjectTemplate.create ObjectSpawner battery\nObjectTemplate.setObjectTemplate 2 usart_lw155\n"
    "ObjectTemplate.create ObjectSpawner nest\nObjectTemplate.setObjectTemplate 1 ch_hmg\n"
    "Object.create A\nObject.absolutePosition 0/0/0\nObject.create B\nObject.absolutePosition 400/0/0\nObject.create C\nObject.absolutePosition 0/0/400\n"
    "Object.create tank\nObject.absolutePosition 10/0/0\nObject.setControlPointId 1\nObject.create heli\nObject.absolutePosition 20/0/0\nObject.setControlPointId 1\n"
    "Object.create jeep\nObject.absolutePosition 400/0/10\nObject.setControlPointId 2\nObject.create jet\nObject.absolutePosition 0/0/390\nObject.setControlPointId 3\n"
    "Object.create battery\nObject.absolutePosition 0/0/380\nObject.setControlPointId 3\nObject.create nest\nObject.absolutePosition 5/0/0\nObject.setControlPointId 1\n";

static CardFiles invented()
{
    CardFiles files;
    files.level = [](const std::string& path) {
        return std::string(path.find("GamePlayObjects") != std::string::npos ? kObjects
                           : path == "Heightdata.con" ? "heightmapcluster.setHeightmapSize 1000\n"
                           : path == "Init.con" ? "gameLogic.setTeamName 1 \"CH\"\ngameLogic.setTeamName 2 \"US\"\n" : "");
    };
    files.game = [](const std::string&) { return std::string("gameLogic.setDefaultNumberOfTickets 1 100\n"); };
    files.tweak = [](const std::string& vehicle) {
        return "ObjectTemplate.vehicleHud.hudName \"" + vehicle + "\"\n"
             + (vehicle == "usart_lw155" ? "ObjectTemplate.createComponent StrategicObject\nObjectTemplate.StrategicObject.intactIcon Ingame/battery.tga\n"
                                           "ObjectTemplate.Radio.destroyedMessage artillery_destroyed\n"
                : vehicle == "ch_hmg" ? "ObjectTemplate.setVehicleType VTStationaryMG\n" : "");
    };
    files.picture = [](const std::string& path) { return "game:" + path; };
    files.text = [](const std::string&, const std::string& otherwise) { return otherwise; };
    return files;
}

static const CardVehicle* named(const MapCard& card, const char* name)
{
    for (const CardVehicle& one : card.vehicles)
        if (one.name == name)
            return &one;
    return 0;
}

static const CardSpot* spotOf(const MapCard& card, const char* name)
{
    for (const CardSpot& one : card.spots)
        if (card.vehicles[one.vehicle].name == name)
            return &one;
    return 0;
}

// How much a flag weighs on its map: what it counts in the loss of tickets, the tanks and aircraft that stand there, and whether it is a base.
static void weights()
{
    MapCard card;
    const auto flag = [&](bool base, int counts) {
        CardFlag one = CardFlag();
        one.base = base;
        one.told.value[0] = one.told.value[1] = counts;
        one.weight = 1;
        card.flags.push_back(one);
    };
    const auto stands = [&](int where, int team, bool heavy) {
        CardSpot one = CardSpot();
        one.flag = where;
        one.team = team;
        one.heavy = heavy;
        one.sort = Driven;
        card.spots.push_back(one);
    };
    flag(false, 10), flag(false, 10), flag(false, 10);
    weigh(card);
    check(card.flags[0].weight == 1 && card.flags[1].weight == 1 && card.flags[2].weight == 1 && std::fabs(card.flags[0].share - 1.0 / 3.0) < 1e-9, "flags that are alike are as large as each other");
    card.flags[1].told.value[1] = 20;                                   // for one side alone
    weigh(card);
    check(card.flags[1].weight == 2 && card.flags[0].weight == 0 && std::fabs(card.flags[1].share - 0.5) < 1e-9, "one that counts twice as much is larger, the others smaller");
    card = MapCard();
    flag(true, 0), flag(false, 0), flag(false, 0), flag(false, 0);
    weigh(card);
    check(card.flags[0].weight == 2 && card.flags[1].weight == 1 && card.flags[0].share == 0.0, "a base, where no flag counts");
    stands(1, 1, true), stands(1, 2, true), stands(1, 1, true), stands(1, 2, true), stands(2, 0, true), stands(3, 1, false);
    weigh(card);
    check(card.flags[1].weight == 2 && card.flags[2].weight == 1 && card.flags[3].weight == 0 && card.flags[0].weight == 1, "the tanks of whoever holds it, and a jeep is none");
    card = MapCard();
    weigh(card);
    check(card.flags.empty(), "a map without flags");
}

int main()
{
    const dice::hfe::pages::Contents& shipped = dice::hfe::pages::contents();
    dice::hfe::mapinfo::callThem(shipped.list("vehicles.named"));
    check(shortName("Main Entrance") == "Main Entrance" && shortName("Japan: Main Island: Destroy enemy hangar, fuel tanks and radar sites.") == "Japan: Main Island: Destroy enemy\xE2\x80\xA6",
          "the goals of a match as the name of a flag");
    check(shortName(std::string(30, 'x') + "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9").size() == 30 + 10 + 3, "one long word: not within a letter");
    dice::hfe::mapinfo::Plan plan;
    std::vector<dice::hfe::mapinfo::Leg> legs;
    const MapCard card = cardOf("gpm_cq", 64, invented(), dice::hfe::mapinfo::Description(), plan, legs);

    check(card.vehicles.size() == 8 && card.spots.size() == 8, "each vehicle that one of the sides can have, a battery and a machine gun");
    const CardVehicle* const tank = named(card, "Ch_tnk_type98"), * const theirs = named(card, "Ustnk_m1a2"), * const heli = named(card, "Us_ahe_ah1z"),
                     * const jet = named(card, "Usair_f18");
    check(tank && !tank->later && tank->team == 1 && theirs && theirs->later && theirs->team == 2, "the tank of who holds the flag, and that of who takes it");
    check(heli && heli->later && heli->team == 2 && heli->soonest == 60.0 && heli->flags.size() == 1 && heli->flags[0] == 0, "the helicopter that comes with the flag, and which flag");
    check(jet && !jet->later && jet->flags.size() == 1 && jet->flags[0] == 2, "what stands at a base");
    if (tank && theirs && heli && jet)
        check(jet < tank && tank < theirs && theirs < heli, "first those of a base, then those at a flag, then those that come with one");

    check(tank && tank->held && tank->sort == Driven && jet && !jet->held && theirs && !theirs->held && heli && !heli->held,
          "a tank at a flag that the enemy can take is not for good, a jet at a base is");
    const CardVehicle& last = card.vehicles.back(), & battery = card.vehicles[card.vehicles.size() - 2];
    check(last.sort == Gun && last.kind == "mg" && last.name == "Ch_hmg" && last.held && battery.sort == Asset && battery.kind == "artillery" && battery.name.empty()
          && battery.icon == "game:Ingame/Minimap/Icons/icon_artillery" && !battery.held && battery.team == 2, "after them what the commander uses, then the weapons that stay");
    check(card.spots.back().sort == Gun && card.spots.back().held && card.spots[card.spots.size() - 2].sort == Asset, "the same on the map");

    CardFiles bare = invented();
    bare.picture = [](const std::string& path) { return path.find("Minimap/Icons/icon_") == std::string::npos ? "game:" + path : std::string(); };
    const MapCard without = cardOf("gpm_cq", 64, bare, dice::hfe::mapinfo::Description(), plan, legs);
    check(without.vehicles.size() == 8 && without.vehicles[6].icon == "page:/images/asset_artillery.png", "a mod without the marks gets those of the page");

    std::string dark("DDS ", 4);
    dark.resize(128 + 16 * 8);
    dark[12] = dark[16] = 16;                               // 16 x 16, 16 blocks
    dark.replace(84, 4, "DXT1");
    check(allBlack(dark), "an icon that is black everywhere");
    std::string light = dark;
    light[128 + 8 * 9] = light[128 + 8 * 9 + 1] = '\xFF';
    check(!allBlack(light), "one with a white block");
    std::string solid = dark;
    solid.replace(84, 4, "DXT5");
    solid.resize(128 + 16 * 16);
    solid[128] = solid[128 + 16] = '\xFF';                  // of the alpha
    check(allBlack(solid) && !allBlack(dark.substr(0, 200)) && !allBlack("nothing of the kind"), "alpha is no colour, and a cut file is left alone");

    const CardSpot* const taken = spotOf(card, "Ch_tnk_type98"), * const waiting = spotOf(card, "Ustnk_m1a2"), * const free = spotOf(card, "Us_ahe_ah1z");
    check(taken && taken->team == 1 && !taken->later && !taken->quiet && waiting && waiting->quiet, "one picture for a place that both sides use");
    check(free && !free->quiet && free->later && free->team == 2 && free->flag == 0, "a place that is empty at the start shows what comes there");
    const CardSpot* const first = spotOf(card, "Ch_jeep_nanjing"), * const second = spotOf(card, "Us_jep_hmmwv");
    check(first && first->team == 0 && first->later && !first->quiet && second && second->quiet, "at a flag of nobody it is for whoever takes it");

    check(card.flags.size() == 3 && card.flags[0].name == "Plant" && std::fabs(card.flags[0].reach[2] - 100.0 / card.metres) < 1e-9
          && std::fabs(card.flags[0].reach[0] + card.flags[0].reach[2] / 2.0 - card.flags[0].x) < 1e-9 && card.flags[0].told.radius == 50.0
          && card.flags[2].base, "the reach of a flag, in sizes of the frame");

    // The flags of a layout for a match against bots: no text has their names, that of another size does.
    CardFiles words = invented();
    const std::function<std::string(const std::string& path)> level = words.level;
    words.level = [level](const std::string& path) {
        std::string file = level(path);
        const char* const names[3][2] = { { "CPNAME_X_64_plant", "CPNAME_X_SP32_mainentrance" }, { "ControlPoint B\n", "ControlPoint B\nObjectTemplate.setControlPointName CPNAME_X_SP32_crane\n" },
                                          { "ControlPoint C\n", "ControlPoint C\nObjectTemplate.setControlPointName 16_WakeIsland_2007_CP_NorthBase\n" } };
        for (const auto& name : names)
            if (file.find(name[0]) != std::string::npos)
                file.replace(file.find(name[0]), std::strlen(name[0]), name[1]);
        return file;
    };
    dice::hfe::mapinfo::Plan bots;
    words.text = [](const std::string& key, const std::string& otherwise) { return key == "CPNAME_X_32_mainentrance" ? std::string("Entr\xC3\xA9" "e") : otherwise; };
    const MapCard alone = cardOf("gpm_cq", 64, words, dice::hfe::mapinfo::Description(), bots, legs);
    check(alone.flags.size() == 3 && alone.flags[0].name == "Entr\xC3\xA9" "e", "a flag without a word of its own has that of another layout");
    check(alone.flags.size() == 3 && alone.flags[1].name == "Crane" && alone.flags[2].name == "North Base", "and else the part of its name that is its own");

    dice::hfe::matchrules::Rules rules;
    rules.choose(dice::hfe::matchrules::Vehicles, dice::hfe::matchrules::OnFoot);
    const MapCard onFoot = underRules(card, rules);
    check(onFoot.vehicles.size() == 2 && onFoot.spots.size() == 2 && onFoot.vehicles[0].sort == Asset && onFoot.vehicles[onFoot.spots[1].vehicle].sort == Gun
          && onFoot.flags.size() == 3, "on foot there are none, but what the commander uses and the weapons stay");

    // A place of the world, as the spawn page has it, and the same on the card.
    check(std::fabs(card.across(card.flags[0].told.x) - card.flags[0].x) < 1e-9 && std::fabs(card.down(card.flags[0].told.z) - card.flags[0].y) < 1e-9
          && std::fabs(card.across(card.flags[1].told.x) - card.flags[1].x) < 1e-9, "a place of the world is found on the card");

    // What is written below the zones: in the frame, and none on another.
    const auto apart = [](const std::vector<MapLabel>& all) {
        for (std::size_t i = 0; i < all.size(); ++i)
            for (std::size_t k = i + 1; k < all.size(); ++k)
                if (all[i].seen && all[k].seen && all[i].x < all[k].x + all[k].wide && all[k].x < all[i].x + all[i].wide && all[i].y < all[k].y + all[k].high && all[k].y < all[i].y + all[i].high)
                    return false;
        return true;
    };
    const auto inside = [](const std::vector<MapLabel>& all, double wide, double high) {
        for (const MapLabel& one : all)
            if (one.seen && (one.x < 0.0 || one.y < 0.0 || one.x + one.wide > wide || one.y + one.high > high))
                return false;
        return true;
    };
    const auto labelAt = [](double x, double y, double wide, bool seen) { MapLabel one; one.x = x; one.y = y; one.wide = wide; one.high = 24.0; one.seen = seen; return one; };
    std::vector<MapLabel> labels = { labelAt(400, 300, 200, true), labelAt(1100, 500, 260, true), labelAt(420, 310, 180, true), labelAt(390, 330, 210, true) };
    settle(labels, 1144, 874);
    check(labels[0].x == 400 && labels[0].y == 300, "what has room stays where it is");
    check(labels[1].x == 1144 - 6 - 260 && labels[1].y == 500, "what hangs over the edge comes back into the frame");
    check(labels[2].x == 420 && labels[2].y == 327 && labels[3].y == 354, "and what lies on another goes below it, one after the other");
    check(apart(labels) && inside(labels, 1144, 874), "none is on another");
    labels = { labelAt(500, 860, 200, true), labelAt(520, 855, 200, true), labelAt(510, 850, 200, true) };
    settle(labels, 1144, 874);
    check(apart(labels) && inside(labels, 1144, 874) && labels[1].y < labels[0].y && labels[2].y < labels[1].y, "at the lower edge they go up instead");
    labels = { labelAt(500, 2000, 200, false), labelAt(500, 300, 200, true), labelAt(500, 300, 0, true) };
    settle(labels, 1144, 874);
    check(labels[0].y == 2000 && labels[1].y == 300 && labels[2].x == 500, "a zone out of sight keeps its label with it, and pushes nobody");
    labels = { labelAt(300, -10, 200, true), labelAt(320, 20, 200, true) };
    settle(labels, 1144, 874, 44);
    check(labels[0].y == 50 && labels[1].y == 77, "below the buttons that lie over the upper edge");
    unsigned int dice = 7;
    for (int round = 0; round < 400; ++round)
    {
        labels.clear();
        for (int i = 0; i < 8; ++i)
        {
            const auto next = [&dice](int below) { dice = dice * 1103515245u + 12345u; return static_cast<double>((dice >> 16) % below); };
            labels.push_back(labelAt(next(1300) - 100, next(1000) - 60, 120 + next(180), true));
        }
        settle(labels, 1144, 874);
        check(apart(labels) && inside(labels, 1144, 874), "wherever eight of them are");
    }

    // A flag and its name stay in sight.
    const auto boxAt = [](double x, double y, double wide, double high) { MapLabel one; one.x = x; one.y = y; one.wide = wide; one.high = high; return one; };
    const std::vector<MapLabel> flag = { boxAt(340, 306, 36, 36), boxAt(382, 314, 90, 20) };
    labels = { labelAt(200, 310, 260, true) };
    settle(labels, 1144, 874, 0, flag);
    check(labels[0].x == 200 && labels[0].y == 306 - 24 - 3, "it goes to the side of the flag that is nearer: above it");
    labels = { labelAt(200, 330, 260, true) };
    settle(labels, 1144, 874, 0, flag);
    check(labels[0].y == 342 + 3, "or below it");
    labels = { labelAt(600, 310, 200, true) };
    settle(labels, 1144, 874, 0, flag);
    check(labels[0].x == 600 && labels[0].y == 310, "beside it, it stays");
    std::vector<MapLabel> many;
    for (int i = 0; i < 30; ++i)
        many.push_back(boxAt(340, 30.0 * i, 36, 30));
    labels = { labelAt(200, 310, 260, true) };
    settle(labels, 1144, 874, 0, many);
    check(labels[0].y == 310, "where there is no room beside the flags it rather covers one than being far from its zone");

    // The numbers of the squads: none on another, each as near to its place as can be.
    const auto discAt = [](double x, double y, double size) { MapDisc one; one.x = x; one.y = y; one.size = size; return one; };
    const auto far = [](const MapDisc& one, const MapDisc& other) { return std::sqrt((one.x - other.x) * (one.x - other.x) + (one.y - other.y) * (one.y - other.y)); };
    std::vector<MapDisc> discs = { discAt(100, 100, 30), discAt(200, 100, 30) };
    spread(discs);
    check(discs[0].x == 100 && discs[1].x == 200 && discs[0].y == 100 && discs[1].y == 100, "those with room stay in their places");
    discs = { discAt(100, 100, 30), discAt(100, 100, 30) };
    spread(discs);
    check(std::fabs(discs[0].x - 85) < 0.6 && std::fabs(discs[1].x - 115) < 0.6 && std::fabs(discs[0].y - 100) < 0.01, "two in one place stand side by side, the first of them to the left");
    discs = { discAt(100, 100, 30), discAt(101, 99, 30), discAt(99, 100, 30) };
    spread(discs);
    check(far(discs[0], discs[1]) > 29 && far(discs[0], discs[2]) > 29 && far(discs[1], discs[2]) > 29, "three in one boat can all be read");
    check(std::fabs((discs[0].x + discs[1].x + discs[2].x) / 3 - 100) < 1 && std::fabs((discs[0].y + discs[1].y + discs[2].y) / 3 - 99.7) < 1, "and are about their boat");
    const std::vector<MapDisc> pole = { discAt(100, 100, 40) };
    discs = { discAt(100, 100, 30) };
    spread(discs, pole);
    check(far(discs[0], pole[0]) > 24 && far(discs[0], pole[0]) < 36 && discs[0].y > 100, "who stands at the flag lets it be seen, and has his number below it");
    const std::vector<MapLabel> told = { boxAt(125, 90, 80, 20), boxAt(82, 56, 36, 20) };
    for (const double x : { 95.0, 104.0, 120.0, 150.0, 190.0 })
        for (const double y : { 70.0, 88.0, 99.0, 104.0, 118.0 })
        {
            discs = { discAt(x, y, 30), discAt(x + 3, y, 30) };
            spread(discs, pole, told);
            for (const MapDisc& one : discs)
                for (const MapLabel& box : told)
                    check(one.x + 13 < box.x || one.x - 13 > box.x + box.wide || one.y + 13 < box.y || one.y - 13 > box.y + box.high
                              || std::hypot(one.x - std::max(box.x, std::min(one.x, box.x + box.wide)), one.y - std::max(box.y, std::min(one.y, box.y + box.high))) > 12.0,
                          "the name of the flag and what has been ordered there can be read");
            check(far(discs[0], discs[1]) > 27 && far(discs[0], pole[0]) > 23 && far(discs[1], pole[0]) > 23, "and so can the two and the flag");
        }
    for (int round = 0; round < 400; ++round)
    {
        const auto next = [&dice](int below) { dice = dice * 1103515245u + 12345u; return static_cast<double>((dice >> 16) % below); };
        discs.clear();
        for (int i = 0; i < 9; ++i)
            discs.push_back(discAt(300 + next(120), 300 + next(120), 30));
        const std::vector<MapDisc> before = discs;
        spread(discs);
        double least = 1000, most = 0;
        for (std::size_t i = 0; i < discs.size(); ++i)
        {
            most = std::max(most, far(discs[i], before[i]));
            for (std::size_t k = i + 1; k < discs.size(); ++k)
                least = std::min(least, far(discs[i], discs[k]));
        }
        check(least > 24 && most < 60, "nine of them in a crowd");
        // Where they have moved by a hair, nobody jumps.
        std::vector<MapDisc> later = before;
        for (MapDisc& one : later)
            one.x += 0.05;
        spread(later);
        double jump = 0;
        for (std::size_t i = 0; i < discs.size(); ++i)
            jump = std::max(jump, far(discs[i], later[i]));
        check(jump < 1.0, "all of them moved together");
    }

    // Whoever runs is seen to run: his mark is with him all the way, at any number of pictures a second, and whether his place is new with each of them or not.
    for (const int pictures : { 30, 60, 144, 300 })
        for (const int ticks : { 0, 30, 5, 1 })             // how often he has a new place in a second; 0: with every picture
        {
            MapMotion mark;
            const double speed = 6.0, step = 1.0 / pictures;                // metres in a second
            double behind = 0.0, most = 0.0, before = 0.0;
            for (int i = 1; i <= 6 * pictures; ++i)
            {
                const double clock = i * step, known = ticks ? std::floor(clock * ticks + 1e-9) / ticks : clock;
                const double where[4] = { speed * known, 0.0, 0.0, 0.0 };
                mark.heads(where, clock, 60.0);
                mark.goes(clock);
                if (clock > 3.0)
                {
                    behind = std::max(behind, speed * clock - mark.now[0]);
                    most = std::max(most, mark.now[0] - before);
                }
                before = mark.now[0];
            }
            char what[128];
            std::snprintf(what, sizeof what, "he runs, %d pictures, %d places a second: %.2f m behind, %.2f m at most in a picture", pictures, ticks, behind, most);
            check(behind < speed * (0.12 + (ticks ? 2.0 / ticks : 0.0)), what);
            check(most < 2.5 * speed * step + 0.01, what);
        }

    // He has stood for a while and gets into a vehicle twenty metres away: his mark is there at once, too.
    {
        MapMotion mark;
        double where[4] = { 0.0, 0.0, 0.0, 0.0 };
        for (int i = 0; i < 600; ++i)
            mark.heads(where, i / 120.0, 60.0, 0.1), mark.goes(i / 120.0);
        where[0] = 20.0;
        for (int i = 600; i < 615; ++i)
            mark.heads(where, i / 120.0, 60.0, 0.1), mark.goes(i / 120.0);
        check(mark.now[0] > 19.9, "who has stood for long is followed as fast as anybody");
    }

    // The leader stands or walks by the flag, over it and round it: his number stays with him, and does not go from one side of it to the other at every step.
    const auto shown = [](const MapDisc& one, const MapAside& by) { MapDisc is = one; is.x += by.x; is.y += by.y; return is; };
    const auto stirs = [&dice]() { dice = dice * 1103515245u + 12345u; return ((dice >> 16) % 61) / 100.0 - 0.3; };
    for (const bool keeps : { false, true })
    {
        double rests = 0.0, walks = 0.0;
        int crossings = 0;
        for (double x = 30; x <= 210; x += 7.5)
            for (double y = 30; y <= 170; y += 7.5)
            {
                std::vector<MapAside> by(1);
                std::vector<MapDisc> from;
                for (int i = 0; i < 480; ++i)               // he only breathes
                {
                    discs = { discAt(x + stirs(), y + stirs(), 30) };
                    std::vector<MapDisc> now = discs;
                    if (keeps)
                    {
                        keepRoom(discs, by, 1.0 / 120, pole, told);
                        now[0] = shown(discs[0], by[0]);
                    }
                    else
                        spread(now, pole, told);
                    if (i == 240)
                        from = now;
                    if (i > 240)
                        rests = std::max(rests, far(now[0], from[0]));
                }
            }
        for (int way = 0; way < 24; ++way)
            for (double off = -30.0; off <= 30.0; off += 7.5)
            {
                const double turn = way * 3.14159265 / 12.0, ahead[2] = { std::cos(turn), std::sin(turn) };
                std::vector<MapAside> by(1);
                std::vector<MapDisc> last;
                bool fast = false;
                for (double along = -90.0; along <= 90.0; along += 0.25)            // 30 pixels in a second
                {
                    discs = { discAt(100 + ahead[0] * along - ahead[1] * off, 100 + ahead[1] * along + ahead[0] * off, 30) };
                    std::vector<MapDisc> now = discs;
                    if (keeps)
                    {
                        keepRoom(discs, by, 1.0 / 120, pole, told);
                        now[0] = shown(discs[0], by[0]);
                    }
                    else
                        spread(now, pole, told);
                    if (!last.empty())
                    {
                        const double step = far(now[0], last[0]);
                        walks = std::max(walks, step);
                        crossings += step > 1.5 && !fast;
                        fast = step > 1.5;
                    }
                    last = now;
                }
            }
        std::printf("   %s: he stands, the number goes %.1f pixels; he walks, %.1f at most in a picture, %d times more than 1.5\n", keeps ? "kept" : "anew", rests, walks, crossings);
        if (keeps)
            check(rests < 5.0 && walks < 2.5, "the number of a leader at a flag stays on its side");
    }

    weights();
    std::printf(s_failed ? "%d FAILED\n" : "map card: all checks passed\n", s_failed);
    return s_failed != 0;
}
