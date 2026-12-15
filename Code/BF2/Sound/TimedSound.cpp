// [CHOSEN, not recovered] See TimedSound.h (docs/retail-fixes.md, "Sounds timed on an approach").

#include "TimedSound.h"
#if !DEDICATED

#include "ApproachTiming.h"
#include "BfSound.h"
#include "NullSound.h"
#include "SoundObjectTemplate.h"
#include "../Core/Ids.h"
#include "../Game/Objects/Base/SimpleObjectTemplate.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"
#include "../Game/Objects/IPlayer.h"
#include "../Physics/HeightmapCluster.h"
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectPredicator.h"
#include "../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../Scene/Object/PlayerManager.h"

#include <cmath>
#include <string>

namespace dice {
namespace hfe {

namespace world { extern IBase* heightmapCluster; }

namespace {

const float kTallestBuilding = 60.0f;       // metres above the ground from which objects are tested

class ImpactPredicator : public world::ObjectPredicator
{
public:
    ImpactPredicator(world::IObject* projectile, world::IObject* launcher)
        : m_projectile(projectile), m_launcher(launcher ? world::getRootParent(launcher) : 0) {}
    virtual bool predicate(world::IObject* object)
    {
        return object != m_projectile && object->getTemplate()->getClassID() != world::CID_SoldierTemplate
            && (object->getFlags() & world::IObject::OFHasCollision) != 0
            && (!m_launcher || world::getRootParent(object) != m_launcher);
    }
    virtual unsigned int getFlags() const { return 256; }
    virtual bool performCulling(world::IObject*) { return true; }
    virtual bool predicateSurface(int) { return true; }

private:
    world::IObject* m_projectile;
    world::IObject* m_launcher;             // the shell starts inside its barrel
};

struct ImpactTest
{
    ImpactPredicator* predicator;
    world::IHeightmapCluster* ground;

    bool operator()(const Vec3& from, const Vec3& to, Vec3& where) const
    {
        const float terrain = static_cast<float>(ground->getHeightInWorldCoords(to.x, to.z));
        const float water   = ground->getSeaWaterLevel();
        const float floor   = terrain > water ? terrain : water;
        if (to.y < floor + kTallestBuilding && world::objectManager)
        {
            world::IObject* object = 0;
            Vec3 normal = { 0.0f, 0.0f, 0.0f };
            int  part   = 0;
            const Vec3 delta = { to.x - from.x, to.y - from.y, to.z - from.z };
            if (world::objectManager->intersectLine(object, where, normal, part, from, delta, predicator,
                                                    true, false, false, false, 0))
                return true;
        }
        if (to.y > floor)
            return false;
        const float drop = from.y - to.y;
        float part = drop > 0.01f ? (from.y - floor) / drop : 0.0f;
        part = part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
        where.x = from.x + (to.x - from.x) * part;
        where.y = floor;
        where.z = from.z + (to.z - from.z) * part;
        return true;
    }
};

} // namespace

TimedSound::TimedSound() : m_sound(0), m_transform(Mat4::getIdentity())
{
    m_velocity.x = m_velocity.y = m_velocity.z = 0.0f;
}

TimedSound::~TimedSound() { letGo(); }

const Mat4& TimedSound::getTransform()            { return m_transform; }
const Math::Vec3* TimedSound::getVelocity()       { return &m_velocity; }
bool TimedSound::isPlaying() const                { return m_sound && m_sound->isPlaying(); }

void TimedSound::place(const Vec3& position)
{
    m_transform.m[12] = position.x;
    m_transform.m[13] = position.y;
    m_transform.m[14] = position.z;
}

bool TimedSound::start(const world::SimpleObjectTemplate* owner, const char* name, world::IObject* object,
                       const Vec3& position, float skip)
{
    letGo();
    m_sound = static_cast<ISound*>(owner->createSoundFromTemplate(std::string(name), object));
    if (!m_sound)
        return false;
    place(position);
    m_velocity.x = m_velocity.y = m_velocity.z = 0.0f;
    m_gain.m_scale = 1.0f;
    m_sound->setParent(this);
    m_sound->playFrom(skip);
    if (m_sound->isPlaying())
        return true;
    letGo();                                                // out of earshot, or no such file
    return false;
}

bool TimedSound::fade(bool up, float seconds, float dt)
{
    if (!m_sound || (up && m_gain.m_scale >= 1.0f))
        return m_sound != 0;
    if (m_gain.m_sound != m_sound)
    {
        m_gain.m_sound = m_sound;
        m_sound->setVolumeEvaluator(&m_gain, 0);
    }
    m_gain.m_scale = approach::fade(m_gain.m_scale, up, seconds, dt);
    if (m_gain.m_scale > 0.0f)
        return true;
    m_sound->stop();
    letGo();
    return false;
}

void TimedSound::letGo()
{
    if (m_sound)
        m_sound->release();
    m_sound = 0;
    m_gain.m_sound = 0;
}

bool listenerPosition(Vec3& position)
{
    if (!g_bfSound || !g_bfSound->engine())
        return false;
    const Vec3* listener = g_bfSound->engine()->getListenerPosition();
    if (!listener)
        return false;
    position = *listener;
    return true;
}

const Vec3* listenerVelocity()
{
    return g_bfSound && g_bfSound->engine() ? g_bfSound->engine()->getListenerVelocity() : 0;
}

float soundDelay(float distance)
{
    ISoundEngine* engine = g_bfSound->engine();
    return approach::travelDelay(distance, engine->getProperty("distance-delay-threshold"),
                                 engine->getProperty("distance-delay-factor"));
}

float blastDelay(float distance)
{
    ISoundEngine* engine = g_bfSound->engine();
    const float threshold = engine->getProperty("explosion-delay-threshold");
    if (engine->getProperty("sound-rework") < 0.5f || threshold < 0.5f)
        return soundDelay(distance);
    return approach::travelDelay(distance, threshold, 1.0f);
}

bool predictImpact(world::IObject* projectile, world::IObject* launcher, const Vec3& velocity, float gravity,
                   float& seconds, Vec3& where)
{
    if (!world::heightmapCluster)
        return false;
    ImpactPredicator predicator(projectile, launcher);
    ImpactTest test = { &predicator, static_cast<world::IHeightmapCluster*>(world::heightmapCluster) };
    return approach::impact(Vec3(projectile->getAbsolutePosition()), velocity, gravity, 20.0f, test, seconds, where);
}

void addTimedSoundTemplate(world::SimpleObjectTemplate* owner, const char* name, float minDistance,
                           float halfVolumeDistance)
{
    if (!owner || world::objectTemplateManager->getTemplate(owner->makeSoundTemplateName(std::string(name)), 9986001u))
        return;
    const world::IObjectTemplate* const active = world::objectTemplateManager->getActiveObjectTemplate();
    SoundObjectTemplate* const sound =
        static_cast<SoundObjectTemplate*>(owner->addSoundTemplate(std::string(name)));
    sound->impl()->setIs3dSound(true);
    sound->impl()->setLoopCount(1);
    sound->impl()->setMinDistance(minDistance);
    sound->impl()->setHalfVolumeDistance(halfVolumeDistance);
    world::objectTemplateManager->setActiveObjectTemplate(active);
}

void VehicleFlyby::update(const FlybySettings& settings, const world::SimpleObjectTemplate* owner,
                          world::IObject* engine, world::IObject* root, const Vec3& velocity, float dt)
{
    const Vec3 position = root->getAbsolutePosition();
    m_sound.place(position);
    m_wait = m_wait > dt ? m_wait - dt : 0.0f;
    m_untilPass -= dt;
    const bool playing = m_sound.isPlaying();
    if (m_wait > 0.0f && !playing)
        return;
    Vec3 listener;
    if (!listenerPosition(listener))
        return;
    const Vec3 relative = { position.x - listener.x, position.y - listener.y, position.z - listener.z };
    Vec3 speed = velocity;
    world::IPlayer* player  = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    world::IObject* vehicle = player ? player->getVehicle() : 0;
    if (vehicle)
    {
        if (world::getRootParent(vehicle) == root)
            return;                                         // not for the one who sits in it
        if (const Vec3* own = g_bfSound->engine()->getListenerVelocity())
        {
            speed.x -= own->x;
            speed.y -= own->y;
            speed.z -= own->z;
        }
    }
    if (playing)
    {
        const float apart = std::sqrt(relative.x * relative.x + relative.y * relative.y + relative.z * relative.z);
        m_passed = m_passed || apart <= settings.radius * 1.25f;
        if (!m_sound.fade(m_passed || !approach::strays(relative, speed, m_untilPass, settings.radius), 0.4f, dt)
            && m_wait > 1.0f)
            m_wait = 1.0f;                                  // it may still come
    }
    if (m_wait > 0.0f)
        return;
    if (speed.x * speed.x + speed.y * speed.y + speed.z * speed.z < settings.minSpeed * settings.minSpeed)
        return;
    float seconds = 0.0f, distance = 0.0f;
    if (!approach::closest(relative, speed, seconds, distance) || distance > settings.radius)
        return;
    const float now  = std::sqrt(relative.x * relative.x + relative.y * relative.y + relative.z * relative.z);
    const float wait = approach::startsIn(seconds, settings.peak, 0.0f, soundDelay(now));
    if (wait > 0.0f)
        return;
    // A pass noticed in its last moments, after a turn, is left alone.
    if (-wait > settings.peak * 0.8f)
        return;
    m_wait      = settings.cooldown;
    m_untilPass = seconds;
    m_passed    = !m_sound.start(owner, "Flyby", engine, position, -wait);
}

} // namespace hfe
} // namespace dice

#endif
