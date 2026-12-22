// [CHOSEN, not recovered] docs/accessories.md: Game/Kits/Accessories. No game data: the weapon is made up.
#include "../BF2/Game/Kits/Accessories.h"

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

int main()
{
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
    check(told(chosen(made, "pistol", { "quiet", "dot" })) == "quiet" && told(chosen(made, "pistol", { "dot", "quiet" })) == "dot", "what cannot be made is not had: the first stays");
    check(told(chosen(made, "rifle", { "quiet", "dot" })) == "dot quiet" && chosen(made, "rifle", { "dot" }).empty(), "only as the mod has it");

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
