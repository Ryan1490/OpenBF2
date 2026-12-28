// [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots. docs/smoke-volume.md: and fills the room it is in.

#include "SmokeClouds.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>
#include <memory>
#include <set>
#include <sstream>
#include <vector>

#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../../Functions/FunctionEngine.h"
#include "../../Functions/ModLog.h"
#include "../Fx/EffectBundleTemplate.h"
#include "../Fx/ParticleSystemTemplates.h"
#include "../../../Core/Ids.h"
#include "../IPlayer.h"
#include "../IPlayerControlObjectTemplate.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Smoke/SmokeLight.h"
#include "../../Weather/WeatherEngine.h"
#include "../../Smoke/SmokeWalls.h"
#include "../../IEventListener.h"
#include "../../IGameLogic.h"
#include "../../Common/OpenBF2Channel.h"
#include "../../../AI/AIInterface/AutoControllerTemplate.h"     // autoControllerLog
#include "../../../Core/EventManager.h"
#include "../../../Core/System.h"
#include "../../../Math/Vec3.h"
#include "../../../RendMisc/SmokeViews.h"

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

namespace {

typedef std::chrono::steady_clock Clock;
bool s_log = false;                 // openbf2.smoke.log

// Its room, worked out beside the game: some hundredths of a second, once.
struct Room
{
    Making            making;
    std::vector<Vec3> corners;
    std::size_t       faces;
    float             walls, took;      // milliseconds: of the game, for the walls, and beside it
    bool              told;
    Volume            volume;
    std::future<void> work;

    Room() : faces(0), walls(0.0f), took(0.0f), told(false) {}
    bool ready() const { return !work.valid() || work.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
};

#if !DEDICATED
// Its light, worked out beside the game too, whenever the smoke has changed enough to be seen.
struct Lit
{
    std::shared_ptr<Room>      room;
    std::vector<unsigned char> shown, coming;
    unsigned                   number = 0;      // of the light that is shown; 0: there is none yet
    Moment                     moment;          // of the one that was asked for last
    std::vector<Hole>          holes;
    float                      opened = 0.0f;   // how much of it is holes
    Vec3                       sun = { 0.0f, 0.0f, 0.0f };
    std::future<void>          work;            // the last one, so that it is waited for before the others go
};
#endif

struct Opened                       // a hole
{
    Vec3   a, b;
    float  radius;
    double when;
    float  lasts;
    const void* by;                 // the helicopter that blows it open, and goes on doing so
    bool   traced;                  // it glows for a moment
};

struct Cloud
{
    IObject* projectile;            // null once it is gone
    Vec3     at;
    Settings settings;
    double   launched;
    double   still;                 // when it was seen to move for the last time
    double   began;                 // when smoke began to fill the room; below 0: not yet
    unsigned number;
    std::shared_ptr<Room> room;
#if !DEDICATED
    std::shared_ptr<Lit>  lit;
#endif
    std::vector<Opened>   holes;
    // As it is at the moment `known` of the world: bots ask some thousand times a second.
    double                known;
    Moment                moment;
    std::vector<Hole>     open;
    Vec3                  low, high;            // nothing of it is outside
};

std::vector<Cloud>& clouds()
{
    static std::vector<Cloud>* const all = new std::vector<Cloud>;  // projectiles may outlive statics
    return *all;
}
unsigned s_number = 0;

Cloud cloudOf(IObject* projectile, const Vec3& at, const Settings& settings)
{
    Cloud cloud;
    cloud.projectile = projectile;
    cloud.at = at;
    cloud.settings = settings;
    cloud.launched = cloud.still = WorldPref::getWorldTime();
    cloud.began = -1.0;
    cloud.number = ++s_number;
    cloud.known = -1.0;
    cloud.low = cloud.high = at;
    return cloud;
}

// The world time starts again with each map: a cloud launched later than now is from the last one.
bool gone(const Cloud& cloud, double now)
{
    if (now < cloud.launched)
        return true;
    const double since = cloud.began >= 0.0 ? cloud.began - cloud.settings.startDelay : cloud.launched;
    return now - since >= cloud.settings.lifetime();
}

// ---- smoke that fills rooms

const float kRest = 0.25f;          // seconds without moving, and it lies where it will stay
const float kLatest = 2.5f;         // it comes out by then, wherever it is

void begin(Cloud& cloud, double now)
{
    cloud.began = now;
    const std::shared_ptr<Room> room = std::make_shared<Room>();
    room->making.from = cloud.at;
    room->making.cubic = cloud.settings.cubic();
    room->making.heat = cloud.settings.heat;
    const Vec3 wind = weather::windNow();
    room->making.windX = wind.x;
    room->making.windZ = wind.z;
    const Clock::time_point begun = Clock::now();
    wallsAbout(cloud.at, room->corners);
    room->faces = room->corners.size() / 3;
    room->walls = std::chrono::duration<float, std::milli>(Clock::now() - begun).count();
    Room* const its = room.get();   // the cloud keeps it, and waits for it before it goes
    room->work = std::async(std::launch::async, [its] {
        const Clock::time_point start = Clock::now();
        its->volume.make(its->making, its->corners);
        std::vector<Vec3>().swap(its->corners);
        its->took = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
    });
    cloud.room = room;
}

void look(Cloud& cloud, double now)
{
    if (cloud.projectile)
    {
        const Vec3& on = cloud.projectile->getAbsolutePosition();
        const float x = on.x - cloud.at.x, y = on.y - cloud.at.y, z = on.z - cloud.at.z;
        if (x * x + y * y + z * z > 0.0025f) cloud.still = now;
        if (cloud.began < 0.0) cloud.at = on;
    }
    if (cloud.began >= 0.0 || !fillsRooms() || now - cloud.launched < cloud.settings.startDelay)
        return;
    if (!cloud.projectile || now - cloud.still >= kRest || now - cloud.launched >= cloud.settings.startDelay + kLatest)
        begin(cloud, now);
}

bool fills(const Cloud& cloud) { return cloud.room && cloud.room->ready() && cloud.room->volume.made(); }

// The wash of a helicopter that hangs over smoke blows it away under it, down to the ground or to the roof that is there; a second after it has gone the smoke closes again.
void wash(double now)
{
    static double s_last = 0.0;
    if (now >= s_last && now - s_last < 0.2)
        return;
    s_last = now;
    bool any = false;
    for (const Cloud& cloud : clouds()) any = any || fills(cloud);
    if (!any || !playerManager)
        return;
    for (IPlayer* const player : playerManager->getPlayers())
    {
        IObject* const seat = player && player->getIsAlive() ? player->getVehicle() : 0;
        IPlayerControlObject* const controls = seat && seat != player->getDefaultVehicle() ? static_cast<IPlayerControlObject*>(seat->queryInterface(IID_IPlayerControlObject)) : 0;
        if (!controls || controls->getPcoId() != 0)
            continue;                                   // its pilot
        IPlayerControlObjectTemplate* const made = static_cast<IPlayerControlObjectTemplate*>(seat->getTemplate()->queryInterface(IID_IPlayerControlObjectTemplate));
        if (!made || made->getVehicleCategory() != 3)
            continue;
        IObject* const root = getRootParent(seat);
        const Vec3 from = root->getAbsolutePosition();
        for (Cloud& cloud : clouds())
        {
            const float x = from.x - cloud.at.x, z = from.z - cloud.at.z, over = from.y - cloud.at.y, away = fills(cloud) ? cloud.room->volume.reach() + 8.0f : 0.0f;
            if (x * x + z * z > away * away || over < -2.0f || over > 25.0f)
                continue;
            Vec3 to = { from.x, cloud.at.y - 1.0f, from.z }, point = { 0.0f, 0.0f, 0.0f };
            IObject* hit = 0;
            const Vec3 below = { from.x, from.y - 1.0f, from.z };
            if (checkIfRayHitAnyObjectOrGround(below, to, root, hit, false, false, true, &point))
                to = point;
            const Opened hole = { from, to, 9.0f - 0.22f * (std::max)(over, 0.0f), now, 1.2f, root, false };
            std::vector<Opened>::iterator its = cloud.holes.begin();
            while (its != cloud.holes.end() && its->by != root) ++its;
            if (its != cloud.holes.end()) *its = hole;
            else cloud.holes.push_back(hole);
        }
    }
}

// The same line on the server and on every computer: then they have the same smoke.
void tell(const Cloud& cloud)
{
    Room&         room = *cloud.room;
    const Volume& volume = room.volume;
    unsigned      cells = 0, sum = 2166136261u;
    for (std::size_t i = 0; i < volume.texels().size(); i += kBytes)
        if (volume.texels()[i + 1])
        {
            cells += volume.texels()[i] * kWayStep <= volume.reach() ? 1 : 0;
            sum = ((sum ^ static_cast<unsigned>(i)) * 16777619u ^ volume.texels()[i]) * 16777619u;
        }
    char text[256];
    std::snprintf(text, sizeof(text), "Smoke at %.2f/%.2f/%.2f, wind %.1f/%.1f: %u cells, %.2f m of way, sum %08x; %u faces in %.1f ms, the rest beside the game in %.0f ms",
        cloud.at.x, cloud.at.y, cloud.at.z, room.making.windX, room.making.windZ, cells, volume.reach(), sum, static_cast<unsigned>(room.faces), room.walls, room.took);
    modlog::note(text);
    room.told = true;
}

// Those that are gone leave, and those that are there go on.
void tick()
{
    std::vector<Cloud>& all = clouds();
    if (all.empty())
        return;
    const double now = WorldPref::getWorldTime();
    for (std::vector<Cloud>::size_type i = 0; i < all.size();)
        if (gone(all[i], now))
            all.erase(all.begin() + i);
        else
            look(all[i++], now);
    if (fillsRooms()) wash(now);
    if (s_log)
        for (const Cloud& cloud : all)
            if (fills(cloud) && !cloud.room->told) tell(cloud);
}

// How it is now. `holes` has to stay as long as the moment does.
Moment momentOf(const Cloud& cloud, double now, std::vector<Hole>& holes)
{
    const Settings& s = cloud.settings;
    Moment          moment;
    const float     out = static_cast<float>(now - cloud.began), share = s.growTime > 0.0f ? (std::min)(out / s.growTime, 1.0f) : 1.0f;
    moment.front = cloud.room->volume.frontAt(share * std::sqrt(share));        // the ball of before grew by the root of the time
    const float thinning = out - s.duration;
    moment.thick = thinning <= 0.0f ? s.density : thinning < s.fadeTime ? s.density * (1.0f - thinning / s.fadeTime) : 0.0f;
    for (const Opened& one : cloud.holes)
    {
        const float since = static_cast<float>(now - one.when);
        if (since < 0.0f || since >= one.lasts)
            continue;
        const float shut = 0.6f * one.lasts;            // open for two fifths of the time, then it closes
        const Hole  hole = { one.a, one.b, one.radius, since <= one.lasts - shut ? 1.0f : (one.lasts - since) / shut, one.traced ? (std::max)(1.0f - 4.0f * since, 0.0f) : 0.0f };
        holes.push_back(hole);
    }
    moment.holes = holes.empty() ? 0 : &holes[0];
    moment.holeCount = static_cast<int>(holes.size());
    return moment;
}

const Moment& nowOf(Cloud& cloud, double now)
{
    if (cloud.known != now)
    {
        cloud.known = now;
        cloud.open.clear();
        cloud.moment = momentOf(cloud, now, cloud.open);
        cloud.room->volume.box(cloud.moment.front, cloud.low, cloud.high);
    }
    cloud.moment.holes = cloud.open.empty() ? 0 : &cloud.open[0];       // the list of clouds may have moved
    return cloud.moment;
}

bool crosses(const Vec3& from, const Vec3& to, const Vec3& low, const Vec3& high)
{
    const float a[3] = { from.x, from.y, from.z }, b[3] = { to.x, to.y, to.z }, l[3] = { low.x, low.y, low.z }, h[3] = { high.x, high.y, high.z };
    float       begin = 0.0f, end = 1.0f;
    for (int axis = 0; axis < 3; ++axis)
    {
        const float way = b[axis] - a[axis];
        if (std::fabs(way) < 1.0e-6f)
        {
            if (a[axis] < l[axis] || a[axis] > h[axis]) return false;
            continue;
        }
        const float one = (l[axis] - a[axis]) / way, two = (h[axis] - a[axis]) / way;
        begin = (std::max)(begin, (std::min)(one, two));
        end = (std::min)(end, (std::max)(one, two));
        if (begin > end) return false;
    }
    return true;
}

// Metres of smoke, five of which hide.
float metresOf(Cloud& cloud, const Vec3& from, const Vec3& to, double now)
{
    if (fills(cloud))
    {
        const Moment& moment = nowOf(cloud, now);
        if (!crosses(from, to, cloud.low, cloud.high))
            return 0.0f;
        return smoke::between(cloud.room->volume.cells(), from, to, moment, 2.0f * kCell) * kClearMetres / cloud.settings.clear;
    }
    if (cloud.room || fillsRooms())
        return 0.0f;                                    // not out yet
    const float age = static_cast<float>(now - cloud.launched);
    return densityAt(cloud.settings, age) * smokeBetween(from.x, from.y, from.z, to.x, to.y, to.z, cloud.at.x, cloud.at.y, cloud.at.z, radiusAt(cloud.settings, age));
}

std::string lower(std::string word)
{
    for (char& c : word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return word;
}

std::set<std::string>& stoodFor()
{
    static std::set<std::string>* const all = new std::set<std::string>;
    return *all;
}
bool s_drawn = false;               // the renderer shows smoke that fills rooms

#if !DEDICATED
std::vector<SmokeView> s_views;
// The rooms of this picture and of the one before: the renderer may look at their cells until it has asked again.
std::vector<std::shared_ptr<Room> > s_held[2];
int                    s_holds = 0;
Vec3                   s_sun = { 0.0f, 1.0f, 0.0f };

float openedBy(const std::vector<Hole>& holes)
{
    float sum = 0.0f;
    for (const Hole& hole : holes) sum += hole.left * hole.radius;
    return sum;
}

// Whether there is light to show; asks for the next one when this one is no longer right.
bool lights(Cloud& cloud, const Moment& moment, const std::vector<Hole>& holes)
{
    if (!cloud.lit)
    {
        cloud.lit = std::make_shared<Lit>();
        cloud.lit->room = cloud.room;
    }
    Lit& lit = *cloud.lit;
    if (lit.work.valid())
    {
        if (lit.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return lit.number != 0;
        lit.work.get();
        lit.shown.swap(lit.coming);
        ++lit.number;
    }
    const float opened = openedBy(holes), turned = lit.sun.x * s_sun.x + lit.sun.y * s_sun.y + lit.sun.z * s_sun.z;
    if (lit.number && std::fabs(moment.front - lit.moment.front) < 0.12f && std::fabs(moment.thick - lit.moment.thick) < 0.04f && std::fabs(opened - lit.opened) < 0.15f && turned > 0.9995f)
        return true;
    lit.moment = moment;
    lit.holes = holes;
    lit.moment.holes = lit.holes.empty() ? 0 : &lit.holes[0];
    lit.opened = opened;
    lit.sun = s_sun;
    Lit* const its = &lit;                      // it waits for this before it goes
    const float clear = cloud.settings.clear;
    lit.work = std::async(std::launch::async, [its, clear] { lightIn(its->room->volume.cells(), its->moment, its->sun, clear, its->coming); });
    return lit.number != 0;
}

class Answers final : public IEventListener
{
public:
    void handleEvent(EventCategory, unsigned int id, EventNode*, void* data) override
    {
        if (id == kSmokeBlocksEvent && data)
        {
            SmokeBlocksAsk& ask = *static_cast<SmokeBlocksAsk*>(data);
            ask.blocks = blocks(Vec3{ ask.from[0], ask.from[1], ask.from[2] }, Vec3{ ask.to[0], ask.to[1], ask.to[2] }, Settings::Names);
            return;
        }
        if (id != kSmokeViewsEvent || !data)
            return;
        SmokeViewsAsk& ask = *static_cast<SmokeViewsAsk*>(data);
        const bool same = ask.size == sizeof(SmokeView);
        s_drawn = same && ask.draws;
        if (same) s_sun = Vec3{ ask.sun[0], ask.sun[1], ask.sun[2] };
        ask.size = sizeof(SmokeView);
        ask.on = same && fillsRooms();
        ask.views = same && !s_views.empty() ? &s_views[0] : 0;
        ask.count = same ? static_cast<int>(s_views.size()) : 0;
    }
} s_answers;
bool s_answering = false;

void viewsNow()
{
    s_views.clear();
    s_holds ^= 1;
    s_held[s_holds].clear();
    const double now = WorldPref::getWorldTime();
    for (Cloud& cloud : clouds())
    {
        if (!fills(cloud) || !s_drawn)
            continue;
        std::vector<Hole> holes;
        const Moment  moment = momentOf(cloud, now, holes);
        const Volume& volume = cloud.room->volume;
        if (!(moment.front > 0.0f) || !(moment.thick > 0.0f) || !lights(cloud, moment, holes))
            continue;
        s_held[s_holds].push_back(cloud.room);
        SmokeView view = SmokeView();
        view.number = cloud.number;
        view.texels = &volume.texels()[0];
        view.across = kAcross;
        view.high = kHigh;
        view.cell = kCell;
        view.wayStep = kWayStep;
        view.low[0] = volume.low().x; view.low[1] = volume.low().y; view.low[2] = volume.low().z;
        view.front = moment.front;
        view.edge = edgeOf(moment.front);
        view.thick = moment.thick * volume.full();
        view.clear = cloud.settings.clear;
        for (int i = 0; i < 3; ++i) view.colour[i] = cloud.settings.colour[i];
        view.age = static_cast<float>(now - cloud.began);
        Vec3 low, high;
        volume.box(moment.front + 1.5f, low, high);
        view.from[0] = volume.from().x; view.from[1] = volume.from().y; view.from[2] = volume.from().z;
        view.boxLow[0] = low.x; view.boxLow[1] = low.y; view.boxLow[2] = low.z;
        view.boxHigh[0] = high.x; view.boxHigh[1] = high.y; view.boxHigh[2] = high.z;
        view.reach = volume.reach();
        view.steep = volume.steep();
        view.light = &cloud.lit->shown[0];
        view.lightNumber = cloud.lit->number;
        view.lightAcross = kLightAcross;
        view.lightHigh = kLightHigh;
        // The largest holes, when there are too many.
        std::sort(holes.begin(), holes.end(), [](const Hole& a, const Hole& b) { return a.radius * a.left > b.radius * b.left; });
        view.holes = (std::min)(static_cast<int>(holes.size()), static_cast<int>(SmokeView::Holes));
        for (int i = 0; i < view.holes; ++i)
        {
            const Hole& hole = holes[i];
            const SmokeHoleView one = { { hole.a.x, hole.a.y, hole.a.z }, hole.radius, { hole.b.x, hole.b.y, hole.b.z }, hole.left, hole.glow };
            view.hole[i] = one;
        }
        s_views.push_back(view);
    }
}
#endif

void open(const Vec3& a, const Vec3& b, float radius, bool explosion, bool traced)
{
    if (clouds().empty() || !fillsRooms())
        return;
    const double now = WorldPref::getWorldTime();
    for (Cloud& cloud : clouds())
    {
        const float lasts = explosion ? cloud.settings.holeBlast : cloud.settings.holeShot;
        if (!(lasts > 0.0f) || !fills(cloud))
            continue;
        for (std::size_t i = 0; i < cloud.holes.size();)
            if (now - cloud.holes[i].when >= cloud.holes[i].lasts) cloud.holes.erase(cloud.holes.begin() + i);
            else ++i;
        std::vector<Hole> holes;
        const Moment moment = momentOf(cloud, now, holes);
        const Vec3   over = { a.x, a.y + 0.01f, a.z };
        if (explosion ? cloud.room->volume.between(Vec3{ a.x - radius, a.y + 0.5f, a.z }, Vec3{ a.x + radius, a.y + 0.5f, a.z }, moment) <= 0.0f && cloud.room->volume.thickAt(over, moment) <= 0.0f
                      : cloud.room->volume.between(a, b, moment) < 0.2f)
            continue;                                   // it is somewhere else
        const Opened hole = { a, b, radius, now, lasts, 0, traced };
        if (cloud.holes.size() < 32) cloud.holes.push_back(hole);
        else *std::min_element(cloud.holes.begin(), cloud.holes.end(), [](const Opened& x, const Opened& y) { return x.radius < y.radius || (x.radius == y.radius && x.when < y.when); }) = hole;
    }
}

} // namespace

// On somebody else's server only when that one has it as well: everybody there sees the same smoke.
bool fillsRooms()
{
    if (!functions::on(functions::SmokeVolume))
        return false;
#if DEDICATED
    return true;
#else
    return (gameLogic && gameLogic->isServer()) || (openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_ROOM_SMOKE) != 0;
#endif
}
void log(bool on) { s_log = on; }

void follow(IObject* projectile, const Settings& settings)
{
    leave(projectile, 0);
    clouds().push_back(cloudOf(projectile, projectile->getAbsolutePosition(), settings));
}

void burst(const Vec3& at, const Settings& settings) { clouds().push_back(cloudOf(0, at, settings)); }

void leave(const IObject* projectile, const Vec3* at)
{
    std::vector<Cloud>& all = clouds();
    for (std::vector<Cloud>::iterator it = all.begin(); it != all.end(); ++it)
    {
        if (!it->projectile || it->projectile != projectile)
            continue;
        if (at && it->began < 0.0)
            it->at = *at;
        it->projectile = 0;
    }
}

bool hides(const Vec3& from, const Vec3& to)
{
    if (clouds().empty())
        return false;
    tick();
    const double now = WorldPref::getWorldTime();
    float metres = 0.0f;
    for (Cloud& cloud : clouds()) metres += metresOf(cloud, from, to, now);
    return metres >= kClearMetres;
}

bool blocks(const Vec3& from, const Vec3& to, unsigned what)
{
    if (clouds().empty() || !fillsRooms())
        return false;
    tick();
    const double now = WorldPref::getWorldTime();
    float metres = 0.0f;
    for (Cloud& cloud : clouds())
        if (cloud.settings.blocks & what) metres += metresOf(cloud, from, to, now);
    return metres >= kClearMetres;
}

bool gasAt(const Vec3& at, Vec3& middle, float& radius)
{
    if (clouds().empty())
        return false;
    tick();
    const double now = WorldPref::getWorldTime();
    for (const Cloud& cloud : clouds())
    {
        if (!cloud.settings.gas)
            continue;
        if (fills(cloud))
        {
            std::vector<Hole> holes;
            const Moment moment = momentOf(cloud, now, holes);
            if (!(cloud.room->volume.thickAt(at, moment) > 0.25f))
                continue;
            middle = cloud.at;
            radius = moment.front;
            return true;
        }
        if (cloud.room || fillsRooms())
            continue;
        const float age = static_cast<float>(now - cloud.launched), reach = radiusAt(cloud.settings, age);
        const float x = at.x - cloud.at.x, y = at.y - cloud.at.y, z = at.z - cloud.at.z;
        if (!(reach > 0.0f) || !(densityAt(cloud.settings, age) > 0.25f) || x * x + y * y + z * z >= reach * reach)
            continue;
        middle = cloud.at;
        radius = reach;
        return true;
    }
    return false;
}

bool gasOn(const Vec3& head, float& blur, float& hold, float& damage)
{
    if (clouds().empty() || !fillsRooms())
        return false;
    tick();
    const double now = WorldPref::getWorldTime();
    for (const Cloud& cloud : clouds())
    {
        if (!cloud.settings.gas || !fills(cloud))
            continue;
        std::vector<Hole> holes;
        if (!(cloud.room->volume.thickAt(head, momentOf(cloud, now, holes)) > 0.25f))
            continue;
        blur = 4.0f; hold = 2.0f; damage = 0.0f;                // the original's own first values
        const IObjectTemplate* const effect = objectTemplateManager ? objectTemplateManager->getTemplate(cloud.settings.insteadOf) : 0;
        if (effect && effect->getClassID() == CID_EffectBundleTemplate)
            for (int i = 0; i < static_cast<const EffectBundleTemplate*>(effect)->getNoTemplates(); ++i)
            {
                const IObjectTemplate* const made = objectTemplateManager->getTemplate(static_cast<const EffectBundleTemplate*>(effect)->getTemplate(i));
                if (!made || made->getClassID() != CID_SpriteParticleSystemTemplate)
                    continue;
                const geom::IParticleSystemTemplate* const sprites = static_cast<const ParticleSystemTemplateBase*>(made)->made();
                if (!sprites || sprites->getGasCloudType() != 1)
                    continue;
                blur = sprites->getBlurryVisionTime();
                hold = sprites->getBlurryVisionHoldTime();
                damage = sprites->getGasCloudDamage();
                break;
            }
        return true;
    }
    return false;
}

bool isAnywhere()
{
    for (const Cloud& cloud : clouds())
        if (cloud.room) return true;
    return false;
}

void blast(const Vec3& at, float radius) { open(at, at, (std::min)((std::max)(radius, 1.0f), 9.0f), true, false); }

// What flies slowly makes no hole, and nothing does that has not flown yet.
void shot(const Vec3& from, const Vec3& to, bool traced)
{
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z, way = x * x + y * y + z * z;
    if (way > 4.0f && way < 250000.0f) open(from, to, 0.35f, false, traced);
}

unsigned blocksOf(const std::string& words)
{
    static const char* const names[] = { "names", "laser", "lock", "heat" };
    std::string all = lower(words);
    std::replace(all.begin(), all.end(), '/', ' ');
    std::istringstream in(all);
    unsigned out = 0;
    for (std::string word; in >> word;)
        for (int i = 0; i < 4; ++i)
            if (word == names[i]) out |= 1u << i;
    return out;
}

std::string wordsOf(unsigned blocks)
{
    static const char* const names[] = { "names", "laser", "lock", "heat" };
    std::string out;
    for (int i = 0; i < 4; ++i)
        if (blocks & (1u << i)) out += (out.empty() ? "" : "/") + std::string(names[i]);
    return out.empty() ? "none" : out;
}

void standsFor(const std::string& effect) { if (!effect.empty()) stoodFor().insert(lower(effect)); }
bool isStoodFor(const std::string& effect) { return s_drawn && !stoodFor().empty() && fillsRooms() && stoodFor().count(lower(effect)) != 0; }

void step() { if (!clouds().empty()) tick(); }

void frame()
{
#if !DEDICATED
    if (!s_answering && eventManager)
        s_answering = eventManager->registerEventHandler(static_cast<EventCategory>(11), &s_answers, 0);
    tick();
    viewsNow();
#endif
}

void levelEnds()
{
    clouds().clear();
#if !DEDICATED
    s_views.clear();
#endif
}

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice
