// [CHOSEN, not recovered] docs/retail-fixes.md: Smoke hides from bots. docs/smoke-volume.md: and fills the room it is in.

#include "SmokeClouds.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <future>
#include <memory>
#include <set>
#include <sstream>
#include <vector>

#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../../Functions/FunctionEngine.h"
#include "../../Smoke/SmokeWalls.h"
#include "../../IEventListener.h"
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

// Its room, worked out beside the game: some hundredths of a second, once.
struct Room
{
    Making            making;
    std::vector<Vec3> corners;
    Volume            volume;
    std::future<void> work;

    bool ready() const { return !work.valid() || work.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
};

struct Opened                       // a hole
{
    Vec3   a, b;
    float  radius;
    double when;
    float  lasts;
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
    std::vector<Opened>   holes;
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
    wallsAbout(cloud.at, room->corners);
    Room* const its = room.get();   // the cloud keeps it, and waits for it before it goes
    room->work = std::async(std::launch::async, [its] {
        its->volume.make(its->making, its->corners);
        std::vector<Vec3>().swap(its->corners);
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
}

bool fills(const Cloud& cloud) { return cloud.room && cloud.room->ready() && cloud.room->volume.made(); }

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
        const Hole  hole = { one.a, one.b, one.radius, since <= one.lasts - shut ? 1.0f : (one.lasts - since) / shut };
        holes.push_back(hole);
    }
    moment.holes = holes.empty() ? 0 : &holes[0];
    moment.holeCount = static_cast<int>(holes.size());
    return moment;
}

// Metres of smoke, five of which hide.
float metresOf(const Cloud& cloud, const Vec3& from, const Vec3& to, double now)
{
    if (fills(cloud))
    {
        std::vector<Hole> holes;
        return cloud.room->volume.between(from, to, momentOf(cloud, now, holes)) * kClearMetres / cloud.settings.clear;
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

class Answers final : public IEventListener
{
public:
    void handleEvent(EventCategory, unsigned int id, EventNode*, void* data) override
    {
        if (id != kSmokeViewsEvent || !data)
            return;
        SmokeViewsAsk& ask = *static_cast<SmokeViewsAsk*>(data);
        const bool same = ask.size == sizeof(SmokeView);
        s_drawn = same && ask.draws;
        ask.size = sizeof(SmokeView);
        ask.views = same && !s_views.empty() ? &s_views[0] : 0;
        ask.count = same ? static_cast<int>(s_views.size()) : 0;
    }
} s_answers;
bool s_answering = false;

void viewsNow()
{
    s_views.clear();
    const double now = WorldPref::getWorldTime();
    for (const Cloud& cloud : clouds())
    {
        if (!fills(cloud))
            continue;
        std::vector<Hole> holes;
        const Moment  moment = momentOf(cloud, now, holes);
        const Volume& volume = cloud.room->volume;
        if (!(moment.front > 0.0f) || !(moment.thick > 0.0f))
            continue;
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
        // The largest holes, when there are too many.
        std::sort(holes.begin(), holes.end(), [](const Hole& a, const Hole& b) { return a.radius * a.left > b.radius * b.left; });
        view.holes = (std::min)(static_cast<int>(holes.size()), static_cast<int>(SmokeView::Holes));
        for (int i = 0; i < view.holes; ++i)
        {
            const Hole& hole = holes[i];
            const SmokeHoleView one = { { hole.a.x, hole.a.y, hole.a.z }, hole.radius, { hole.b.x, hole.b.y, hole.b.z }, hole.left };
            view.hole[i] = one;
        }
        s_views.push_back(view);
    }
}
#endif

void open(const Vec3& a, const Vec3& b, float radius, bool explosion)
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
        const Opened hole = { a, b, radius, now, lasts };
        if (cloud.holes.size() < 32) cloud.holes.push_back(hole);
        else *std::min_element(cloud.holes.begin(), cloud.holes.end(), [](const Opened& x, const Opened& y) { return x.radius < y.radius || (x.radius == y.radius && x.when < y.when); }) = hole;
    }
}

} // namespace

bool fillsRooms() { return functions::on(functions::SmokeVolume); }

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
    for (const Cloud& cloud : clouds()) metres += metresOf(cloud, from, to, now);
    return metres >= kClearMetres;
}

bool blocks(const Vec3& from, const Vec3& to, unsigned what)
{
    if (clouds().empty() || !fillsRooms())
        return false;
    tick();
    const double now = WorldPref::getWorldTime();
    float metres = 0.0f;
    for (const Cloud& cloud : clouds())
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

void blast(const Vec3& at, float radius) { open(at, at, radius, true); }
void shot(const Vec3& from, const Vec3& to) { open(from, to, 0.35f, false); }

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
