// [CHOSEN, not recovered] See ModernMenuArming.h and docs/arsenal.md.
#include "../../Core/BuildConfig.h"

#if !DEDICATED && defined(_WIN32)

#include "ModernMenuArming.h"

#include "../../Game/Arsenal/WeaponReader.h"
#include "../../Game/GraphicsSettingsEngine.h"
#include "../../Game/Kits/KitEngine.h"
#include "../../Game/Kits/WeaponShow.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Functions/FunctionEngine.h"
#include "../../RendMisc/ShownThing.h"
#include "../../Scene/Object/PlayerManager.h"

namespace dice {
namespace hfe {
namespace modern {
namespace arming {

namespace {

int s_page = 0;
bool s_there = false;

int backSetting()
{
    static const int s_setting = graphics::settingNamed("arsenal.back");
    return s_setting;
}

} // anonymous namespace

bool offered() { return functions::on(functions::PagesArsenal); }
bool open() { return s_page == 2 && offered(); }
void turnTo(int page) { s_page = page; }

modernmenu::ArsenalSheet sheet(const modernmenu::ArsenalThing& thing, const spawning::Help& help)
{
    modernmenu::ArsenalSheet sheet;
    if (thing.item.empty())
        return sheet;
    const world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    sheet.name = spawning::weaponName(thing.item, help);
    sheet.icon = spawning::weaponPicture(thing.item, help);
    sheet.fits = spawning::fits(thing);
    sheet.facts = arsenal::factsOf(spawning::templateOf(thing), player && player->getTeam() == 1 ? 2 : 1);
    return sheet;
}

// Where on a weapon a thing of that kind is, from its tail to its muzzle and from below to above: every mod puts its own ones a little elsewhere, and a
// line on the page need not be more exact.
modernmenu::ArsenalSpot spot(const std::string& type)
{
    struct Place { const char* type; float up, ahead; };
    static const Place kPlaces[] = { { "optic", 0.86f, 0.44f }, { "barrel", 0.62f, 0.95f }, { "under", 0.34f, 0.70f }, { "grip", 0.34f, 0.66f }, { "side", 0.56f, 0.74f },
                                     { "magazine", 0.20f, 0.46f }, { "ammo", 0.24f, 0.48f }, { "stock", 0.46f, 0.10f }, { "camo", 0.44f, 0.24f } };
    float up = 0.5f, ahead = 0.5f;
    for (const Place& place : kPlaces)
        if (type == place.type)
        {
            up = place.up;
            ahead = place.ahead;
        }
    modernmenu::ArsenalSpot spot;
    float x = 0.0f, y = 0.0f;
    spot.there = kits::weaponshow::spot(up, ahead, x, y);
    spot.x = x;
    spot.y = y;
    return spot;
}

std::string behind(const std::string& chosen)
{
    if (!chosen.empty())
        graphics::choose(backSetting(), chosen);
    return graphics::value(backSetting());
}

void frame(bool there) { s_there = there; }

Backdrop backdropNow()
{
    Backdrop back;
    const std::string chosen = s_there ? graphics::value(backSetting()) : std::string("clear");
    if (chosen == "clear" || !spawning::views(true))
        return back;
    back.soft = 1.0f;
    back.light = chosen == "dark" ? 0.32f : 0.85f;
    return back;
}

arsenal::Scale scale()
{
    const world::IPlayer* const player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    return arsenal::scaleOf(player && player->getTeam() == 2 ? 2 : 1);
}

} // namespace arming
} // namespace modern
} // namespace hfe
} // namespace dice

#endif // !DEDICATED && _WIN32
