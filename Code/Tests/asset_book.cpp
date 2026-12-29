// [CHOSEN, not recovered] docs/command-assets.md: what a mod writes in Weapons/common/RemoteControlledObjects, what it costs to use it, and what a player is told of it. Without the
// engine and without files of the game.
#include "../BF2/Game/Command/AssetBook.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>

using namespace dice::hfe::command;

namespace {

int s_failed = 0;

void check(bool holds, const char* what)
{
    if (holds)
        return;
    ++s_failed;
    std::printf("FAILED: %s\n", what);
}

bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

std::string s_kit;                              // ModKit/Objects/Weapons/common/RemoteControlledObjects, what a mod gets from us

std::string kit(const std::string& name)
{
    std::ifstream in(s_kit + "/" + name, std::ios::binary);
    check(in.good(), ("the file " + name).c_str());
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()) + "\n";
}

// The templates of the original game that a commander has something of.
AssetBook game()
{
    AssetBook book;
    book.read("ObjectTemplate.create RemoteControlledObject SatelliteControlObject\nObjectTemplate.rcType RCSatellite\nObjectTemplate.create RemoteControlledObject UAVControlObject\n"
              "ObjectTemplate.rcType RCUav\nObjectTemplate.create RemoteControlledObject ArtilleryControlObjectUS\nObjectTemplate.rcType RCArtillery\n"
              "ObjectTemplate.create SupplyObject supply_crate\nObjectTemplate.create DropVehicle dropVehicle\nObjectTemplate.create SupplyObject some_repair_pad\n", "the game");
    return book;
}

const AssetSheet& of(const AssetBook& book, const char* id)
{
    static const AssetSheet s_none;
    const AssetSheet* const found = book.find(id);
    if (!found)
        std::printf("no asset %s\n", id);
    return found ? *found : s_none;
}

void nothingWritten()
{
    AssetBook book = game();
    book.read("", "Command/a.con");
    check(book.finish().empty(), "nothing is wrong with nothing");
    check(book.all().size() == 5, "the five of the game");
    check(book.all()[AssetScan].id == "scan" && book.all()[AssetDrone].id == "drone" && book.all()[AssetArtillery].id == "artillery" && book.all()[AssetCrate].id == "crate"
              && book.all()[AssetVehicle].id == "vehicle", "in the order of the game");
    for (const AssetSheet& one : book.all())
        check(one.standard && one.reloadTime < 0.0f && one.duration < 0.0f && one.radius < 0.0f && one.dials.empty() && one.charges < 0.0f, "and nothing about them has changed");
    check(!book.changes(), "a mod without lines has the original");
    check(of(book, "scan").needs == "satellite" && of(book, "drone").needs == "uav" && of(book, "artillery").needs == "guns" && of(book, "crate").needs.empty(), "each with what it hangs on");
}

void edited()
{
    AssetBook book = game();
    book.read("rem the drone\n"
              "ObjectTemplate.active UAVControlObject\r\n"
              "ObjectTemplate.asset.duration 45\n"
              "  ObjectTemplate.Asset.reloadTime   60 \n"
              "ObjectTemplate.asset.radius 120\n"
              "ObjectTemplate.create Something\n"
              "ObjectTemplate.active supply_crate\n"
              "ObjectTemplate.asset.reloadTime 30\n",
              "Command/a.con");
    check(book.finish().empty(), "all of it is understood");
    check(near(of(book, "drone").duration, 45) && near(of(book, "drone").reloadTime, 60) && near(of(book, "drone").radius, 120), "its values");
    check(near(of(book, "crate").reloadTime, 30) && of(book, "crate").duration < 0.0f, "each has its own");
    check(book.changes(), "something is different now");
    book.read("ObjectTemplate.active UAVControlObject\nObjectTemplate.asset.radius 80\n", "Levels/x/Command/a.con");
    check(near(of(book, "drone").radius, 80) && near(of(book, "drone").duration, 45), "a map changes what the mod has, line by line");
}

void dials()
{
    AssetBook book = game();
    book.read("ObjectTemplate.active ArtilleryControlObjectUS\n"
              "ObjectTemplate.asset.reloadTime 60\n"
              "ObjectTemplate.asset.choice shells 4 x0.6\n"
              "ObjectTemplate.asset.choice shells 8 x1\n"
              "ObjectTemplate.asset.choice shells 16 x1.8\n"
              "ObjectTemplate.asset.choice radius 25 x1.3\n"
              "ObjectTemplate.asset.choice radius 50 x1\n"
              "ObjectTemplate.asset.choice radius 90 x1.1\n"
              "ObjectTemplate.asset.start shells 8\n"
              "ObjectTemplate.asset.start radius 50\n",
              "Command/a.con");
    check(book.finish().empty(), "dials are understood");
    {
        // what the engine has for a mod that says nothing of the guns and of the drone
        AssetBook plain = game();
        plain.read(kit("../../ZZ_OpenBF2/Commander.con"), "the engine");
        check(plain.finish().empty(), "its own lines are understood");
        AssetSheet his = *plain.find("artillery");
        const AssetSheet drone = *plain.find("drone");
        const std::vector<int> none;
        check(near(valueOf(his, none, "shells", 24.0f), 24) && near(reloadOf(his, none, 60.0f), 60) && near(valueOf(drone, none, "duration", 35.0f), 35)
              && near(valueOf(drone, none, "radius", 100.0f), 100) && near(reloadOf(drone, none, 60.0f), 45) && wordOf(drone, none, "mode", "") == "sweep", "as it stands it is the original, but for a drone that is ready sooner");
        his.dials[0].own = 20.0f;               // the engine knows how many its guns have: AssetEngine
        const int forty = placeOf(his.dials[0], 40.0f), narrow = placeOf(his.dials[1], 25.0f);
        check(near(valueOf(his, { forty }, "shells", 20.0f), 40) && near(costAt(his.dials[0], forty), 1.85f) && near(costAt(his.dials[0], -1), 1.0f) && near(costAt(his.dials[0], 0), 0.4f)
              && near(costAt(his.dials[0], placesOf(his.dials[0]) - 1), 2.7f), "any number of shells, and the more the longer it takes");
        float times = 0.0f;
        check(!timesOf(his, { forty, narrow }, "radius", times) && near(valueOf(his, { forty, narrow }, "radius", -1.0f), 25), "a tight salvo, in metres");
        check(near(valueOf(his, none, "radius", -1.0f), -1.0f), "what nobody knows stays unknown");
        check(near(numberAt(his.dials[1], 9999), 150) && placeOf(his.dials[1], 1000.0f) == placesOf(his.dials[1]) - 1 && placeOf(his.dials[1], 0.0f) == 0, "never beyond its ends");
        check(near(valueOf(his, { 9999 }, "shells", 20.0f), 20), "who asks for nonsense has it as it stands");
        plain.read("ObjectTemplate.active ArtilleryControlObjectUS\nObjectTemplate.asset.choice shells 6 x0.6\nObjectTemplate.asset.choice shells 15 x1\nObjectTemplate.asset.start shells 15\n"
                   "ObjectTemplate.asset.range radius 30 90 10 x2 x3\nObjectTemplate.asset.start radius 60\n"
                   "ObjectTemplate.active UAVControlObject\nObjectTemplate.asset.noChoice radius\nObjectTemplate.asset.duration 50\n", "mod.con");
        check(plain.finish().empty(), "a mod writes its own");
        const AssetSheet own = *plain.find("artillery"), looks = *plain.find("drone");
        check(own.dials.size() == 3 && own.dials[0].name == "shells" && own.dials[0].notches.size() == 2 && near(valueOf(own, none, "shells", 24.0f), 15)
              && near(valueOf(own, none, "radius", 50.0f), 60) && placesOf(own.dials[1]) == 7, "which stands there instead of ours, and the others stay");
        check(looks.dials.size() == 5 && looks.dials[2].name == "duration" && near(looks.dials[2].own, 50) && near(valueOf(looks, none, "duration", 35.0f), 50), "one is taken away; another begins at what the mod has written");
        // Along a way: Route.h
        check(canRoute(drone) && !canRoute(his) && !canRoute(*plain.find("scan")) && wordOf(drone, none, "path", "") == "still", "a drone can fly along a way, and stays where it is until somebody says so");
        const std::vector<int> about = { 0, 2 };
        check(drone.dials[1].name == "path" && wordOf(drone, about, "path", "") == "back" && near(reloadOf(drone, about, 60.0f), 58.5f) && near(reloadOf(drone, stillOf(drone, about), 60.0f), 45.0f)
              && stillOf(drone, about)[0] == 0 && stillOf(drone, none).size() == 2, "it costs something, and nothing without a way");
        check(stillOf(his, { 4 }) == std::vector<int>(1, 4), "what has no such dial stands as it did");
        plain.read("ObjectTemplate.active UAVControlObject\nObjectTemplate.asset.noChoice path\nObjectTemplate.asset.speed 35\n", "map.con");
        check(plain.finish().empty() && !canRoute(*plain.find("drone")) && near(valueOf(*plain.find("drone"), none, "speed", 22.0f), 35), "a map takes that away, or says how fast it is");
        plain.read("ObjectTemplate.active UAVControlObject\nObjectTemplate.asset.path loop\n", "map.con");
        check(plain.finish().empty() && canRoute(*plain.find("drone")) && wordOf(*plain.find("drone"), none, "path", "") == "loop", "or has it always fly along one");
        AssetSheet heard;
        check(readTold(tellOf(*plain.find("drone")), heard) && canRoute(heard) && near(heard.speed, 35) && heard.path == "loop", "and a player is told of that");
        AssetBook odd = game();
        odd.read("ObjectTemplate.active UAVControlObject\nObjectTemplate.asset.speed 1\nObjectTemplate.asset.speed 900\nObjectTemplate.asset.path sideways\nObjectTemplate.active supply_crate\nObjectTemplate.asset.speed 40\nObjectTemplate.asset.path back\n", "bad.con");
        check(odd.finish().size() == 5 && odd.find("drone")->speed < 0.0f, "how fast a drone can be is not how fast a shell can be, and a crate has neither");
        AssetBook wrong = game();
        wrong.read("ObjectTemplate.active ArtilleryControlObjectUS\nObjectTemplate.asset.range radius 90 30 10\nObjectTemplate.asset.range radius 0 1000 1\nObjectTemplate.asset.range colour 1 5 1\nObjectTemplate.asset.range shells 1 5\n"
                   "ObjectTemplate.asset.range shells 1 5 1 x0 x2\n", "bad.con");
        check(wrong.finish().size() == 5 && wrong.find("artillery")->dials.empty(), "what makes no sense");
        AssetSheet told;
        check(readTold(tellOf(his), told) && told.dials.size() == 3 && near(told.dials[0].own, 20) && near(told.dials[0].most, 60) && near(told.dials[1].step, 5) && told.dials[0].start == -1
              && near(reloadOf(told, { forty, narrow }, 60.0f), reloadOf(his, { forty, narrow }, 60.0f)), "a player is told of all that");
        AssetBook early = game();
        early.read(kit("../../ZZ_OpenBF2/Commander.con"), "the engine");
        early.read("ObjectTemplate.active ArtilleryControlObjectUS\nObjectTemplate.asset.choice radius 25 x1\n", "mod.con");
        check(early.finish().empty(), "our own start does not look for a notch that has gone");
        early.read("ObjectTemplate.active ArtilleryControlObjectUS\nObjectTemplate.asset.noChoice\n", "map.con");
        check(early.finish().empty() && early.find("artillery")->dials.empty(), "a map takes them all away");
    }
    const AssetSheet& guns = of(book, "artillery");
    check(guns.dials.size() == 2 && guns.dials[0].name == "shells" && guns.dials[0].notches.size() == 3 && guns.dials[0].start == 1 && guns.dials[1].start == 1, "two dials, each with where it stands");
    check(near(reloadOf(guns, { 2, 2 }, 30.0f), 60 * 1.8f * 1.1f), "16 shells over 90 metres: 1 min 59");
    check(near(reloadOf(guns, { 1, 1 }, 30.0f), 60), "as it stands: what is written");
    check(near(reloadOf(guns, {}, 30.0f), 60) && near(reloadOf(guns, { 9, -4 }, 30.0f), 60), "who says nothing, or nonsense, has it as it stands");
    check(near(valueOf(guns, { 2, 0 }, "shells", 5.0f), 16) && near(valueOf(guns, { 2, 0 }, "radius", 5.0f), 25) && near(valueOf(guns, { 2, 0 }, "rhythm", 5.0f), 5), "what has been chosen; what has no dial is as it was");
    check(near(reloadOf(guns, { 0, 1 }, 30.0f, 15.0f), 60 * 0.6f + 15.0f), "a damaged post costs seconds more");
    check(near(reloadOf(guns, { 0, 1 }, 30.0f, 15.0f, 2.0f), (60 * 0.6f + 15.0f) * 2.0f), "away from it twice as long");
    AssetBook plain = game();
    plain.finish();
    check(near(reloadOf(of(plain, "artillery"), {}, 30.0f), 30), "a mod that writes nothing keeps what its guns have");
    check(near(reloadOf(of(plain, "artillery"), {}, 1.0f), 5), "never below five seconds");
    check(near(valueOf(of(book, "artillery"), {}, "delay", 2.0f), 2), "a value that nobody has written");
}

void added()
{
    AssetBook book = game();
    book.read("ObjectTemplate.create RemoteControlledObject tomahawk\nObjectTemplate.rcType RCStrike\n"
              "ObjectTemplate.asset.name \"Missile de croisi\xC3\xA8re\"\n"
              "ObjectTemplate.asset.post RCSatellite\n"
              "ObjectTemplate.asset.projectile bgm109_tomahawk\n"
              "ObjectTemplate.asset.shells 1\n"
              "ObjectTemplate.asset.delay 12\n"
              "ObjectTemplate.asset.reloadTime 300\n"
              "ObjectTemplate.asset.safe 120\n"
              "ObjectTemplate.asset.speed 70\n"
              "ObjectTemplate.create RemoteControlledObject truck\nObjectTemplate.rcType RCDrop\n"
              "ObjectTemplate.asset.object us_truck ch_truck\n"
              "ObjectTemplate.asset.from anywhere\n"
              "ObjectTemplate.asset.charges 3\n"
              "ObjectTemplate.asset.first 60\n",
              "Command/t.con");
    check(book.finish().empty(), "assets of a mod are understood");
    check(book.all().size() == 7 && book.all()[5].id == "tomahawk" && !book.all()[5].standard && book.all()[5].kind == KindStrike, "after the five");
    const AssetSheet& missile = of(book, "tomahawk");
    check(missile.name == "Missile de croisi\xC3\xA8re" && missile.projectile == "bgm109_tomahawk" && near(missile.shells, 1) && near(missile.delay, 12) && near(missile.safe, 120) && near(missile.speed, 70), "with their values");
    check(missile.from == FromPost && of(book, "truck").from == FromAnywhere && of(book, "scan").from == FromPost && of(book, "crate").from == FromLink, "from where they can be asked for");
    check(of(book, "truck").object[0] == "us_truck" && of(book, "truck").object[1] == "ch_truck" && near(of(book, "truck").charges, 3) && near(of(book, "truck").first, 60), "an object for each side");
    check(of(book, "truck").name == "truck", "without a name it is called as it is written");
    check(book.indexOf("tomahawk") == 5 && book.indexOf("scan") == AssetScan && book.indexOf("nobody") == -1, "each has its number");
    book.read("ObjectTemplate.create RemoteControlledObject one\nObjectTemplate.rcType RCDrop\nObjectTemplate.asset.object crate\n", "Command/u.con");
    check(book.finish().empty() && of(book, "one").object[1] == "crate", "one object is for both");
}

void wrong()
{
    AssetBook book = game();
    book.read("ObjectTemplate.asset.radius 40\n"                        // of what?
              "ObjectTemplate.active tank\n"                        // there is none
              "ObjectTemplate.asset.radius 41\n"                        // still of nothing, and one word is enough
              "ObjectTemplate.active UAVControlObject\n"
              "ObjectTemplate.asset.radius many\n"
              "ObjectTemplate.asset.radius 90000\n"
              "ObjectTemplate.asset.radus 50\n"
              "ObjectTemplate.asset.projectile bomb\n"                  // a drone has none
              "ObjectTemplate.asset.choice radius 50\n"                 // what does it cost?
              "ObjectTemplate.asset.choice radius 50 x-1\n"
              "ObjectTemplate.asset.start radius 70\n"
              "ObjectTemplate.asset.duration 20\n"
              "ObjectTemplate.create RemoteControlledObject drone\nObjectTemplate.rcType RCStrike\n"              // there is one already
              "ObjectTemplate.create RemoteControlledObject big\n"
              "ObjectTemplate.create RemoteControlledObject big\nObjectTemplate.rcType bomber\n"
              "ObjectTemplate.create RemoteControlledObject a|b\nObjectTemplate.rcType RCStrike\n"
              "ObjectTemplate.create RemoteControlledObject empty\nObjectTemplate.rcType RCStrike\n"              // never says what falls
              "ObjectTemplate.create RemoteControlledObject hollow\nObjectTemplate.rcType RCDrop\n"
              "ObjectTemplate.create RemoteControlledObject good\nObjectTemplate.rcType RCStrike\n"
              "ObjectTemplate.asset.projectile shell\n",
              "Command/w.con");
    const std::vector<std::string> said = book.finish();
    check(near(of(book, "drone").duration, 20) && of(book, "drone").radius < 0.0f && of(book, "drone").dials.empty(), "a line that makes no sense changes nothing, the good ones count");
    check(book.all().size() == 6 && book.find("good") && !book.find("empty") && !book.find("hollow") && !book.find("big"), "what cannot work is not there, the rest is");
    check(said.size() == 13, "each of them is told once");
    for (const std::string& one : said)
        check(one.compare(0, 14, "Command/w.con:") == 0, "with its file");
    check(!said.empty() && said[0].compare(0, 16, "Command/w.con:5:") == 0, "and its line");
}

void limits()
{
    AssetBook book = game();
    std::string text;
    for (int i = 0; i < 60; ++i)
        text += "ObjectTemplate.create RemoteControlledObject a" + std::to_string(i) + "\nObjectTemplate.rcType RCStrike\nObjectTemplate.asset.projectile p\n";
    text += "ObjectTemplate.active a1\n";
    for (int i = 0; i < 20; ++i)
        text += "ObjectTemplate.asset.choice shells " + std::to_string(i + 1) + " x1\n";
    for (int i = 0; i < 9; ++i)
        text += "ObjectTemplate.asset.choice d" + std::to_string(i) + " 1 x1\n";
    book.read(text, "Command/l.con");
    check(!book.finish().empty(), "too much is told");
    check(book.all().size() == static_cast<std::size_t>(kMostAssets), "no more than there can be numbers for");
    check(of(book, "a1").dials.size() == static_cast<std::size_t>(kMostDials) && of(book, "a1").dials[0].notches.size() == static_cast<std::size_t>(kMostNotches), "nor more dials and notches than a page has room for");
}

void taken()
{
    AssetBook book = game();
    book.read("ObjectTemplate.active SatelliteControlObject\nObjectTemplate.asset.enabled 0\nObjectTemplate.create RemoteControlledObject x\nObjectTemplate.rcType RCStrike\nObjectTemplate.asset.projectile p\nObjectTemplate.active x\nObjectTemplate.asset.enabled 0\nObjectTemplate.active nobody\nObjectTemplate.asset.enabled 0\n", "Command/r.con");
    check(book.finish().size() == 1, "one of them is not there");
    check(book.all().size() == 5 && of(book, "scan").removed && !book.find("x"), "one of the five keeps its number and is off, another one is gone");
    check(book.changes(), "that is a change");
    AssetBook other = game();
    other.read("ObjectTemplate.create RemoteControlledObject x\nObjectTemplate.rcType RCStrike\nObjectTemplate.asset.projectile p\n", "Command/s.con");
    other.finish();
    other.leaveOut("scan");
    other.leaveOut("x");
    check(other.all().size() == 5 && !other.find("x"), "one that the game cannot make is taken out, one of the five is not");
}

void told()
{
    AssetBook book = game();
    book.read("ObjectTemplate.create RemoteControlledObject tomahawk\nObjectTemplate.rcType RCStrike\nObjectTemplate.asset.name \"Missile | 1\"\nObjectTemplate.asset.hint \"Falls after 12 s\"\nObjectTemplate.asset.icon Menu/missile.tga\nObjectTemplate.asset.projectile p\nObjectTemplate.asset.radius 40\nObjectTemplate.asset.reloadTime 90\n"
              "ObjectTemplate.asset.choice shells 1 x1\nObjectTemplate.asset.choice shells 3 x2.5\nObjectTemplate.asset.start shells 3\nObjectTemplate.asset.from anywhere\nObjectTemplate.asset.post RCSatellite\n",
              "Command/t.con");
    book.finish();
    const AssetSheet& sent = of(book, "tomahawk");
    AssetSheet got;
    check(readTold(tellOf(sent), got), "what is sent can be read");
    check(got.id == sent.id && got.kind == sent.kind && got.name == sent.name && got.hint == sent.hint && got.icon == sent.icon && near(got.radius, 40) && near(got.reloadTime, 90) && got.duration < 0.0f && got.from == FromAnywhere && got.needs == "satellite", "it is the same there");
    check(got.dials.size() == 1 && got.dials[0].notches.size() == 2 && got.dials[0].notches[1].name == "3" && near(got.dials[0].notches[1].factor, 2.5f) && got.dials[0].start == 1, "with its dials");
    check(got.projectile.empty(), "what falls is the business of the server");
    AssetSheet bad;
    check(!readTold("", bad) && !readTold("nonsense", bad) && !readTold(tellOf(sent).substr(0, 9), bad), "half a line is nothing");
    const std::string whole = tellOf(sent);
    for (std::size_t i = 0; i < whole.size(); ++i)          // whatever comes over the network, it does not fall
    {
        std::string hurt = whole;
        hurt[i] = static_cast<char>(hurt[i] ^ 0x15);
        AssetSheet any;
        readTold(hurt, any);
        readTold(whole.substr(0, i), any);
        check(any.dials.size() <= static_cast<std::size_t>(kMostDials), "never more than there can be");
    }
}

void falling()
{
    for (const float angle : { 90.0f, 60.0f, 20.0f })
        for (const float gravity : { 0.0f, 14.7f, 73.5f })
        {
            const Shot shot = shotAt(100.0f, 50.0f, -30.0f, 400.0f, angle, 1.0f, 150.0f, gravity);
            float x = shot.x, y = shot.y, z = shot.z, vy = shot.vy;
            for (int i = 0; i < 200000 && y > 50.0f; ++i)               // step by step, as the engine lets it fall
            {
                const float step = 0.0005f;
                x += shot.vx * step;
                y += vy * step;
                z += shot.vz * step;
                vy -= gravity * step;
            }
            check(std::fabs(x - 100.0f) < 1.5f && std::fabs(z + 30.0f) < 1.5f, "it falls where it is wanted, whatever its weight");
            check(near(shot.y, 450.0f), "from as high as it is written");
        }
    for (const float least : { 40.0f, 70.0f, 300.0f })
    {
        const Shot shot = shotAt(0.0f, 0.0f, 0.0f, 400.0f, 75.0f, 0.5f, 70.0f, 19.9f, least);
        check(std::sqrt(shot.vx * shot.vx + shot.vy * shot.vy + shot.vz * shot.vz) >= least, "a missile begins as fast as its own engine would make it");
        float px = shot.x, py = shot.y, pz = shot.z, vy = shot.vy;
        for (int i = 0; i < 200000 && py > 0.0f; ++i)
        {
            const float step = 0.0005f, before = vy;
            px += shot.vx * step;
            pz += shot.vz * step;
            vy -= 19.9f * step;
            py += 0.5f * (before + vy) * step;
        }
        check(std::fabs(px) < 1.5f && std::fabs(pz) < 1.5f, "and still falls where it is wanted");
    }
    float x = 0.0f, z = 0.0f, far = 0.0f, other = 0.0f;
    spread(0, 1, 40.0f, 7u, x, z);
    check(x == 0.0f && z == 0.0f, "a single one falls on the place itself");
    int inner = 0;
    for (int i = 0; i < 16; ++i)
    {
        spread(i, 16, 40.0f, 7u, x, z);
        const float away = std::sqrt(x * x + z * z);
        far = away > far ? away : far;
        inner += away < 20.0f ? 1 : 0;
        check(away <= 40.01f, "none outside of the circle");
    }
    check(far > 30.0f && inner >= 3 && inner <= 6, "all over it, a quarter in the inner half");
    spread(3, 16, 40.0f, 8u, other, z);
    spread(3, 16, 40.0f, 7u, x, z);
    check(!near(x, other), "another strike falls otherwise");
}

void judged()
{
    AssetBook book = game();
    book.read("ObjectTemplate.create RemoteControlledObject truck\nObjectTemplate.rcType RCDrop\nObjectTemplate.asset.object truck\nObjectTemplate.asset.post RCSatellite\nObjectTemplate.asset.reloadTime 90\nObjectTemplate.asset.first 60\nObjectTemplate.asset.charges 2\nObjectTemplate.asset.minPlayers 4\n"
              "ObjectTemplate.asset.team 2\n",
              "Command/j.con");
    book.finish();
    const AssetSheet& truck = of(book, "truck");
    AssetUse use;
    AssetCase now;
    now.now = 1000.0;
    now.round = 900.0;
    now.team = 2;
    now.players = 10;
    AssetAnswer said = judge(truck, use, now);
    check(said.ready && said.why[0] == '\0', "all of it is there: ready");
    now.team = 1;
    check(std::string(judge(truck, use, now).why) == "none" && !judge(truck, use, now).ready, "the other side does not have it");
    now.team = 2;
    now.had = false;
    check(std::string(judge(truck, use, now).why) == "none", "a map without the post does not speak of it");
    now.had = true;
    now.stands = false;
    check(std::string(judge(truck, use, now).why) == "destroyed", "the post is down");
    now.cut = true;
    check(std::string(judge(truck, use, now).why) == "flag", "or it stands at a flag that is lost");
    now.cut = false;
    now.stands = true;
    now.inReach = false;
    check(std::string(judge(truck, use, now).why) == "far", "he is too far away");
    now.inReach = true;
    now.players = 3;
    check(std::string(judge(truck, use, now).why) == "few", "too few are there");
    now.players = 4;
    now.round = 970.0;
    said = judge(truck, use, now);
    check(!said.ready && std::string(said.why) == "cooldown" && near(said.left, 30) && near(said.whole, 60), "not in the first minute of the round");
    now.round = 900.0;
    use.at = 980.0;
    use.wait = 90.0f;
    use.used = 1;
    said = judge(truck, use, now);
    check(!said.ready && std::string(said.why) == "cooldown" && near(said.left, 70) && near(said.whole, 90), "it has just been used");
    now.now = 1071.0;
    check(judge(truck, use, now).ready, "and is ready again");
    use.used = 2;
    check(std::string(judge(truck, use, now).why) == "empty", "there were two of them");
    now.now = 100.0;                            // the clock has begun again
    check(std::string(judge(truck, use, now).why) == "empty", "and that does not bring them back");

    // One of the five: what the game says of it, and then what the mod wants.
    AssetBook five = game();
    five.read("ObjectTemplate.active SatelliteControlObject\nObjectTemplate.asset.charges 1\nObjectTemplate.active UAVControlObject\nObjectTemplate.asset.team 1\nObjectTemplate.active supply_crate\nObjectTemplate.asset.enabled 0\nObjectTemplate.active ArtilleryControlObjectUS\nObjectTemplate.asset.first 120\n", "Command/k.con");
    five.finish();
    AssetAnswer game;
    game.ready = true;
    game.why = "";
    AssetCase here;
    here.now = 1000.0;
    here.round = 990.0;
    here.team = 2;
    here.players = 1;
    AssetUse none, once;
    once.used = 1;
    check(limited(of(five, "scan"), none, here, game).ready && std::string(limited(of(five, "scan"), once, here, game).why) == "empty", "one scan and no more");
    check(std::string(limited(of(five, "drone"), none, here, game).why) == "none" && std::string(limited(of(five, "crate"), none, here, game).why) == "none", "not for this side, or not at all");
    said = limited(of(five, "artillery"), none, here, game);
    check(std::string(said.why) == "cooldown" && near(said.left, 110) && !said.ready, "the guns wait two minutes at first");
    game.ready = false;
    game.why = "destroyed";
    check(std::string(limited(of(five, "scan"), once, here, game).why) == "destroyed", "what the game says no to stays no");
    check(limited(of(five, "vehicle"), none, here, AssetAnswer()).why == std::string("none"), "what it does not have it does not get");
}

// What flies: a drone that looks, and one that jams.
void flying()
{
    AssetBook book = game();
    book.read(kit("JammerControlObject.con") + kit("JammerControlObject.tweak"), "the engine");
    book.read("ObjectTemplate.create RemoteControlledObject eye\nObjectTemplate.rcType RCRecon\nObjectTemplate.asset.object my_eye\nObjectTemplate.asset.targets foot air\nObjectTemplate.asset.share commander\nObjectTemplate.asset.radar radarDetectProne 0\n"
              "ObjectTemplate.asset.radar radarMode Continuous\nObjectTemplate.asset.follow 2\nObjectTemplate.active UAVControlObject\nObjectTemplate.asset.measure original\n", "Command/a.con");
    const std::vector<std::string> said = book.finish();
    for (const std::string& line : said)
        std::printf("  %s\n", line.c_str());
    check(said.empty(), "nothing is wrong with what flies");
    const AssetSheet& jammer = of(book, "jammercontrolobject");
    const std::vector<int> none, chosen = { 1, 11, 2 };
    check(jammer.kind == KindJam && jammer.needs == "uav" && jammer.group == "uav" && of(book, "drone").group == "uav" && of(book, "scan").group.empty(), "one trailer, one drone in the air");
    check(wordOf(jammer, none, "effect", "") == "blind" && wordOf(jammer, chosen, "effect", "") == "shield" && jammer.dials[0].notches.size() == 3, "its dials have words");
    check(near(valueOf(jammer, none, "radius", 0.0f), 100.0f) && near(valueOf(jammer, chosen, "radius", 0.0f), 150.0f) && near(valueOf(jammer, chosen, "duration", 0.0f), 20.0f), "and numbers");
    check(near(reloadOf(jammer, none, 60.0f), 60.0f) && near(reloadOf(jammer, { 1, -1, -1 }, 60.0f), 72.0f) && near(reloadOf(jammer, { 2, -1, -1 }, 60.0f), 48.0f), "a minute, more to shield and less to deceive");
    check(near(reloadOf(jammer, none, 60.0f, 0.0f, jammer.follow), 90.0f), "longer if it goes along with a squad");
    const AssetSheet& eye = of(book, "eye");
    check(eye.kind == KindRecon && eye.object[1] == "my_eye" && eye.targets == "foot-air" && eye.share == "commander" && eye.radar.size() == 2 && eye.radar[1].second == "Continuous", "a drone of the mod");
    check(wordOf(eye, none, "targets", "all") == "foot-air" && wordOf(eye, none, "measure", "radar") == "radar" && wordOf(of(book, "drone"), none, "measure", "radar") == "original", "what is written, else what the engine has");

    AssetSheet read;
    check(readTold(tellOf(jammer), read) && read.kind == KindJam && read.dials.size() == 3 && near(read.follow, 1.5f) && read.speed < 0.0f && !canRoute(read) && read.name == "command.asset.jammer", "a player is told of it");
    check(readTold(tellOf(of(book, "drone")), read) && read.follow < 0.0f && readTold(tellOf(of(book, "scan")), read) && read.follow < 0.0f, "one that stays says so");
    const std::vector<int> cheap = { 0, 0, 0 };
    check(near(reloadOf(jammer, cheap, 60.0f), 25.0f), "and there is always a time without it");

    // The five words of an older file are three: what blinds, what shields, and the later of two for the same says what it costs.
    AssetBook older = game();
    older.read("ObjectTemplate.create RemoteControlledObject old\nObjectTemplate.rcType RCJammer\nObjectTemplate.asset.choice effect map x1\nObjectTemplate.asset.choice effect lock x1\nObjectTemplate.asset.choice effect both x1.6\n"
               "ObjectTemplate.asset.choice effect cover x1.2\nObjectTemplate.asset.choice effect decoys x1.3\nObjectTemplate.asset.start effect cover\nObjectTemplate.asset.effect lock\n", "Command/a.con");
    check(older.finish().empty() && of(older, "old").dials.size() == 1 && of(older, "old").dials[0].notches.size() == 4 && of(older, "old").dials[0].notches[0].name == "blind"
              && of(older, "old").dials[0].notches[1].name == "shield" && near(of(older, "old").dials[0].notches[1].factor, 1.2f) && of(older, "old").dials[0].start == 1 && of(older, "old").effect == "shield",
          "older words are read as what they mean now");

    AssetBook less = game();
    less.read(kit("JammerControlObject.con") + kit("JammerControlObject.tweak"), "the engine");
    less.read("ObjectTemplate.active JammerControlObject\nObjectTemplate.asset.enabled 0\n", "Command/a.con");
    less.finish();
    check(!less.find("jammercontrolobject"), "a mod takes it out");

    AssetBook bad = game();
    bad.read("ObjectTemplate.create RemoteControlledObject a\nObjectTemplate.rcType RCJammer\nObjectTemplate.asset.effect all\nObjectTemplate.asset.targets tanks\nObjectTemplate.asset.choice effect loud x1\nObjectTemplate.asset.share everybody\nObjectTemplate.asset.radar mode x\n"
             "ObjectTemplate.create RemoteControlledObject b\nObjectTemplate.rcType RCStrike\nObjectTemplate.asset.effect map\nObjectTemplate.asset.follow 2\nObjectTemplate.asset.projectile c\n", "Command/a.con");
    check(bad.finish().size() == 7, "each line that makes no sense is told");

    AssetCase now;
    now.now = 1000.0;
    now.busy = true;
    now.busyFor = 12.0f;
    AssetUse use;
    const AssetAnswer held = judge(jammer, use, now);
    check(!held.ready && std::string(held.why) == "busy" && near(held.left, 12.0f), "it waits for the other drone");
    use.used = 1;
    use.at = 990.0;
    use.wait = 96.0f;
    check(std::string(judge(jammer, use, now).why) == "cooldown", "its own time comes first");
    AssetAnswer game;
    game.ready = true;
    game.why = "";
    check(std::string(limited(of(book, "drone"), AssetUse(), now, game).why) == "busy", "the drone of the game waits as well");
    now.busy = false;
    check(limited(of(book, "drone"), AssetUse(), now, game).ready, "and is ready when it has come back");
}

// Men out of the sky, and what flies about a place and shoots.
void menAndShips()
{
    AssetBook book = game();
    book.read(kit("ParadropControlObject.con") + kit("ParadropControlObject.tweak"), "the engine");
    book.read("ObjectTemplate.create RemoteControlledObject gunship\nObjectTemplate.rcType RCGunship\nObjectTemplate.asset.body my_plane\nObjectTemplate.asset.orbit 250 600\nObjectTemplate.asset.duration 60\nObjectTemplate.asset.health 1500\n"
              "ObjectTemplate.asset.gun my_shell_105 1 6\nObjectTemplate.asset.gun my_shell_40 4 2.5 450\nObjectTemplate.asset.gunner commander\nObjectTemplate.asset.post RCUav\nObjectTemplate.asset.reloadTime 420\n"
              "ObjectTemplate.active ParadropControlObject\nObjectTemplate.asset.who team\nObjectTemplate.asset.height 0\nObjectTemplate.asset.glide 0.4\n", "Command/a.con");
    const std::vector<std::string> wrong = book.finish();
    for (const std::string& line : wrong)
        std::printf("  %s\n", line.c_str());
    check(wrong.empty(), "nothing is wrong with them");
    const std::vector<int> none;
    const AssetSheet& men = of(book, "paradropcontrolobject");
    check(men.kind == KindReinforce && men.needs.empty() && wordOf(men, none, "who", "squad") == "team" && near(valueOf(men, none, "places", 0.0f), 6.0f) && near(valueOf(men, none, "clear", 0.0f), 80.0f), "how many, for whom");
    check(near(men.height, 0.0f) && near(men.glide, 0.4f), "a mod changes how they come in");
    check(near(reloadOf(men, none, 60.0f), 180.0f) && near(lastsOf(men), 45.0f), "three minutes");
    const AssetSheet& ship = of(book, "gunship");
    check(ship.kind == KindAircraft && ship.object[0] == "my_plane" && ship.object[1] == "my_plane" && near(ship.height, 250.0f) && near(ship.circle, 600.0f) && near(ship.health, 1500.0f), "a ship");
    check(ship.guns.size() == 2 && ship.guns[1].projectile == "my_shell_40" && ship.guns[1].shells == 4 && near(ship.guns[1].every, 2.5f) && near(ship.guns[0].speed, 300.0f) && near(ship.guns[1].speed, 450.0f) && wordOf(ship, none, "gunner", "") == "commander", "and its guns");
    check(near(reloadOf(ship, none, 60.0f), 420.0f) && near(lastsOf(ship), 60.0f) && lastsOf(of(book, "artillery")) == 0.0f, "how long it is there");
    AssetSheet read;
    check(readTold(tellOf(men), read) && read.kind == KindReinforce && read.name == "command.asset.paradrop" && near(read.duration, 45.0f), "a player is told of the men");
    check(readTold(tellOf(ship), read) && read.kind == KindAircraft && near(read.duration, 60.0f), "and of the ship");

    AssetBook ours = game();                             // what everybody can set without a line of the mod
    ours.read(kit("../../ZZ_OpenBF2/Commander.con"), "the engine");
    ours.read(kit("ParadropControlObject.con") + kit("ParadropControlObject.tweak"), "the engine");
    check(ours.finish().empty(), "the dials of the engine are understood");
    const std::vector<int> stands;
    check(of(ours, "artillery").dials.size() == 3 && of(ours, "drone").dials.size() == 6 && of(ours, "scan").dials.size() == 5 && of(ours, "crate").dials.size() == 1
              && of(ours, "vehicle").dials.size() == 1 && of(ours, "paradropcontrolobject").dials.size() == 4, "each of them has some");
    for (const char* const id : { "artillery", "drone", "scan", "crate", "vehicle" })
        check(near(reloadOf(of(ours, id), stands, 100.0f, 0.0f, 1.0f), std::string(id) == "drone" ? 45.0f : 100.0f), "where they stand at first, it is the original");
    check(near(valueOf(of(ours, "crate"), stands, "count", 1.0f), 1.0f) && near(valueOf(of(ours, "crate"), { 2 }, "count", 1.0f), 3.0f) && near(reloadOf(of(ours, "crate"), { 2 }, 60.0f, 0.0f, 1.0f), 168.0f), "three crates take longer");
    check(near(valueOf(of(ours, "vehicle"), { 1 }, "count", 1.0f), 2.0f), "two vehicles");
    const AssetSheet& sky = of(ours, "scan");                       // mode, radius, pace, direction, share
    check(sky.dials[0].name == "mode" && sky.dials[1].name == "radius" && sky.dials[2].name == "pace" && sky.dials[3].name == "direction" && sky.dials[4].name == "share", "the dials of the scan");
    check(wordOf(sky, stands, "mode", "") == "pass" && wordOf(sky, stands, "direction", "") == "east" && wordOf(sky, stands, "share", "") == "commander" && near(valueOf(sky, stands, "pace", 0.0f), 100.0f)
              && near(sky.lying, 100.0f), "where they stand it goes over the level once, as in the original");
    const int wide = placeOf(sky.dials[1], 500.0f);
    check(near(reloadOf(sky, { 0, wide, -1, -1, -1 }, 100.0f, 0.0f, 1.0f), 100.0f) && near(reloadOf(sky, { 1, wide, -1, -1, -1 }, 100.0f, 0.0f, 1.0f), 150.0f), "how wide it is costs nothing where it has no width");
    check(wordOf(sky, { 2, wide }, "mode", "") == "strip" && near(valueOf(sky, { 2, wide }, "radius", 0.0f), 500.0f) && near(reloadOf(sky, { 2, wide, -1, -1, -1 }, 100.0f, 0.0f, 1.0f), 96.0f), "a strip costs less, a wide one more");
    check(near(reloadOf(sky, { 0, -1, 2, 1, 2 }, 100.0f, 0.0f, 1.0f), 160.0f) && wordOf(sky, { 0, -1, 2, 1, 2 }, "share", "") == "team" && wordOf(sky, { 0, -1, 2, 1, 2 }, "direction", "") == "south", "a quick one for all of them");
    const AssetSheet& down = of(ours, "paradropcontrolobject");
    const int ten = placeOf(down.dials[0], 10.0f), low = placeOf(down.dials[2], 120.0f);
    check(near(valueOf(down, stands, "places", 1.0f), 6.0f) && near(valueOf(down, { ten, -1, low }, "height", 1.0f), 120.0f) && near(valueOf(down, { ten, -1, low }, "places", 1.0f), 10.0f)
              && near(reloadOf(down, stands, 0.0f), 180.0f) && near(reloadOf(down, { ten }, 0.0f), 180.0f * (1.0f + 1.4f * 4.0f / 10.0f)), "the paradrop");
    const Dial& pace = of(ours, "drone").dials[5];
    check(pace.name == "pace" && near(valueOf(of(ours, "drone"), stands, "pace", 100.0f), 100.0f) && near(valueOf(of(ours, "drone"), { -1, -1, -1, -1, -1, placeOf(pace, 50.0f) }, "pace", 100.0f), 50.0f)
              && near(reloadOf(of(ours, "drone"), { -1, -1, -1, -1, -1, 0 }, 100.0f, 0.0f, 1.0f), 45.0f), "how fast it searches, which costs nothing");
    const std::vector<int> cone = { 1, -1, -1, -1, 2 };
    check(wordOf(of(ours, "drone"), stands, "targets", "") == "all" && wordOf(of(ours, "drone"), cone, "targets", "") == "ground" && wordOf(of(ours, "drone"), cone, "mode", "") == "cone", "what the drone looks for, and how");

    ours = AssetBook();
    ours.read(kit("ParadropControlObject.con") + kit("ParadropControlObject.tweak"), "the engine");
    ours.read(kit("JammerControlObject.con") + kit("JammerControlObject.tweak"), "the engine");
    ours.read("ObjectTemplate.active ParadropControlObject\nObjectTemplate.asset.places 20\nObjectTemplate.asset.height 0\nObjectTemplate.active JammerControlObject\nObjectTemplate.asset.radius 80\n", "mod.con");
    check(ours.finish().empty() && near(valueOf(of(ours, "paradropcontrolobject"), stands, "places", 1.0f), 20.0f) && of(ours, "paradropcontrolobject").dials[0].most >= 20.0f
              && near(valueOf(of(ours, "paradropcontrolobject"), stands, "height", 200.0f), 0.0f) && near(of(ours, "paradropcontrolobject").dials[2].least, 0.0f), "it reaches as far as the number of the mod");
    check(near(valueOf(of(ours, "jammercontrolobject"), stands, "radius", 1.0f), 80.0f) && near(reloadOf(of(ours, "jammercontrolobject"), stands, 60.0f), 60.0f), "and costs nothing more there");

    AssetBook two = game();                     // one for each army, as with the guns of the game
    two.read("ObjectTemplate.create RemoteControlledObject JammerControlObjectUS\nObjectTemplate.rcType RCJammer\nObjectTemplate.asset.effect map\n"
             "ObjectTemplate.create RemoteControlledObject JammerControlObjectMEC\nObjectTemplate.rcType RCJammer\nObjectTemplate.asset.effect lock\n", "Weapons/a.con");
    check(two.finish().empty() && two.all().size() == 7 && of(two, "jammercontrolobjectus").effect == "blind" && of(two, "jammercontrolobjectmec").effect == "shield"
              && of(two, "jammercontrolobjectmec").needs == "JammerControlObjectMEC", "each hangs on what carries it");
    two.read("ObjectTemplate.create RemoteControlledObject JammerControlObjectUS\nObjectTemplate.rcType RCJammer\n", "Weapons/b.con");
    check(two.finish().empty() && two.all().size() == 7, "twice the same is once");
    AssetBook without = game();
    without.read("ObjectTemplate.active JammerControlObject\nObjectTemplate.asset.radius 80\n", "Levels/x/Init.con");
    check(without.finish().size() == 1 && without.all().size() == 5 && !without.changes(), "a level that changes what the mod does not have is told so");
    AssetBook later;                            // its lines before its type, as when a .tweak is read first
    later.read("ObjectTemplate.active Late\nObjectTemplate.asset.reloadTime 90\nObjectTemplate.asset.projectile p\nObjectTemplate.create RemoteControlledObject Late\nObjectTemplate.rcType RCStrike\n", "a.tweak");
    check(later.finish().empty() && near(of(later, "late").reloadTime, 90.0f), "the order of its files does not matter");
    for (const std::string& line : AssetBook::lines())          // a console has an object for each of them
    {
        bool known = false;
        for (const char* const type : { "RCUav", "RCGunship" })
        {
            AssetBook one;
            one.read(std::string("ObjectTemplate.create RemoteControlledObject x\nObjectTemplate.rcType ") + type + "\nObjectTemplate.asset.gun a 1 6\nObjectTemplate.asset." + line + "\n", "x");
            bool strange = false;
            for (const std::string& said : one.finish())
                strange = strange || said.find("asset." + line + ": there is no such line") != std::string::npos;
            known = known || !strange;
        }
        check(known, ("the line " + line).c_str());
    }

    // Those that come with the engine, to be copied.
    for (const char* const name : { "modern.con", "ww2.con" })
    {
        const std::string here = __FILE__;
        std::ifstream file(here.substr(0, here.find_last_of("/\\")) + "/../../docs/examples/commander/" + name, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        AssetBook copied = game();
        copied.read(kit("JammerControlObject.con") + kit("JammerControlObject.tweak"), "the engine");
        copied.read(kit("ParadropControlObject.con") + kit("ParadropControlObject.tweak"), "the engine");
        copied.read(text, name);
        const std::vector<std::string> told = copied.finish();
        for (const std::string& line : told)
            std::printf("  %s\n", line.c_str());
        check(!text.empty() && told.empty() && copied.all().size() > 7, name);
    }

    AssetBook other = game();                            // another level: other guns; and never ready again before it has gone
    other.read("ObjectTemplate.create RemoteControlledObject gunship\nObjectTemplate.rcType RCGunship\nObjectTemplate.asset.gun a 1 6\nObjectTemplate.asset.nogun\nObjectTemplate.asset.gun b 2 1\nObjectTemplate.asset.reloadTime 5\nObjectTemplate.asset.duration 90\n", "Command/a.con");
    check(other.finish().empty() && of(other, "gunship").guns.size() == 1 && of(other, "gunship").guns[0].projectile == "b" && near(reloadOf(of(other, "gunship"), none, 60.0f), 105.0f), "other guns");

    AssetBook bad = game();
    bad.read("ObjectTemplate.create RemoteControlledObject a\nObjectTemplate.rcType RCGunship\nObjectTemplate.asset.orbit 10 600\nObjectTemplate.asset.orbit 250\nObjectTemplate.asset.gun x 1 6 5\nObjectTemplate.asset.gun x 0 6\nObjectTemplate.asset.gunner pilot\nObjectTemplate.asset.places 3\n"
             "ObjectTemplate.create RemoteControlledObject b\nObjectTemplate.rcType RCParadrop\nObjectTemplate.asset.who everybody\nObjectTemplate.asset.gun x 1 6\nObjectTemplate.asset.object c\nObjectTemplate.create RemoteControlledObject c\nObjectTemplate.rcType RCStrike\nObjectTemplate.asset.body d\nObjectTemplate.asset.projectile e\n", "Command/a.con");
    check(bad.finish().size() == 11 && !bad.find("a") && bad.find("b"), "what makes no sense, and a ship without a gun");

    // From where it flies to where it aims: there after so many seconds, whatever the shell falls by itself.
    const Shot shot = shotFrom(0.0f, 250.0f, 600.0f, 100.0f, 10.0f, 0.0f, 300.0f, 9.81f);
    const float seconds = std::sqrt(100.0f * 100.0f + 240.0f * 240.0f + 600.0f * 600.0f) / 300.0f;
    check(std::fabs(shot.x + shot.vx * seconds - 100.0f) < 0.1f && std::fabs(shot.z + shot.vz * seconds) < 0.1f && std::fabs(shot.y + shot.vy * seconds - 0.5f * 9.81f * seconds * seconds - 10.0f) < 0.1f, "it hits");
    const Shot fast = shotFrom(0.0f, 250.0f, 600.0f, 0.0f, 0.0f, 0.0f, 50.0f, 9.81f, 200.0f);
    check(std::sqrt(fast.vx * fast.vx + fast.vy * fast.vy + fast.vz * fast.vz) >= 200.0f, "and no slower than the engine of a missile makes it");
}

void looks()
{
    AssetBook book = game();
    book.read("ObjectTemplate.create RemoteControlledObject myjammer\nObjectTemplate.rcType RCJammer\nObjectTemplate.asset.effect map\nObjectTemplate.asset.look snow Dead\nObjectTemplate.asset.lookColor #B28CFF 255/80/72\n"
              "ObjectTemplate.activeSafe RemoteControlledObject UAVControlObject\nObjectTemplate.asset.look images/My_Drone.png\nObjectTemplate.asset.lookFrames 8 20\n", "a.tweak");
    check(book.finish().empty(), "the lines of a look are known");
    const AssetSheet* const jammer = book.find("myjammer") ? book.find("myjammer") : book.find("MyJammer");
    check(jammer && lookOf(*jammer, false) == "snow,#b28cff,1,12" && lookOf(*jammer, true) == "dead,#ff5048,1,12", "one look for its side and one for the other");
    check(lookOf(book.all()[AssetDrone], false) == "images/My_Drone.png,-,8,20" && lookOf(book.all()[AssetDrone], true).empty(), "a picture of the mod for the drone");
    AssetBook bad = game();
    bad.read("ObjectTemplate.activeSafe RemoteControlledObject UAVControlObject\nObjectTemplate.asset.look fog\nObjectTemplate.asset.look ../secret.png\nObjectTemplate.asset.look a|b.png\n"
             "ObjectTemplate.asset.lookColor green\nObjectTemplate.asset.lookColor 1/2/300\nObjectTemplate.asset.lookFrames 0\nObjectTemplate.asset.lookFrames 4 900\n", "b.con");
    check(bad.finish().size() == 7 && lookOf(bad.all()[AssetDrone], false).empty(), "what makes no sense changes nothing, and is said");
}

// docs/command-assets.md, "What a client takes": a server names pictures of the mod, and nothing else of the computer that plays, or of another one.
void namedByAServer()
{
    AssetBook book = game();
    AssetSheet sheet = book.all()[AssetDrone], back;
    for (const char* const good : { "", "images/my_drone.png", "game:Ingame/Commander/uav.dds", "game:Menu/HUD/Texture/My Mod/uav (2).tga" })
    {
        sheet.icon = good;
        check(readTold(tellOf(sheet), back) && back.icon == good, "a picture of the mod");
    }
    for (const char* const bad : { "C:/a.png", "game:C:/a.png", "game:D:\\a.png", "game:x:/a.png", "../../a.png", "game:Menu/../../../a.png", "a.png\" ) image( \"b.png" })
    {
        sheet.icon = bad;
        check(readTold(tellOf(sheet), back) && back.icon.empty() && back.id == sheet.id, "no picture for what is not one of the mod, and the rest of it stays");
    }

    State state, heard;
    ZoneState zone;
    zone.id = 3;
    zone.radius = 120;
    zone.effect = "map";
    for (const char* const good : { "", "snow,#b28cff,1,12", "dead,-,1,12", "-,#ff5048,1,12", "images/My_Drone.png,-,8,20", "fog,-,1,12" })
    {
        zone.look = good;
        state.zones.assign(1, zone);
        check(read(write(state), heard) && heard.zones.size() == 1 && heard.zones[0].look == good, "a look that is one, also a word of a server that knows more of them");
    }
    for (const char* const bad : { "game:x:/a.png,-,1,12", "C:/a.png,-,1,12", "../../a.png,-,1,12", "/a.png,-,1,12", "snow,red,1,12", "snow,#b28cff", "snow,#b28cff,1,12,5", "snow,#b28cff,x,12" })
    {
        zone.look = bad;
        state.zones.assign(1, zone);
        check(read(write(state), heard) && heard.zones.size() == 1 && heard.zones[0].look.empty() && heard.zones[0].radius == 120, "the circle is drawn as usual for what is none");
    }
}

} // anonymous namespace

int main(int count, char** words)
{
    std::string here = __FILE__;
    const std::string::size_type slash = here.find_last_of("\\/");
    s_kit = count > 1 ? words[1] : (slash == std::string::npos ? std::string(".") : here.substr(0, slash)) + "/../../ModKit/Objects/Weapons/common/RemoteControlledObjects";
    menAndShips();
    nothingWritten();
    edited();
    dials();
    added();
    wrong();
    limits();
    taken();
    told();
    judged();
    falling();
    flying();
    looks();
    namedByAServer();
    std::printf(s_failed ? "asset book: %d check(s) failed\n" : "asset book: all checks passed\n", s_failed);
    return s_failed ? 1 : 0;
}
