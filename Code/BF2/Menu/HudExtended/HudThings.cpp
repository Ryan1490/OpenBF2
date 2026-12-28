// [CHOSEN, not recovered] docs/hud-extended.md. The screen under the HUD: its true edges, how wide a unit is there, and where a thing of the world is on it.
#include "../../Platform/NumericPolicyCheck.h"

#include "HudExtended.h"
#if !DEDICATED
#include "HudValues.h"
#include "HudRide.h"
#include "../HudWidescreen.h"
#include "../Ref2System.h"
#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Core/ClassManager.h"
#include "../../Game/Cameras/CameraEngine.h"
#include "../../Game/GameLogic/SquadManager/ISquadInfo.h"
#include "../../Game/GameLogic/SquadManager/ISquadManager.h"
#include "../../Game/GameLogic/SquadManager/SquadOrder.h"
#include "../../Game/IGameLogic.h"
#include "../../Game/MapPictures.h"
#include "../../Game/Main/BF2ClientSeams.h"
#include "../../Game/Feel/ShakeEngine.h"
#include "../../Game/Objects/ICameraObject.h"
#include "../../Game/Objects/IControlPoint.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/IWeaponObject.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"
#include "../../GeomMisc/MenuRend/HudScreenFit.h"
#include "../../GeomMisc/MenuRend/HudScreens.h"
#include "../../GeomMisc/MenuRend/IMemeTexture.h"
#include "../../GeomMisc/MenuRend/IQuadDrawer.h"
#include "../../IO/Network/NetworkManager.h"
#include "../../RendMisc/IRenderer.h"
#include "../../RendMisc/IRenderView.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#include <shlobj.h>
#undef near
#undef far
#endif

namespace dice {
namespace hfe {
extern ClassManager* classManager;
extern IBase*        squadManager;
namespace hud {
namespace extended {

namespace {

// Of the picture that is being made: read once, before the parts are placed.
struct Screen
{
    float                   half = 400.0f;                  // units of the HUD from its middle to the edge of the screen
    float                   reach = 400.0f;                 // and to that of the zone in which the player wants his HUD
    float                   shape = 1.0f;                   // how wide a unit is there, against its height
    float                   pixel = 1.0f;                   // units high of one pixel
    float                   width = 800.0f, height = 600.0f; // pixels
    geom::screenfit::Plain* plain = nullptr;
    bool                    seen = false;                   // there is a camera
    float                   right[3], up[3], ahead[3], at[3], perX = 1.0f, perY = 1.0f;
} s;

struct Thing { enum Kind { None, Mate, Flag, Order, Target, Contact, Mark, Missile, Nose, Way, Gun, Horizon, Ride } kind; int number; };

Thing thingNamed(const std::string& name)
{
    std::string word;
    int         number = 0;
    for (const char one : name)
        if (one >= '0' && one <= '9')
            number = number * 10 + (one - '0');
        else
            word += one >= 'A' && one <= 'Z' ? static_cast<char>(one + 32) : one;
    const struct { const char* word; Thing::Kind kind; int most; } all[] = { { "mate", Thing::Mate, 5 }, { "flag", Thing::Flag, 16 }, { "order", Thing::Order, 0 }, { "target", Thing::Target, 0 }, { "contact", Thing::Contact, 8 }, { "mark", Thing::Mark, 8 },
        { "missile", Thing::Missile, 0 }, { "nose", Thing::Nose, 0 }, { "way", Thing::Way, 0 }, { "gun", Thing::Gun, 0 }, { "horizon", Thing::Horizon, 0 }, { "ride", Thing::Ride, 0 } };
    for (const auto& one : all)
        if (word == one.word && number <= one.most && (number > 0) == (one.most > 0 && !(one.kind == Thing::Flag && name.size() == 4)))
            return Thing{ one.kind, number };
    return Thing{ Thing::None, 0 };
}

// The order that the squad of this man has now, or null.
SquadOrder* orderOf(world::IPlayer* self)
{
    ISquadManager* const squads = static_cast<ISquadManager*>(squadManager);
    ISquadInfo* const    own = squads && self->getSquadId() > 0 ? squads->getSquadInfo(self->getTeam(), self->getSquadId()) : nullptr;
    SquadOrder* const    order = own ? own->getSquadOrders() : nullptr;
    return order && order->orderId >= 4 && order->orderId <= 10 ? order : nullptr;
}

bool placeOf(const Thing& thing, Vec3& out)
{
    world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
    if (!self)
        return false;
    if (thing.kind == Thing::Mate)
    {
        world::IPlayer* const mate = mateAt(thing.number - 1);
        world::IObject* const seat = mate && mate->getIsAlive() ? mate->getVehicle() : nullptr;
        world::IObject* const body = seat ? world::getRootParent(seat) : nullptr;
        if (!body)
            return false;
        out = body->getAbsolutePosition();
        out.y += seat == mate->getDefaultVehicle() ? 1.1f : 1.6f;       // over his head, or over what he sits in
        return true;
    }
    if (thing.kind == Thing::Flag)
    {
        world::IObject* flag = thing.number ? flagAt(thing.number - 1) : nullptr;
        if (!thing.number)                                  // the nearest
        {
            float least = 0.0f;
            for (int i = 0; world::IObject* const one = flagAt(i); ++i)
            {
                const Vec3& at = one->getAbsolutePosition();
                const float far = (at.x - s.at[0]) * (at.x - s.at[0]) + (at.z - s.at[2]) * (at.z - s.at[2]);
                if (!flag || far < least)
                {
                    flag = one;
                    least = far;
                }
            }
        }
        if (!flag)
            return false;
        out = flag->getAbsolutePosition();
        out.y += 8.0f;
        return true;
    }
    if (thing.kind == Thing::Order)
    {
        SquadOrder* const order = orderOf(self);
        if (!order)
            return false;
        out = order->points[0];
        if (order->targetNetId && io::networkManager)
            if (world::IObject* const target = io::networkManager->getObject(order->targetNetId))
                out = target->getAbsolutePosition();
        out.y += 2.0f;
        return out.x > -3999.0f;                             // the game's word for "nowhere"
    }
    if (thing.kind == Thing::Target)
    {
        world::IObject* const              held = heldWeapon(self);
        const world::IWeaponObject* const  weapon = held ? static_cast<const world::IWeaponObject*>(held->queryInterface(world::IID_IWeaponObject)) : nullptr;
        world::IObject* const              target = weapon ? weapon->getTargetObject() : nullptr;
        if (!target)
            return false;
        out = target->getAbsolutePosition();
        return true;
    }
    return placeSaid(thing.kind == Thing::Contact ? 'c' : thing.kind == Thing::Mark ? 'm' : thing.kind == Thing::Missile ? 'r' : thing.kind == Thing::Nose ? 'n' : thing.kind == Thing::Way ? 'w'
                     : thing.kind == Thing::Gun ? 'g' : thing.kind == Thing::Horizon ? 'h' : ' ', thing.number - 1, Vec3{ s.at[0], s.at[1], s.at[2] }, Vec3{ s.ahead[0], s.ahead[1], s.ahead[2] }, out);
}

} // anonymous namespace

bool viewedPlace(float& x, float& y, float& z)
{
    if (!s.seen)
        return false;
    const float           reach = 1200.0f;
    const mapviews::Point from = { s.at[0], s.at[1], s.at[2] }, way = { s.ahead[0], s.ahead[1], s.ahead[2] };
    const float           far = mappictures::sight(from, way, reach).distance;
    if (!(far > 1.0f) || far >= reach - 1.0f)
        return false;
    x = from.x + way.x * far;
    y = from.y + way.y * far;
    z = from.z + way.z * far;
    return true;
}

unsigned orderNow()
{
    world::IPlayer* const self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
    const SquadOrder* const order = self ? orderOf(self) : nullptr;
    if (!order)
        return 0;
    const int parts[] = { static_cast<int>(order->orderId), static_cast<int>(order->targetNetId), static_cast<int>(order->points[0].x), static_cast<int>(order->points[0].z) };
    unsigned  out = 2166136261u;
    for (const int one : parts)
        out = (out ^ static_cast<unsigned>(one)) * 16777619u;
    return out ? out : 1u;
}

void readScreen(meme::System* system)
{
    s.half = s.reach = 400.0f;
    s.shape = s.pixel = 1.0f;
    s.plain = nullptr;
    s.seen = false;
    menu::Ref2System* const own = static_cast<menu::Ref2System*>(system);        // hudBuilder builds in no other
    IBase* const            renderer = own ? classManager->getSingleton(std::string("Renderer")) : nullptr;
    if (!renderer)
        return;
    const float* const viewport = static_cast<dx9rend::IRenderer*>(renderer)->getRenderView()->getViewport();
    const float        pixels = viewport && viewport[3] > 0.0f ? viewport[2] / viewport[3] : 4.0f / 3.0f;
    if (viewport && viewport[3] > 0.0f)
    {
        s.pixel = 600.0f / viewport[3];
        s.width = viewport[2];
        s.height = viewport[3];
    }
    s.half = 0.5f * widescreen::width(system);
    s.reach = 0.5f * widescreen::reach(system);
    if (!widescreen::enabled(system))
    {
        if (geom::IQuadDrawer* const drawer = static_cast<geom::IQuadDrawer*>(classManager->getSingleton(std::string("QuadDrawer"))))
            s.plain = static_cast<geom::screenfit::Plain*>(drawer->queryInterface(geom::screenfit::kPlainLayoutQuery));
        if (s.plain && s.plain->squeeze > 0.05f)
            s.half /= s.plain->squeeze;
        if (s.plain && s.plain->read > 0.0f)                // the shader of the mod has a factor: its HUD is as wide as the screen, or as the zone
            s.reach = s.plain->read;
        s.shape = pixels * 300.0f / s.half;
    }
    world::IPlayer* const          self = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
    dx9rend::IRenderView* const    scene = static_cast<dx9rend::IRenderView*>(own->getPreviousRenderView());
    if (!self || !self->getCamera() || !scene)
        return;
    Mat4        camera(self->getCamera()->getTransformation(0.0f));
    feel::turned(camera);                       // docs/camera-shake.md
    const Mat4& lens = *scene->getProjectionMatrixPtr();
    for (int i = 0; i < 3; ++i)
    {
        s.right[i] = camera.m[i];
        s.up[i] = camera.m[4 + i];
        s.ahead[i] = camera.m[8 + i];
        s.at[i] = camera.m[12 + i];
    }
    s.perX = lens.m[0];
    s.perY = lens.m[5];
    s.seen = true;
}

std::string recordsFolder()
{
#if defined(_WIN32)
    char documents[MAX_PATH] = "";
    SHGetFolderPathA(0, CSIDL_PERSONAL, 0, 0, documents);
    std::string folder = std::string(documents) + "/Battlefield 2";
    std::replace(folder.begin(), folder.end(), '\\', '/');
    CreateDirectoryA(folder.c_str(), 0);
    folder += "/HudRecords";
    CreateDirectoryA(folder.c_str(), 0);
    return folder + "/";
#else
    return std::string();
#endif
}

Edges edges(meme::System*) { return Edges{ -s.reach, s.reach, -300.0f, 300.0f }; }
Edges wholeScreen() { return Edges{ -s.half, s.half, -300.0f, 300.0f }; }

// Two units beyond it, where the scopes of Battlefield 2 have one (-1 -1 802 602): the painter puts everything half a unit to the left and up, and the bend of the
// visor would draw a last row that was left free out into a stripe of the world.
Edges overScreen() { return Edges{ -s.half - 2.0f, s.half + 2.0f, -302.0f, 302.0f }; }

float unitShape(meme::System*) { return s.shape; }
float pixelSize() { return s.pixel; }

// The painter puts every quad half a unit to the left and up, and Direct3D 9 counts from the middle of a dot.
void ontoDot(float& x, float& y)
{
    const float across = 0.5f * s.width / s.half, down = s.height / 600.0f;
    x = (std::floor((x - 0.5f) * across + 0.5f * s.width + 1.0f) - 0.5f - 0.5f * s.width) / across + 0.5f;
    y = (std::floor((y - 0.5f) * down + 0.5f * s.height + 1.0f) - 0.5f - 0.5f * s.height) / down + 0.5f;
}

meme::TextureHandle white(meme::System*)
{
    static geom::IMemeTexture* s_white = nullptr;           // for as long as the program runs
    if (!s_white && (s_white = static_cast<geom::IMemeTexture*>(classManager->createInstance(geom::CID_MemeTexture, geom::IID_IMemeTexture, nullptr))))
    {
        const std::vector<unsigned char> dots(4 * 4 * 4, 255);
        if (const geom::MemePixels* const pixels = static_cast<const geom::MemePixels*>(s_white->queryInterface(geom::kPixelsQuery)))
            pixels->set(s_white, 4, 4, dots.data());
    }
    return reinterpret_cast<meme::TextureHandle>(s_white);
}

meme::TextureHandle disc(meme::System*)
{
    static geom::IMemeTexture* s_disc = nullptr;
    if (!s_disc && (s_disc = static_cast<geom::IMemeTexture*>(classManager->createInstance(geom::CID_MemeTexture, geom::IID_IMemeTexture, nullptr))))
    {
        const int                  size = 256;
        std::vector<unsigned char> dots(static_cast<size_t>(size * size * 4), 255);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                const float far = std::sqrt((x + 0.5f - 0.5f * size) * (x + 0.5f - 0.5f * size) + (y + 0.5f - 0.5f * size) * (y + 0.5f - 0.5f * size));
                dots[static_cast<size_t>((y * size + x) * 4 + 3)] = static_cast<unsigned char>(255.0f * (std::max)(0.0f, (std::min)(1.0f, 0.5f * size - 1.0f - far)));
            }
        if (const geom::MemePixels* const pixels = static_cast<const geom::MemePixels*>(s_disc->queryInterface(geom::kPixelsQuery)))
            pixels->set(s_disc, size, size, dots.data());
    }
    return reinterpret_cast<meme::TextureHandle>(s_disc);
}

meme::TextureHandle square(meme::System*)
{
    static geom::IMemeTexture* s_square = nullptr;
    if (!s_square && (s_square = static_cast<geom::IMemeTexture*>(classManager->createInstance(geom::CID_MemeTexture, geom::IID_IMemeTexture, nullptr))))
    {
        const int                  size = 256;
        std::vector<unsigned char> dots(static_cast<size_t>(size * size * 4), 255);
        for (int i = 0; i < size; ++i)
            for (const int at : { i, (size - 1) * size + i, i * size, i * size + size - 1 })
                std::fill_n(dots.begin() + at * 4, 4, static_cast<unsigned char>(0));
        if (const geom::MemePixels* const pixels = static_cast<const geom::MemePixels*>(s_square->queryInterface(geom::kPixelsQuery)))
            pixels->set(s_square, size, size, dots.data());
    }
    return reinterpret_cast<meme::TextureHandle>(s_square);
}

namespace {
bool s_onto = false;
}
bool ontoScreens() { return s_onto; }

void paintScreens(meme::System* system)
{
    const geom::Screens* screens = nullptr;
    // What is not to be seen any longer goes first: those that share its picture are drawn again at once.
    for (const std::unique_ptr<Part>& one : parts().all())
    {
        if (one->screen.empty() && !one->display)
            continue;
        if (!screens)
        {
            geom::IQuadDrawer* const drawer = static_cast<geom::IQuadDrawer*>(classManager->getSingleton(std::string("QuadDrawer")));
            screens = drawer ? static_cast<const geom::Screens*>(drawer->queryInterface(geom::kScreensQuery)) : nullptr;
            if (!screens)
                return;
        }
        if (one->due == clock().frame || !one->due || one->display)
            continue;
        screens->restore(one->screen.c_str());
        one->due = 0;
        for (const std::unique_ptr<Part>& other : parts().all())
            if (other->screen == one->screen)
                other->screenAt = -1.0;
    }
    if (!screens)
        return;
    for (const std::unique_ptr<Part>& one : parts().all())
    {
        if ((one->screen.empty() && !one->display) || one->due != clock().frame)
            continue;
        const double now = clock().now;
        if (one->display)
        {
            int                       wide = 0, high = 0;
            geom::IMemeTexture* const sheet = cameras::sheetOf(one->name, wide, high);
            if (!sheet || !screens->beginOn(sheet))
                continue;
            s_onto = true;
            static_cast<menu::Ref2System*>(system)->paintDots(one->node, wide, high);
            s_onto = false;
            screens->end();
            continue;
        }
        if (one->screenEach > 0.0 && one->screenAt >= 0.0 && now >= one->screenAt && now - one->screenAt < one->screenEach)
            continue;
        one->screenAt = now;
        const geom::ScreenZone zone = { one->zone[0], one->zone[1], one->zone[2], one->zone[3] };
        if (!screens->begin(one->screen.c_str(), one->screenWide, one->screenHigh, zone))
            continue;
        s_onto = true;
        static_cast<menu::Ref2System*>(system)->paintDots(one->node, one->screenWide, one->screenHigh);
        s_onto = false;
        screens->end();
    }
}

bool stayPut(bool now)
{
    if (!s.plain)
        return false;
    const bool before = s.plain->on;
    s.plain->on = now;
    return before;
}

bool thingKnown(const std::string& name) { return thingNamed(name).kind != Thing::None; }

// The box of the vehicle as it is seen: what of it is beside the screen or behind him does not count.
bool rideAt(float& x, float& y, float& wide, float& high)
{
    Vec3 corners[8];
    if (!s.seen || !rideCorners(corners))
        return false;
    const Edges edge = wholeScreen();
    const float middle = 0.5f * (edge.left + edge.right), centre = 0.5f * (edge.top + edge.bottom);
    float       left = 1.0e6f, right = -1.0e6f, top = 1.0e6f, foot = -1.0e6f;
    for (const Vec3& one : corners)
    {
        const float way[3] = { one.x - s.at[0], one.y - s.at[1], one.z - s.at[2] };
        const auto  along = [&](const float (&axis)[3]) { return way[0] * axis[0] + way[1] * axis[1] + way[2] * axis[2]; };
        const float over = 1.0f / (std::max)(0.3f, along(s.ahead));
        const float atX = middle + along(s.right) * s.perX * over * s.half, atY = centre - along(s.up) * s.perY * over * 300.0f;
        left = (std::min)(left, atX);
        right = (std::max)(right, atX);
        top = (std::min)(top, atY);
        foot = (std::max)(foot, atY);
    }
    const float rim = 14.0f;
    left = (std::max)(left, edge.left + rim);
    right = (std::min)(right, edge.right - rim);
    top = (std::max)(top, edge.top + rim);
    foot = (std::min)(foot, edge.bottom - rim);
    if (right - left < 4.0f || foot - top < 4.0f)
        return false;
    x = 0.5f * (left + right);
    y = 0.5f * (top + foot);
    wide = right - left;
    high = foot - top;
    return true;
}

bool thingAt(meme::System*, const std::string& name, float& x, float& y, bool& ahead)
{
    Vec3 place;
    ahead = false;
    const Thing thing = thingNamed(name);
    if (thing.kind == Thing::Ride)
    {
        float wide = 0.0f, high = 0.0f;
        return ahead = rideAt(x, y, wide, high);
    }
    if (!s.seen || !placeOf(thing, place))
        return false;
    const float way[3] = { place.x - s.at[0], place.y - s.at[1], place.z - s.at[2] };
    const auto  along = [&](const float (&axis)[3]) { return way[0] * axis[0] + way[1] * axis[1] + way[2] * axis[2]; };
    const float right = along(s.right), up = along(s.up), deep = along(s.ahead);
    ahead = deep > 0.1f;
    // What is behind him has no place on the screen, but a direction from its middle.
    const float over = ahead ? 1.0f / deep : 100.0f / (std::max)(0.1f, std::sqrt(right * right + up * up));
    x = right * s.perX * over * s.half;
    y = -up * s.perY * over * 300.0f;
    return true;
}

} // namespace extended
} // namespace hud
} // namespace hfe
} // namespace dice

#endif
