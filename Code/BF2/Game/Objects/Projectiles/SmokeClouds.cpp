// [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots. docs/smoke-volume.md: and fills the room it is in.

#include "SmokeClouds.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <future>
#include <memory>
#include <vector>

#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "GenericProjectileTemplate.h"
#include "../../Functions/FunctionEngine.h"
#include "../../Functions/ModLog.h"
#include "../../Effects/EffectVeils.h"
#include "../../../Core/Ids.h"
#include "../IPlayer.h"
#include "../IPlayerControlObjectTemplate.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../../Weather/WeatherEngine.h"
#include "../../Smoke/SmokeWalls.h"
#include "../../IEventListener.h"
#include "../../IGameLogic.h"
#include "../../Common/OpenBF2Channel.h"
#include "../../../AI/AIInterface/AutoControllerTemplate.h"     // autoControllerLog
#include "../../../Core/EventManager.h"
#include "../../../Core/System.h"
#include "../../../Math/Mat4.h"
#include "../../../Math/Vec3.h"
#include "../../../RendMisc/SmokeViews.h"

namespace dice {
namespace hfe {
namespace world {
namespace smoke {

namespace {

typedef std::chrono::steady_clock Clock;
int  s_log = 0;                             // openbf2.smoke.log
bool s_watch = false;                       // openbf2.smoke.watch

// Its room, worked out beside the game: some hundredths of a second, once.
struct Room
{
    Making            making;
    std::vector<Vec3> corners;
    std::size_t       faces;
    float             walls, took;      // milliseconds: of the game, for the walls, and beside it
    bool              told;
    Volume            volume;
    std::vector<Stood> stood;           // what is around it
    std::shared_ptr<Room> before;       // one that was made because some of that has changed: the one until then, for as long as the work takes,
    float             held;             // and how far its front had come
    std::future<void> work;

    Room() : faces(0), walls(0.0f), took(0.0f), told(false), held(-1.0f) {}
    bool ready() const { return !work.valid() || work.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
};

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
    float    ahead;                 // seconds that it had been out by then: somebody who comes later is told of it
    unsigned number;
    unsigned of;                    // the template of its round, 0: of none
    bool     placed;                // by hand: nobody has seen a round there, so the server tells them
    std::shared_ptr<Room> room, next;           // `next`: in the making
    double   renewed, looked;       // when `room` took the place of another one, and when it was last seen whether it has to
    int      renewals;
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
    cloud.ahead = 0.0f;
    cloud.number = ++s_number;
    cloud.of = 0;
    cloud.placed = false;
    cloud.renewed = cloud.looked = 0.0;
    cloud.renewals = 0;
    cloud.known = -1.0;
    cloud.low = cloud.high = at;
    return cloud;
}

// The world time starts again with each map: a cloud launched later than now is from the last one.
bool gone(const Cloud& cloud, double now)
{
    if (now < cloud.launched)
        return true;
    const double since = cloud.began >= 0.0 ? cloud.began - cloud.settings.startDelay - cloud.ahead : cloud.launched;
    return now - since >= cloud.settings.lifetime();
}

// ---- smoke that fills rooms

const float kRest = 0.25f;          // seconds without moving, and it lies where it will stay
const float kLatest = 2.5f;         // it comes out by then, wherever it is
const float kStreams = 7.0f;        // seconds until it has gone through a wall that is not there any more
const int   kRenewals = 4;          // so often it goes by what has changed around it

// openbf2.smoke.log 2: what the smoke has around it, to look at it outside of the game. Seven numbers of its making, then three corners to a face, all of them four bytes.
void keep(const Cloud& cloud, const Room& room)
{
    char name[32];
    std::snprintf(name, sizeof(name), "Smoke_%u.walls", cloud.number);
    std::FILE* const file = std::fopen(name, "wb");
    if (!file)
        return;
    const Making& m = room.making;
    const float   made[7] = { m.from.x, m.from.y, m.from.z, m.cubic, m.heat, m.windX, m.windZ };
    std::fwrite(made, sizeof(float), 7, file);
    for (const Vec3& corner : room.corners)
    {
        const float place[3] = { corner.x, corner.y, corner.z };
        std::fwrite(place, sizeof(float), 3, file);
    }
    std::fclose(file);
}

void work(const Cloud& cloud, const std::shared_ptr<Room>& room)
{
    const Clock::time_point begun = Clock::now();
    wallsAbout(cloud.at, room->corners, room->stood);
    room->faces = room->corners.size() / 3;
    room->walls = std::chrono::duration<float, std::milli>(Clock::now() - begun).count();
    if (s_log > 1) keep(cloud, *room);
    Room* const its = room.get();   // the cloud keeps it, and waits for it before it goes
    room->work = std::async(std::launch::async, [its] {
        const Clock::time_point start = Clock::now();
        its->volume.make(its->making, its->corners, its->before ? &its->before->volume : 0, its->held);
        std::vector<Vec3>().swap(its->corners);
        its->took = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
    });
}

void begin(Cloud& cloud, double now, const Vec3& wind)
{
    cloud.began = cloud.looked = now;
    const std::shared_ptr<Room> room = std::make_shared<Room>();
    room->making.from = cloud.at;
    room->making.cubic = cloud.settings.cubic();
    room->making.heat = cloud.settings.heat;
    room->making.windX = wind.x;
    room->making.windZ = wind.z;
    work(cloud, room);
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
        begin(cloud, now, weather::windNow());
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
    char text[320];
    std::snprintf(text, sizeof(text), "Smoke at %.2f/%.2f/%.2f, wind %.1f/%.1f: %u cells, %.2f m of way, sum %08x; %u faces in %.1f ms, the rest beside the game in %.0f ms",
        cloud.at.x, cloud.at.y, cloud.at.z, room.making.windX, room.making.windZ, cells, volume.reach(), sum, static_cast<unsigned>(room.faces), room.walls, room.took);
    const std::size_t length = std::strlen(text);
    if (cloud.ahead > 0.0f && length + 48 < sizeof(text))
        std::snprintf(text + length, sizeof(text) - length, "; out for %.1f s when the server told of it", cloud.ahead);
    modlog::note(text);
    room.told = true;
}

Moment momentOf(const Cloud& cloud, double now, std::vector<Hole>& holes);

// A wall that has been blown down lets it out, and where a vehicle stood it closes.
void renew(Cloud& cloud, double now)
{
    if (cloud.next)
    {
        if (!cloud.next->ready())
            return;
        cloud.next->before.reset();
        if (cloud.next->volume.made())
        {
            cloud.room = cloud.next;
            cloud.renewed = now;
            cloud.number = ++s_number;                  // the renderer has the cells by it
            cloud.known = -1.0;
        }
        cloud.next.reset();
        return;
    }
    if (cloud.settings.dust || cloud.renewals >= kRenewals || !fills(cloud) || (now >= cloud.looked && now - cloud.looked < 0.5))
        return;
    cloud.looked = now;
    if (!haveChanged(cloud.room->stood))
        return;
    ++cloud.renewals;
    std::vector<Hole> holes;
    const std::shared_ptr<Room> room = std::make_shared<Room>();
    room->making = cloud.room->making;
    room->held = (std::max)(momentOf(cloud, now, holes).front, 0.0f);
    room->before = cloud.room;
    work(cloud, room);
    cloud.next = room;
}

void tellOf(const Cloud& cloud, int connection, double now);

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
    if (fillsRooms())
    {
        wash(now);
        for (Cloud& cloud : all) renew(cloud, now);
        for (Cloud& cloud : all)
            if (cloud.placed && cloud.room)
            {
                cloud.placed = false;
                for (const int connection : openbf2_channel::serverPeers(openbf2_channel::CAP_ROOM_SMOKE)) tellOf(cloud, connection, now);
            }
    }
    if (s_log)
        for (const Cloud& cloud : all)
            if (fills(cloud) && !cloud.room->told) tell(cloud);
}

// How it is now. `holes` has to stay as long as the moment does.
Moment momentOf(const Cloud& cloud, double now, std::vector<Hole>& holes)
{
    const Settings& s = cloud.settings;
    Moment          moment;
    const float     out = static_cast<float>(now - cloud.began) + cloud.ahead, share = s.growTime > 0.0f ? (std::min)(out / s.growTime, 1.0f) : 1.0f;
    const Volume&   volume = cloud.room->volume;
    if (cloud.room->held >= 0.0f)                       // it goes on from where it was, fast at first
    {
        const float since = (std::min)(static_cast<float>(now - cloud.renewed) / kStreams, 1.0f), had = volume.amountAt(cloud.room->held);
        moment.front = volume.frontWith(had + (volume.amount() - had) * since * (2.0f - since));
    }
    else
        moment.front = volume.frontAt(share * std::sqrt(share));                // the ball of before grew by the root of the time
    const float thinning = out - s.duration;
    moment.thick = s.density;
    moment.lasts = thinning <= 0.0f ? 1.0f : thinning < s.fadeTime ? 1.0f - thinning / s.fadeTime : 0.0f;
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

void add(Depth& depth, Cloud& cloud, const Vec3& from, const Vec3& to, double now)
{
    const Settings& s = cloud.settings;
    if (fills(cloud))
    {
        const Moment& moment = nowOf(cloud, now);
        if (crosses(from, to, cloud.low, cloud.high))
            depth.add(3.0f * smoke::between(cloud.room->volume.cells(), from, to, moment, 2.0f * kCell) / s.clear, depthOf(s.hidden), depthOf(s.outline));
        return;
    }
    if (cloud.room || fillsRooms())
        return;                                         // not out yet
    const float age = static_cast<float>(now - cloud.launched);
    depth.add(3.0f * densityAt(s, age) * smokeBetween(from.x, from.y, from.z, to.x, to.y, to.z, cloud.at.x, cloud.at.y, cloud.at.z, radiusAt(s, age)) / kClearMetres, 3.0f, 3.0f);
}

bool s_drawn = false;               // the renderer shows smoke that fills rooms

#if !DEDICATED
std::vector<SmokeView> s_views;
// The rooms of this picture and of the one before: the renderer may look at their cells until it has asked again.
std::vector<std::shared_ptr<Room> > s_held[2];
int                    s_holds = 0;

void look()
{
    static double s_last = 0.0;
    const double  now = WorldPref::getWorldTime();
    if ((now >= s_last && now - s_last < 0.2) || !objectManager)
        return;
    s_last = now;
    Mat4  eye = Mat4::getIdentity();
    float reach = 0.0f;
    objectManager->getCameraInfo(&eye, &reach, 0);
    const Vec3 from = { eye.m[12], eye.m[13], eye.m[14] }, to = { from.x + 300.0f * eye.m[8], from.y + 300.0f * eye.m[9], from.z + 300.0f * eye.m[10] };
    Vec3       there = to;
    IObject*   hit = 0;
    const Vec3 ahead = { from.x + 1.2f * eye.m[8], from.y + 1.2f * eye.m[9], from.z + 1.2f * eye.m[10] };       // not his own head
    if (!checkIfRayHitAnyObjectOrGround(ahead, to, 0, hit, true, false, false, &there)) there = to;
    const Sight sight = smoke::sight(from, there);
    char        text[256];
    int         used = std::snprintf(text, sizeof(text), "Sight %.2f s: %.3f%s, %.1f m to %.1f/%.1f/%.1f", now, sight.left, sight.hidden ? " hidden" : sight.outline ? " outline" : "",
        std::sqrt((there.x - from.x) * (there.x - from.x) + (there.y - from.y) * (there.y - from.y) + (there.z - from.z) * (there.z - from.z)), there.x, there.y, there.z);
    static const struct { unsigned what; const char* name; } kinds[] = {
        { Settings::Names, "names" }, { Settings::Nametags, "nametags" }, { Settings::LaserTarget, "laser" }, { Settings::HeatTarget, "heat" }, { Settings::Thermal, "thermal" },
        { Settings::Spotted, "spotted" }, { Settings::Uav, "uav" }, { Settings::Scan, "scan" }, { Settings::Radar, "radar" } };
    const char* before = "; blocks ";
    for (const auto& kind : kinds)
        if (blocks(from, there, kind.what) && used > 0 && used < static_cast<int>(sizeof(text)))
        {
            used += std::snprintf(text + used, sizeof(text) - used, "%s%s", before, kind.name);
            before = ", ";
        }
    modlog::note(text);
}

class Answers final : public IEventListener
{
public:
    void handleEvent(EventCategory, unsigned int id, EventNode*, void* data) override
    {
        if (id == kSmokeBlocksEvent && data)
        {
            SmokeBlocksAsk& ask = *static_cast<SmokeBlocksAsk*>(data);
            ask.blocks = blocks(Vec3{ ask.from[0], ask.from[1], ask.from[2] }, Vec3{ ask.to[0], ask.to[1], ask.to[2] }, ask.friendly ? Settings::Nametags : Settings::Names);
            return;
        }
        if (id != kSmokeViewsEvent || !data)
            return;
        SmokeViewsAsk& ask = *static_cast<SmokeViewsAsk*>(data);
        const bool same = ask.size == sizeof(SmokeView);
        s_drawn = same && ask.draws;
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
        if (!(moment.front > 0.0f) || !(moment.thick > 0.0f) || !(moment.lasts > 0.0f))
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
        view.lasts = moment.lasts;
        view.clear = cloud.settings.clear;
        for (int i = 0; i < 3; ++i) view.colour[i] = cloud.settings.colour[i];
        view.ground = cloud.settings.ground;
        view.age = static_cast<float>(now - cloud.began) + cloud.ahead;
        Vec3 low, high;
        volume.box(moment.front + kBeyond, low, high);
        view.from[0] = volume.from().x; view.from[1] = volume.from().y; view.from[2] = volume.from().z;
        view.boxLow[0] = low.x; view.boxLow[1] = low.y; view.boxLow[2] = low.z;
        view.boxHigh[0] = high.x; view.boxHigh[1] = high.y; view.boxHigh[2] = high.z;
        volume.box(volume.reach() + kBeyond, low, high);
        view.allLow[0] = low.x; view.allLow[1] = low.y; view.allLow[2] = low.z;
        view.allHigh[0] = high.x; view.allHigh[1] = high.y; view.allHigh[2] = high.z;
        view.wind[0] = volume.windX(); view.wind[1] = volume.windZ();
        view.rises = 0.55f + 0.5f * cloud.settings.heat;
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
void log(int much) { s_log = much; }
bool logs() { return s_log > 0; }
void watch(bool on) { s_watch = on; }

void follow(IObject* projectile, const Settings& settings)
{
    leave(projectile, 0);
    const Vec3&    at = projectile->getAbsolutePosition();
    const unsigned of = projectile->getTemplate() ? projectile->getTemplate()->getId() : 0u;
    for (Cloud& cloud : clouds())                       // the server has told of it already, to somebody who has just come
        if (cloud.ahead > 0.0f && cloud.of == of && !cloud.projectile)
        {
            const float x = at.x - cloud.at.x, y = at.y - cloud.at.y, z = at.z - cloud.at.z;
            if (x * x + y * y + z * z > 2.25f)
                continue;
            cloud.projectile = projectile;
            return;
        }
    clouds().push_back(cloudOf(projectile, at, settings));
    clouds().back().of = of;
}

void burst(const Vec3& at, const Settings& settings, unsigned of)
{
    clouds().push_back(cloudOf(0, at, settings));
    clouds().back().of = of;
}

// ---- for somebody who comes later: smoke whose round is gone, or lay there before he came

unsigned nameSum(const std::string& name)
{
    unsigned sum = 2166136261u;
    for (const char c : name) sum = (sum ^ static_cast<unsigned char>(c >= 'A' && c <= 'Z' ? c + 32 : c)) * 16777619u;
    return sum;
}

namespace {
void tellOf(const Cloud& cloud, int connection, double now)
{
    const float out = static_cast<float>(now - cloud.began) + cloud.ahead;
    const IObjectTemplate* const made = cloud.of ? objectTemplateManager->getTemplate(cloud.of) : 0;
    if (!cloud.room || cloud.settings.dust || !made || cloud.settings.lifetime() - cloud.settings.startDelay - out < 2.0f)
        return;
    openbf2_channel::RoomSmokeMessage message = openbf2_channel::RoomSmokeMessage();
    message.version = openbf2_channel::kRoomSmokeVersion;
    message.gas = cloud.settings.gas ? 1 : 0;
    message.round = cloud.of;
    message.name = nameSum(made->getName());
    message.at[0] = cloud.at.x; message.at[1] = cloud.at.y; message.at[2] = cloud.at.z;
    message.out = out;
    message.wind[0] = cloud.room->making.windX;
    message.wind[1] = cloud.room->making.windZ;
    openbf2_channel::serverSendRoomSmoke(connection, message);
}
} // namespace

void tellPeer(int connection)
{
    if (!fillsRooms() || !objectTemplateManager)
        return;
    const double now = WorldPref::getWorldTime();
    for (const Cloud& cloud : clouds()) tellOf(cloud, connection, now);
}

std::string place(const std::string& round, const Vec3& at)
{
    if (!gameLogic || !gameLogic->isServer())
        return "only in a match of this computer";
    if (!fillsRooms())
        return "the mod has no smoke that fills rooms: openbf2.smoke.volume 1";
    const IObjectTemplate* const made = objectTemplateManager ? objectTemplateManager->getTemplate(round) : 0;
    if (!made || made->getClassID() != CID_GenericProjectileTemplate)
        return "the mod has no round of the name " + round;
    Settings settings = static_cast<const GenericProjectileTemplate*>(made)->smoke;
    if (!settings.used())
        return round + " has no lines ObjectTemplate.smoke";
    settings.startDelay = 0.0f;
    burst(at, settings, made->getId());
    clouds().back().placed = true;
    char text[96];
    std::snprintf(text, sizeof(text), "%.2f/%.2f/%.2f", at.x, at.y, at.z);
    return text;
}

void told(const openbf2_channel::RoomSmokeMessage& message)
{
    if (message.version != openbf2_channel::kRoomSmokeVersion || !fillsRooms() || !objectTemplateManager || (gameLogic && gameLogic->isServer()))
        return;
    IObjectTemplate* const made = objectTemplateManager->getTemplate(message.round);
    if (!made || made->getClassID() != CID_GenericProjectileTemplate || nameSum(made->getName()) != message.name || !(message.out >= 0.0f && message.out < 600.0f)
        || !(std::fabs(message.at[0]) < 1.0e5f && std::fabs(message.at[1]) < 1.0e5f && std::fabs(message.at[2]) < 1.0e5f) || !(std::fabs(message.wind[0]) + std::fabs(message.wind[1]) < 400.0f))
        return;
    Settings settings = static_cast<const GenericProjectileTemplate*>(made)->smoke;
    if (!settings.used())
        return;
    settings.gas = message.gas != 0;
    const Vec3 at = { message.at[0], message.at[1], message.at[2] }, wind = { message.wind[0], 0.0f, message.wind[1] };
    for (const Cloud& cloud : clouds())
    {
        const float x = at.x - cloud.at.x, y = at.y - cloud.at.y, z = at.z - cloud.at.z;
        if (cloud.of == message.round && x * x + y * y + z * z < 0.25f && cloud.ahead > 0.0f)
            return;                                     // he asked twice
    }
    const double now = WorldPref::getWorldTime();
    // Its round may lie there still, and have begun to smoke for him as if it had just been thrown.
    for (std::size_t i = 0; i < clouds().size(); ++i)
    {
        Cloud& cloud = clouds()[i];
        const float x = at.x - cloud.at.x, y = at.y - cloud.at.y, z = at.z - cloud.at.z;
        if (cloud.of != message.round || x * x + y * y + z * z > 2.25f)
            continue;
        IObject* const projectile = cloud.projectile;
        cloud = cloudOf(projectile, at, settings);
        cloud.of = message.round;
        cloud.ahead = (std::max)(message.out, 0.01f);
        begin(cloud, now, wind);
        return;
    }
    Cloud cloud = cloudOf(0, at, settings);
    cloud.of = message.round;
    cloud.ahead = (std::max)(message.out, 0.01f);
    clouds().push_back(cloud);
    begin(clouds().back(), now, wind);
}

bool dust(const Vec3& at, const Settings& settings)
{
    const int   kMost = 12;                 // of them at a time: a barrage throws up ten in a few seconds
    int         there = 0;
    tick();
    for (const Cloud& cloud : clouds()) there += cloud.settings.dust ? 1 : 0;
    if (there >= kMost)
        return false;
#if !DEDICATED
    // Far away it is no more than a few points of the picture. A server needs it for its bots, wherever it is.
    if (gameLogic && !gameLogic->isServer() && objectManager)
    {
        Mat4  eye = Mat4::getIdentity();
        float reach = 0.0f;
        objectManager->getCameraInfo(&eye, &reach, 0);
        const float x = at.x - eye.m[12], y = at.y - eye.m[13], z = at.z - eye.m[14];
        if (x * x + y * y + z * z > 400.0f * 400.0f)
            return false;
    }
#endif
    burst(at, settings);
    return true;
}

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

Sight sight(const Vec3& from, const Vec3& to)
{
    Depth depth;
    if (!clouds().empty())
    {
        tick();
        const double now = WorldPref::getWorldTime();
        for (Cloud& cloud : clouds()) add(depth, cloud, from, to, now);
    }
    if (effects::anyVeil()) effects::addVeils(depth, from, to);
    return depth.sight();
}

bool blocks(const Vec3& from, const Vec3& to, unsigned what)
{
    Depth depth;
    if (!clouds().empty() && fillsRooms())
    {
        tick();
        const double now = WorldPref::getWorldTime();
        for (Cloud& cloud : clouds())
            if (cloud.settings.blocks & what) add(depth, cloud, from, to, now);
    }
    if ((what & Settings::Names) && effects::anyVeil()) effects::addVeils(depth, from, to);
    const Sight sight = depth.sight();
    return what & (Settings::Names | Settings::Nametags | Settings::Spotted) ? sight.outline || sight.hidden : sight.hidden;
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
        blur = cloud.settings.gasBlur; hold = cloud.settings.gasHold; damage = cloud.settings.gasDamage;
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

void step() { if (!clouds().empty()) tick(); }

void frame()
{
#if !DEDICATED
    if (!s_answering && eventManager)
        s_answering = eventManager->registerEventHandler(static_cast<EventCategory>(11), &s_answers, 0);
    tick();
    viewsNow();
    if (s_watch) look();
#endif
}

void levelEnds()
{
    clouds().clear();
    effects::veilsGone();
#if !DEDICATED
    s_views.clear();
#endif
}

} // namespace smoke
} // namespace world
} // namespace hfe
} // namespace dice
