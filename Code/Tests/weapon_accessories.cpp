// [CHOSEN, not recovered] docs/accessories.md: Game/Kits/Accessories. No game data: the weapon is made up.
#include "../BF2/Game/Kits/Accessories.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace dice::hfe::kits;

static int failures = 0;

static void check(bool right, const char* what)
{
    if (right)
        return;
    std::printf("FAILED: %s\n", what);
    ++failures;
}

static std::string told(const std::vector<const Accessory*>& list)
{
    std::string text;
    for (const Accessory* one : list)
        text += (text.empty() ? "" : " ") + one->name;
    return text;
}

static std::string told(const std::vector<std::string>& list)
{
    std::string text;
    for (const std::string& one : list)
        text += (text.empty() ? "" : " ") + one;
    return text;
}

static bool has(const std::string& text, const std::string& line)
{
    return ("\n" + text).find("\n" + line + "\n") != std::string::npos;
}

static const char kFile[] =
    "rem the optics\r\n"
    "AccessoryTemplate.create acog optic\r\n"
    "AccessoryTemplate.title \"Trijicon ACOG\"\r\n"
    "AccessoryTemplate.icon Ingame/Weapons/acog.dds\r\n"
    "AccessoryTemplate.fits picatinny\r\n"
    "AccessoryTemplate.set zoom.addZoomFactor 0 0.25\r\n"
    "AccessoryTemplate.set zoom.zoomDelay 0.17\r\n"
    "AccessoryTemplate.replace \"\\\"iron\\\"\" \"\\\"acog\\\"\"\r\n"
    "AccessoryTemplate.part acog_piece 0/0.1/0.05\r\n"
    "\r\n"
    "accessorytemplate.create reflex optic\n"
    "AccessoryTemplate.fits picatinny\n"
    "AccessoryTemplate.set zoom.zoomDelay 0.12\n"
    "AccessoryTemplate.create silencer barrel\n"
    "AccessoryTemplate.fits m14x1\n"
    "AccessoryTemplate.fits thread762\n"
    "AccessoryTemplate.set velocity x0.5\n"
    "AccessoryTemplate.swap e_muzz_1p e_muzz_quiet 0/0.05/0.64\n"
    "AccessoryTemplate.swap e_muzz_3p e_muzz_quiet_3p\n"
    "AccessoryTemplate.swap e_smoke none\n"
    "AccessoryTemplate.replace fire.wav fire_s.wav\n"
    "AccessoryTemplate.line ObjectTemplate.cullRadiusScale 2\n"
    "WeaponTemplate.rail USRIF_test optic picatinny\n"
    "WeaponTemplate.rail usrif_test barrel thread762\n"
    "WeaponTemplate.rail pistol barrel m14x1\n"
    "WeaponTemplate.geometry usrif_test optic usrif_test_bare\n"
    "WeaponTemplate.variant usrif_test silencer+reflex usrif_test_ready\n";

static const char kWeapon[] =
    "GeometryTemplate.create BundledMesh usrif_test\n"
    "ObjectTemplate.create GenericFireArm usrif_test\n"
    "ObjectTemplate.geometry usrif_test\n"
    "GeometryTemplate.compressVertexData 1\n"
    "ObjectTemplate.activeSafe GenericFireArm USRIF_test\n"
    "include ../../common/deviation.con \"assaultrifle\" \"iron\"\n"
    "ObjectTemplate.createComponent DefaultZoomComp\n"
    "ObjectTemplate.zoom.zoomDelay 0.15\n"
    "ObjectTemplate.zoom.addZoomFactor 0\n"
    "ObjectTemplate.zoom.addZoomFactor 0.8\n"
    "ObjectTemplate.addTemplate S_usrif_test_Fire1P\n"
    "ObjectTemplate.addTemplate usrif_test_magazine\n"
    "ObjectTemplate.addTemplate e_muzz_1p\n"
    "ObjectTemplate.setPosition 0/0.05/0.46\n"
    "ObjectTemplate.addTemplate e_muzz_3p\n"
    "ObjectTemplate.setPosition 0/0.06/0.51\n"
    "ObjectTemplate.addTemplate e_smoke\n"
    "ObjectTemplate.setPosition 1/2/3\n"
    "ObjectTemplate.animationSystem1P Objects/Weapons/Handheld/usrif_test/AnimationSystem1p.inc\n"
    "ObjectTemplate.velocity 980\n"
    "ObjectTemplate.activeSafe Sound S_usrif_test_Fire1P\n"
    "ObjectTemplate.soundFilename \"objects/weapons/handheld/usrif_test/sounds/fire.wav\"\n"
    "ObjectTemplate.volume 1\n";

void shared()
{
    // one sight for two weapons: its mesh has its own space, and each weapon says where its rail is
    Rack rack;
    std::vector<std::string> complaints;
    readAccessories("AccessoryTemplate.create acog optic\nAccessoryTemplate.fits picatinny\nAccessoryTemplate.part acog_piece\nAccessoryTemplate.eyePoint 0/0.03/-0.12\n"
                          "AccessoryTemplate.create laser side\nAccessoryTemplate.fits picatinny\nAccessoryTemplate.part laser_piece 0.01/0/0\n"
                          "WeaponTemplate.rail scar optic picatinny 0/0.0975/-0.07\nWeaponTemplate.rail m4 optic picatinny 0/0.05/-0.05\nWeaponTemplate.rail m4 side picatinny 0.02/0/0.3\n"
                          "WeaponTemplate.eyePoint scar 0/0.1428/-0.2192/0.59\nWeaponTemplate.place m4 acog 0/0.05/-0.04\n", rack, complaints);
    check(complaints.empty(), "places and eyes are understood");
    const std::string scar = "ObjectTemplate.create GenericFireArm scar\n", m4 = "ObjectTemplate.create GenericFireArm m4\n";
    const std::string one = variantText(rack, "scar", scar, std::vector<std::string>(1, "acog")), other = variantText(rack, "m4", m4, std::vector<std::string>(1, "acog"));
    check(one.find("ObjectTemplate.addTemplate acog_piece\nObjectTemplate.setPosition 0/0.0975/-0.07\n") != std::string::npos, "on the rail of the one");
    check(other.find("ObjectTemplate.addTemplate acog_piece\nObjectTemplate.setPosition 0/0.05/-0.04\n") != std::string::npos, "and where the mod wants it on the other");
    check(variantText(rack, "m4", m4, std::vector<std::string>(1, "laser")).find("ObjectTemplate.setPosition 0.03/0/0.3\n") != std::string::npos, "a part with a place of its own is as far from the rail");
    check(aimedWith(rack, "SCAR", *accessoryOf(rack, "acog")) == "0/0.0153/-0.0292/0.59", "his eye comes behind the sight");
    check(aimedWith(rack, "m4", *accessoryOf(rack, "acog")).empty(), "nothing is known of the eye behind the m4");
    readAccessories("WeaponTemplate.rail scar optic picatinny here\nWeaponTemplate.eyePoint m4 0/1\nWeaponTemplate.place m4\n", rack, complaints);
    check(complaints.size() == 3, "a place is three numbers");

    // its iron sights are not there under a scope, and no other mesh is needed for that
    readAccessories("WeaponTemplate.hide scar optic 0.03/0.1/0.1 -0.03/0.2/0.2\nWeaponTemplate.hide scar optic -0.03/0.1/-0.2 0.03/0.2/-0.15\n", rack, complaints);
    const std::string whole = "GeometryTemplate.create BundledMesh scar\nGeometryTemplate.setSubGeometryLodDistance 1 0 5\n"
                              "ObjectTemplate.create GenericFireArm scar\nObjectTemplate.geometry scar\nGeometryTemplate.create BundledMesh other\nGeometryTemplate.maxTextureRepeat 4\n";
    std::string name;
    const std::vector<std::string> acog(1, "acog");
    check(meshText(rack, "scar", whole, acog, name) == "GeometryTemplate.create BundledMesh scar__optic\nGeometryTemplate.meshOf scar\nGeometryTemplate.setSubGeometryLodDistance 1 0 5\n"
                                                       "GeometryTemplate.hideBox -0.03/0.1/0.1 0.03/0.2/0.2\nGeometryTemplate.hideBox -0.03/0.1/-0.2 0.03/0.2/-0.15\n" && name == "scar__optic",
          "its own mesh, without two boxes of it");
    check(variantText(rack, "scar", whole, acog).find("ObjectTemplate.geometry scar__optic\n") != std::string::npos, "the weapon with a scope has that one");
    check(variantText(rack, "scar", whole, acog, std::function<bool(const std::string&)>(), false).find("ObjectTemplate.geometry scar\n") != std::string::npos, "but not on a server");
    check(meshText(rack, "m4", whole, acog, name).empty() && name.empty(), "nothing is said about the other one");

    // what shines in the glass
    complaints.clear();
    readAccessories("AccessoryTemplate.create holo optic\nAccessoryTemplate.fits picatinny\nAccessoryTemplate.eyePoint 0/0.03/-0.1\n"
                    "AccessoryTemplate.dot a/ring.dds 0/0.03/0.01 0.014/0.011 2.5 1/0.1/0\nAccessoryTemplate.dot a/marks.dds 0/0.03/0.01 0.014/0.011 25 crosshair\n"
                    "WeaponTemplate.dot famas b/dot.dds 0.001/0.12/0.05 0.012 0.5\nWeaponTemplate.eyePoint famas 0/0.12/-0.2/0.3\n"
                    "WeaponTemplate.dot famas b/dot.dds 0/0.12 0.012 0.5\nAccessoryTemplate.dot a/ring.dds 0/0/0 0 2.5\n", rack, complaints);
    check(complaints.size() == 2, "a place has three numbers, and a glass a size");
    double up = 9.0;
    std::vector<Dot> dots = dotsWith(rack, "scar", std::vector<std::string>(1, "holo"), up);
    check(dots.size() == 2 && dots[0].texture == "a/ring.dds" && !dots[0].round && dots[0].high == 0.011 && dots[0].colour[1] == 0.1 && !dots[0].crosshair,
          "a wide glass, and a colour");
    check(dots.size() == 2 && dots[1].texture == "a/marks.dds" && dots[1].crosshair && dots[1].across == 25.0, "marks over it, in the colour of his crosshair");
    check(dots.size() == 2 && std::fabs(dots[1].glass[1] - 0.1275) < 1e-9 && std::fabs(dots[0].glass[1] - 0.1275) < 1e-9 && std::fabs(dots[0].glass[2] + 0.06) < 1e-9
              && std::fabs(up) < 1e-9, "where the rail brings it, and the weapon is level then");
    check(dotsWith(rack, "scar", acog, up).empty() && dotsWith(rack, "scar", std::vector<std::string>(), up).empty(), "nothing in the others");
    dots = dotsWith(rack, "famas", std::vector<std::string>(), up);
    check(dots.size() == 1 && dots[0].round && dots[0].wide == 0.012 && dots[0].glass[0] == 0.001 && dots[0].colour[2] == 1.0 && std::fabs(up - 0.3) < 1e-9,
          "a sight that is a part of the weapon, whose nose points up a little");
    complaints.clear();
    std::string five;
    for (int i = 0; i < 5; ++i)
        five += "WeaponTemplate.dot mp5 b/dot.dds 0/0.1/0.05 0.012 0.5\n";
    readAccessories(five, rack, complaints);
    check(complaints.size() == 1 && dotsWith(rack, "mp5", std::vector<std::string>(), up).size() == kMostDots, "four over each other are enough");
}

// What shines from a weapon, how the world looks in its sight, and other textures on it.
void lights()
{
    Rack rack;
    std::vector<std::string> complaints;
    readAccessories("AccessoryTemplate.create laser side\nAccessoryTemplate.fits rail\nAccessoryTemplate.laser 0.01/0/0.02 0/1/0.2 150\n"
                    "AccessoryTemplate.create both side\nAccessoryTemplate.fits rail\nAccessoryTemplate.lamp 0/0/0.03 1/0.9/0.8 40 30\nAccessoryTemplate.laser 0/0.01/0.03\n"
                    "AccessoryTemplate.create night optic\nAccessoryTemplate.fits rail\nAccessoryTemplate.dot a/ring.dds 0/0.03/0.01 0.014 2.5\nAccessoryTemplate.view night 6 0.3/1/0.4\n"
                    "AccessoryTemplate.create heat optic\nAccessoryTemplate.fits rail\nAccessoryTemplate.set zoom.zoomDelay 0.2\nAccessoryTemplate.view tis/on.con tis/off.con\n"
                    "AccessoryTemplate.create sand camo\nAccessoryTemplate.fits paint\nAccessoryTemplate.texture m4_c.dds m4_sand_c.dds\n"
                    "AccessoryTemplate.create empty side\nAccessoryTemplate.fits rail\n"
                    "WeaponTemplate.rail m4 side rail 0.02/0.05/0.3\nWeaponTemplate.rail m4 optic rail 0/0.1/0\nWeaponTemplate.rail m4 camo paint\n"
                    "WeaponTemplate.lamp mp5 0/0.02/0.2 1/1/1\nWeaponTemplate.view mp5 night\nWeaponTemplate.texture m4 sand m4_sight.dds m4_sand_sight.dds\n", rack, complaints);
    check(complaints.empty(), "each of these lines is known");
    typedef std::vector<std::string> Names;
    std::vector<Ray> rays = raysWith(rack, "m4", Names(1, "laser"));
    check(rays.size() == 1 && !rays[0].lamp && rays[0].colour[1] == 1.0 && rays[0].reach == 150.0, "a green laser");
    check(rays.size() == 1 && std::fabs(rays[0].from[0] - 0.03) < 1e-9 && std::fabs(rays[0].from[1] - 0.05) < 1e-9 && std::fabs(rays[0].from[2] - 0.32) < 1e-9, "from where the rail brings it");
    rays = raysWith(rack, "M4", Names(1, "BOTH"));
    check(rays.size() == 2 && rays[0].lamp && rays[0].wide == 30.0 && !rays[1].lamp && rays[1].colour[0] == 1.0 && rays[1].reach == 200.0, "a lamp and a red laser in one, as nothing else is said");
    rays = raysWith(rack, "mp5", Names());
    check(rays.size() == 1 && rays[0].lamp && rays[0].from[2] == 0.2 && rays[0].reach == 40.0 && rays[0].wide == 36.0, "a lamp that is a part of the weapon");
    check(raysWith(rack, "m4", Names()).empty(), "nothing without one");
    View view;
    check(viewWith(rack, "m4", Names(1, "night"), view) && view.night && view.gain == 6.0 && view.colour[1] == 1.0, "a sight for the night");
    check(viewWith(rack, "m4", Names(1, "heat"), view) && !view.night && view.on == "tis/on.con" && view.off == "tis/off.con", "or the scripts of the mod");
    check(viewWith(rack, "mp5", Names(), view) && view.night && view.gain == 40.0 && !viewWith(rack, "m4", Names(1, "laser"), view), "in the sight of the weapon itself, and in no other");
    check(told(chosen(rack, "m4", { "laser", "night", "sand" })) == "laser night sand", "each of these is a change on its own");
    {
        std::vector<std::string> more;
        readAccessories("AccessoryTemplate.create m203 under\nAccessoryTemplate.fits rail\nAccessoryTemplate.weapon usrif_m203\nWeaponTemplate.rail m4 under rail\n", rack, more);
        check(more.empty() && told(chosen(rack, "m4", { "m203", "laser" })) == "laser m203" && told(weaponsWith(rack, { "laser", "m203" })) == "usrif_m203", "a weapon that comes with one");
    }
    check(chosen(rack, "m4", { "empty" }).empty(), "one that says nothing is not to be had");
    // other textures: the mesh stays the same one
    const std::string whole = "ObjectTemplate.create GenericFireArm m4\nGeometryTemplate.create BundledMesh m4\nObjectTemplate.geometry m4\n";
    std::string name;
    check(paintText(rack, "m4", { "laser", "sand" }, "m4__laser__sand") == "GeometryTemplate.paint m4__laser__sand m4_sight.dds m4_sand_sight.dds\n"
                                                                           "GeometryTemplate.paint m4__laser__sand m4_c.dds m4_sand_c.dds\n", "what is said of the two together comes first");
    check(meshText(rack, "m4", whole, { "sand" }, name).empty() && has(variantText(rack, "m4", whole, { "sand" }), "ObjectTemplate.geometry m4"), "no other mesh for colours");
    check(!isHeavy(rack, "m4", *accessoryOf(rack, "sand")) && !isHeavy(rack, "m4", *accessoryOf(rack, "laser")) && isHeavy(rack, "m4", *accessoryOf(rack, "heat")), "nothing to load with the level");
    // on a weapon that the mod has with a sight on it
    {
        std::vector<std::string> more, left;
        readAccessories("AccessoryTemplate.create acog optic\nWeaponTemplate.variant m4 acog m4_acog\nWeaponTemplate.variant m4 acog+silencer m4_acog_s\nWeaponTemplate.laser m4_acog 0/0.1/0\n"
                        "AccessoryTemplate.create silencer barrel\n", rack, more);
        check(more.empty() && startOf(rack, "m4", { "acog", "sand" }, left) == "m4_acog" && told(left) == "sand", "the colours go on that one");
        check(startOf(rack, "m4", { "acog", "silencer", "sand" }, left) == "m4_acog_s" && told(left) == "sand" && startOf(rack, "m4", { "sand" }, left) == "m4" && told(left) == "sand", "on the one that has most of them");
        check(told(chosen(rack, "m4", { "acog", "sand", "laser" })) == "laser sand acog" && told(chosen(rack, "m4", { "silencer", "sand" })) == "sand", "a silencer is not to be had without the sight");
        check(told(pressed(rack, "m4_acog", { "acog" }, "sand")) == "sand acog", "a kit that has it already");
        check(paintText(rack, "m4_acog", { "sand" }, "m4_acog__sand").find("m4_acog__sand m4_c.dds m4_sand_c.dds") != std::string::npos, "with the textures of the weapon it was made from");
        check(raysWith(rack, "m4", { "acog" }).empty() && raysWith(rack, "m4", { "acog" }, "m4_acog").size() == 1, "and what is a part of its mesh");
    }
    {
        Rack hung;
        std::vector<std::string> wrong;
        readAccessories("AccessoryTemplate.create strobe side\nAccessoryTemplate.fits rail\nAccessoryTemplate.effect e_strobe 0/0.03/0.1\nAccessoryTemplate.effect e_smoke 0/0/0.5 hot\nWeaponTemplate.rail m4 side rail 0.01/0/0.2\n"
                        "WeaponTemplate.effect m4 e_spark 0/0/0.6 fire\nWeaponTemplate.effect m4 e_spark 0/0/0.6 sometimes\nAccessoryTemplate.effect e_strobe\n", hung, wrong);
        const std::vector<Hung> on = hungWith(hung, "M4", Names(1, "strobe")), bare = hungWith(hung, "m4", Names());
        check(on.size() == 3 && on[0].effect == "e_strobe" && on[0].when == Hung::On && std::fabs(on[0].from[2] - 0.3) < 1e-9 && on[1].when == Hung::Hot, "any effect hangs on it, in its place");
        check(bare.size() == 1 && bare[0].when == Hung::Fire && bare[0].from[2] == 0.6 && wrong.size() == 2, "and on the weapon itself; what is written wrong is told");
        Rack other;
        readAccessories("AccessoryTemplate.create strobe side\nAccessoryTemplate.fits rail\nWeaponTemplate.rail m4 side rail 0.01/0/0.2\n", other, wrong);
        check(printOf(hung) != printOf(other), "both sides have to have the same effects");
    }
    const unsigned int before = printOf(rack);
    rack.accessories[0].rays[0].reach = 151.0;
    check(printOf(rack) != before, "both sides have to have the same");
    complaints.clear();
    readAccessories("AccessoryTemplate.create wrong side\nAccessoryTemplate.laser 0/0\nAccessoryTemplate.lamp 0/0/0 1/1 40\nAccessoryTemplate.laser 0/0/0 1/0/0 0\nAccessoryTemplate.view thermal\n"
                    "AccessoryTemplate.view night 0\nAccessoryTemplate.texture one.dds\nWeaponTemplate.laser m4\n", rack, complaints);
    check(complaints.size() == 7, "a place, a colour, a reach, two scripts, a gain, two textures and a weapon are asked for");
}

// A kit of the mod has a weapon that is a variant already.
void variants()
{
    Rack rack;
    std::vector<std::string> complaints;
    readAccessories("AccessoryTemplate.create acog optic\nAccessoryTemplate.create reflex optic\nAccessoryTemplate.create silencer barrel\n"
                    "WeaponTemplate.variant l85 acog l85_acog\nWeaponTemplate.variant l85 reflex l85_reflex\nWeaponTemplate.variant l85 reflex+silencer l85_reflex_s\n", rack, complaints);
    typedef std::vector<std::string> Names;
    const Names reflex(1, "reflex"), acog(1, "acog"), silencer(1, "silencer"), none(1, kNothing);
    check(complaints.empty() && fitting(rack, "l85_Reflex").size() == 3, "it takes what the weapon it was made from takes");
    check(worn(rack, "l85_reflex", Names()) == reflex && worn(rack, "l85", Names()).empty(), "its own sight is on it");
    check(choiceFor(rack, "l85_reflex", acog) == acog && worn(rack, "l85_reflex", acog) == acog, "another one in its place");
    check(choiceFor(rack, "l85_reflex", reflex).empty(), "its own again: nothing is chosen");
    check(choiceFor(rack, "l85_reflex", Names()) == none && worn(rack, "l85_reflex", none).empty(), "all off");
    check(chosen(rack, "l85_reflex", none) == none && chosen(rack, "l85", none).empty(), "that is no accessory of any other weapon");
    check(chosen(rack, "l85_reflex", silencer).empty(), "the mod does not have it with a silencer alone: it stays as it is");
    Names both = reflex;
    both.push_back("silencer");
    check(choiceFor(rack, "l85_reflex", both) == both, "one more on it");
    check(readyMade(rack, "l85", both) == "l85_reflex_s", "which the mod has as well");

    // pressed on the page
    readAccessories("WeaponTemplate.variant m16 acog+silencer m16_acog_s\nWeaponTemplate.variant m16 reflex m16_reflex\n"
                    "WeaponTemplate.variant m16 reflex+silencer m16_reflex_s\n", rack, complaints);
    Names pair = acog;
    pair.push_back("silencer");
    check(pressed(rack, "m16", Names(), "reflex") == reflex && pressed(rack, "m16_reflex", reflex, "reflex").empty(), "it comes, and goes");
    check(pressed(rack, "m16", Names(), "acog") == pair, "what the mod has together alone comes together");
    check(pressed(rack, "m16_acog_s", pair, "silencer").empty() && pressed(rack, "m16_acog_s", Names(), "silencer") == pair, "goes together, and comes back");
    check(pressed(rack, "m16", pair, "reflex") == both, "another sight, and the silencer stays");
    check(pressed(rack, "m16", reflex, "silencer") == both && pressed(rack, "l85", both, "acog") == acog, "as near to what was on as the mod can");
}

// A weapon of the mod that is another one with a sight, by its name alone.
static void inName()
{
    Rack rack;
    std::vector<std::string> complaints;
    readAccessories("AccessoryTemplate.create coyote optic\nAccessoryTemplate.create acog optic\n", rack, complaints);
    check(accessoryInName(rack, "chsht_Hawk_Coyote", "CHSHT_hawk") == "coyote", "by its name it is that weapon with that sight");
    check(accessoryInName(rack, "chsht_hawk_long", "chsht_hawk").empty(), "a word that is no accessory: another weapon");
    check(accessoryInName(rack, "chsht_hawk", "chsht_hawk").empty() && accessoryInName(rack, "chsht_hawk", "chsht_hawk_coyote").empty(), "not itself, and not the other way round");
    check(accessoryInName(rack, "usrif_m4", "").empty(), "nor of nothing");
}

int main()
{
    inName();
    variants();
    shared();
    Rack rack;
    std::vector<std::string> complaints;
    readAccessories(kFile, rack, complaints);
    check(complaints.empty() && rack.accessories.size() == 3, "a file is read");
    const Accessory* const acog = accessoryOf(rack, "ACOG");
    check(acog && acog->type == "optic" && acog->title == "Trijicon ACOG" && acog->icon == "Ingame/Weapons/acog.dds" && acog->changes.size() == 4,
          "names in quotes, large and small letters");

    // ---- what a weapon takes
    check(told(fitting(rack, "usrif_test")) == "acog reflex silencer" && told(fitting(rack, "PISTOL")) == "silencer", "by its rails");
    check(fitting(rack, "knife").empty() && fitting(rack, "usrif").empty(), "a weapon without a rail takes nothing");
    check(told(chosen(rack, "usrif_test", { "silencer", "acog" })) == "acog silencer", "in the order of the rack, whoever was first");
    check(told(chosen(rack, "usrif_test", { "reflex", "acog", "reflex" })) == "reflex", "one of each type: the first that he wants");
    check(chosen(rack, "usrif_test", { "laser", "" }).empty() && chosen(rack, "pistol", { "acog" }).empty(), "what is unknown or does not fit is left out");

    // ---- its name, and those that the mod has
    check(variantName("usrif_test", { "acog", "silencer" }) == "usrif_test__acog__silencer" && variantName("usrif_test", {}) == "usrif_test", "the name says what is on it");
    check(readyMade(rack, "Usrif_Test", { "reflex", "silencer" }) == "usrif_test_ready", "the mod has that one, in whatever order it wrote them");
    check(readyMade(rack, "usrif_test", { "reflex" }).empty() && readyMade(rack, "usrif_test", {}).empty(), "and not that one");

    // ---- its text
    check(variantText(rack, "usrif_test", kWeapon, {}) == kWeapon, "without accessories nothing changes");
    const std::string optic = variantText(rack, "usrif_test", kWeapon, { "acog" });
    check(has(optic, "ObjectTemplate.create GenericFireArm usrif_test__acog") && has(optic, "ObjectTemplate.activeSafe GenericFireArm usrif_test__acog"), "another template");
    check(has(optic, "ObjectTemplate.geometry usrif_test_bare") && optic.find("GeometryTemplate.") == std::string::npos, "with the mesh for an optic");
    check(has(optic, "ObjectTemplate.addTemplate S_usrif_test_Fire1P") && optic.find("activeSafe Sound") == std::string::npos, "with the sounds of the weapon: an optic does not change them");
    check(has(optic, "ObjectTemplate.addTemplate usrif_test_magazine"), "a child that another file makes keeps its name");
    check(has(optic, "ObjectTemplate.animationSystem1P Objects/Weapons/Handheld/usrif_test/AnimationSystem1p.inc"), "files stay where they are");
    check(has(optic, "include ../../common/deviation.con \"assaultrifle\" \"acog\""), "words are replaced");
    check(has(optic, "ObjectTemplate.zoom.addZoomFactor 0\nObjectTemplate.zoom.addZoomFactor 0.25") && !has(optic, "ObjectTemplate.zoom.addZoomFactor 0.8"),
          "all the lines of a property give way to the new ones, in their place");
    check(has(optic, "ObjectTemplate.zoom.zoomDelay 0.17") && !has(optic, "ObjectTemplate.zoom.zoomDelay 0.15"), "or one");
    check(optic.find("ObjectTemplate.velocity 980\nObjectTemplate.activeSafe GenericFireArm usrif_test__acog\nObjectTemplate.addTemplate acog_piece\nObjectTemplate.setPosition 0/0.1/0.05\n")
          != std::string::npos, "a part is hung on the weapon at the end, when that is the active template again");

    const std::string quiet = variantText(rack, "usrif_test", kWeapon, { "silencer" });
    check(has(quiet, "ObjectTemplate.geometry usrif_test"), "or with the one that is there already");
    check(has(quiet, "ObjectTemplate.velocity 490"), "a factor counts on what the weapon says");
    check(quiet.find("ObjectTemplate.addTemplate e_muzz_quiet\nObjectTemplate.setPosition 0/0.05/0.64\n") != std::string::npos, "another child, at another place");
    check(quiet.find("ObjectTemplate.addTemplate e_muzz_quiet_3p\nObjectTemplate.setPosition 0/0.06/0.51\n") != std::string::npos, "or at the same");
    check(quiet.find("e_smoke") == std::string::npos && quiet.find("1/2/3") == std::string::npos, "or none, and its position goes with it");
    check(has(quiet, "ObjectTemplate.addTemplate S_usrif_test__silencer_Fire1P") && has(quiet, "ObjectTemplate.activeSafe Sound S_usrif_test__silencer_Fire1P")
          && has(quiet, "ObjectTemplate.soundFilename \"objects/weapons/handheld/usrif_test/sounds/fire_s.wav\"") && has(quiet, "ObjectTemplate.cullRadiusScale 2"),
          "a sound of its own: that of the weapon may not change; and a line as it is");
    const std::string both = variantText(rack, "usrif_test", kWeapon, { "acog", "silencer" });
    check(has(both, "ObjectTemplate.create GenericFireArm usrif_test__acog__silencer") && has(both, "ObjectTemplate.velocity 490")
          && has(both, "ObjectTemplate.zoom.zoomDelay 0.17"), "several at once");
    check(has(both, "ObjectTemplate.addTemplate S_usrif_test__silencer_Fire1P") && has(both, "ObjectTemplate.activeSafe Sound S_usrif_test__silencer_Fire1P"),
          "with the sound that the silencer has alone: it was loaded with the level");
    const std::string again = variantText(rack, "usrif_test", kWeapon, { "acog", "silencer" }, [](const std::string& name) { return name == "S_usrif_test__silencer_Fire1P"; });
    check(has(again, "ObjectTemplate.addTemplate S_usrif_test__silencer_Fire1P") && again.find("activeSafe Sound") == std::string::npos, "that is not made twice");
    const std::string other = variantText(rack, "usrif_test", std::string(kWeapon) + "ObjectTemplate.addTemplate boom\nObjectTemplate.active USRIF_TEST\nObjectTemplate.addTemplate box\n"
                                          "ObjectTemplate.create Bundle box\nObjectTemplate.addTemplate boom\nObjectTemplate.create Sound boom\nObjectTemplate.soundFilename fire.wav\n", { "silencer" });
    check(has(other, "ObjectTemplate.create Sound boom__silencer") && has(other, "ObjectTemplate.create Bundle box__silencer\nObjectTemplate.addTemplate boom__silencer")
          && has(other, "ObjectTemplate.active usrif_test__silencer\nObjectTemplate.addTemplate box__silencer"), "whatever its name is, and what has it below it");

    // ---- what nobody should write
    Rack odd;
    complaints.clear();
    readAccessories("AccessoryTemplate.title nobody\nAccessoryTemplate.create\nAccessoryTemplate.create one type\nAccessoryTemplate.colour red\n"
                    "AccessoryTemplate.set velocity\nAccessoryTemplate.fits rail\nAccessoryTemplate.create ONE type\nAccessoryTemplate.fits other\n"
                    "AccessoryTemplate.create two__three type\nWeaponTemplate.rail gun\nWeaponTemplate.variant gun one\nObjectTemplate.create Kit x\n", odd, complaints);
    check(complaints.size() == 9 && complaints[0].find("line 1") != std::string::npos && odd.accessories.size() == 1 && odd.accessories[0].rails.size() == 1,
          "nine lines are wrong, each is told, and the others count; those of an accessory that is refused go with it");

    // ---- an accessory that says nothing about itself is only on weapons that the mod has made
    Rack made;
    complaints.clear();
    readAccessories("AccessoryTemplate.create dot optic\nAccessoryTemplate.create quiet barrel\nAccessoryTemplate.fits thread\nAccessoryTemplate.set velocity x0.9\n"
                    "WeaponTemplate.rail pistol barrel thread\nWeaponTemplate.variant pistol dot pistol_dot\nWeaponTemplate.variant rifle dot+quiet rifle_dot_s\n", made, complaints);
    check(complaints.empty() && told(fitting(made, "pistol")) == "dot quiet" && told(fitting(made, "rifle")) == "dot quiet", "a weapon of the mod says what fits, too");
    check(told(chosen(made, "pistol", { "quiet", "dot" })) == "dot quiet" && told(chosen(made, "pistol", { "dot", "quiet" })) == "dot quiet", "the silencer goes on the one that has the sight");
    readAccessories("AccessoryTemplate.create grip under\nWeaponTemplate.variant pistol grip pistol_grip\n", made, complaints);
    check(told(chosen(made, "pistol", { "dot", "grip" })) == "dot" && told(chosen(made, "pistol", { "grip", "dot" })) == "grip"
              && told(chosen(made, "pistol", { "grip", "dot", "quiet" })) == "quiet grip", "what cannot be made is not had: the first stays, and what goes with it");
    check(told(chosen(made, "rifle", { "quiet", "dot" })) == "dot quiet" && chosen(made, "rifle", { "dot" }).empty(), "only as the mod has it");

    lights();

    // ---- bots
    {
        const auto throwing = [](int side) { return [side](int sides) { return side < sides ? side : sides - 1; }; };
        check(drawnFor(rack, "usrif_test", throwing(0)).empty() && drawnFor(rack, "usrif_test", throwing(1)).empty(), "a bot has nothing on it on two sides of the dice");
        check(told(drawnFor(rack, "usrif_test", throwing(2))) == "acog silencer" && told(drawnFor(rack, "usrif_test", throwing(3))) == "reflex silencer", "or one of each type");
        check(drawnFor(rack, "knife", throwing(5)).empty() && told(drawnFor(made, "rifle", throwing(9))) == "dot quiet", "of what fits");
    }

    // ---- factors
    Rack odds;
    complaints.clear();
    readAccessories("AccessoryTemplate.create a t\nAccessoryTemplate.fits r\nAccessoryTemplate.set recoil.recoilForceUp x2\nAccessoryTemplate.set deviation.minDev x1.05\n"
                    "AccessoryTemplate.set fire.addFireRate 1 2\nWeaponTemplate.rail gun t r\n", odds, complaints);
    const std::string scaled = variantText(odds, "gun", "ObjectTemplate.create GenericFireArm gun\r\nObjectTemplate.recoil.recoilForceUp CRD_UNIFORM/1.5/-2/1\r\n", { "a" });
    check(has(scaled, "ObjectTemplate.recoil.recoilForceUp CRD_UNIFORM/3/-4/1"), "the two numbers of a distribution, not the yes or no at its end");
    check(has(scaled, "scale ObjectTemplate.deviation.minDev 1.05"), "what the text of the weapon does not say is left to the engine");
    check(has(scaled, "ObjectTemplate.fire.addFireRate 1\nObjectTemplate.fire.addFireRate 2"), "what is added takes a line for each value");

    Rack none;
    complaints.clear();
    readAccessories("", none, complaints);
    check(none.accessories.empty() && complaints.empty() && fitting(none, "usrif_test").empty() && readyMade(none, "x", { "y" }).empty(), "a mod without them");
    check(variantText(none, "usrif_test", kWeapon, { "acog" }) == kWeapon, "an accessory that is not there changes nothing");

    std::printf("accessories: %s\n", failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
