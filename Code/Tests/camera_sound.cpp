// What is heard through the camera of a mate, docs/cameras.md: SoundCategory.h, throughCamera, and the property that says how loud it is. No engine.
#include "../BF2/Game/Command/CommandLink.h"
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
    const float kLoud[] = { 0.0f, 0.3f, 0.7f, 1.0f };
    for (int category = 0; category < CategoryCount; ++category)
    {
        const std::string name = categoryName(category);
        for (int placed = 0; placed < 2; ++placed)
            check(throughCamera(-1.0f, category, placed != 0) == 1.0f, "with his own ears " + name + " is as it was");
        for (float loud : kLoud)
        {
            const std::string at = " at " + std::to_string(loud);
            check(throughCamera(loud, category, true) == loud, name + " beside the camera is as loud as the camera" + at);
            const float flat = throughCamera(loud, category, false);
            if (category == Voice || category == Interface)
                check(flat == 1.0f, name + " without a place is his radio or a menu, not the camera's" + at);
            else if (category == Other || category == Ambience || category == Explosion || category == Impact || category == Projectile || category == Death)
                check(flat == loud, name + " without a place is what the land sounds like" + at);
            else
                check(flat == 0.0f, name + " without a place is his own, and he is not there" + at);
        }
    }
    check(throughCamera(1.5f, Weapon, true) == 1.0f, "never louder than it is");

    // The dish of his side is worn, ruined or jammed: the sound goes with the picture.
    for (int i = 0; i < 400; ++i)
        check(throughTorn(0.0f, 0.05 * i) == 1.0f, "a whole picture has its whole sound");
    for (const float torn : { command::kWorn, 1.0f })
    {
        int gone = 0, silent = 0, longest = 0;
        float loudest = 0.0f;
        const int kSteps = 30 * 600;                        // ten minutes, as often as the engine asks for it
        for (int i = 0; i < kSteps; ++i)
        {
            const float left = throughTorn(torn, 1234.5 + i / 30.0);
            silent = left > 0.0f ? 0 : silent + 1;
            gone += left > 0.0f ? 0 : 1;
            longest = silent > longest ? silent : longest;
            loudest = left > loudest ? left : loudest;
        }
        const double share = double(gone) / kSteps;
        check(torn < 1.0f ? share > 0.06 && share < 0.14 : share > 0.3 && share < 0.4, "gone for " + std::to_string(share) + " of the time at " + std::to_string(torn));
        check(loudest < 1.0f && loudest > 0.6f, "what is left is weaker: " + std::to_string(loudest));
        check(longest < 45, "never gone for longer than a second and a half: " + std::to_string(longest));
    }
    command::State state;
    check(command::torn(state) == 0.0f, "a server that does not say how the dish is leaves it whole");
    command::PostState guns, dish;
    guns.post = command::PostGuns; guns.total = 2; guns.standing = 0; guns.health = 0;
    dish.post = command::PostSatellite; dish.total = 1; dish.standing = 1; dish.health = 100;
    state.posts = { guns, dish };
    check(command::torn(state) == 0.0f, "ruined guns do not tear the picture");
    state.posts[1].health = 60;
    check(command::torn(state) == 0.0f, "nor does a dish at 60");
    state.posts[1].health = 59;
    check(command::torn(state) == command::kWorn, "below it the picture is torn a little");
    state.posts[1].health = 25;
    check(command::torn(state) == command::kWorn, "down to 25");
    state.posts[1].health = 24;
    check(command::torn(state) == 1.0f, "and altogether below that");
    state.posts[1].health = 100;
    state.posts[1].standing = 0;
    check(command::torn(state) == 1.0f, "or when it does not stand");
    state.posts[1].total = 0;
    check(command::torn(state) == 0.0f, "a map without a dish has nothing that could be torn");
    state.jam.camera = true;
    check(command::torn(state) == 1.0f, "a jammed place tears it whatever the dish is like");

    // The names stand in the order of the numbers.
    const PropertyDefault* const all = propertyDefaults();
    check(std::string(all[CameraLevel - SoundProperties::RetailCount].name) == "camera-level", "the level of the camera has its name");
    check(all[CameraLevel - SoundProperties::RetailCount].value == -1.0f, "and until it is told the ear is his own");
    check(std::string(all[Rework - SoundProperties::RetailCount].name) == "sound-rework", "the first is where it was");
    check(std::string(all[FacadeDiagonal - SoundProperties::RetailCount].name) == "facade-diagonal", "and so is the one before it");
    for (int i = 0; i < CategoryBase - SoundProperties::RetailCount; ++i)
        check(all[i].name != nullptr, "property " + std::to_string(i) + " has a name");

    if (s_failed == 0)
        std::printf("camera sound: all checks passed\n");
    return s_failed ? 1 : 0;
}
