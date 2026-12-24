// Zipline rider control, collision and animation. [INFERRED] Source placement.

#include "ZiplineContainer.h"
#include <cstdio>                 // [TEMP]
#include <cstdlib>
#include "ZiplineCollisionArithmetic.h"
#include "ContainerArithmetic.h"
#include "ContainerEntry.h"
#include "ZiplineUpdateArithmetic.h"

#include "Zipline.h"
#include "RotationalBundle.h"
#include "Soldier.h"
#include "../ICameraObject.h"
#include "../IPlayer.h"
#include "../ISoldier.h"
#include "../ObjectLayoutAccess.h"
#include "../ObjectTemplate.h"
#include "../TemplateLeaves.h"
#include "../../../Animation/BoneAnimation/AnimationSystem.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Game/IGameLogic.h"
#include "../../../Math/Mat4.h"
#include "../../../Physics/HeightmapCluster.h"
#include "../../../Physics/ICollisionMesh.h"
#include "../../../Physics/IPhysicsNode.h"
#include "../../../Physics/IResponsePhysics.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/ObjectPredicator.h"
#include "../../Utility/Vars.h"
#if !DEDICATED
#include "../../../Sound/BfSound.h"
#endif

#include <cfloat>
#include <cmath>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;                 // ds:0x8AC85A0, Core/Globals.cpp

namespace world {

extern IBase* heightmapCluster;                    // ds:0x8ABAF24, Core/Globals.cpp

// TU static initialization in both ports registers this one Vars value. The ELF stores the
// returned pointer at 0x8AADFAC; the PE stores it at 0x88723C.
extern float* const ziplineSoldierHeight = Vars::getFloat("zipline-soldier-height", 1.49f);

namespace {

template <class T>
T* weakTarget(int* control)
{
    return control
        ? reinterpret_cast<typename WeakPtr<T>::Ctrl*>(control)->target
        : 0;
}

float mappedInput(const io::PlayerInput& input, io::PlayerInputMap index)
{
    const unsigned int bit = static_cast<unsigned int>(index);
    return (input.mappingFlags & (1ULL << bit)) ? input.inputs[bit] : 0.0f;
}

float dot(const Vec3& a, const Vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

float lengthSq(const Vec3& value)
{
    return dot(value, value);
}

float length(const Vec3& value)
{
    return std::sqrt(lengthSq(value));
}

Vec3 subtract(const Vec3& lhs, const Vec3& rhs)
{
    Vec3 out = { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
    return out;
}

void normalizeLikeEngine(Vec3& value)
{
    const float squared = lengthSq(value);
    if (std::fabs(squared - 1.0f) >= FLT_EPSILON)
    {
        if (std::fabs(squared) >= FLT_EPSILON)
        {
            const float inverse = 1.0f / std::sqrt(squared);
            value.x *= inverse;
            value.y *= inverse;
            value.z *= inverse;
        }
        else
        {
            value.x = value.y = value.z = 0.0f;
        }
    }
}

Vec3 getObjectRotation(IObject* object)
{
    const bool hasParent = object_detail::LayoutAccess::parent(object) != 0;
    const Mat4& transform = hasParent
        ? object->getRelativeTransformation()
        : object->getAbsoluteTransformation();
    float z, x, y;
    getRotationZXY(transform, z, x, y);
    Vec3 out = { -y, -x, -z };
    return out;
}

void setObjectRotation(IObject* object, const Vec3& rotation)
{
    const bool hasParent = object_detail::LayoutAccess::parent(object) != 0;
    Mat4 transform = hasParent
        ? object->getRelativeTransformation()
        : object->getAbsoluteTransformation();
    setRotationZXY(transform, -rotation.z, -rotation.y, -rotation.x);
    if (hasParent)
        object->setRelativeTransformation(transform);
    else
        object->setAbsoluteTransformation(transform);
}

// IDebugRenderer and IDebugCylinderMesh remain unrecovered interfaces. Isolate the three retail
// dispatches here. The renderer's draw/get slots are +0x14/+0x18 in both ports; the cylinder's
// setColour slot is +0xF8 in PE and +0xFC in ELF because of the destructor-slot ABI difference.
#if defined(_MSC_VER)
#  define BF2_ZIPLINE_VCALL __thiscall
#else
#  define BF2_ZIPLINE_VCALL
#endif

template <class Fn>
Fn ziplineVSlot(void* object, unsigned int byteOffset)
{
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(object))[byteOffset / 4]);
}

typedef void (BF2_ZIPLINE_VCALL* DebugDrawObjectFn)(void*, unsigned int,
                                                     const Mat4&, const std::string&);
typedef IBase* (BF2_ZIPLINE_VCALL* DebugGetObjectFn)(void*, unsigned int);
typedef void (BF2_ZIPLINE_VCALL* DebugSetColourFn)(void*, const Vec4&);

#undef BF2_ZIPLINE_VCALL

} // anonymous namespace

// BF2.exe 0x005DAC40.
ZiplineContainer::ZiplineContainer(const ZiplineContainerTemplate* objectTemplate)
    : PlayerControlObject(objectTemplate)
    , m_refCount2(1)
    , m_zipline(0)
    , m_action(0.0f)
    , m_use(-1.0f)
    , m_throttle(0.0f)
    , _dword3D0(0)
    , m_positionRefreshTimer(0.0f)
    , m_motion()
    , _vec3E4()
    , _vec3F0()
    , m_exitRotation()
    , m_exitPosition()
    , m_traversalStart()
    , m_traversalEnd()
    , m_lastSoldierPosition()
    , m_accumulatedSlopeMotion()
#if !DEDICATED
    , m_soundNode(0)
    , m_usedSound(0)
#endif
    , m_slopeSpeed(0.0f)
    , m_force(0.0f)
    , _byte44C(false)
{
    m_motion.x = m_motion.y = m_motion.z = 0.0f;
    _vec3E4.x = _vec3E4.y = _vec3E4.z = 0.0f;
    _vec3F0.x = _vec3F0.y = _vec3F0.z = 0.0f;
    m_exitRotation.x = m_exitRotation.y = m_exitRotation.z = 0.0f;
    m_exitPosition.x = m_exitPosition.y = m_exitPosition.z = 0.0f;
    m_traversalStart.x = m_traversalStart.y = m_traversalStart.z = 0.0f;
    m_traversalEnd.x = m_traversalEnd.y = m_traversalEnd.z = 0.0f;
    m_lastSoldierPosition.x = m_lastSoldierPosition.y = m_lastSoldierPosition.z = 0.0f;
    m_accumulatedSlopeMotion.x = m_accumulatedSlopeMotion.y = m_accumulatedSlopeMotion.z = 0.0f;
#if !DEDICATED
    // BF2.exe 0x5DAD72..0x5DADDA. Both evaluators read the live slide speed.
    m_usedSound = g_bfSound->getSound(std::string("S_ZiplineUsed"));
    if (m_usedSound)
    {
        m_soundNode.m_object = this;
        m_usedSound->setParent(&m_soundNode);
        m_usedSound->setVolumeEvaluator(0, &m_slopeSpeed);
        m_usedSound->setPitchEvaluator(0, &m_slopeSpeed);
    }
#endif
}

// BF2.exe 0x005DA0A0.
ZiplineContainer::~ZiplineContainer()
{
#if !DEDICATED
    // BF2.exe 0x5DA0A3..0x5DA0E5. BfSound owns/releases it (0x7E15B0..0x7E15D5).
    if (m_usedSound)
    {
        if (m_usedSound->isPlaying())
            m_usedSound->forceStop();
        // [CHOSEN, not recovered] Retail fix "Shared zipline ride sound detaches from a destroyed container".
        // BfSound lends the same sound to every container; preserve another container's bindings.
        if (m_usedSound->getParent() == &m_soundNode)
        {
            m_usedSound->setParent(0);
            m_usedSound->setVolumeEvaluator(0, 0);
            m_usedSound->setPitchEvaluator(0, 0);
        }
        m_usedSound = 0;
    }
#endif
    if (!getParent())
        gameLogic->removePco(this);
}

void ZiplineContainer::addRef() { ++m_refCount2; }
int ZiplineContainer::getRef() { return m_refCount2; }
int ZiplineContainer::release()
{
    const int left = --m_refCount2;
    if (left == 0)
        delete this;
    return left;
}

void* ZiplineContainer::queryInterface(unsigned int iid) const
{
    return PlayerControlObject::queryInterface(iid);
}

bool ZiplineContainer::enter(IPlayer*)
{
    return false;
}

void ZiplineContainer::exit()
{
    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    if (occupant && m_zipline)
        m_zipline->detachSoldier(static_cast<ISoldier*>(static_cast<Soldier*>(occupant)));
}

bool ZiplineContainer::_enter(IPlayer* player)
{
    IObject* vehicle = player->getVehicle();
    IPlayerControlObject* vehiclePco = static_cast<IPlayerControlObject*>(
        vehicle->queryInterface(IID_IPlayerControlObject));

    m_lastSoldierPosition = vehicle->getAbsolutePosition();
    const Vec3& ziplinePosition = m_zipline->getAbsolutePosition();
    m_zipline->getZiplineHeight();                         // shipped dead call

    ICameraObject* activeCamera = vehiclePco->getActiveCamera();
    IObject* activeCameraObject = static_cast<IObject*>(
        activeCamera->queryInterface(IID_IObject));
    Vec3 savedRotation = { 0.0f, 0.0f, 0.0f };
    if (activeCameraObject)
#if DEDICATED && !defined(_MSC_VER)
        savedRotation=container_entry::cameraRotation(activeCameraObject);
#else
        savedRotation = getObjectRotation(activeCameraObject);
#endif
    const CameraViewMode savedViewMode = activeCamera->getViewMode();

    vehiclePco->onEnter(this);
    const bool entered = PlayerControlObject::enter(player);

    const Vec3 vehicleLocalPosition = { 0.0f, 1.1f, 0.0f };
    vehicle->setRelativePosition(vehicleLocalPosition);
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 position=container_arithmetic::enterPosition(ziplinePosition);
#else
    const Vec3 position = { ziplinePosition.x, ziplinePosition.y + 1.0f, ziplinePosition.z };
#endif
    setAbsolutePosition(position);

    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    if (occupant)
    {
        occupant->updateFlags(0, 1);
        updateFlags(0x800, 0);

        IPhysicsNode* physicsNode = static_cast<IPhysicsNode*>(
#if DEDICATED && !defined(_MSC_VER)
            object_detail::LayoutAccess::physicsNode(weakTarget<IObject>(m_occupyingObject)));
#else
            object_detail::LayoutAccess::physicsNode(occupant));
#endif
        physicsNode->reset(true);

        IResponsePhysics* response = static_cast<IResponsePhysics*>(
#if DEDICATED && !defined(_MSC_VER)
            object_detail::LayoutAccess::responsePhysics(weakTarget<IObject>(m_occupyingObject)));
#else
            object_detail::LayoutAccess::responsePhysics(occupant));
#endif
        response->reset();
#if DEDICATED && !defined(_MSC_VER)
        response=static_cast<IResponsePhysics*>(object_detail::LayoutAccess::responsePhysics(weakTarget<IObject>(m_occupyingObject)));
#endif
        const Vec3 stopped = { 0.0f, 0.0f, 0.0f };
        response->setSurfacePositionalSpeed(stopped);
    }

    // Retail repeats getCamera rather than caching it and restores pitch only.
    if (getCamera())
    {
        IObject* cameraObject = getCamera();
        ICameraObject* camera = static_cast<ICameraObject*>(
            cameraObject->queryInterface(IID_ICameraObject));
        camera->setViewMode(savedViewMode, 0, false);

        Vec3 rotation = { 0.0f, savedRotation.y, 0.0f };
#if DEDICATED && !defined(_MSC_VER)
        container_entry::setCameraRotation(getCamera(),rotation);
#else
        setObjectRotation(getCamera(), rotation);
#endif
        static_cast<RotationalBundle*>(getCamera())->setCurrentRotation(rotation);
    }

#if !DEDICATED
    // BF2.exe 0x5DB361..0x5DB37B: only a successful entry starts the ride sound.
    if (entered && m_usedSound)
    {
        // [CHOSEN, not recovered] Retail fix "Shared zipline ride sound detaches from a destroyed container".
        // A previous parent may have gone away, or another constructor may have rebound the sound.
        m_usedSound->setParent(&m_soundNode);
        m_usedSound->setVolumeEvaluator(0, &m_slopeSpeed);
        m_usedSound->setPitchEvaluator(0, &m_slopeSpeed);
        m_usedSound->play();
    }
#endif
    return entered;
}

void ZiplineContainer::_exit()
{
    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    IPlayerControlObject* occupantPco = static_cast<IPlayerControlObject*>(
        occupant->queryInterface(IID_IPlayerControlObject));

    PlayerControlObject::exit();
    occupantPco->onExit();
    _byte44C = false;
    _dword3D0 = 0;
    m_motion.x = m_motion.y = m_motion.z = 0.0f;
    m_accumulatedSlopeMotion.x = m_accumulatedSlopeMotion.y = m_accumulatedSlopeMotion.z = 0.0f;

    IPhysicsNode* physicsNode = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(occupant));
    physicsNode->reset(true);
    IResponsePhysics* response = static_cast<IResponsePhysics*>(
        object_detail::LayoutAccess::responsePhysics(occupant));
    response->reset();
}

void ZiplineContainer::handlePlayerInput(IPlayer* player, const io::PlayerInput& input,
                                         float deltaTime, unsigned int flags)
{
    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    if (occupant)
        occupant->handlePlayerInput(player, input, deltaTime, 0);

    for (std::list<IObject*>::iterator it = m_playerInputObjects.begin();
         it != m_playerInputObjects.end(); ++it)
        (*it)->handlePlayerInput(player, input, deltaTime, flags);

    m_action = mappedInput(input, io::PIAction);

    if (m_use != -1.0f)
    {
        m_use = mappedInput(input, io::PIUse);
    }
    else if (mappedInput(input, io::PIUse) == 0.0f)
    {
        // The -1 sentinel suppresses a use button already held when the soldier grabs the line.
        m_use = 0.0f;
    }

    const float throttle = mappedInput(input, io::PIThrottle);
#if DEDICATED && !defined(_MSC_VER)
    m_throttle=container_arithmetic::throttle(throttle);
#else
    float clampedThrottle = -1.0f;
    if (throttle >= -1.0f)
    {
        clampedThrottle = throttle;
        if (throttle > 1.0f)
            clampedThrottle = 1.0f;
    }
    m_throttle = clampedThrottle;
#endif
}

void ZiplineContainer::handleUpdate(float deltaTime, unsigned int flags)
{
    if (!m_zipline)
        return;

    PlayerControlObject::handleUpdate(deltaTime, flags);
    IObject* occupant = weakTarget<IObject>(m_occupyingObject);

    // Shipped code performs this query and discards its result, without guarding the camera.
    getActiveCamera()->queryInterface(IID_IObject);

#if DEDICATED && !defined(_MSC_VER)
    const bf2x87::Real refresh=bf2x87::add(bf2x87::wide(deltaTime),bf2x87::wide(m_positionRefreshTimer));
    m_positionRefreshTimer=bf2x87::store(refresh);
    if (occupant && bf2x87::greater(refresh,bf2x87::wide(1)))
#else
    m_positionRefreshTimer += deltaTime;
    if (occupant && m_positionRefreshTimer > 1.0f)
#endif
    {
#if DEDICATED && !defined(_MSC_VER)
        m_positionRefreshTimer=bf2x87::store(bf2x87::sub(refresh,bf2x87::wide(1)));
#else
        m_positionRefreshTimer -= 1.0f;             // exactly once, not a catch-up loop
#endif

        // Shipped defect, common to ELF and PE: both endpoints are read from Zipline::m_startPoint.
        // Keep the full zero-length projection instead of simplifying it to m_startPoint.
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 segmentStart=zipline_collision_arithmetic::snapshot(m_zipline->m_startPoint);
        const Vec3 segmentEnd=zipline_collision_arithmetic::snapshot(m_zipline->m_startPoint);
        const float segmentLength=bf2x87::store(traversal_arithmetic::root(
            zipline_entry_arithmetic::squaredDifference(segmentEnd,segmentStart)));
        const Vec3 fromStart=subtract(occupant->getAbsolutePosition(),segmentStart);
        const Vec3 segment=traversal_arithmetic::normalisedDifference(segmentEnd,segmentStart,false);
        const Vec3 candidate=zipline_update_arithmetic::projected(segmentStart,segment,fromStart,segmentLength);
#else
        const Vec3 segmentStart = m_zipline->m_startPoint;
        const Vec3 segmentEnd = m_zipline->m_startPoint;
        Vec3 segment = subtract(segmentEnd, segmentStart);
        const float segmentLength = length(segment);
        normalizeLikeEngine(segment);
        const Vec3 fromStart = subtract(occupant->getAbsolutePosition(), segmentStart);
        float along = dot(segment, fromStart);
        if (along > segmentLength)
            along = segmentLength;                 // no lower clamp in retail
        Vec3 candidate = {
            segmentStart.x + segment.x * along,
            segmentStart.y + segment.y * along,
            segmentStart.z + segment.z * along
        };
#endif
        m_lastSoldierPosition = m_zipline->getNewSoldierPosition(
            candidate, m_lastSoldierPosition);
    }

#if DEDICATED && !defined(_MSC_VER)
    const Vec3 direction=traversal_arithmetic::normalisedDifference(m_traversalEnd,m_traversalStart,true,false);
    m_slopeSpeed=zipline_update_arithmetic::integrate(m_accumulatedSlopeMotion,direction,deltaTime);
#else
    Vec3 direction = subtract(m_traversalEnd, m_traversalStart);
    normalizeLikeEngine(direction);
    const Vec3 up = { 0.0f, 0.98000002f, 0.0f };
    const float slope = std::fabs(dot(up, direction));
    const Vec3 acceleration = {
        direction.x * slope, direction.y * slope, direction.z * slope
    };
    m_accumulatedSlopeMotion.x += acceleration.x * deltaTime;
    m_accumulatedSlopeMotion.y += acceleration.y * deltaTime;
    m_accumulatedSlopeMotion.z += acceleration.z * deltaTime;
    m_slopeSpeed = length(m_accumulatedSlopeMotion);
#endif

    if (gameLogic->isServer() && occupant)
    {
#if DEDICATED && !defined(_MSC_VER)
        const float distanceFromStart=zipline_collision_arithmetic::objectDistance(
            m_traversalStart,occupant->getAbsolutePosition()); // ELF 081D3918..081D398F
#else
        const float distanceFromStart = length(
            subtract(m_traversalStart, occupant->getAbsolutePosition()));
#endif
        const float collisionStartRadius = m_zipline->getCollisionStartRadius();
        ISoldier* soldier = static_cast<ISoldier*>(static_cast<Soldier*>(occupant));

        // Both tests run even when the terrain test detached the soldier; retail does not
        // short-circuit these calls.
        const bool terrainCollision = CheckTerrainCollision(soldier);
        const bool objectCollision = CheckObjectCollision(soldier);
        if (!terrainCollision && !objectCollision)
        {
            updateZiplineAnimation(deltaTime);
            if (m_use > 0.0f && distanceFromStart > collisionStartRadius)
            {
                m_zipline->detachSoldier(soldier);
                static_cast<Soldier*>(occupant)->m_byte399 = true;
            }
        }
    }
}

bool ZiplineContainer::CheckTerrainCollision(ISoldier* soldier)
{
    ICollisionMesh* mesh = static_cast<ICollisionMesh*>(
        object_detail::LayoutAccess::collisionMesh(this));
    if (mesh && mesh->hasLod(0))
        mesh->getBoundingBox(0);                   // shipped dead prelude

#if DEDICATED && !defined(_MSC_VER)
    const float height=bf2x87::store(bf2x87::wide(*ziplineSoldierHeight)); // ELF 081D4301, before position callback
#endif
    const Vec3 from = getAbsolutePosition();
    const Mat4& transform = getAbsoluteTransformation();
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 down=zipline_collision_arithmetic::down(height);
#else
    const Vec3 down = { 0.0f, -*ziplineSoldierHeight, 0.0f };
#endif
    Vec3 thirdRow = { transform.m[8], transform.m[9], transform.m[10] };
#if DEDICATED && !defined(_MSC_VER)
    thirdRow=zipline_collision_arithmetic::normal(thirdRow,true); // ELF SQRTF 081D4552
    const Vec3 to=zipline_collision_arithmetic::terrainEnd(from,down,thirdRow);
#else
    normalizeLikeEngine(thirdRow);
    const Vec3 to = {
        from.x + down.x - thirdRow.x,
        from.y + down.y - thirdRow.y,
        from.z + down.z - thirdRow.z
    };
#endif

    Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
    Vec3 hitNormal = { 0.0f, 0.0f, 0.0f };
    float hitFraction;
    unsigned char material;
    if (static_cast<IHeightmapCluster*>(heightmapCluster)->intersectRayInWorldCoords(
            from, to, hitPoint, hitFraction, hitNormal, material, true))
    {
        if (std::getenv("BF2_ROPE_TRACE"))
            std::fprintf(stderr, "[ROPE] terrain: from %.1f/%.1f/%.1f to %.1f/%.1f/%.1f hit %.1f/%.1f/%.1f\n", (double) from.x, (double) from.y, (double) from.z, (double) to.x,
                         (double) to.y, (double) to.z, (double) hitPoint.x, (double) hitPoint.y, (double) hitPoint.z);
        m_zipline->detachSoldier(soldier);
        return true;
    }
    return false;
}

bool ZiplineContainer::CheckObjectCollision(ISoldier* soldier)
{
    ICollisionMesh* mesh = static_cast<ICollisionMesh*>(
        object_detail::LayoutAccess::collisionMesh(this));
    if (mesh && mesh->hasLod(0))
        mesh->getBoundingBox(0);                   // shipped dead prelude

    const Vec3 position = getAbsolutePosition();
    const Mat4& transform = getAbsoluteTransformation();
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 down=zipline_collision_arithmetic::down(*ziplineSoldierHeight);
#else
    const Vec3 down = { 0.0f, -*ziplineSoldierHeight, 0.0f };
#endif
    Vec3 thirdRow = { transform.m[8], transform.m[9], transform.m[10] };
#if DEDICATED && !defined(_MSC_VER)
    thirdRow=zipline_collision_arithmetic::objectNormal(thirdRow);
#else
    normalizeLikeEngine(thirdRow);
#endif

    ObjectFlagPredicator predicator(0x100);
    IObject* hitObject = 0;
    Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
    Vec3 hitNormal = { 0.0f, 0.0f, 0.0f };
    int hitPart;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 081D3C99..081D3D28 captures these before either side-ray callback.
    const Vec3 lowerPosition={position.x+down.x,position.y+down.y,position.z+down.z};
    const Vec3 rawThirdRow={transform.m[8],transform.m[9],transform.m[10]};
#endif
    const Vec3 sidePositive = {
        transform.m[0] * 0.40000001f,
        transform.m[1] * 0.40000001f,
        transform.m[2] * 0.40000001f
    };
    const Vec3 sideNegative = {
        -transform.m[0] * 0.40000001f,
        -transform.m[1] * 0.40000001f,
        -transform.m[2] * 0.40000001f
    };
    if (objectManager->intersectLine(hitObject, hitPoint, hitNormal, hitPart,
                                     position, sidePositive, &predicator,
                                     true, false, false, true, 0)
        || objectManager->intersectLine(hitObject, hitPoint, hitNormal, hitPart,
                                        position, sideNegative, &predicator,
                                        true, false, false, true, 0))
    {
        if (std::getenv("BF2_ROPE_TRACE"))
            std::fprintf(stderr, "[ROPE] beside: %s at %.1f/%.1f/%.1f\n", hitObject ? hitObject->getTemplate()->getName().c_str() : "?", (double) hitPoint.x, (double) hitPoint.y,
                         (double) hitPoint.z);
        m_zipline->detachSoldier(soldier);
        return true;
    }

#if !DEDICATED || defined(_MSC_VER)
    const Vec3 lowerPosition = {
        position.x + down.x, position.y + down.y, position.z + down.z
    };
    const Vec3 rawThirdRow = { transform.m[8], transform.m[9], transform.m[10] };
#endif
    if (!objectManager->intersectLine(hitObject, hitPoint, hitNormal, hitPart,
                                      lowerPosition, rawThirdRow, &predicator,
                                      true, false, false, true, 0))
    {
#if DEDICATED && !defined(_MSC_VER)
        Vec3 fallbackFrom,fallbackDirection;
        zipline_collision_arithmetic::fallback(position,thirdRow,down,fallbackFrom,fallbackDirection);
#else
        const Vec3 fallbackFrom = {
            position.x - thirdRow.x * 0.1f,
            position.y - thirdRow.y * 0.1f,
            position.z - thirdRow.z * 0.1f
        };
        const Vec3 fallbackDirection = {
            fallbackFrom.x - position.x + down.x,
            fallbackFrom.y - position.y + down.y,
            fallbackFrom.z - position.z + down.z
        };
#endif
        // Retail ignores this bool and decides from the output object pointer.
        objectManager->intersectLine(hitObject, hitPoint, hitNormal, hitPart,
                                     fallbackFrom, fallbackDirection, &predicator,
                                     true, false, false, true, 0);
    }

    if (!hitObject)
        return false;

    const unsigned int classId = hitObject->getTemplate()->getClassID();
    if (classId == CID_ZiplineRopeTemplate
        || classId == CID_ZiplineTemplate
        || classId == CID_ZiplineContainerTemplate)
        return false;

#if DEDICATED && !defined(_MSC_VER)
    if(classId==CID_SoldierTemplate)
    {
        IObject* const teamObject=hitObject; // ELF 081D40E4, before the first callback.
        const int ownTeam=getTeam();
        const int otherTeam=static_cast<Soldier*>(teamObject)->getTeam();
        if(ownTeam==otherTeam)return false;
    }
#else
    if (classId == CID_SoldierTemplate
        && getTeam() == static_cast<Soldier*>(hitObject)->getTeam())
        return false;
#endif

    Soldier* concreteSoldier = static_cast<Soldier*>(soldier);
#if DEDICATED && !defined(_MSC_VER)
    const float distanceFromStart=zipline_collision_arithmetic::objectDistance(
        m_traversalStart,concreteSoldier->getAbsolutePosition());
    Zipline* const line=m_zipline;
    const float collisionStartRadius=line->getCollisionStartRadius();
    const float entryRadius=line->getEntryRadius();
    if (distanceFromStart>collisionStartRadius || bf2x87::greater(
        bf2x87::mul(bf2x87::wide(entryRadius),bf2x87::wide(entryRadius)),
        zipline_entry_arithmetic::squaredDifference(m_traversalEnd,m_traversalStart)))
#else
    const float distanceFromStart = length(
        subtract(m_traversalStart, concreteSoldier->getAbsolutePosition()));
    const float collisionStartRadius = m_zipline->getCollisionStartRadius();
    const float entryRadius = m_zipline->getEntryRadius();
    const Vec3 traversal = subtract(m_traversalEnd, m_traversalStart);
    if (distanceFromStart > collisionStartRadius
        || lengthSq(traversal) < entryRadius * entryRadius)
#endif
    {
        if (std::getenv("BF2_ROPE_TRACE"))
            std::fprintf(stderr, "[ROPE] under him: %s at %.1f/%.1f/%.1f\n", hitObject->getTemplate()->getName().c_str(), (double) hitPoint.x, (double) hitPoint.y,
                         (double) hitPoint.z);
#if DEDICATED && !defined(_MSC_VER)
        line->detachSoldier(soldier);
#else
        m_zipline->detachSoldier(soldier);
#endif
        return true;
    }
    return false;
}

void ZiplineContainer::updateZiplineAnimation(float deltaTime)
{
    if (m_zipline)
    {
        m_zipline->getAbsolutePosition();              // shipped dead calls
        m_zipline->getAbsoluteTransformation();

#if DEDICATED && !defined(_MSC_VER)
        const Vec3 savedEnd=zipline_collision_arithmetic::snapshot(m_traversalEnd);
        const Vec3 savedStart=zipline_collision_arithmetic::snapshot(m_traversalStart);
        const Vec3 direction=zipline_collision_arithmetic::animationDirection(savedEnd,savedStart);
        if (traversal_arithmetic::root(zipline_collision_arithmetic::squared(m_motion))==bf2x87::wide(0))
#else
        Vec3 direction = subtract(m_traversalEnd, m_traversalStart);
        normalizeLikeEngine(direction);

        if (length(m_motion) == 0.0f)
#endif
        {
#if DEDICATED && !defined(_MSC_VER)
            Vec3 start=savedStart;start.y=bf2x87::store(bf2x87::sub(bf2x87::wide(start.y),bf2x87::wide(.07f)));
#else
            Vec3 start = m_traversalStart;
            start.y -= 0.07f;
#endif
            setAbsolutePosition(start);
        }

#if DEDICATED && !defined(_MSC_VER)
        zipline_collision_arithmetic::advance(m_motion,direction,deltaTime);
#else
        const Vec3 up = { 0.0f, 0.98000002f, 0.0f };
        const float slope = std::fabs(dot(up, direction));
        m_motion.x += direction.x * slope * deltaTime;
        m_motion.y += direction.y * slope * deltaTime;
        m_motion.z += direction.z * slope * deltaTime;
#endif

        const Vec3 current = getAbsolutePosition();
        IObject* occupant = weakTarget<IObject>(m_occupyingObject);
#if DEDICATED && !defined(_MSC_VER)
        const bf2x87::Real distanceToEnd=zipline_collision_arithmetic::animationDistance(savedEnd,getAbsolutePosition());
        if (bf2x87::greater(bf2x87::wide(1),distanceToEnd))
#else
        const float distanceToEnd = length(
            subtract(m_traversalEnd, getAbsolutePosition()));
        if (!(distanceToEnd >= 1.0f))
#endif
        {
            m_zipline->detachSoldier(occupant
                ? static_cast<ISoldier*>(static_cast<Soldier*>(occupant)) : 0);
            return;                                    // skips the animation triggers in retail
        }

        ObjectFlagPredicator predicator(0x100);
        IObject* hitObject = 0;
        Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
        Vec3 hitNormal = { 0.0f, 0.0f, 0.0f };
        int hitPart;
        objectManager->setOverrideLineTestLod(2);
        if (objectManager->intersectLine(hitObject, hitPoint, hitNormal, hitPart,
                                         current, m_motion, &predicator,
                                         true, false, false, true, 0)
            && hitPart == 666 && gameLogic->isServer())
        {
            const Vec3 zero = { 0.0f, 0.0f, 0.0f };
            const Vec3 upright = { 0.0f, 1.0f, 0.0f };
#if DEDICATED && !defined(_MSC_VER)
            IObject* damaged=weakTarget<IObject>(m_occupyingObject);
            gameLogic->giveDamage(damaged,1.0e10f,0,0,0,-1,0,0,zero,upright,-1,false,true,false);
#else
            gameLogic->giveDamage(occupant, 1.0e10f, 0, 0, 0, -1, 0, 0,
                                  zero, upright, -1, false, true, false);
#endif
        }
        objectManager->setOverrideLineTestLod(-1);

#if DEDICATED && !defined(_MSC_VER)
        const Mat4& transform=getAbsoluteTransformation();
        const Mat4 next=zipline_collision_arithmetic::animationTranslation(transform,m_motion,current);
#else
        Mat4 next = getAbsoluteTransformation();
        next.m[12] = current.x + m_motion.x;
        next.m[13] = current.y + m_motion.y;
        next.m[14] = current.z + m_motion.z;
#endif
        setAbsoluteTransformation(next);
    }

    if (m_activeAnimationSystem)
    {
        m_activeAnimationSystem->clearTriggerMessage(2);
        m_activeAnimationSystem->setTriggerMessage(1);
    }
}

void ZiplineContainer::drawDebugline(Vec3& start, Vec3& end, float width, Vec4 colour)
{
    IBase* renderer = classManager->getSingleton(std::string("DebugRenderer"));

    const Vec3 direction = subtract(end, start);
    Mat4 scale = Mat4::getIdentity();
    scale.m[0] = width;
    scale.m[5] = width;
    scale.m[10] = length(direction);

    Mat4 orientation = Mat4::getIdentity();
    orientation.m[8] = direction.x;
    orientation.m[9] = direction.y;
    orientation.m[10] = direction.z;
    Vec3& up = *reinterpret_cast<Vec3*>(&orientation.m[0]);
    Vec3& right = *reinterpret_cast<Vec3*>(&orientation.m[4]);
    Vec3& forward = *reinterpret_cast<Vec3*>(&orientation.m[8]);
    right.makeOrthonormalBasis(forward, up);          // return deliberately ignored
    orientation.m[12] = start.x + direction.x * 0.5f;
    orientation.m[13] = start.y + direction.y * 0.5f;
    orientation.m[14] = start.z + direction.z * 0.5f;

    Mat4 transform;
    transform.mult(scale, orientation);
    ziplineVSlot<DebugDrawObjectFn>(renderer, 0x14)(
        renderer, geom::CID_DebugCylinderMeshTemplate, transform, std::string());
    IBase* cylinder = ziplineVSlot<DebugGetObjectFn>(renderer, 0x18)(
        renderer, geom::CID_DebugCylinderMeshTemplate);
    void* debugCylinder = cylinder->queryInterface(geom::IID_IDebugCylinderMesh);
    if (debugCylinder)
    {
#if defined(_MSC_VER)
        const unsigned int setColourOffset = 0xF8;
#else
        const unsigned int setColourOffset = 0xFC;
#endif
        ziplineVSlot<DebugSetColourFn>(debugCylinder, setColourOffset)(debugCylinder, colour);
    }
}

void ZiplineContainer::handleMessage(TemplateMessage, IPlayer*, bool) {}

bool ZiplineContainer::handleCollision(IObject*, const Vec3&, const Vec3&, const Vec3&,
                                       int, int, CollisionFaceInfo*, CollisionFaceInfo*)
{
    return false;
}

io::INetworkable* ZiplineContainer::getNetworkable() const
{
    if (!weakTarget<IObject>(m_occupyingObject))
        return 0;
    return weakTarget<IObject>(m_occupyingObject)->getNetworkable();
}

bool ZiplineContainer::getExitPosition(Vec3& out)
{
    out = _getExitPosition();
    return true;
}

bool ZiplineContainer::applyCameraAnimation(const Mat4&, Mat4&)
{
    return false;
}

Vec3* ZiplineContainer::getExitRotation()
{
    return &m_exitRotation;
}

Vec3 ZiplineContainer::_getExitPosition()
{
    return m_exitPosition;
}

// BF2.exe 0x005DA1C0, folded camera-bearing-child lookup.
IObject* ZiplineContainer::getCamera()
{
    for (IObject* object = getChild(); object; object = object->getSibling())
    {
        if (object->queryInterface(IID_ICameraObject))
            return object;
    }
    return 0;
}

bool ZiplineContainer::isAllowedToExit()
{
    return false;
}

void ZiplineContainer::addForce(float force)
{
#if DEDICATED && !defined(_MSC_VER)
    container_arithmetic::addForce(m_force,force);
#else
    float total = m_force + force;
    if (total >= -30.0f)
    {
        if (total > 30.0f)
            total = 30.0f;
    }
    else
    {
        total = -30.0f;
    }
    m_force = total;
#endif
}

void ZiplineContainer::setExitPosition(Vec3 position)
{
    m_exitPosition = position;
}

bool ZiplineContainer::allowEnterOtherVehicle()
{
    return false;
}

} // namespace world
} // namespace hfe
} // namespace dice
