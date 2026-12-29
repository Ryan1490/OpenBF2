// [CHOSEN, not recovered] See GunTurn.h and docs/hud-extended.md, "A key that turns the gun". It reads the contacts that the server has told this player anyway
// (docs/ability-radar.md) and moves nothing but his own mouse: no packet, no measurement, nothing that he could not do by hand.
#if !DEDICATED
#include "GunTurn.h"

#include "../Functions/FunctionEngine.h"
#include "../GraphicsSettingsEngine.h"
#include "../Main/ViewNow.h"
#include "../Objects/GameLogicComp/AbilityRadarDisplay.h"
#include "../Objects/IObject.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IWeaponObject.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../IO/Input/Input.h"
#include "../../IO/Input/PlayerInput.h"
#include "../../Math/Mat4.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"

#include <vector>

namespace dice {
namespace hfe {
namespace gunturn {

namespace {

struct State
{
    Turn     turn;
    unsigned contact = 0;
    double   at = 0.0, own = 0.0;
} s;

double clock() { return g_system ? g_system->getExactTime() : 0.0; }

const std::vector<world::radar::Mark>& contacts()
{
    static std::vector<world::radar::Mark> s_marks;
    const world::radar::Display&           shown = world::radar::display();
    const int                              slot = shown.select("auto");
    s_marks.clear();
    if (slot >= 0)
        shown.subset(slot, false, "all", s_marks);
    return s_marks;
}

world::IObject* gunOf(world::IPlayer& player, world::IObject*& root)
{
    world::IObject* const seat = player.getIsAlive() ? player.getVehicle() : 0;
    if (!seat || seat == player.getDefaultVehicle())
        return 0;
    world::IPlayerControlObject* const control = static_cast<world::IPlayerControlObject*>(seat->queryInterface(world::IID_IPlayerControlObject));
    root = world::getRootParent(seat);
    return control ? control->getActiveWeapon(0) : 0;
}

// Degrees round and up, as whoever sits in the hull has them.
void angles(const Mat4& hull, float x, float y, float z, double& round, double& up)
{
    const double right = x * hull.m[0] + y * hull.m[1] + z * hull.m[2], above = x * hull.m[4] + y * hull.m[5] + z * hull.m[6], ahead = x * hull.m[8] + y * hull.m[9] + z * hull.m[10];
    round = std::atan2(right, ahead) * 57.29577951308232;
    up = std::atan2(above, std::sqrt(right * right + ahead * ahead)) * 57.29577951308232;
}

bool missing(world::IPlayer& player, const world::radar::Point& place, double& across, double& up)
{
    world::IObject*       root = 0;
    world::IObject* const gun = gunOf(player, root);
    if (!gun || !root)
        return false;
    const Mat4& hull = root->getAbsoluteTransformation();
    const Mat4& barrel = gun->getAbsoluteTransformation();
    double      nowRound = 0.0, nowUp = 0.0, toRound = 0.0, toUp = 0.0;
    angles(hull, barrel.m[8], barrel.m[9], barrel.m[10], nowRound, nowUp);
    angles(hull, place.x - barrel.m[12], place.y - barrel.m[13], place.z - barrel.m[14], toRound, toUp);
    across = std::remainder(toRound - nowRound, 360.0);
    up = toUp - nowUp;
    return true;
}

float held(const io::PlayerInput& input, int which) { return (input.mappingFlags & (1ULL << which)) ? input.inputs[which] : 0.0f; }

} // anonymous namespace

bool offered() { return functions::on(functions::HudTurnToContact); }
bool turns() { return s.turn.on(); }

bool pressed(const std::string& key)
{
    static const int s_setting = graphics::settingNamed("hud.key.turn");
    if (key.empty() || s_setting < 0 || !offered() || graphics::value(s_setting) != key)
        return false;
    if (s.turn.on())
    {
        s.turn.ends();
        return true;
    }
    // Of all contacts the one that is nearest to where he looks.
    const viewnow::Sight& sight = viewnow::sight();
    const float* const    m = sight.camera.m;
    double                best = -2.0;
    for (const world::radar::Mark& one : contacts())
    {
        const double x = one.pos.x - m[12], y = one.pos.y - m[13], z = one.pos.z - m[14], far = std::sqrt(x * x + y * y + z * z);
        const double ahead = far > 0.5 ? (x * m[8] + y * m[9] + z * m[10]) / far : -2.0;
        if (sight.known && ahead > best)
        {
            best = ahead;
            s.contact = one.key;
        }
    }
    if (best > -1.5)
    {
        s.turn.begin();
        s.at = clock();
        s.own = 0.0;
    }
    return true;
}

void apply(world::IPlayer* player, io::PlayerInput& input)
{
    if (!s.turn.on())
        return;
    const double now = clock(), gone = (std::max)(0.0, (std::min)(0.2, now - s.at));
    s.at = now;
    const world::radar::Mark* to = 0;
    for (const world::radar::Mark& one : contacts())
        if (one.key == s.contact)
            to = &one;
    double across = 0.0, up = 0.0;
    if (!player || !to || !missing(*player, to->pos, across, up))
    {
        s.turn.ends();
        return;
    }
    // What he moves the mouse himself, over about a quarter of a second.
    s.own = s.own * std::exp(-4.0 * gone) + std::fabs(held(input, io::PIMouseLookX)) + std::fabs(held(input, io::PIMouseLookY));
    float x = 0.0f, y = 0.0f;
    if (!s.turn.step(across, up, gone, s.own, x, y))
        return;
    input.setInput(io::PIMouseLookX, x);
    input.setInput(io::PIMouseLookY, y);
}

} // namespace gunturn
} // namespace hfe
} // namespace dice
#endif // !DEDICATED
