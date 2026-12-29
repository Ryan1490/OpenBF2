// [CHOSEN, not recovered] See SpawnCamera.h.
#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "SpawnCamera.h"
#include "../../Core/FrameClock.h"
#include "../../Core/System.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "SpawnViews.h"
#include "../Feel/DeathEngine.h"
#include "WeaponShow.h"

#include "../GameLogic/SpawnSystem/SpawnGroup.h"
#include "../GameLogic/SpawnSystem/SpawnManager.h"
#include "../IGameLogic.h"
#include "../MapPictures.h"
#include "../Pages/PageContents.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/IControlPoint.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ISpawnPoint.h"
#include "../Objects/PlayerControlObjectTemplate.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../Objects/Game/Soldier.h"
#include "../../Animation/BoneAnimation/Skeleton.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Core/Ids.h"
#include "../../Math/LocalBoundingBox.h"
#include "../../Math/Mat4.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/PlayerManager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace dice {
namespace hfe {

extern IGameLogic* gameLogic;
extern IBase*      spawnManager;
namespace world { extern IBase* heightmapCluster; }

namespace spawncamera {

namespace {

using spawnviews::Point;
using spawnviews::View;

const float kDegree = 57.29578f;
const float kGlideSeconds = 0.8f;
float s_enterSeconds = 0.75f;
const float kEyes = 0.88f;                  // the part of the way in after which one is in the head, and sees his own hands

struct State
{
    Wish  wish;
    Sky   sky;
    Ship  ship;
    float lies = 0.0f;                      // 0 to 1: the one whose camera it is has fallen
    bool  helmet = false;                   // it is on his head: camera.mate of contents.con
    bool  clipped = false;                  // it is clipped to his shoulder, and `clip` is where it is and how it lies there
    Mat4  clip = Mat4::getIdentity(), fixed = Mat4::getIdentity();        // fixed: likewise, seen from his chest
    int   clipOf = -1;
    float falls = 0.0f;                     // seconds since he went down
    int   aims = -1;                        // the mate whose looks these are, softened: a bot turns his head in steps
    float yaw = 0.0f, pitch = 0.0f, back = 0.0f;
    View  stood, down;                      // from where he was seen when he fell, and from where he is seen then
    float gone = 0.0f;                      // seconds since he is dead: the last picture stays for a moment
    bool  worn = false;                     // it is a camera on a helmet, or on the hull of a vehicle
    bool  rides = false;                    // the latter: it leans with that
    Point right = { 1.0f, 0.0f, 0.0f };     // what is right for that vehicle
    unsigned int hull = 0;                  // the number of the vehicle whose roof has been measured, over the seat of `rider`
    int   rider = -1;
    float roof = 0.0f;
    bool  ordered = false;                  // in the picture before: Wish::commands
    float depth = 400.0f;                   // of the picture from above
    View  now, from, to;                    // `now`: without the slow sway
    float part = 1.0f;                      // of the way between the two
    bool  seen = false;                     // `now` is something
    int   group = 0, mate = -1;             // what `to` shows
    Point spot = { 0.0f, 0.0f, 0.0f };
    bool  leaps = false;
    float enters = 0.0f;                    // 0: not on the way in
    bool  held = false;                     // the last picture of the page, before the way in
    Point head = { 0.0f, 0.0f, 0.0f };      // of the mate `headOf`, from where he stands
    Point stands = { 0.0f, 0.0f, 0.0f }, speed = { 0.0f, 0.0f, 0.0f };      // he himself
    int   headOf = -1;
    Point last = { 0.0f, 0.0f, 0.0f };      // his eyes in the picture before, and for how long they have been in one place
    float rests = 0.0f, waits = 0.0f;
    double clock = 0.0;
    bool  lived = false;                    // in the picture before, and where he was then
    Point body = { 0.0f, 0.0f, 0.0f };
    float dies = 0.0f;                      // 0: not now
    View  fell, over;
    int   watched = -1;                     // the player who has killed him, and is seen now
    float aside = 1000.0f, toward = 0.0f;   // from which side: spawnviews::facing
    float narrow = 0.0f;                    // 0 to 1, how much of the way to the narrower picture
    int   leaves = 0;                       // pictures in which he is shown for the last time, for what comes to fade in over them
    Mat4  before;                           // the camera of the last picture, with all that it leant, and how high that was
    float wide = 0.0f;
} s;

const float kNarrow = 42.0f / kDegree;      // the height of the picture while he is looked at
const float kWorn = 77.0f / kDegree;        // likewise through the camera on somebody's helmet
const int   kOfKiller = 1000;               // State::headOf of one who is not a mate
const float kMourns = 2.2f;                 // seconds

View viewOf(const Mat4& camera)
{
    View view;
    view.at.x = camera.m[12];
    view.at.y = camera.m[13];
    view.at.z = camera.m[14];
    view.yaw = std::atan2(camera.m[8], camera.m[10]) * kDegree;
    view.pitch = std::asin((std::max)(-1.0f, (std::min)(1.0f, camera.m[9]))) * kDegree;
    return view;
}

void put(Mat4& camera, const View& view)
{
    const Point ahead = mapviews::directionOf(view.yaw, view.pitch), right = mapviews::directionOf(view.yaw + 90.0f, 0.0f);
    float* const m = camera.m;
    m[0] = right.x; m[1] = right.y; m[2] = right.z; m[3] = 0.0f;
    m[4] = ahead.y * right.z - ahead.z * right.y;
    m[5] = ahead.z * right.x - ahead.x * right.z;
    m[6] = ahead.x * right.y - ahead.y * right.x;
    m[7] = 0.0f;
    m[8] = ahead.x; m[9] = ahead.y; m[10] = ahead.z; m[11] = 0.0f;
    m[12] = view.at.x; m[13] = view.at.y; m[14] = view.at.z; m[15] = 1.0f;
}

// Three sides at right angles again, after it has been turned by parts of them.
void upright(Mat4& camera)
{
    float* const m = camera.m;
    const auto whole = [](float* a) {
        const float size = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        for (int i = 0; size > 1.0e-5f && i < 3; ++i)
            a[i] /= size;
    };
    whole(m + 8);
    m[0] = m[5] * m[10] - m[6] * m[9];
    m[1] = m[6] * m[8] - m[4] * m[10];
    m[2] = m[4] * m[9] - m[5] * m[8];
    whole(m);
    m[4] = m[9] * m[2] - m[10] * m[1];
    m[5] = m[10] * m[0] - m[8] * m[2];
    m[6] = m[8] * m[1] - m[9] * m[0];
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
}

world::IPlayer* self() { return world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0; }

float flat(const Point& a, const Point& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }

// From a place one looks to the nearest flag that is not his: that is where he is going to walk.
float aheadOf(const Point& spot, int team, float otherwise)
{
    float nearest = 1.0e9f, yaw = otherwise;
    const std::map<unsigned int, world::IObject*>* const points = gameLogic ? gameLogic->getControlPointMap() : 0;
    if (!points)
        return yaw;
    for (const auto& one : *points)
    {
        world::IControlPoint* const point = one.second ? static_cast<world::IControlPoint*>(one.second->queryInterface(world::IID_IControlPoint)) : 0;
        if (!point || point->getTeam() == team)
            continue;
        const Vec3& at = one.second->getAbsolutePosition();
        const Point flag = { at.x, at.y, at.z };
        const float far = flat(spot, flag);
        if (far < 15.0f || far >= nearest)
            continue;
        nearest = far;
        yaw = std::atan2(flag.x - spot.x, flag.z - spot.z) * kDegree;
    }
    return yaw;
}

// A server tells its clients where a group is on the map, to a few metres, and not how high.
float heightAt(const Point& place)
{
    world::IHeightmapCluster* const ground = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    float high = ground ? static_cast<float>(ground->getHeightInWorldCoords(place.x, place.z)) : place.y, nearest = 200.0f;
    const std::map<unsigned int, world::IObject*>* const points = gameLogic ? gameLogic->getControlPointMap() : 0;
    if (points)
        for (const auto& one : *points)
        {
            if (!one.second)
                continue;
            const Vec3& at = one.second->getAbsolutePosition();
            const Point flag = { at.x, at.y, at.z };
            if (flat(place, flag) >= nearest)
                continue;
            nearest = flat(place, flag);
            high = (std::max)(high, flag.y);        // on the deck of a ship, not in the water below it
        }
    return high;
}

// The boxes of what stands around a place, trees and parked aircraft among them; not those who walk about.
spawnviews::Around boxesAt(const Point& spot)
{
    struct Box { Vec3 at, side[3], low, high; };
    std::vector<Box> boxes;
    if (world::objectManager)
    {
        std::vector<world::IObject*> near, loose;                       // a net or a bush stops nobody: these are kept apart
        const Vec3 middle = { spot.x, spot.y, spot.z };
        world::objectManager->getObjectsFromGrid(middle, 30.0f, near, 0);
        world::objectManager->getNoCollisionObjectsFromGrid(middle, 30.0f, loose, 0);
        near.insert(near.end(), loose.begin(), loose.end());
        for (world::IObject* const one : near)
        {
            const world::IObjectTemplate* const made = one ? one->getTemplate() : 0;
            const unsigned int kind = made ? made->getClassID() : 0;
            const LocalBoundingBox* const box = !made || one->getParent() || kind == world::CID_SoldierTemplate || kind == world::CID_FreeCameraTemplate
                ? 0 : one->getFullBoundingBox();
            if (!box)
                continue;
            const float* const m = one->getAbsoluteTransformation().m;
            Box now = { { m[12], m[13], m[14] }, { { m[0], m[1], m[2] }, { m[4], m[5], m[6] }, { m[8], m[9], m[10] } }, box->m_min, box->m_max };
            boxes.push_back(now);
        }
    }
    return [boxes](const Point& at)
    {
        int within = 0;
        for (const Box& box : boxes)
        {
            const Vec3 to = { at.x - box.at.x, at.y - box.at.y, at.z - box.at.z };
            const float low[3] = { box.low.x, box.low.y, box.low.z }, high[3] = { box.high.x, box.high.y, box.high.z };
            bool in = true;
            for (int i = 0; i < 3 && in; ++i)
            {
                const Vec3& side = box.side[i];
                const float across = side.x * side.x + side.y * side.y + side.z * side.z;       // a tree may be larger than its mesh
                const float far = across > 1.0e-6f ? (to.x * side.x + to.y * side.y + to.z * side.z) / across : 0.0f;
                in = far > low[i] && far < high[i];
            }
            within += in;
        }
        return within;
    };
}

// The middle of a group may lie in a hill or in a wall; where one of its points is, somebody can stand: that of them which is nearest to
// the middle. The computer that hosts the match has the points; a client keeps to the middle.
Point standingAt(ISpawnGroup& group)
{
    const Vec3 middle = group.getPos();
    Point best = { middle.x, middle.y, middle.z };
    float nearest = 1.0e9f;
    if (gameLogic && gameLogic->isServer())
        for (ISpawnPoint* const point : group.getSpawnPoints())
        {
            world::IObject* const object = point && point->getActive(false, group.getTeam()) ? static_cast<world::IObject*>(point->queryInterface(world::IID_IObject)) : 0;
            if (!object)
                continue;
            const Vec3& at = object->getAbsolutePosition();
            const float x = at.x - middle.x, y = at.y - middle.y, z = at.z - middle.z, far = x * x + y * y + z * z;
            if (far >= nearest)
                continue;
            nearest = far;
            best = Point{ at.x, at.y, at.z };
        }
    return best;
}

// Where the group brings one in, on the ground.
bool spotOf(int id, Point& spot)
{
    SpawnManager* const manager = static_cast<SpawnManager*>(spawnManager);
    ISpawnGroup* const group = manager && id ? manager->getSpawnGroup(id) : 0;
    if (!group)
        return false;
    Point above = standingAt(*group);
    const Point down = { 0.0f, -1.0f, 0.0f };
    if (gameLogic && !gameLogic->isServer())
        above.y = heightAt(above);
    above.y += 1.0f;
    const mapviews::Met met = mappictures::sight(above, down, 40.0f);
    spot = above;
    spot.y -= met.what == mapviews::Sky ? 1.0f : met.distance;
    return true;
}

// Where he stands, without the steps in which the game moves him: `head` is followed slowly from there, and that without falling behind.
Point follows(int id, const Point& here, const Point& head, float step)
{
    if (s.headOf != id || s.wish.still || flat(here, s.stands) > 3.0f || std::fabs(here.y - s.stands.y) > 3.0f)
    {
        s.headOf = id;
        s.head = head;
        s.stands = here;
        s.speed = Point{ 0.0f, 0.0f, 0.0f };
    }
    const float part = 1.0f - std::exp(-5.0f * step);
    s.head = Point{ s.head.x + (head.x - s.head.x) * part, s.head.y + (head.y - s.head.y) * part, s.head.z + (head.z - s.head.z) * part };
    const Point before = s.stands;
    spawnviews::follow(here.x, step, s.stands.x, s.speed.x);
    spawnviews::follow(here.y, step, s.stands.y, s.speed.y);
    spawnviews::follow(here.z, step, s.stands.z, s.speed.z);
    return Point{ s.stands.x - before.x, s.stands.y - before.y, s.stands.z - before.z };
}

// The one who has killed him, from the side where he himself lies.
bool killerOf(int id, float step, View& view, Point& moved)
{
    moved = Point{ 0.0f, 0.0f, 0.0f };
    world::IPlayer* const other = id >= 0 && world::playerManager ? world::playerManager->getPlayerFromId(id) : 0;
    world::IObject* const body = other && other->getIsAlive() && !other->getIsManDown() ? other->getVehicle() : 0;
    if (!body || !body->getTemplate())
        return false;
    const bool foot = body->getTemplate()->getClassID() == world::CID_SoldierTemplate;
    world::IObject* const whole = foot ? body : world::getRootParent(body);
    const Vec3 at = whole->getAbsolutePosition();
    const Point here = { at.x, at.y, at.z };
    float tall = 1.8f, radius = 0.0f;
    if (foot)
    {
        world::Soldier* const soldier = static_cast<world::Soldier*>(body);
        const Vec3 head = soldier->getSkeletonRayTestPoint(world::Soldier::SkeletonRayTestPointHead);
        const float x = head.x - at.x, y = head.y - at.y, z = head.z - at.z;
        tall = x * x + y * y + z * z < 6.0f ? (std::max)(0.5f, y + 0.2f) : 1.8f;        // not drawn yet: he stands
    }
    else
        radius = (std::max)(2.0f, whole->getPhysicBoundingRadius());
    const bool first = s.headOf != id + kOfKiller;
    moved = follows(id + kOfKiller, here, Point{ 0.0f, tall, 0.0f }, step);
    if (first)                              // the side is chosen once: it does not turn about him when he runs past
    {
        s.toward = std::atan2(s.body.x - here.x, s.body.z - here.z) * kDegree;
        s.aside = 1000.0f;
    }
    view = spawnviews::facing(s.stands, s.head.y, radius, s.toward, kNarrow, mappictures::sight, s.aside);
    return true;
}

// One vehicle alone, and nobody who sits in it.
class HullOf : public world::ObjectPredicator
{
public:
    explicit HullOf(world::IObject* whole) : m_whole(whole) {}
    virtual bool predicate(world::IObject* object)
    {
        const world::IObjectTemplate* const made = object ? object->getTemplate() : 0;
        return made && made->getClassID() != world::CID_SoldierTemplate && world::getRootParent(object) == m_whole;
    }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool         performCulling(world::IObject*) { return true; }

private:
    world::IObject* const m_whole;
};

float roofOf(world::IObject& whole, const Point& eyes, const Point& up)
{
    HullOf hull(&whole);
    return spawnviews::roofOver([&](float high) {
        const float reach = 6.0f;
        const Vec3 from = { eyes.x + up.x * high, eyes.y + up.y * high, eyes.z + up.z * high }, way = { -up.x * reach, -up.y * reach, -up.z * reach };
        world::IObject* object = 0;
        Vec3 point = from, normal = { 0.0f, 0.0f, 0.0f };
        int part = 0;
        if (!world::objectManager || !world::objectManager->intersectLine(object, point, normal, part, from, way, &hull, true, false, false, false, 0) || !object)
            return -1.0f;
        const float x = point.x - from.x, y = point.y - from.y, z = point.z - from.z;
        return std::sqrt(x * x + y * y + z * z);
    });
}

// About the line of sight. `part`: how much of it.
void lean(Mat4& camera, const Point& right, float part)
{
    float* const m = camera.m;
    const float across = right.x * m[0] + right.y * m[1] + right.z * m[2], high = right.x * m[4] + right.y * m[5] + right.z * m[6];
    if (across * across + high * high < 0.05f)                  // he looks to the side: there is no telling
        return;
    const float roll = std::atan2(high, across) * part, c = std::cos(roll), t = std::sin(roll);
    for (int i = 0; i < 3; ++i)
    {
        const float r = m[i], up = m[4 + i];
        m[i] = c * r + t * up;
        m[4 + i] = c * up - t * r;
    }
}

float nearer(float from, float to, float part)      // degrees, the short way
{
    float turn = std::fmod(to - from, 360.0f);
    turn = turn > 180.0f ? turn - 360.0f : turn < -180.0f ? turn + 360.0f : turn;
    return from + turn * part;
}

// Over his shoulder: his back and his weapon at the left, and before him what he looks at. It goes with him softly, for his steps and the way a bot turns his head
// would shake it. When he falls it stays where it is, goes back a little and looks down at him.
void beside(int id, const Point& stands, const Point& head, const View& eyes, bool down, float step, View& view)
{
    const pages::Contents& set = pages::contents();
    const bool anew = s.aims != id;
    follows(id, stands, head, step);
    s.aims = id;
    const float soft = anew ? 1.0f : 1.0f - std::exp(-10.0f * step);
    s.yaw = nearer(s.yaw, eyes.yaw, down ? 0.0f : soft);
    s.pitch += (eyes.pitch - s.pitch) * (down ? 0.0f : soft);
    s.lies = anew ? (down ? 1.0f : 0.0f) : (std::max)(0.0f, (std::min)(1.0f, s.lies + (down ? step / 1.3f : -step / 0.6f)));
    s.worn = true;
    const spawnviews::Shoulder size = { static_cast<float>(set.number("camera.mate.beside")), static_cast<float>(set.number("camera.mate.over")), static_cast<float>(set.number("camera.mate.back")) };
    const Point top = { s.stands.x + s.head.x, s.stands.y + s.head.y, s.stands.z + s.head.z };
    View over = spawnviews::shoulder(top, s.head.y, s.yaw, s.pitch, mappictures::sight, size);
    // A wall behind him brings it nearer at once, and it takes its time to go back.
    const float x = over.at.x - top.x, y = over.at.y - top.y, z = over.at.z - top.z, away = std::sqrt(x * x + y * y + z * z);
    s.back = anew || away < s.back ? away : s.back + (away - s.back) * (1.0f - std::exp(-4.0f * step));
    if (away > 0.01f)
        over.at = Point{ top.x + x * s.back / away, top.y + y * s.back / away, top.z + z * s.back / away };
    over.yaw -= 1.2f;                       // the two lines of sight meet some thirty metres before him
    over.pitch = (std::max)(-80.0f, over.pitch + static_cast<float>(set.number("camera.mate.tilt")));       // the lower part of the picture belongs to the page
    if (!down && s.lies <= 0.0f)
        s.stood = over;
    if (s.lies > 0.0f)
    {
        const Point body = { stands.x + head.x, (std::max)(stands.y, groundAt(stands.x, stands.z)), stands.z + head.z };
        if (down)
            s.down = spawnviews::fallen(body, s.yaw, mappictures::sight);
        over = spawnviews::between(down ? s.stood : over, s.down, spawnviews::eased(s.lies));
    }
    view = over;
}

// The water he swims in, or the ground.
float dryAt(float x, float z)
{
    world::IHeightmapCluster* const land = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    return land ? (std::max)(static_cast<float>(land->getHeightInWorldCoords(x, z)), static_cast<float>(land->getWaterLevelInWorldCoords(x, z))) : -1.0e6f;
}

// First `one`, and then `other`: the operator of Mat4 gives back the transposed product, as the original has it.
Mat4 after(const Mat4& one, const Mat4& other)
{
    Mat4 both;
    both.fullMult(one, other);
    return both;
}

// A small camera on the strap of his vest, before his shoulder joint: it looks where his chest does, so his weapon and his hands are in the picture, the edge of his
// helmet, and never his back. When he goes down it stays where it is fixed: it falls with him, turns over with him and lies there with him.
bool clipped(int id, world::Soldier& soldier, const Point& stands, const Point& head, const View& eyes, bool down, float step, View& view)
{
    enum { kTorso = 13, kLeft = 15, kRight = 31 };         // of 3p_setup.ske: torso, left_shoulder, right_shoulder
    const pages::Contents& set = pages::contents();
    const bool left = set.word("camera.mate.side") != "right";
    anim::Skeleton* const bones = soldier.getCollisionSkeleton(soldier.getPose());
    if (!bones || !bones->m_transforms || bones->m_boneCount <= kRight)
        return false;
    const Mat4 whole = soldier.getAbsoluteTransformation();
    const Mat4 chest = after(bones->m_transforms[kTorso], whole), joint = after(bones->m_transforms[left ? kLeft : kRight], whole);
    const float x = joint.m[12] - stands.x, y = joint.m[13] - stands.y, z = joint.m[14] - stands.z;
    if (!(x * x + y * y + z * z < 6.0f))                    // not drawn yet
        return false;
    const bool anew = s.clipOf != id;
    s.clipOf = id;
    s.falls = down && !anew ? s.falls + step : down ? 1.0f : 0.0f;
    if (!down || anew)
    {
        const float soft = anew ? 1.0f : 1.0f - std::exp(-16.0f * step);    // a bot turns his head in steps
        s.yaw = nearer(s.yaw, eyes.yaw, soft);
        s.pitch = anew ? eyes.pitch : s.pitch + (eyes.pitch - s.pitch) * soft;
        const float out = left ? -90.0f : 90.0f;
        const Point aside = mapviews::directionOf(s.yaw + out, 0.0f), ahead = mapviews::directionOf(s.yaw, 0.0f);
        const float wide = static_cast<float>(set.number("camera.mate.aside")), high = static_cast<float>(set.number("camera.mate.up")), far_ = static_cast<float>(set.number("camera.mate.ahead"));
        View now;
        now.at = Point{ joint.m[12] + aside.x * wide + ahead.x * far_, joint.m[13] + high, joint.m[14] + aside.z * wide + ahead.z * far_ };
        // Nothing stands between it and his neck: a wall right before him pushes it back to him.
        const Point neck = { stands.x + head.x, joint.m[13] + high, stands.z + head.z };
        const float dx = now.at.x - neck.x, dz = now.at.z - neck.z, away = std::sqrt(dx * dx + dz * dz);
        if (away > 0.01f)
        {
            const mapviews::Met met = mappictures::sight(neck, Point{ dx / away, 0.0f, dz / away }, away + 0.12f);
            const float part = (std::max)(0.0f, (std::min)(away, met.distance - 0.12f)) / away;
            now.at.x = neck.x + dx * part;
            now.at.z = neck.z + dz * part;
        }
        now.at.y = (std::max)(now.at.y, dryAt(now.at.x, now.at.z) + 0.1f);          // while he swims it stays over the water
        now.yaw = s.yaw - (left ? -1.0f : 1.0f) * static_cast<float>(set.number("camera.mate.turn"));
        now.pitch = (std::max)(-75.0f, (std::min)(75.0f, 0.9f * s.pitch + static_cast<float>(set.number("camera.mate.tilt"))));
        s.clip = Mat4::getIdentity();
        put(s.clip, now);
        Mat4 back;
        back.setInverse(chest);
        s.fixed = after(s.clip, back);
        if (!down)
        {
            view = now;
            s.worn = s.clipped = true;
            return true;
        }
    }
    Mat4 lies = after(s.fixed, chest);
    // What is below his chest: the ground, or the floor that he lies on.
    const mapviews::Met under = mappictures::sight(Point{ chest.m[12], chest.m[13] + 0.3f, chest.m[14] }, Point{ 0.0f, -1.0f, 0.0f }, 3.0f);
    const float floor = (std::max)(dryAt(lies.m[12], lies.m[14]), under.distance < 3.0f ? chest.m[13] + 0.3f - under.distance : -1.0e6f) + 0.13f;
    if (lies.m[13] < floor)
        lies.m[13] = floor;
    const float soft = 1.0f - std::exp(-22.0f * step);      // the bones shake where he comes to rest
    for (int i = 12; i < 15; ++i)
        s.clip.m[i] = anew ? lies.m[i] : s.clip.m[i] + (lies.m[i] - s.clip.m[i]) * soft;
    for (int i = 0; i < 11; ++i)
        s.clip.m[i] += (lies.m[i] - s.clip.m[i]) * (anew ? 1.0f : soft);
    upright(s.clip);
    view = viewOf(s.clip);
    s.worn = s.clipped = true;
    return true;
}

// On a ladder or a rope, and with his own weapon in his hands in a seat where he is to be seen (the back of a boat or of a jeep), he is looked out of as on foot: what the game
// calls the camera of such a place stands beside him, or in his hood. 0: he is on foot anyhow, or has a vehicle in his hands.
world::IObject* onHisOwn(world::IPlayer& mate, world::IObject& place)
{
    const world::IObjectTemplate* const made = place.getTemplate();
    const unsigned int kind = made ? made->getClassID() : 0;
    bool alone = kind == world::CID_LadderContainerTemplate || kind == world::CID_GrapplingHookRopeContainerTemplate || kind == world::CID_ZiplineContainerTemplate;
    if (kind == world::CID_PlayerControlObjectTemplate && world::getRootParent(&place) != &place)
    {
        world::IPlayerControlObject* const seat = static_cast<world::IPlayerControlObject*>(place.queryInterface(world::IID_IPlayerControlObject));
        const std::vector<world::IObject*>* const guns = seat ? static_cast<const std::vector<world::IObject*>*>(seat->getWeapons()) : 0;
        alone = guns && guns->empty()
             && !const_cast<world::PlayerControlObjectTemplate*>(static_cast<const world::PlayerControlObjectTemplate*>(made))->getSeatAnimationSystem().empty();
    }
    world::IObject* const man = alone ? mate.getDefaultVehicle() : 0;
    return man && man->getTemplate() && man->getTemplate()->getClassID() == world::CID_SoldierTemplate ? man : 0;
}

bool shoulderOf(int id, float step, View& view, Point& moved)
{
    moved = Point{ 0.0f, 0.0f, 0.0f };
    world::IPlayer* const mate = id >= 0 && world::playerManager ? world::playerManager->getPlayerFromId(id) : 0;
    if (mate && !mate->getIsAlive() && s.mate == id && (s.aims == id || s.clipOf == id || s.clipOf == -2 - id || s.rider == id) && !s.helmet && !s.rides && (s.gone += step) < kMourns)
    {
        view = s.now;                       // he has just died: his place is looked at a little longer
        s.worn = true;
        s.clipped = s.clipOf == id;
        return true;
    }
    s.gone = mate && mate->getIsAlive() ? 0.0f : s.gone;
    if (!mate || !mate->getIsAlive() || !self() || mate->getTeam() != self()->getTeam() || !mate->getVehicle() || !mate->getCamera())
        return false;
    world::IObject* const man = onHisOwn(*mate, *mate->getVehicle());
    world::IObject* const body = man ? man : mate->getVehicle();
    // Where he looks to, not what he is shown: a bot's camera follows him from metres behind.
    world::IObject* const camera = static_cast<world::IObject*>(mate->getCamera()->queryInterface(world::IID_IObject));
    const View eyes = viewOf(camera ? camera->getAbsoluteTransformation() : mate->getCamera()->getTransformation(0.0f));
    if (body->getTemplate() && body->getTemplate()->getClassID() == world::CID_SoldierTemplate)
    {
        world::Soldier* const soldier = static_cast<world::Soldier*>(body);
        s.rider = -1;
        const Vec3 stands = body->getAbsolutePosition(), seen = soldier->getSkeletonRayTestPoint(world::Soldier::SkeletonRayTestPointHead);
        Point head = { seen.x - stands.x, seen.y - stands.y, seen.z - stands.z };
        if (!(head.x * head.x + head.y * head.y + head.z * head.z < 6.0f))              // not drawn yet
            head = Point{ eyes.at.x - stands.x, eyes.at.y - stands.y, eyes.at.z - stands.z };
        const std::string where = pages::contents().word("camera.mate");
        s.helmet = where == "helmet";
        if (!s.helmet && where != "behind" && clipped(id, *soldier, Point{ stands.x, stands.y, stands.z }, head, eyes, mate->getIsManDown(), step, view))
        {
            s.aims = -1;
            return true;
        }
        if (!s.helmet && where != "behind")
        {
            // His bones are not to be had: where his shoulder would be.
            if (s.clipOf != -2 - id && std::getenv("OPENBF2_MENU_TRACE"))
                std::printf("SpawnCamera: no bones of player %d on a %s\n", id, mate->getVehicle()->getTemplate() ? mate->getVehicle()->getTemplate()->getName().c_str() : "?"),
                    std::fflush(stdout);
            const bool anew = s.clipOf != -2 - id;
            s.clipOf = -2 - id;
            s.aims = -1;
            const float soft = anew ? 1.0f : 1.0f - std::exp(-16.0f * step);
            s.yaw = nearer(s.yaw, eyes.yaw, soft);
            s.pitch = anew ? eyes.pitch : s.pitch + (eyes.pitch - s.pitch) * soft;
            const Point aside = mapviews::directionOf(s.yaw - 90.0f, 0.0f), ahead = mapviews::directionOf(s.yaw, 0.0f);
            const float tall = mate->getIsManDown() ? 0.35f : seen.y - stands.y > 0.5f && seen.y - stands.y < 2.2f ? seen.y - stands.y - 0.2f : 1.4f;
            view = View{ Point{ stands.x + 0.2f * aside.x + 0.14f * ahead.x, stands.y + tall, stands.z + 0.2f * aside.z + 0.14f * ahead.z }, s.yaw, s.pitch };
            s.worn = s.clipped = true;
            return true;
        }
        if (!s.helmet)
        {
            s.clipOf = -1;
            beside(id, Point{ stands.x, stands.y, stands.z }, head, eyes, mate->getIsManDown(), step, view);
            return true;
        }
        // His steps shake it, and his looks turn it: it is on his helmet. When he goes down it goes down with him, and lies there.
        s.lies = (std::max)(0.0f, (std::min)(1.0f, s.lies + (mate->getIsManDown() ? step / 0.7f : -4.0f * step)));
        s.worn = true;
        view = spawnviews::eyes(Point{ stands.x + head.x, stands.y + head.y, stands.z + head.z }, eyes.yaw, eyes.pitch, mappictures::sight);
        if (s.lies > 0.0f)
        {
            const View fallen = { Point{ stands.x + head.x, (std::max)(stands.y, groundAt(stands.x, stands.z)) + 0.26f, stands.z + head.z }, eyes.yaw, 6.0f };
            view = spawnviews::between(view, fallen, spawnviews::eased(s.lies));
        }
        return true;
    }
    // Through his eyes, or on the roof over his seat ("roof"), where the blades of a helicopter are in the picture; it looks where he does: with the turret, or through the window
    // of his cabin.
    const bool roof = pages::contents().word("camera.mate.ride") == "roof";
    world::IObject* const whole = world::getRootParent(body);
    const float* const hull = whole->getAbsoluteTransformation().m;
    const float* const seat = camera ? camera->getAbsoluteTransformation().m : hull;
    const Point up = { hull[4], hull[5], hull[6] };
    if (s.hull != whole->getObjectId() || s.rider != id)
    {
        s.hull = whole->getObjectId();
        s.rider = id;
        s.roof = roof ? roofOf(*whole, eyes.at, up) : 0.0f;
        if (std::getenv("OPENBF2_MENU_TRACE"))
            std::printf("SpawnCamera: on a %s, %.2f m over his eyes\n", whole->getTemplate() ? whole->getTemplate()->getName().c_str() : "?", s.roof), std::fflush(stdout);
    }
    s.right = Point{ seat[0], seat[1], seat[2] };
    s.worn = s.rides = true;
    s.lies = 0.0f;
    view = spawnviews::mounted(eyes, up, s.roof, mappictures::sight);
    return true;
}

// Among the numbers of BF2_FRAME_LOG: how long the search for a view took.
class Timed
{
public:
    explicit Timed(const char* what) : m_what(what), m_from(frameclock::armed() && g_system ? g_system->getWallClockTime() : 0.0) {}
    ~Timed()
    {
        if (!(m_from > 0.0))
            return;
        char text[80];
        std::snprintf(text, sizeof text, "%s: %.1f ms", m_what, 1000.0 * (g_system->getWallClockTime() - m_from));
        frameclock::mark(text);
    }

private:
    const char* const m_what;
    const double      m_from;
};

// Something else is to be seen from now on.
void go(const View& to)
{
    s.to = to;
    if (s.seen && !s.wish.still && spawnviews::glides(s.now, to, mappictures::sight))
    {
        s.from = s.now;
        s.part = 0.0f;
        return;
    }
    s.part = 1.0f;
    s.leaps = s.seen;
    s.now = s.leaps ? s.now : to;
    s.seen = true;
}

} // anonymous namespace

void wish(const Wish& now)
{
    s.wish = now;
    if (now.on)
        s.held = false;
}

bool leaps() { return s.leaps; }
bool watches() { return s.watched >= 0; }

int mate() { return s.mate >= 0 && s.worn && !s.sky.on && !s.ship.on ? s.mate : -1; }

float field(float now)
{
    if (s.ship.on)
        return s.ship.field;
    if (s.leaps && s.wide > 0.0f)
        return s.wide;                      // before a cut the picture is still the one of before
    s.wide = s.narrow > 0.0f && kNarrow < now ? now + (kNarrow - now) * spawnviews::eased(s.narrow) : now;
    if (mate() >= 0)
    {
        const float wide = s.helmet || (s.rides && !s.clipped) ? kWorn : static_cast<float>(pages::contents().number("camera.mate.field")) / kDegree;
        s.wide = now + (wide - now) * (s.part < 1.0f ? spawnviews::eased(s.part) : 1.0f);
    }
    return s.wide;
}

// The one who has killed him, or a moment ago still did: then the view goes back to himself.
static bool watch(Mat4& camera, const View& real, bool lies, float step)
{
    View over;
    Point moved;
    const bool wanted = s.wish.killer >= 0 && lies;
    if (wanted && killerOf(s.wish.killer, step, over, moved))
    {
        if (s.watched != s.wish.killer)
        {
            if (!s.seen)
                s.now = real;
            s.seen = true;
            s.watched = s.wish.killer;
            s.leaves = s.group = 0;
            s.mate = -1;
            s.narrow = 0.0f;
            go(over);
        }
        s.to = over;
        if (s.part >= 1.0f && !s.leaps)
        {
            s.now.at = Point{ s.now.at.x + moved.x, s.now.at.y + moved.y, s.now.at.z + moved.z };
            s.now = spawnviews::between(s.now, over, s.wish.still ? 1.0f : 1.0f - std::exp(-6.0f * step));
        }
    }
    else if (!wanted || s.watched < 0)      // he has fallen himself, or left: the view stays where he was
    {
        if (s.watched < 0)
            return false;
        if (lies && s.leaves < 2)
        {
            s.leaps = !s.leaves++ || s.leaps;
            if (s.leaps)
            {
                s.to = s.now;
                put(camera, s.now);
                return true;
            }
        }
        s.watched = s.headOf = -1;
        s.leaves = 0;
        s.narrow = 0.0f;
        s.seen = s.leaps = false;
        return false;
    }
    if (s.part < 1.0f)
    {
        s.part = (std::min)(1.0f, s.part + step / kGlideSeconds);
        s.now = spawnviews::between(s.from, s.to, spawnviews::eased(s.part));
    }
    s.narrow = s.leaps ? s.narrow : s.part;                     // before a cut the picture is still the one of before
    put(camera, s.now);
    return true;
}

void leap()
{
    s.leaps = false;
    s.now = s.to;
}

// Asked before aim() in the picture in which he comes in, too: his hands would hang in the air there.
void sky(const Sky& now) { s.sky = now; }
void ship(const Ship& now) { s.ship = now; }

bool fromShip(float& depth)
{
    if (!s.ship.on || s.sky.on)
        return false;
    const float x = s.ship.toX - s.ship.x, y = s.ship.toY - s.ship.y, z = s.ship.toZ - s.ship.z;
    depth = 2.0f * std::sqrt(x * x + y * y + z * z) + 200.0f;
    return true;
}

// Level with the horizon, whichever way it leans itself.
static void lookFromShip(Mat4& camera)
{
    float x = s.ship.toX - s.ship.x, y = s.ship.toY - s.ship.y, z = s.ship.toZ - s.ship.z;
    const float flat = (std::max)(0.01f, std::sqrt(x * x + z * z)), length = (std::max)(0.01f, std::sqrt(flat * flat + y * y));
    const float right[3] = { z / flat, 0.0f, -x / flat };
    x /= length;
    y /= length;
    z /= length;
    const float up[3] = { y * right[2] - z * right[1], z * right[0] - x * right[2], x * right[1] - y * right[0] };
    const float ahead = (std::min)(25.0f, 0.5f * length);       // from where its shells begin: a wing would be in the way
    const float all[16] = { right[0], right[1], right[2], 0.0f, up[0], up[1], up[2], 0.0f, x, y, z, 0.0f, s.ship.x + ahead * x, s.ship.y + ahead * y, s.ship.z + ahead * z, 1.0f };
    std::copy(all, all + 16, camera.m);
}

bool looksDown(float& wide, float& high, float& depth)
{
    if (!s.sky.on)
        return false;
    wide = s.sky.wide;
    high = s.sky.high;
    depth = s.depth;
    return true;
}

// As high over the ground as the game has the camera of its commander, so that mist and the coarser models are as they are there.
static void lookDown(Mat4& camera)
{
    float top = -1.0e9f, bottom = 1.0e9f;
    for (int i = -2; i <= 2; ++i)
        for (int k = -2; k <= 2; ++k)
        {
            const float ground = groundAt(s.sky.x + 0.25f * i * s.sky.wide, s.sky.z + 0.25f * k * s.sky.high);
            top = (std::max)(top, ground);
            bottom = (std::min)(bottom, ground);
        }
    const float high = (std::max)(groundAt(s.sky.x, s.sky.z) + s.sky.above, top + 40.0f);
    const float down[16] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, s.sky.x, high, s.sky.z, 1.0f };
    std::copy(down, down + 16, camera.m);
    s.depth = high - bottom + 60.0f;
}

bool hearsBelow(Mat4& ear)
{
    if (!s.sky.on)
        return false;
    const float high = (std::max)(6.0f, (std::min)(45.0f, 0.12f * (std::min)(s.sky.wide, s.sky.high)));
    const float down[16] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, s.sky.x, dryAt(s.sky.x, s.sky.z) + high, s.sky.z, 1.0f };
    std::copy(down, down + 16, ear.m);
    return true;
}

float groundAt(float x, float z)
{
    const Point there = { x, 0.0f, z };
    return heightAt(there);
}

// The page shows a thing before his own eyes: what he has in his hands would stand in it.
bool handsAway() { return s.lived && s.wish.on && kits::weaponshow::stands(); }

bool outside()
{
    if (s.sky.on || s.ship.on || s.ordered)
        return true;
    if (s.enters > 0.0f)
        return s.enters < kEyes;
    return s.seen && s.wish.enters && !s.wish.still && self() && self()->getIsAlive();
}

void levelEnds()
{
    kits::weaponshow::gone();
    if (s.sky.on || s.ship.on)
        mappictures::clearFog(false);       // before the next level sets its own
    s = State();
}

bool takes() { return s.wish.on || s.sky.on || s.ship.on || s.watched >= 0 || s.enters > 0.0f; }
bool still() { return s.wish.still; }

float enterSeconds() { return s_enterSeconds; }
void setEnterSeconds(float seconds) { s_enterSeconds = seconds >= 0.2f && seconds <= 20.0f ? seconds : 0.75f; }

void aim(Mat4& camera, double seconds)
{
    const float step = static_cast<float>((std::max)(0.0, (std::min)(seconds, 0.05)));
    world::IPlayer* const player = self();
    const bool alive = player && player->getIsAlive();
    if (s.sky.on || s.ship.on)
    {
        s.sky.on ? lookDown(camera) : lookFromShip(camera);
        s.seen = s.leaps = false;           // afterwards the view of the game is simply there again
        s.part = 1.0f;
        s.lived = alive;
        return;
    }
    const View real = viewOf(camera);
    s.clock += step;
    if (watch(camera, real, player && (!alive || player->getIsManDown()), step))
    {
        s.lived = alive;
        return;
    }

    if (alive)
    {
        s.dies = 0.0f;
        if (world::IObject* const vehicle = player->getVehicle())
        {
            const Vec3& at = vehicle->getAbsolutePosition();
            s.body = Point{ at.x, at.y, at.z };
        }
    }
    else if (s.lived && player && s.wish.dies > 0.0f && !s.wish.still && !s.wish.on && !feel::deathHas())
    {
        s.dies = 0.001f;
        s.fell = real;
        s.over = spawnviews::above(s.body, real, mappictures::sight);
        if (!spawnviews::glides(s.fell, s.over, mappictures::sight))
            s.fell = View{ Point{ s.body.x, s.body.y + 0.5f, s.body.z }, real.yaw, real.pitch };
    }
    s.lived = alive;

    if (s.enters > 0.0f)
    {
        s.enters += step / s_enterSeconds;
        if (s.enters >= 1.0f || !alive)
        {
            s.enters = 0.0f;                // he has arrived, or was shot on the way
            frameclock::mark("he has arrived");
            s.seen = false;
            return;
        }
        put(camera, spawnviews::between(s.now, real, spawnviews::eased(s.enters)));
        return;
    }
    const bool orders = alive && s.wish.commands && s.wish.mate >= 0;
    if (alive && !orders && s.ordered)      // he is himself again at once: nothing flies back to him
        s.seen = s.leaps = false;
    s.ordered = orders;
    if (alive && !orders)
    {
        const bool goes = s.seen && s.wish.enters && !s.wish.still;
        s.leaps = false;
        s.group = 0;
        s.mate = -1;
        if (!goes)
        {
            s.seen = false;
            if (s.wish.on)
                kits::weaponshow::stand(camera);        // before his own eyes, instead of what he has in his hands
            return;
        }
        if (!s.held)
        {
            // The page is still there: its last picture is laid over the first ones of the way, which may begin somewhere else.
            s.held = true;
            s.last = real.at;
            s.rests = s.waits = 0.0f;
            put(camera, s.now);
            return;
        }
        // On somebody else's server he is said to live before he stands where he is going to stand, a floor higher or lower.
        const float x = real.at.x - s.last.x, y = real.at.y - s.last.y, z = real.at.z - s.last.z;
        s.rests = x * x + y * y + z * z < 0.06f ? s.rests + step : 0.0f;
        s.waits += step;
        s.last = real.at;
        if (s.rests < 0.1f && s.waits < 0.6f)
        {
            put(camera, s.now);
            return;
        }
        s.held = false;
        {
            const Timed timed("the way in");
            if (!spawnviews::glides(s.now, real, mappictures::sight))
                s.now = spawnviews::into(real, mappictures::sight);
        }
        s.enters = 0.001f;
        frameclock::mark("into the soldier");
        if (const char* const slowly = std::getenv("OPENBF2_ENTER_SECONDS"))        // [TEMP] for pictures of it
            setEnterSeconds(static_cast<float>(std::atof(slowly)));
        if (std::getenv("OPENBF2_MENU_TRACE"))      // where a script of Platform/InputScript waits for it
            std::printf("SpawnCamera: into the soldier, from %.1f m\n", std::sqrt((s.now.at.x - real.at.x) * (s.now.at.x - real.at.x)
                         + (s.now.at.y - real.at.y) * (s.now.at.y - real.at.y) + (s.now.at.z - real.at.z) * (s.now.at.z - real.at.z))), std::fflush(stdout);
        put(camera, s.now);
        return;
    }
    if (!s.wish.on)
    {
        s.leaps = s.held = false;
        s.group = 0;
        s.mate = -1;
        s.dies = s.wish.dies > 0.0f ? s.dies : 0.0f;
        s.seen = s.dies > 0.0f;             // the page begins there
        if (feel::deathHas())               // docs/death-camera.md: or where the view out of his body has got to
        {
            s.dies = 0.0f;
            s.now = real;
            s.seen = true;
        }
        if (s.dies > 0.0f)
        {
            s.dies = (std::min)(1.0f, s.dies + step / s.wish.dies);
            s.now = spawnviews::between(s.fell, s.over, spawnviews::eased(s.dies));
            put(camera, s.now);
        }
        return;
    }
    s.dies = 0.0f;

    View over;
    Point spot, moved;
    s.worn = s.rides = s.clipped = false;
    if (shoulderOf(s.wish.mate, step, over, moved))
    {
        if (s.mate != s.wish.mate)
        {
            s.mate = s.wish.mate;
            s.group = 0;
            go(over);
        }
        s.to = over;
        if (s.part >= 1.0f && !s.leaps && s.worn)
            s.now = over;
        else if (s.part >= 1.0f && !s.leaps)        // it is carried along with him, and turns after him softly
        {
            s.now.at = Point{ s.now.at.x + moved.x, s.now.at.y + moved.y, s.now.at.z + moved.z };
            s.now = spawnviews::between(s.now, over, s.wish.still ? 1.0f : 1.0f - std::exp(-14.0f * step));
        }
    }
    else if (spotOf(s.wish.group, spot))
    {
        // a place that drives or swims away is followed in steps
        if (s.group != s.wish.group || s.mate >= 0 || flat(spot, s.spot) > 2.0f || std::fabs(spot.y - s.spot.y) > 2.0f)
        {
            const Timed timed("a view of the place");
            s.group = s.wish.group;
            s.mate = -1;
            s.spot = spot;
            go(spawnviews::place(spot, aheadOf(spot, player ? player->getTeam() : 0, real.yaw), mappictures::sight, 180.0f, boxesAt(spot)));
        }
    }
    else if (s.group || s.mate >= 0 || !s.seen)
    {
        s.group = 0;
        s.mate = -1;
        go(real);
    }

    if (s.part < 1.0f)
    {
        s.part = (std::min)(1.0f, s.part + step / kGlideSeconds);
        s.now = spawnviews::between(s.from, s.to, spawnviews::eased(s.part));
    }
    View shown = s.now;
    if (!s.wish.still && s.mate < 0)
    {
        shown.yaw += 1.6f * static_cast<float>(std::sin(s.clock * 0.23));
        shown.pitch += 0.5f * static_cast<float>(std::sin(s.clock * 0.17));
    }
    put(camera, shown);
    if (s.mate < 0 || !s.worn)
        s.lies = 0.0f;
    if (s.lies > 0.0f && s.helmet)          // about the line of sight
    {
        const float roll = 64.0f / kDegree * spawnviews::eased(s.lies), c = std::cos(roll), t = std::sin(roll);
        float* const m = camera.m;
        for (int i = 0; i < 3; ++i)
        {
            const float right = m[i], up = m[4 + i];
            m[i] = c * right + t * up;
            m[4 + i] = c * up - t * right;
        }
    }
    if (s.mate >= 0 && s.clipped && s.part >= 1.0f && !s.leaps)            // it is turned over with him, which a View cannot say
        std::copy(s.clip.m, s.clip.m + 16, camera.m);
    if (s.mate >= 0 && s.rides && !s.leaps)
        lean(camera, s.right, s.part < 1.0f ? spawnviews::eased(s.part) : 1.0f);
    // A picture before a cut is kept and laid over the next: it is the one of before, as that leant, and not as the vehicle of the next mate does.
    const float* const b = s.before.m;
    if (!s.leaps)
        s.before = camera;
    else if (std::fabs(b[12] - s.now.at.x) + std::fabs(b[13] - s.now.at.y) + std::fabs(b[14] - s.now.at.z) < 0.01f)
        camera = s.before;
    kits::weaponshow::stand(camera);
}

} // namespace spawncamera
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
