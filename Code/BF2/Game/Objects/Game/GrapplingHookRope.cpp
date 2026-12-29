// Grappling-rope lifecycle, simulation, traversal and shared object registry. [INFERRED] Source placement.

#include "GrapplingHookRope.h"
#include "RopeDismountArithmetic.h"
#include "LibrarySiteArithmetic.h"
#include "WireBoxArithmetic.h"
#include "RopeCollisionArithmetic.h"
#include "TraversalArithmetic.h"
#include "RopeForceArithmetic.h"
#include "RopePullArithmetic.h"

#include "GrapplingHookRopeContainer.h"
#include "Ladder.h"
#include "RopeLink.h"
#include "Soldier.h"
#include "../ISoldier.h"
#include "../IPlayer.h"
#include "../GrapplingHookRopeTemplate.h"
#include "HangingRopes.h"                       // [CHOSEN] docs/bot-soldiers.md
#include "../../IGame.h"
#include "../../GameLogic/Player.h"
#include "../../../Core/Ids.h"
#include "../../../Core/System.h"
#include "../../../IO/Network/INetworkable.h"
#include "../../../Physics/PhysicsUtil.h"
#include "../../../Physics/ResponseArithmetic.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/ObjectPredicator.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../GameEvents/GrapplingHookContainerCreateEvent.h"
#include "../../GameEvents/GrapplingHookUpdateEvent.h"
#include "../../IGameLogic.h"
#include "../../Python/PyRef.h"
#include "../../Python/PythonHost.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../../../Sound/BfSound.h"

#include <algorithm>
#include <cmath>
#include "../../../Platform/X87Compat.h"

namespace dice {
namespace hfe {
namespace world {

// ds:0x8AAD024 - constructed empty by static init, exactly like Zipline.cpp's ziplineMap and
// Ladder.cpp's ladderMap. The element type is attested by the insert_unique instantiation
// GrapplingHookRope::initialize compiles at 0x8177CBF; see the header.
std::map<int, GrapplingHookRope*> grapplingHookRopeMap;
int GrapplingHookRope::globalGrapplingHookRopeId = 0; // ds:0x8AAD020
float GrapplingHookRope::m_frameRate = 0.033333335f; // ds:0x8987A14, raw 0x3D088889
float GrapplingHookRope::m_kineticFriction = 0.1f; // ds:0x8987A04; PE 0x8301EC
float GrapplingHookRope::m_staticFriction = 0.0001f; // ds:0x8987A08; PE 0x8301F0
Vec3 GrapplingHookRope::m_gravity = { 0.0f, -0.03f, 0.0f };

// ELF C2 0x8177350 / C1 0x81775D0; PE constructor independently confirms the scalar sheet and
// updateFlags(0x3000, 0). Members omitted from this list are deliberately uninitialized in retail.
GrapplingHookRope::GrapplingHookRope(const GrapplingHookRopeTemplate* objectTemplate)
    : SimpleObject(objectTemplate)
    , m_refCount(1)
    , m_soldiers()
    , m_soldierIterator()
    , m_ropeTemplate(objectTemplate)
    , m_networkableId(0)
    , m_particles()
    , m_ropeLinks()
    , m_unusedLifetime(0.0f)
    , m_riderCount(0)
    , m_globalForce()
    , m_deltaTime(0.0f)
    , m_frameAccumulator(0.0f)
    , m_constraintIterations(6)
    , _float19C(0.2f)
    , m_ownerPlayerId(-1)
    , m_creationPosition()
    , m_creationDirection()
    , _float1C0(0.5f)
    , _byte1C8(false)
    , _float1CC(0.5f)
    , m_hookParticle(0)
    , m_hookPosition()
    , _float1E4(0.3f)
    , _float1E8(1.0f)
    , m_timeAwake(0.0f)
    , m_awake(true)
    , m_hookedAwakeTime(0.0f)
    , _float1F8(6.0f)
    , m_updateEventAccumulator(0.0f)
    , m_updateEventInterval(4.0f)
    , _byte204(false)
    , m_initialized(false)
    , _float208(0.5f)
    , _byte20C(true)
    , _byte20D(true)
{
    m_creationPosition.x = m_creationPosition.y = m_creationPosition.z = 0.0f;
    m_creationDirection.x = m_creationDirection.y = m_creationDirection.z = 0.0f;
    m_globalForce.x = m_globalForce.y = m_globalForce.z = 0.0f;
    m_hookPosition.x = m_hookPosition.y = m_hookPosition.z = 0.0f;
    updateFlags(0x3000u, 0u);
}

// /0x8177880/0x81778C0: STL members own all dynamic tail storage.
GrapplingHookRope::~GrapplingHookRope()
{
}

void GrapplingHookRope::addRef() { ++m_refCount; }
int GrapplingHookRope::getRef() { return m_refCount; }
int GrapplingHookRope::release()
{
    const int left = --m_refCount;
    if (left == 0)
        delete this;
    return left;
}

// only IBase and IObject are exposed.
void* GrapplingHookRope::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase || iid == IID_IObject)
        return const_cast<GrapplingHookRope*>(this);
    return 0;
}

// / 0x8178690: exact base forwards.
void GrapplingHookRope::init()
{
    SimpleObject::init();
}

void GrapplingHookRope::handleVisualUpdate(float deltaTime, float interpolation)
{
    SimpleObject::handleVisualUpdate(deltaTime, interpolation);
}

// / PE counterpart. The fixed-step branch subtracts at most one frame even when the
// accumulator is far behind, and the strict `>` comparison is retained.
void GrapplingHookRope::handleFrameUpdate(float deltaTime)
{
    if (!m_initialized)
        return;

    handleTimers(deltaTime);
    if (m_awake && m_frameAccumulator > m_frameRate)
    {
        m_frameAccumulator -= m_frameRate;
        applyForces();
        doPhysics();
        for (int pass = 0; pass < m_constraintIterations; ++pass)
            constrainParticles();
        handleHookCollision(0);
        for (std::vector<RopeParticle>::iterator it = m_particles.begin() + 1;
             it != m_particles.end(); ++it)
            handleParticleCollision(it, 0);
        handleLinkCollision();
    }
    setRopeLinksTransformations();
    setClimbablePartsOfRope();
}

// the public helper is only the ObjectManager forward.
void GrapplingHookRope::destroyGrapplingHook()
{
    objectManager->destroyObject(this);
}

bool GrapplingHookRope::hangs(HangingRope& rope) const
{
    if (!m_initialized || m_ropeLinks.size() < 4 || m_particles.empty())
        return false;
    rope.hook = rope.low = rope.high = m_particles.front().m_position;
    rope.holds = _byte1C8;
    rope.riders = m_riderCount;
    rope.owner = m_ownerPlayerId;
    rope.thrown = std::atan2(m_creationDirection.y, std::sqrt(m_creationDirection.x * m_creationDirection.x + m_creationDirection.z * m_creationDirection.z)) * 57.29578f;
    float best = 0.0f;
    for (std::size_t i = 1; i + 1 < m_ropeLinks.size(); ++i)
    {
        const int way = m_ropeLinks[i]->m_climbDirection;
        if (!way)
            continue;
        const std::size_t from = i;
        while (i + 2 < m_ropeLinks.size() && m_ropeLinks[i + 1]->m_climbDirection == way)
            ++i;
        const Vec3 one = m_ropeLinks[from]->getMidpoint(), other = m_ropeLinks[i]->getMidpoint();
        if (std::fabs(one.y - other.y) <= best)
            continue;
        best = std::fabs(one.y - other.y);
        rope.low = one.y < other.y ? one : other;
        rope.high = one.y < other.y ? other : one;
    }
    return true;
}

// . The incoming force argument is ignored and the base always receives true. The
// unusual restart-at-begin loop and original rider-count cap prevent an exit callback that failed
// to remove its soldier from spinning forever.
void GrapplingHookRope::destroy(bool)
{
    grapplingHookRopeMap.erase(m_networkableId);
    for (std::vector<RopeLink*>::iterator it = m_ropeLinks.begin();
         it != m_ropeLinks.end(); ++it)
        objectManager->destroyObject(*it);

    const int originalRiderCount = static_cast<int>(m_soldiers.size());
    int processed = 0;
    m_soldierIterator = m_soldiers.begin();
    while (m_soldierIterator != m_soldiers.end())
    {
        ISoldier* soldier = *m_soldierIterator;
        IObject* soldierObject = static_cast<IObject*>(soldier->queryInterface(IID_IObject));
        IObject* parent = soldierObject->getParent();
        if (parent)
        {
            GrapplingHookRopeContainer* container =
                static_cast<GrapplingHookRopeContainer*>(parent);
            container->m_detachPosition = getDismountPosition(
                parent->getAbsolutePosition(),
                container->m_initialSoldierPosition,
                *container->m_segment);
            parent->setAbsolutePosition(container->m_detachPosition);
            container->exit();
        }
        else
        {
            detachSoldier(soldier);
        }

        m_soldierIterator = m_soldiers.begin();
        if (++processed > originalRiderCount)
            break;
    }

    SimpleObject::destroy(true);
}

// / PE counterpart: dwords +0x00..+0x24 and bytes +0x28/+0x29 are zeroed. The two
// padding bytes are not written by retail and are deliberately omitted here.
RopeParticle::RopeParticle()
    : m_position()
    , m_previousPosition()
    , m_force()
    , _state24(0)
    , _byte28(false)
    , m_eventFlag(false)
{
    m_position.x = m_position.y = m_position.z = 0.0f;
    m_previousPosition.x = m_previousPosition.y = m_previousPosition.z = 0.0f;
    m_force.x = m_force.y = m_force.z = 0.0f;
}

namespace {
// The first nine directions serve attachment probes; dismount tests all 17 in first-match order.
const Vec3 kGrapplingHookDirections[17] = {
    {  0.0f,  0.0f,  0.0f },
    {  1.0f,  0.0f,  0.0f }, { -1.0f,  0.0f,  0.0f },
    {  0.0f,  0.0f,  1.0f }, {  0.0f,  0.0f, -1.0f },
    {  1.0f,  0.0f,  1.0f }, {  1.0f,  0.0f, -1.0f },
    { -1.0f,  0.0f,  1.0f }, { -1.0f,  0.0f, -1.0f },
    {  1.0f, -1.0f,  0.0f }, { -1.0f, -1.0f,  0.0f },
    {  0.0f, -1.0f,  1.0f }, {  0.0f, -1.0f, -1.0f },
    {  1.0f, -1.0f,  1.0f }, {  1.0f, -1.0f, -1.0f },
    { -1.0f, -1.0f,  1.0f }, { -1.0f, -1.0f, -1.0f }
};

void normalizeRopeVector(Vec3& value)
{
    const float epsilon = 1.1920929e-7f;
    const float lengthSquared =
        value.x * value.x + value.y * value.y + value.z * value.z;
    if (std::fabs(lengthSquared - 1.0f) >= epsilon)
    {
        if (std::fabs(lengthSquared) >= epsilon)
        {
            const float inverseLength = 1.0f / std::sqrt(lengthSquared);
            value.x *= inverseLength;
            value.y *= inverseLength;
            value.z *= inverseLength;
        }
        else
        {
            value.x = value.y = value.z = 0.0f;
        }
    }
}
#if DEDICATED && !defined(_MSC_VER)
#include "RopeCollisionArithmetic.inl"
#endif
} // namespace

// . This is the complete construction pass: establish the rope id/map
// entry, size the source particles, instantiate the endpoint/interior link objects, seed their
// endpoints, and hand the fully initialized particle set to the throw/drop state machine. Both
// shipped ports leave every template/object/factory lookup unchecked.
void GrapplingHookRope::initialize()
{
    m_initialized = true;
    io::INetworkable* networkable = getNetworkable();
    if (networkable)
        m_networkableId = networkable->m_networkableId;
    else
        m_networkableId = globalGrapplingHookRopeId++;

    grapplingHookRopeMap.insert(std::make_pair(m_networkableId, this));

    _float164 = m_ropeTemplate->m_maxRopeLength;
    _dword168 = m_ropeTemplate->m_numberOfLinks;
#if DEDICATED && !defined(_MSC_VER)
    _dword170=bf2x87::toIntTruncate(bf2x87::wide(bf2x87::store(bf2x87::mul(
        bf2x87::wide(static_cast<float>(_dword168)),bf2x87::wide(0.8f)))));
#else
    _dword170 = static_cast<int>(static_cast<float>(_dword168) * 0.8f);
#endif
    m_ropeLinks.clear();
    _dword16C = _dword168 + 1;
    m_particles.resize(static_cast<std::size_t>(_dword16C));

    for (int i = 0; i < _dword168 + 2; ++i)
    {
        const char* templateName = i == 1 ? "HookLink" : "RopeLink";
        IObjectTemplate* linkTemplate =
            objectTemplateManager->getTemplate(std::string(templateName));
        RopeLink* link = static_cast<RopeLink*>(linkTemplate->createObject());
        link->init();
        objectManager->setActiveObject(link);

        if (gameLogic->isServer())
        {
            IPlayer* player = playerManager->getPlayerFromId(m_ownerPlayerId);
            IObject* defaultVehicle = player->getDefaultVehicle();
            ISoldier* soldier = static_cast<ISoldier*>(
                defaultVehicle->queryInterface(IID_ISoldier));
            link->_dword14C = soldier->getKitType();
        }

        link->m_rope = this;
        if (i == 0)
        {
            link->m_startParticle = &m_particles[0];
            link->m_endParticle = &m_particles[0];
        }
        else if (i == _dword168 + 1)
        {
            link->m_startParticle = &m_particles[static_cast<std::size_t>(_dword168)];
            link->m_endParticle = &m_particles[static_cast<std::size_t>(_dword168)];
        }
        else
        {
            link->m_startParticle = &m_particles[static_cast<std::size_t>(i - 1)];
            link->m_endParticle = &m_particles[static_cast<std::size_t>(i)];
        }
        m_ropeLinks.push_back(link);
    }

#if DEDICATED && !defined(_MSC_VER)
    rope_force_arithmetic::segmentLength(_float164,_dword168,_float174,_float178);
#else
    _float174 = _float164 / static_cast<float>(_dword168);
    _float178 = _float174 * _float174;
#endif
    _float19C = m_ropeTemplate->m_elasticity;
    _float1F8 = m_ropeTemplate->m_awakeTime;

    for (std::vector<RopeParticle>::iterator it = m_particles.begin();
         it != m_particles.end(); ++it)
    {
        it->m_previousPosition = m_creationPosition;
        it->m_position = it->m_previousPosition;
    }

    _particle1C4 = &m_particles[m_particles.size() - 3];
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08178038..08178042: unordered also selects throwRope.
    if (!bf2x87::less(bf2x87::wide(m_creationScalar),bf2x87::wide(0.8f)))
#else
    if (m_creationScalar >= 0.8f)
#endif
        throwRope();
    else
        dropRope();
}

// . The missing-template and failed-create cases are intentionally
// unchecked in retail. The server broadcasts ownership before applying the same local state via
// initContainer; clients replay that state through GrapplingHookContainerCreateEvent.
void GrapplingHookRope::attachSoldier(Soldier* soldier, int segmentIndex, float entryAngle)
{
    if (!soldier->getOccupingPlayer())
        return;

    IObjectTemplate* objectTemplate =
        objectTemplateManager->getTemplate(std::string("GrapplingHookRopeContainer"));
    GrapplingHookRopeContainer* container = static_cast<GrapplingHookRopeContainer*>(
        objectTemplate->createObject());
    container->init();

    game->sendGameEventToAllPlaying(new GrapplingHookContainerCreateEvent(
        soldier->getOccupingPlayer()->getId(),
        m_networkableId,
        segmentIndex,
        entryAngle));
    initContainer(container, soldier, segmentIndex, entryAngle);
}

// . Preserve every occupying-player/vehicle virtual call: the shipped
// source re-queries those weak targets at each test/use, including the unguarded client-side remote
// test after container initialization. setRotateYDeg overwrites all sixteen matrix elements, so
// the soldier position is restored only after that call.
void GrapplingHookRope::initContainer(GrapplingHookRopeContainer* container,
                                      Soldier* soldier,
                                      int segmentIndex,
                                      float entryAngle)
{
    if (soldier->getOccupingPlayer())
    {
        if (soldier->getOccupingPlayer()->getVehicle())
        {
            if (soldier->getOccupingPlayer()->getVehicle()->getTemplate()->getClassID() ==
                    CID_GrapplingHookRopeContainerTemplate ||
                soldier->getOccupingPlayer()->getVehicle()->getTemplate()->getClassID() ==
                    CID_LadderContainerTemplate)
            {
                static_cast<PlayerControlObject*>(
                    soldier->getOccupingPlayer()->getVehicle())->exit();
            }
        }
    }

    Mat4 transformation = soldier->getAbsoluteTransformation();
    setRotateYDeg(transformation, entryAngle);
    const Vec3& soldierPosition = soldier->getAbsolutePosition();
    transformation.m[12] = soldierPosition.x;
    transformation.m[13] = soldierPosition.y;
    transformation.m[14] = soldierPosition.z;
    soldier->setAbsoluteTransformation(transformation);

    container->initialize(soldier, this, static_cast<unsigned int>(segmentIndex));
    container->m_entryAngle = entryAngle;

    if (!game->queryInterface(IID_IGameClient) ||
        !soldier->getOccupingPlayer()->getIsRemote())
    {
        disablePhysics(container, false);
    }

    container->updateFlags(0x100u, 0u);
    container->_enter(soldier->getOccupingPlayer());
    soldier->setGrapplingHookId(static_cast<unsigned int>(m_networkableId));
    soldier->setLookUpDownAngle(container->_float3FC);
    // ELF 817B80D..817B828 passes the header; BF2.exe 5D7714..5D7745
    // links before head using head->prev. Rider visits retain entry order.
    m_soldiers.push_back(static_cast<ISoldier*>(soldier));
    container->setState(GrapplingHookRopeContainer::AnimationState_4);
    ++m_riderCount;
}

void GrapplingHookRope::setAwake()
{
    // / PE counterpart. No null/container work: it resets four rope-wide values and
    // clears the event byte on every particle.
    m_hookedAwakeTime = 0.0f;
    m_timeAwake = 0.0f;
    m_awake = true;
    _byte1C8 = false;
    for (std::vector<RopeParticle>::iterator it = m_particles.begin();
         it != m_particles.end(); ++it)
        it->m_eventFlag = false;
}

// . Reached once per live rope from toggleEntryPoint. Search proceeds
// from the last link toward (but not including) link zero, preserves the two-way height search and
// its asymmetric run-length requirements, and scores candidates by distance plus yaw difference.
// The bool return is confirmed by PE's explicit AL materialization; the current caller discards it.
bool GrapplingHookRope::checkForEntry(IPlayer* player)
{
    if (!player)
        return false;

    Soldier* soldier = static_cast<Soldier*>(player->getDefaultVehicle());
    Vec3 soldierPosition = soldier->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
    soldierPosition.y=bf2x87::store(bf2x87::wide(soldierPosition.y)); // ELF 0817A9F6 / 0817A9FF; X/Z copies are raw.
    float soldierFacing=bf2x87::store(bf2x87::wide(soldier->m_facingDegrees)); // ELF 0817AA16
    if(bf2x87::quietGreater(bf2x87::wide(0),bf2x87::wide(soldierFacing)))
        soldierFacing=bf2x87::store(bf2x87::add(bf2x87::wide(soldierFacing),bf2x87::wide(360.f))); // ELF 0817AA28
#else
    float soldierFacing = soldier->m_facingDegrees;
    if (soldierFacing < 0.0f)
        soldierFacing += 360.0f;
#endif

    bool found = false;
    float attachAngle = 0.0f;
    unsigned int attachIndex = static_cast<unsigned int>(-1);
    float bestScore = 100.0f;

    if (soldier->getPose() == SoldierPose_Prone ||
        !m_networkableId ||
#if DEDICATED && !defined(_MSC_VER)
        !library_site_arithmetic::quietLessEqual(bf2x87::wide(_float1C0),bf2x87::wide(0)) ||
#else
        _float1C0 > 0.0f ||
#endif
        soldier->getGrapplingHookId() ||
#if DEDICATED && !defined(_MSC_VER)
        !library_site_arithmetic::quietLessEqual(bf2x87::wide(soldier->m_readyToClimbTime),bf2x87::wide(0)) ||
#else
        soldier->m_readyToClimbTime > 0.0f ||
#endif
        !_byte1C8)
    {
        return false;
    }

    int currentIndex = _dword16C;
    std::vector<RopeLink*>::iterator link = m_ropeLinks.end() - 1;
    while (link != m_ropeLinks.begin())
    {
        int direction = (*link)->m_climbDirection;
        if (direction)
        {
            const Vec3 midpoint = (*link)->getMidpoint();
#if DEDICATED && !defined(_MSC_VER)
            using namespace bf2x87;
            const auto separation=library_site_arithmetic::entryDistance(midpoint,soldierPosition);
            Vec3 delta=separation.delta;
            const float distance=separation.distance;
            static const float maximumDistance=store(add(wide(m_ropeTemplate->m_attachClimberRadius),wide(1)));
            if(quietGreater(mul(wide(maximumDistance),wide(maximumDistance)),separation.storedSquare))
#else
            Vec3 delta = {
                midpoint.x - soldierPosition.x,
                midpoint.y - soldierPosition.y,
                midpoint.z - soldierPosition.z
            };
            const float distanceSquared =
                delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
            const float distance = std::sqrt(distanceSquared);

            static const float maximumDistance = m_ropeTemplate->m_attachClimberRadius + 1.0f;
            if (distanceSquared < maximumDistance * maximumDistance)
#endif
            {
                int movementMultiplier = 1;
                ObjectFlagPredicator predicator(0x100u);
                IObject* hitObject = 0;
                Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
                Vec3 hitNormal = { 0.0f, 0.0f, 0.0f };
                int hitPart = 0;

                int rangeIndex = findLinkIndexWithinHeightRange(
#if DEDICATED && !defined(_MSC_VER)
                    link,direction,soldierPosition.y,_float1E4,store(add(wide(_float1E4),wide(1.5f)))); // ELF 0817AC5E
#else
                    link, direction, soldierPosition.y, _float1E4, _float1E4 + 1.5f);
#endif
                int runLength = findUnclimbableIndexFromLink(link, direction);
                bool usable = rangeIndex >= 0 && runLength - rangeIndex > 0 &&
                    !objectManager->intersectLine(
                        hitObject, hitPoint, hitNormal, hitPart,
                        soldierPosition, delta, &predicator,
                        true, false, false, false, CID_SoldierTemplate);

                if (!usable)
                {
                    direction = -direction;
                    movementMultiplier = -1;
                    rangeIndex = findLinkIndexWithinHeightRange(
                        link, direction, soldierPosition.y,
#if DEDICATED && !defined(_MSC_VER)
                        store(sub(sub(wide(-0.5f),wide(_float1E8)),wide(_float174))), -_float1E8);
#else
                        -0.5f - _float1E8 - _float174, -_float1E8);
#endif
                    runLength = findUnclimbableIndexFromLink(link, direction);
                    usable = rangeIndex >= 0 && runLength - rangeIndex > 2;
                }

                if (usable)
                {
                    // Retail asks for the current vehicle twice and the default vehicle once.
#if DEDICATED && !defined(_MSC_VER)
                    IObject* const vehicle=player->getVehicle(); // ELF 0817ADF0
                    IObject* const defaultVehicle=player->getDefaultVehicle(); // ELF 0817ADFE
                    if(vehicle!=defaultVehicle)
#else
                    if (player->getVehicle() != player->getDefaultVehicle())
#endif
                    {
                        IObject* currentVehicle = player->getVehicle();
                        if (currentVehicle->getTemplate()->getClassID() ==
                                CID_LadderContainerTemplate)
                        {
                            const unsigned int ladderId = soldier->getLadderId();
                            if (ladderId)
                            {
                                Ladder* ladder = ladderMap[static_cast<int>(ladderId)];
                                if (ladder)
                                    ladder->detachSoldier(static_cast<ISoldier*>(soldier));
                            }
                        }
                    }

#if DEDICATED && !defined(_MSC_VER)
                    const Vec3 horizontal=library_site_arithmetic::ropeHorizontal(delta);
                    const Real score=library_site_arithmetic::entryScore(
                        library_site_arithmetic::ropeYaw(horizontal),soldierFacing,distance);
                    if(quietGreater(wide(bestScore),score))
#else
                    Vec3 horizontal = { delta.x, 0.0f, delta.z };
                    normalizeRopeVector(horizontal);
                    float horizontalX = horizontal.x;
                    if (horizontalX < -1.0f)
                        horizontalX = -1.0f;
                    else if (horizontalX > 1.0f)
                        horizontalX = 1.0f;

                    float candidateFacing = std::asin(horizontalX) * 57.295776f;
                    if (horizontal.z < 0.0f)
                        candidateFacing = 180.0f - candidateFacing;
                    if (candidateFacing < 0.0f)
                        candidateFacing += 360.0f;

                    const float score =
                        std::fabs(candidateFacing - soldierFacing) / 100.0f + distance;
                    if (bestScore > score)
#endif
                    {
#if DEDICATED && !defined(_MSC_VER)
                        bestScore=store(score);
#else
                        bestScore = score;
#endif
                        runLength = findUnclimbableIndexFromLink(
                            link, movementMultiplier * direction);
                        found = true;
#if DEDICATED && !defined(_MSC_VER)
                        attachAngle=bf2x87::store(findAttachAngle(
                            currentIndex + movementMultiplier * direction * (runLength - 1))); // ELF 0817AF8A
#else
                        attachAngle = findAttachAngle(
                            currentIndex + movementMultiplier * direction * (runLength - 1));
#endif
                        attachIndex = static_cast<unsigned int>(
                            currentIndex + direction * rangeIndex);
                    }
                }
            }
        }

        --currentIndex;
        --link;
    }

    if (!found)
        return false;
    attachSoldier(soldier, static_cast<int>(attachIndex), attachAngle);
    return true;
}

// Returns false for a null soldier or a different rope id, true after detaching.
bool GrapplingHookRope::detachSoldier(ISoldier* soldier)
{
    // ELF 0817B90C/0817BA76, dedicated PE 00576BB0/00576BBA and client
    // PE 005D70A0/005D70AA materialize the Boolean; inspected callers discard it.
    if (!soldier || soldier->getGrapplingHookId() != static_cast<unsigned int>(m_networkableId))
        return false;

    std::list<ISoldier*>::iterator found = m_soldiers.begin();
    while (found != m_soldiers.end() && *found != soldier)
        ++found;
    m_soldierIterator = found;
    // [PLATFORM] ELF 0817B993 -> 081803B0 erases unchecked. Both PEs
    // guard their end iterator before unlinking (00576AD6 / 005D6FC6).
#if DEDICATED && !defined(_MSC_VER)
    m_soldiers.erase(found);
#else
    if (found!=m_soldiers.end()) m_soldiers.erase(found);
#endif

    IObject* soldierObject = static_cast<IObject*>(soldier->queryInterface(IID_IObject));
    IObject* parent = soldierObject->getParent();
    soldier->setGrapplingHookId(0);
    soldier->setReadyToClimbTime(0.4f);

    IPlayer* occupyingPlayer = soldier->getOccupingPlayer();
    if (occupyingPlayer)
    {
        static_cast<::dice::hfe::Player*>(occupyingPlayer)->m_worldTime =
            static_cast<float>(WorldPref::getWorldTime()) - 0.3f;
    }

    m_riderCount = m_riderCount < 1 ? 0 : m_riderCount - 1;
    if (parent)
    {
        static_cast<GrapplingHookRopeContainer*>(parent)->_exit();
        parent->destroy(true);
        if (!game->queryInterface(IID_IGameClient) ||
            !soldier->getOccupingPlayer()->getIsRemote())
        {
            disablePhysics(soldierObject, false);
        }
    }
    return true;
}

// . Links zero and size-1 are fixed endpoints; only the interior links rebuild their
// transformations. Retail assumes the initialize-created size >= 2 and performs no guard.
void GrapplingHookRope::setRopeLinksTransformations()
{
#if DEDICATED
    for (std::vector<RopeLink*>::iterator it = m_ropeLinks.begin() + 1;
         it != m_ropeLinks.end() - 1; ++it)
        (*it)->setTransformation((*it)->m_startParticle->m_position, (*it)->m_endParticle->m_position);
#else
    // [CHOSEN, not recovered] docs/retail-fixes.md, "A rope moves with every picture": it makes thirty steps a second. In between it is drawn on the way from where
    // a step has begun to where it has ended. And while no hook holds it, without the folds that its pieces lie in when it leaves the hand.
    static std::vector<Vec3> stands, drawn;
    const std::size_t count = m_particles.size();
    const float part = m_awake ? std::min(1.0f, m_frameAccumulator / m_frameRate) : 1.0f;
    const float loose = _byte1C8 ? std::max(0.0f, 1.0f - m_hookedAwakeTime / 0.4f) : 1.0f;
    stands.resize(count);
    drawn.resize(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const Vec3& from = m_particles[i].m_previousPosition;
        const Vec3& to = m_particles[i].m_position;
        stands[i].x = from.x + (to.x - from.x) * part;
        stands[i].y = from.y + (to.y - from.y) * part;
        stands[i].z = from.z + (to.z - from.z) * part;
    }
    static const float kOfFive[5] = { 0.0625f, 0.25f, 0.375f, 0.25f, 0.0625f };
    for (std::size_t i = 0; i < count; ++i)
    {
        Vec3 even = { 0.0f, 0.0f, 0.0f };
        for (int k = -2; k <= 2; ++k)
        {
            const Vec3& one = stands[static_cast<std::size_t>(std::max(0, std::min(static_cast<int>(count) - 1, static_cast<int>(i) + k)))];
            even.x += one.x * kOfFive[k + 2];
            even.y += one.y * kOfFive[k + 2];
            even.z += one.z * kOfFive[k + 2];
        }
        const float much = i == 0 ? 0.0f : loose;           // the hook is where it is
        drawn[i].x = stands[i].x + (even.x - stands[i].x) * much;
        drawn[i].y = stands[i].y + (even.y - stands[i].y) * much;
        drawn[i].z = stands[i].z + (even.z - stands[i].z) * much;
    }
    for (std::vector<RopeLink*>::iterator it = m_ropeLinks.begin() + 1;
         it != m_ropeLinks.end() - 1; ++it)
        (*it)->setTransformation(drawn[static_cast<std::size_t>((*it)->m_startParticle - &m_particles[0])], drawn[static_cast<std::size_t>((*it)->m_endParticle - &m_particles[0])]);
#endif
}

// . The rope uses a fixed per-step acceleration rather than consulting the world's
// configurable physics gravity. Pinned/event particles are skipped.
void GrapplingHookRope::applyForces()
{
    for (std::vector<RopeParticle>::iterator it = m_particles.begin();
         it != m_particles.end(); ++it)
    {
        if (!it->m_eventFlag)
        {
            it->m_force.y = bf2x87::store(bf2x87::add(
                bf2x87::wide(m_gravity.y), bf2x87::wide(it->m_force.y)));
        }
    }
}

// . Fixed-step Verlet integration: hooked ropes use template damping +0x1C0;
// unhooked ropes use 1.0. Every particle's collision byte and accumulated force are then cleared.
void GrapplingHookRope::doPhysics()
{
    const float damping = _byte1C8 ? m_ropeTemplate->m_airFriction : 1.0f;
    for (std::vector<RopeParticle>::iterator it = m_particles.begin();
         it != m_particles.end(); ++it)
    {
        it->_byte28 = false;
        if (!it->m_eventFlag)
        {
            const Vec3 oldPosition = it->m_position;
#if DEDICATED && !defined(_MSC_VER)
            // ELF 081787AB..08178837: differences and sums live; Y/Z spill before final addition.
            using namespace response_arithmetic;
            const Vector delta=difference(it->m_position,it->m_previousPosition);
            stored(delta);
            const Vector damped=times(delta,wide(damping)); stored(damped);
            const Vector force=plus(damped,load(it->m_force)); stored(force);
            const Vector total=plus(force,load(m_globalForce));
            const Vec3 saved=stored(total);
            it->m_position.x=store(add(total.x,wide(oldPosition.x)));
            it->m_position.y=store(add(wide(saved.y),wide(oldPosition.y)));
            it->m_position.z=store(add(wide(saved.z),wide(oldPosition.z)));
#else
            it->m_position.x += (it->m_position.x - it->m_previousPosition.x) * damping +
                              it->m_force.x + m_globalForce.x;
            it->m_position.y += (it->m_position.y - it->m_previousPosition.y) * damping +
                              it->m_force.y + m_globalForce.y;
            it->m_position.z += (it->m_position.z - it->m_previousPosition.z) * damping +
                              it->m_force.z + m_globalForce.z;
#endif
            it->m_previousPosition = oldPosition;
        }
        else
        {
            it->m_position = it->m_previousPosition;
        }
        it->m_force.x = it->m_force.y = it->m_force.z = 0.0f;
    }
    m_globalForce.x = m_globalForce.y = m_globalForce.z = 0.0f;
}

// . Link index one is the hook segment and uses the shipped asymmetric 0.7/1.3
// correction weights. Later interior links divide correction evenly. No size guards exist.
void GrapplingHookRope::constrainParticles()
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08178870..08178A62: hook correction live for the start, stored for the end;
    // interior links retain only X through the start's addition.
    using namespace response_arithmetic;
    const auto correction=[&](RopeParticle* start,RopeParticle* end) {
        const Vector delta=difference(end->m_position,start->m_position);
        const Real factor=sub(wide(0.5f),div(wide(_float178),add(squaredXYZ(delta),wide(_float178))));
        return times(delta,factor);
    };
    const auto apply=[](Vec3& position,const Vector& value,bool subtracting) {
        const Vec3 saved=stored(value);
        position.x=store(subtracting ? sub(wide(position.x),value.x) : add(value.x,wide(position.x)));
        position.y=store(subtracting ? sub(wide(position.y),wide(saved.y)) : add(wide(saved.y),wide(position.y)));
        position.z=store(subtracting ? sub(wide(position.z),wide(saved.z)) : add(wide(saved.z),wide(position.z)));
    };
    RopeParticle* start=m_ropeLinks[1]->m_startParticle;
    RopeParticle* end=m_ropeLinks[1]->m_endParticle;
    const Vector hook=correction(start,end);
    const Vec3 savedHook=stored(hook);
    if (!start->m_eventFlag) apply(start->m_position,times(hook,wide(0.7f)),false);
    if (!end->m_eventFlag) apply(end->m_position,times(load(savedHook),sub(wide(2),wide(0.7f))),true);
    for (auto it=m_ropeLinks.begin()+2;it!=m_ropeLinks.end()-1;++it) {
        start=(*it)->m_startParticle; end=(*it)->m_endParticle;
        const Vector value=correction(start,end);
        const Vec3 saved=stored(value);
        if (!start->m_eventFlag) apply(start->m_position,{value.x,wide(saved.y),wide(saved.z)},false);
        if (!end->m_eventFlag) end->m_position=stored(minus(load(end->m_position),load(saved)));
    }
#else
    static const float hookWeight = 0.7f; // ds:0x8987A18

    RopeLink* hookLink = m_ropeLinks[1];
    RopeParticle* start = hookLink->m_startParticle;
    RopeParticle* end = hookLink->m_endParticle;
    Vec3 delta = {
        end->m_position.x - start->m_position.x,
        end->m_position.y - start->m_position.y,
        end->m_position.z - start->m_position.z
    };
    const float factor = 0.5f - _float178 /
        (delta.x * delta.x + delta.y * delta.y + delta.z * delta.z + _float178);
    Vec3 correction = { delta.x * factor, delta.y * factor, delta.z * factor };
    if (!start->m_eventFlag)
    {
        start->m_position.x += correction.x * hookWeight;
        start->m_position.y += correction.y * hookWeight;
        start->m_position.z += correction.z * hookWeight;
    }
    if (!end->m_eventFlag)
    {
        const float endWeight = 2.0f - hookWeight;
        end->m_position.x -= correction.x * endWeight;
        end->m_position.y -= correction.y * endWeight;
        end->m_position.z -= correction.z * endWeight;
    }

    for (std::vector<RopeLink*>::iterator it = m_ropeLinks.begin() + 2;
         it != m_ropeLinks.end() - 1; ++it)
    {
        start = (*it)->m_startParticle;
        end = (*it)->m_endParticle;
        delta.x = end->m_position.x - start->m_position.x;
        delta.y = end->m_position.y - start->m_position.y;
        delta.z = end->m_position.z - start->m_position.z;
        const float linkFactor = 0.5f - _float178 /
            (delta.x * delta.x + delta.y * delta.y + delta.z * delta.z + _float178);
        correction.x = delta.x * linkFactor;
        correction.y = delta.y * linkFactor;
        correction.z = delta.z * linkFactor;
        if (!start->m_eventFlag)
        {
            start->m_position.x += correction.x;
            start->m_position.y += correction.y;
            start->m_position.z += correction.z;
        }
        if (!end->m_eventFlag)
        {
            end->m_position.x -= correction.x;
            end->m_position.y -= correction.y;
            end->m_position.z -= correction.z;
        }
    }
#endif
}
// . The hook probes nine 5 cm offsets in shared-table order, accepts
// only a sufficiently upward-facing non-PCO/non-trigger root, and otherwise applies the same
// projection/damped reflection used for ordinary rope particles. Retail mutates `depth` only when
// a root exists (`handleHookCollision(++depth)`), so the depth-one friction gate keeps that quirk.
void GrapplingHookRope::handleHookCollision(int depth)
{
    if (depth > 3)
        return;

    RopeParticle& particle = m_particles.front();
    if (particle.m_eventFlag)
        return;

    Vec3 velocity = {
        particle.m_position.x - particle.m_previousPosition.x,
        particle.m_position.y - particle.m_previousPosition.y,
        particle.m_position.z - particle.m_previousPosition.z
    };
    IObject* hitObject = 0;
    Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
    Vec3 hitNormal = { 0.0f, 0.0f, 0.0f };
    int hitPart; // intersectLine output; neither shipped port initializes it before the call.
    ObjectFlagPredicator predicator(0x100u);

    bool hit = false;
    for (int direction = 0; direction <= 8; ++direction)
    {
        const Vec3& basis = kGrapplingHookDirections[direction];
#if DEDICATED && !defined(_MSC_VER)
        using namespace response_arithmetic;
        const Vector offset=times(load(basis),wide(.05f));
        stored(offset);
        Vec3 from=stored(plus(load(particle.m_previousPosition),offset));
#else
        Vec3 from = {
            particle.m_previousPosition.x + basis.x * 0.05f,
            particle.m_previousPosition.y + basis.y * 0.05f,
            particle.m_previousPosition.z + basis.z * 0.05f
        };
#endif
        if (objectManager->intersectLine(
                hitObject, hitPoint, hitNormal, hitPart,
                from, velocity, &predicator,
                true, false, true, false, CID_SoldierTemplate))
        {
            hit = true;
            break;
        }
    }
    if (!hit)
        return;

    IObject* root = getRootParent(hitObject);
    if (root &&
        root->getTemplate()->getClassID() != CID_PlayerControlObjectTemplate &&
        root->getTemplate()->getClassID() != CID_TriggerableTargetTemplate &&
        hitNormal.y > _float1CC)
    {
        particle.m_eventFlag = true;
        particle.m_previousPosition = hitPoint;
        particle.m_position = particle.m_previousPosition;
        hookRopeTo(&particle);
        pullBackRope();
        return;
    }

    const float surfaceOffset = hitPart == 1 ? 0.01f : 0.00001f;
#if DEDICATED && !defined(_MSC_VER)
    reflectRopeParticle(particle,hitPoint,hitNormal,velocity,surfaceOffset,_float19C);
#else
    hitPoint.x += hitNormal.x * surfaceOffset;
    hitPoint.y += hitNormal.y * surfaceOffset;
    hitPoint.z += hitNormal.z * surfaceOffset;

    const Vec3 savedPrevious = particle.m_previousPosition;
    particle.m_previousPosition.x = hitPoint.x - velocity.x;
    particle.m_previousPosition.y = hitPoint.y - velocity.y;
    particle.m_previousPosition.z = hitPoint.z - velocity.z;

    const float normalMotion =
        velocity.x * hitNormal.x +
        velocity.y * hitNormal.y +
        velocity.z * hitNormal.z;
    const Vec3 projectedPoint = {
        hitPoint.x - hitNormal.x * normalMotion,
        hitPoint.y - hitNormal.y * normalMotion,
        hitPoint.z - hitNormal.z * normalMotion
    };
    particle.m_position.x =
        projectedPoint.x + (projectedPoint.x - particle.m_previousPosition.x);
    particle.m_position.y =
        projectedPoint.y + (projectedPoint.y - particle.m_previousPosition.y);
    particle.m_position.z =
        projectedPoint.z + (projectedPoint.z - particle.m_previousPosition.z);
    particle.m_previousPosition = savedPrevious;

    velocity.x = particle.m_position.x - particle.m_previousPosition.x;
    velocity.y = particle.m_position.y - particle.m_previousPosition.y;
    velocity.z = particle.m_position.z - particle.m_previousPosition.z;
    particle.m_position.x = particle.m_previousPosition.x + velocity.x * _float19C;
    particle.m_position.y = particle.m_previousPosition.y + velocity.y * _float19C;
    particle.m_position.z = particle.m_previousPosition.z + velocity.z * _float19C;
#endif

    if (root)
        handleHookCollision(++depth);
    if (depth == 1)
    {
#if DEDICATED && !defined(_MSC_VER)
        applyRopeFriction(particle,hitNormal,m_kineticFriction,m_staticFriction,true);
#else
        velocity.x = particle.m_position.x - particle.m_previousPosition.x;
        velocity.y = particle.m_position.y - particle.m_previousPosition.y;
        velocity.z = particle.m_position.z - particle.m_previousPosition.z;
        const Vec3 friction = {
            velocity.x * m_kineticFriction,
            velocity.y * m_kineticFriction,
            velocity.z * m_kineticFriction
        };
        particle.m_position.x -= friction.x * hitNormal.y;
        particle.m_position.y -= friction.y * hitNormal.y;
        particle.m_position.z -= friction.z * hitNormal.y;

        velocity.x = particle.m_position.x - particle.m_previousPosition.x;
        velocity.y = particle.m_position.y - particle.m_previousPosition.y;
        velocity.z = particle.m_position.z - particle.m_previousPosition.z;
        if (velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z <
            m_staticFriction)
        {
            particle.m_position = particle.m_previousPosition;
        }
#endif
    }
}

// . Zero-motion particles do not raycast. A hit is projected onto the
// collision plane, reflected through that projection, damped, then recursively retested through
// depth four. Kinetic/static friction is applied only on return from the outermost call.
void GrapplingHookRope::handleParticleCollision(
    std::vector<RopeParticle>::iterator particle,
    int depth)
{
    if (particle->m_eventFlag || depth > 3)
        return;

    Vec3 velocity = {
        particle->m_position.x - particle->m_previousPosition.x,
        particle->m_position.y - particle->m_previousPosition.y,
        particle->m_position.z - particle->m_previousPosition.z
    };
    IObject* hitObject = 0;
    Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
    Vec3 hitNormal = { 0.0f, 0.0f, 0.0f };
    int hitPart; // intersectLine output; neither shipped port initializes it before the call.
    ObjectFlagPredicator predicator(0x100u);

#if DEDICATED && !defined(_MSC_VER)
    using namespace response_arithmetic;
    const Real speedSquared=squaredXYZ(load(velocity));
    if ((ordered(speedSquared,wide(0)) && speedSquared==wide(0)) ||
#else
    if (velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z == 0.0f ||
#endif
        !objectManager->intersectLine(
            hitObject, hitPoint, hitNormal, hitPart,
            particle->m_previousPosition, velocity, &predicator,
            true, false, true, false, CID_SoldierTemplate))
    {
        return;
    }

    const float surfaceOffset = hitPart == 1 ? 0.01f : 0.00001f;
#if DEDICATED && !defined(_MSC_VER)
    reflectRopeParticle(*particle,hitPoint,hitNormal,velocity,surfaceOffset,_float19C);
#else
    hitPoint.x += hitNormal.x * surfaceOffset;
    hitPoint.y += hitNormal.y * surfaceOffset;
    hitPoint.z += hitNormal.z * surfaceOffset;

    const Vec3 savedPrevious = particle->m_previousPosition;
    particle->m_previousPosition.x = hitPoint.x - velocity.x;
    particle->m_previousPosition.y = hitPoint.y - velocity.y;
    particle->m_previousPosition.z = hitPoint.z - velocity.z;

    const float normalMotion =
        velocity.x * hitNormal.x +
        velocity.y * hitNormal.y +
        velocity.z * hitNormal.z;
    const Vec3 projectedPoint = {
        hitPoint.x - hitNormal.x * normalMotion,
        hitPoint.y - hitNormal.y * normalMotion,
        hitPoint.z - hitNormal.z * normalMotion
    };
    particle->m_position.x =
        projectedPoint.x + (projectedPoint.x - particle->m_previousPosition.x);
    particle->m_position.y =
        projectedPoint.y + (projectedPoint.y - particle->m_previousPosition.y);
    particle->m_position.z =
        projectedPoint.z + (projectedPoint.z - particle->m_previousPosition.z);
    particle->m_previousPosition = savedPrevious;

    velocity.x = particle->m_position.x - particle->m_previousPosition.x;
    velocity.y = particle->m_position.y - particle->m_previousPosition.y;
    velocity.z = particle->m_position.z - particle->m_previousPosition.z;
    particle->m_position.x = particle->m_previousPosition.x + velocity.x * _float19C;
    particle->m_position.y = particle->m_previousPosition.y + velocity.y * _float19C;
    particle->m_position.z = particle->m_previousPosition.z + velocity.z * _float19C;
#endif

    const int nextDepth = depth + 1;
    handleParticleCollision(particle, nextDepth);
    if (nextDepth == 1)
    {
#if DEDICATED && !defined(_MSC_VER)
        applyRopeFriction(*particle,hitNormal,m_kineticFriction,m_staticFriction,false);
#else
        velocity.x = particle->m_position.x - particle->m_previousPosition.x;
        velocity.y = particle->m_position.y - particle->m_previousPosition.y;
        velocity.z = particle->m_position.z - particle->m_previousPosition.z;
        const Vec3 friction = {
            velocity.x * m_kineticFriction,
            velocity.y * m_kineticFriction,
            velocity.z * m_kineticFriction
        };
        particle->m_position.x -= friction.x * hitNormal.y;
        particle->m_position.y -= friction.y * hitNormal.y;
        particle->m_position.z -= friction.z * hitNormal.y;

        velocity.x = particle->m_position.x - particle->m_previousPosition.x;
        velocity.y = particle->m_position.y - particle->m_previousPosition.y;
        velocity.z = particle->m_position.z - particle->m_previousPosition.z;
        if (velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z <
            m_staticFriction)
        {
            particle->m_position = particle->m_previousPosition;
        }
#endif
    }
}

// . Interior links sweep both directions at t=1.0..0.0 in fifths,
// rewind free endpoints to the first safe sample, and accumulate low-motion contact time. The
// first template to enter this routine supplies both cached thresholds, as in retail.
void GrapplingHookRope::handleLinkCollision()
{
    static const float lowMotionThreshold = m_ropeTemplate->m_linkAttachMovement;
    static const float hookDelay = m_ropeTemplate->m_linkAttachTime;

    for (std::vector<RopeLink*>::iterator linkIt = m_ropeLinks.begin() + 1;
         linkIt != m_ropeLinks.end() - 1; ++linkIt)
    {
        RopeLink* link = *linkIt;
        RopeParticle* start = link->m_startParticle;
        RopeParticle* end = link->m_endParticle;
        bool startSlow = false;
        bool endSlow = false;

        if (!start->m_eventFlag || !end->m_eventFlag)
        {
            IObject* forwardHit = 0;
            IObject* backwardHit = 0;
            IObject* selectedHit = 0;
            int sampleIndex = 5;
            ObjectFlagPredicator predicator(0x100u);
            Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
            Vec3 forwardNormal = { 0.0f, 0.0f, 0.0f };
            Vec3 backwardNormal = { 0.0f, 0.0f, 0.0f };
            Vec3 combinedNormal = { 0.0f, 0.0f, 0.0f };
            int hitPart; // shared output in both directional probes; uninitialized in retail.

            const Vec3 startVelocity = {
                start->m_position.x - start->m_previousPosition.x,
                start->m_position.y - start->m_previousPosition.y,
                start->m_position.z - start->m_previousPosition.z
            };
            const Vec3 endVelocity = {
                end->m_position.x - end->m_previousPosition.x,
                end->m_position.y - end->m_previousPosition.y,
                end->m_position.z - end->m_previousPosition.z
            };
            Vec3 startSample = { 0.0f, 0.0f, 0.0f };
            Vec3 endSample = { 0.0f, 0.0f, 0.0f };

            for (;;)
            {
#if DEDICATED && !defined(_MSC_VER)
                // ELF 0817968A..08179731 reloads the link and both particles
                // after each pair of collision callbacks.
                link=*linkIt;start=link->m_startParticle;end=link->m_endParticle;
                Vec3 forwardDirection,backwardDirection;
                rope_collision_arithmetic::samples(start->m_previousPosition,startVelocity,
                    end->m_previousPosition,endVelocity,sampleIndex,startSample,endSample,forwardDirection,backwardDirection);
#else
                const float time = static_cast<float>(sampleIndex) / 5.0f;
                startSample.x = start->m_previousPosition.x + startVelocity.x * time;
                startSample.y = start->m_previousPosition.y + startVelocity.y * time;
                startSample.z = start->m_previousPosition.z + startVelocity.z * time;
                endSample.x = end->m_previousPosition.x + endVelocity.x * time;
                endSample.y = end->m_previousPosition.y + endVelocity.y * time;
                endSample.z = end->m_previousPosition.z + endVelocity.z * time;

                const Vec3 forwardDirection = {
                    endSample.x - startSample.x,
                    endSample.y - startSample.y,
                    endSample.z - startSample.z
                };
                const Vec3 backwardDirection = {
                    startSample.x - endSample.x,
                    startSample.y - endSample.y,
                    startSample.z - endSample.z
                };
#endif
                const bool forwardCollision = objectManager->intersectLine(
                    forwardHit, hitPoint, forwardNormal, hitPart,
                    startSample, forwardDirection, &predicator,
                    true, false, false, false, CID_SoldierTemplate);
                const bool backwardCollision = objectManager->intersectLine(
                    backwardHit, hitPoint, backwardNormal, hitPart,
                    endSample, backwardDirection, &predicator,
                    true, false, false, false, CID_SoldierTemplate);
                if (!forwardCollision && !backwardCollision)
                    break;
                if (sampleIndex == 0)
                    break;

#if DEDICATED && !defined(_MSC_VER)
                combinedNormal=rope_collision_arithmetic::normalSum(backwardNormal,forwardNormal);
#else
                combinedNormal.x = forwardNormal.x + backwardNormal.x;
                combinedNormal.y = forwardNormal.y + backwardNormal.y;
                combinedNormal.z = forwardNormal.z + backwardNormal.z;
                normalizeRopeVector(combinedNormal);
#endif
                selectedHit = forwardCollision ? forwardHit : backwardHit;
                --sampleIndex;
            }

#if DEDICATED && !defined(_MSC_VER)
            link=*linkIt;start=link->m_startParticle;end=link->m_endParticle;
#endif
            if (sampleIndex != 5)
            {
                if (!start->m_eventFlag)
                {
#if DEDICATED && !defined(_MSC_VER)
                    start->m_position=rope_collision_arithmetic::offset(startSample,combinedNormal);
#else
                    start->m_position.x = startSample.x + combinedNormal.x * 0.0001f;
                    start->m_position.y = startSample.y + combinedNormal.y * 0.0001f;
                    start->m_position.z = startSample.z + combinedNormal.z * 0.0001f;
#endif
                }
                if (!end->m_eventFlag)
                {
#if DEDICATED && !defined(_MSC_VER)
                    end->m_position=rope_collision_arithmetic::offset(endSample,combinedNormal);
#else
                    end->m_position.x = endSample.x + combinedNormal.x * 0.0001f;
                    end->m_position.y = endSample.y + combinedNormal.y * 0.0001f;
                    end->m_position.z = endSample.z + combinedNormal.z * 0.0001f;
#endif
                }

                if (!_byte1C8)
                {
                    IObject* root = getRootParent(selectedHit);
                    if (root->getTemplate()->getClassID() != CID_PlayerControlObjectTemplate &&
                        root->getTemplate()->getClassID() != CID_TriggerableTargetTemplate)
                    {
#if DEDICATED && !defined(_MSC_VER)
                        // ELF 08179B8E: class callbacks precede fresh particle loads.
                        link=*linkIt;start=link->m_startParticle;end=link->m_endParticle;
                        const auto startSquared=rope_collision_arithmetic::startSquared(start->m_position,start->m_previousPosition);
#else
                        const Vec3 currentStartVelocity = {
                            start->m_position.x - start->m_previousPosition.x,
                            start->m_position.y - start->m_previousPosition.y,
                            start->m_position.z - start->m_previousPosition.z
                        };
#endif
                        const Vec3 currentEndVelocity = {
                            end->m_position.x - end->m_previousPosition.x,
                            end->m_position.y - end->m_previousPosition.y,
                            end->m_position.z - end->m_previousPosition.z
                        };
#if DEDICATED && !defined(_MSC_VER)
                        if (bf2x87::greater(bf2x87::wide(lowMotionThreshold),startSquared))
#else
                        if (currentStartVelocity.x * currentStartVelocity.x +
                            currentStartVelocity.y * currentStartVelocity.y +
                            currentStartVelocity.z * currentStartVelocity.z < lowMotionThreshold)
#endif
                        {
#if DEDICATED && !defined(_MSC_VER)
                            start->_state24=bf2x87::store(bf2x87::add(bf2x87::wide(m_deltaTime),bf2x87::wide(start->_state24)));
#else
                            start->_state24 += m_deltaTime;
#endif
                            startSlow = true;
                        }
#if DEDICATED && !defined(_MSC_VER)
                        if (bf2x87::greater(bf2x87::wide(lowMotionThreshold),rope_collision_arithmetic::endSquared(currentEndVelocity)))
#else
                        if (currentEndVelocity.x * currentEndVelocity.x +
                            currentEndVelocity.y * currentEndVelocity.y +
                            currentEndVelocity.z * currentEndVelocity.z < lowMotionThreshold)
#endif
                        {
#if DEDICATED && !defined(_MSC_VER)
                            end->_state24=bf2x87::store(bf2x87::add(bf2x87::wide(m_deltaTime),bf2x87::wide(end->_state24)));
#else
                            end->_state24 += m_deltaTime;
#endif
                            endSlow = true;
                        }
#if DEDICATED && !defined(_MSC_VER)
                        const auto delay=bf2x87::wide(hookDelay);
                        if(bf2x87::quietGreater(bf2x87::wide(start->_state24),delay) ||
                           bf2x87::quietGreater(bf2x87::wide(end->_state24),delay))
#else
                        if (start->_state24 > hookDelay || end->_state24 > hookDelay)
#endif
                        {
                            start->m_eventFlag = true;
                            end->m_eventFlag = true;
                            hookRopeTo(start);
#if DEDICATED && !defined(_MSC_VER)
                            m_hookPosition=(*linkIt)->getMidpoint();
#else
                            m_hookPosition = link->getMidpoint();
#endif
                            pullBackRope();
                        }
                    }
                }
            }

#if DEDICATED && !defined(_MSC_VER)
            link=*linkIt;start=link->m_startParticle;end=link->m_endParticle;
#endif
            if (!startSlow)
            {
                if (start->_byte28)
                    start->_state24 = 0.0f;
                else
                    start->_byte28 = true;
            }
            if (!endSlow)
            {
                if (end->_byte28)
                    end->_state24 = 0.0f;
                else
                    end->_byte28 = true;
            }
        }
    }
}
// . This one routine owns rope expiry, sleep detection, the fixed-step accumulator,
// local-owner update broadcasts, and the short post-create cooldown. All first-template statics,
// strict comparisons, and the one-frame-at-a-time event cadence are retained.
void GrapplingHookRope::handleTimers(float deltaTime)
{
    m_deltaTime = deltaTime;
    m_timeAwake += deltaTime;
    m_frameAccumulator += deltaTime;

    if (gameLogic->isServer())
    {
        static const float maximumUnusedLifetime = m_ropeTemplate->m_ropeUnusedLifetime;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 08179E1E..08179E31: JB also takes the unused-lifetime arm unordered.
        if (!bf2x87::greaterEqual(bf2x87::wide(m_unusedLifetime), bf2x87::wide(maximumUnusedLifetime)))
#else
        if (m_unusedLifetime < maximumUnusedLifetime)
#endif
        {
            if (m_riderCount)
                m_unusedLifetime = 0.0f;
            else
                m_unusedLifetime += m_deltaTime;
        }
        else if (m_riderCount <= 0)
        {
            objectManager->destroyObject(this);
            m_unusedLifetime = 0.0f;
        }
    }

    if (m_awake && m_timeAwake > 1.5f)
    {
        bool particlesAtRest = true;
        for (std::vector<RopeParticle>::iterator it = m_particles.begin() + 1;
             it != m_particles.end(); ++it)
        {
#if DEDICATED && !defined(_MSC_VER)
            using namespace response_arithmetic;
            const Vector delta = difference(it->m_position,it->m_previousPosition);
            stored(delta);
            if (greater(squaredXYZ(delta),wide(0.000002f)))
#else
            const float dx = it->m_position.x - it->m_previousPosition.x;
            const float dy = it->m_position.y - it->m_previousPosition.y;
            const float dz = it->m_position.z - it->m_previousPosition.z;
            if (dx * dx + dy * dy + dz * dz > 0.000002f)
#endif
            {
                particlesAtRest = false;
                break;
            }
        }
        if (particlesAtRest)
        {
            m_awake = false;
            _byte204 = true;
            m_hookedAwakeTime = _float1F8;
        }
    }

    if (_byte1C8 && m_awake)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 08179F25..08179F43: compare the live sum after saving its float copy.
        const bf2x87::Real next = bf2x87::add(bf2x87::wide(m_hookedAwakeTime),bf2x87::wide(m_deltaTime));
        m_hookedAwakeTime = bf2x87::store(next);
        if (bf2x87::greater(next,bf2x87::wide(_float1F8)))
#else
        m_hookedAwakeTime += m_deltaTime;
        if (m_hookedAwakeTime > _float1F8)
#endif
        {
            m_awake = false;
            _byte204 = true;
        }
    }

    IPlayer* owner = playerManager->getPlayerFromId(m_ownerPlayerId);
    if (owner && owner == playerManager->getLocalHumanPlayer())
    {
        if (m_awake)
            m_updateEventAccumulator += m_deltaTime;

        if (m_updateEventAccumulator >= m_updateEventInterval || _byte204)
        {
            _byte204 = false;
            m_updateEventAccumulator -= m_updateEventInterval;
            const unsigned short ropeId = static_cast<unsigned short>(m_networkableId);
            unsigned int index = 0;
            for (std::vector<RopeParticle>::iterator it = m_particles.begin();
#if DEDICATED && !defined(_MSC_VER)
                 static_cast<int>(index) < _dword16C; ++it, ++index)
#else
                 it != m_particles.end(); ++it, ++index)
#endif
            {
                GrapplingHookUpdateEvent* event = new GrapplingHookUpdateEvent;
                event->m_ropeNetId = ropeId;
                event->m_segmentIndex = static_cast<unsigned char>(index);
                event->m_start = it->m_position;
                event->m_end = it->m_previousPosition;
                event->m_flag28 = it->m_eventFlag;
                game->sendGameEventToAllPlaying(event);
            }
        }
    }

    if (_float1C0 > 0.0f)
        _float1C0 -= m_deltaTime;
}

// . The first collision pins the hook, advances the next update event
// by 0.15 seconds, and performs the one-shot sound/server-script notification. The shipped ports
// differ in the raw ISound playAt slot (ELF +0x18, PE +0x1C); the typed interface preserves that
// source call without baking either ABI into this object.
void GrapplingHookRope::hookRopeTo(RopeParticle* particle)
{
    if (_byte1C8)
        return;

    _byte1C8 = true;
    m_hookParticle = particle;
    m_hookPosition = particle->m_position;
    m_updateEventAccumulator = m_updateEventInterval - 0.15f;
    m_timeAwake = 0.0f;

    if (_byte20D)
    {
        _byte20D = false;
        _float1C0 = 0.8f;
        if (_byte20C)
            _float1C0 = 0.25f;

        ISound* sound = static_cast<ISound*>(
            g_bfSound->getSound(std::string("S_GrapplingHookAttached")));
        if (sound)
            sound->playAt(m_hookPosition);

        if (gameLogic->isServer())
        {
            IPlayer* player = playerManager->getPlayerFromId(m_ownerPlayerId);
            python::PyRef args = python::buildArgs(player);
            python::pythonHost()->handleEvent(static_cast<ScriptEvent>(8), args.get());
        }
    }
}

// . Hex-Rays invents a float* return from a scratch register, while the callers use
// no result, so the source return remains [INFERRED] void. Retail walks from the hooked particle
// toward the final particle, stopping at the private marker, and applies a 0.08 pull impulse.
void GrapplingHookRope::pullBackRope()
{
    if (!m_hookParticle || !_byte20C)
        return;

#if DEDICATED && !defined(_MSC_VER)
    using namespace response_arithmetic;
    using rope_pull_arithmetic::normalized;
    Vec3 pull=normalized(difference(m_creationPosition,m_hookPosition),false);
    pull=normalized({add(wide(pull.x),wide(0)),add(wide(pull.y),wide(1)),
        add(wide(pull.z),wide(0))},true);
#else
    Vec3 pull = {
        m_creationPosition.x - m_hookPosition.x,
        m_creationPosition.y - m_hookPosition.y,
        m_creationPosition.z - m_hookPosition.z
    };
    normalizeRopeVector(pull);
    pull.y += 1.0f;
    normalizeRopeVector(pull);
#endif

    RopeParticle* particle = m_hookParticle;
    while (particle != &m_particles.back() && particle != _particle1C4)
    {
        RopeParticle* next = particle + 1;
#if DEDICATED && !defined(_MSC_VER)
        next->m_position=stored(load(next->m_previousPosition)); // ELF 0817A504 / 0817A509 / 0817A50E
#else
        next->m_position = next->m_previousPosition;
#endif

#if DEDICATED && !defined(_MSC_VER)
        const Vec3 segment=normalized(difference(next->m_previousPosition,particle->m_position),true);
        particle=next;
        rope_pull_arithmetic::addForce(particle->m_force,segment,pull);
#else
        Vec3 segment = {
            next->m_previousPosition.x - particle->m_position.x,
            next->m_previousPosition.y - particle->m_position.y,
            next->m_previousPosition.z - particle->m_position.z
        };
        normalizeRopeVector(segment);

        particle = next;
        particle->m_force.x += (segment.x + pull.x) * 0.08f;
        particle->m_force.y += (segment.y + pull.y) * 0.08f;
        particle->m_force.z += (segment.z + pull.z) * 0.08f;
#endif
    }

    _byte20C = false;
}

// . The first rope template to reach this method supplies the process-wide slope
// threshold, matching retail's function-static initialization quirk.
void GrapplingHookRope::setClimbablePartsOfRope()
{
    static const float maxVerticalComponent = m_ropeTemplate->m_climbableAngle;
    const float epsilon = 1.1920929e-7f;
    for (std::vector<RopeLink*>::iterator it = m_ropeLinks.begin();
         it != m_ropeLinks.end(); ++it)
    {
        RopeLink* link = *it;
        const Vec3& start = link->m_startParticle->m_position;
        const Vec3& end = link->m_endParticle->m_position;
#if DEDICATED && !defined(_MSC_VER)
        const float normalizedY=traversal_arithmetic::normalisedDifference(end,start,false,false).y; // ELF SQRTF 0817A8DB
#else
        const float dx = end.x - start.x;
        float normalizedY = end.y - start.y;
        const float dz = end.z - start.z;
        const float lengthSquared = dx * dx + normalizedY * normalizedY + dz * dz;
        if (std::fabs(lengthSquared - 1.0f) >= epsilon)
        {
            if (std::fabs(lengthSquared) >= epsilon)
                normalizedY *= 1.0f / std::sqrt(lengthSquared);
            else
                normalizedY = 0.0f;
        }
#endif

        if (normalizedY > maxVerticalComponent)
            link->m_climbDirection = 1;
        else if (normalizedY < -maxVerticalComponent)
            link->m_climbDirection = -1;
        else
            link->m_climbDirection = 0;
    }
}

// . The endpoint links terminate every same-direction run, so retail performs no
// explicit bounds check while stepping by -1 or +1.
int GrapplingHookRope::findUnclimbableIndexFromLink(
    std::vector<RopeLink*>::iterator link,
    int direction)
{
    int index = 0;
    std::vector<RopeLink*>::iterator walk = link;
    if (direction)
    {
        do
        {
            ++index;
            walk += direction;
        }
        while ((*walk)->m_climbDirection == (*link)->m_climbDirection);
    }
    return index;
}

// . Search the current same-direction run for a midpoint whose relative height is
// inside the inclusive range. A zero direction or crossing the run boundary yields -1.
int GrapplingHookRope::findLinkIndexWithinHeightRange(
    std::vector<RopeLink*>::iterator link,
    int direction,
    float height,
    float minimum,
    float maximum)
{
    int index = 0;
    std::vector<RopeLink*>::iterator walk = link;
    const int climbDirection = (*link)->m_climbDirection;
    if (!direction)
        return -1;

    for (;;)
    {
        const Vec3 midpoint = (*walk)->getMidpoint();
#if DEDICATED && !defined(_MSC_VER)
        if (rope_force_arithmetic::heightInRange(midpoint.y,height,minimum,maximum))
#else
        const float relativeHeight = midpoint.y - height;
        if (relativeHeight >= minimum && relativeHeight <= maximum)
#endif
            return index;

        ++index;
        walk += direction;
        if ((*walk)->m_climbDirection != climbDirection)
            return -1;
    }
}

// . Samples are taken from t=0 while t<=1 in 0.05 increments. At each,
// retail probes the zero vector followed by the eight horizontal compass directions from the
// shared wire direction table (PE 0x830240) and accumulates the negated first hit normal. If none
// hit, the launch direction supplies the fallback yaw.
RopeAngleScalar GrapplingHookRope::findAttachAngle(int segmentIndex)
{
    RopeLink* link = m_ropeLinks[segmentIndex];
    const Vec3& start = link->m_startParticle->m_position;
    const Vec3& end = link->m_endParticle->m_position;
    const Vec3 segment = {
        end.x - start.x,
        end.y - start.y,
        end.z - start.z
    };

    ObjectFlagPredicator predicator(0x100u);
    IObject* hitObject = 0;
    Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
    Vec3 hitNormal = { 0.0f, 0.0f, 0.0f };
    int hitPart = 0;
    Vec3 accumulatedNormal = { 0.0f, 0.0f, 0.0f };

#if DEDICATED && !defined(_MSC_VER)
    for(float t=0,nextT=0;t<=1;t=nextT)
#else
    for (float t = 0.0f; t <= 1.0f; t += 0.05f)
#endif
    {
#if DEDICATED && !defined(_MSC_VER)
        using namespace bf2x87;
        const Vec3& sampleStart=link->m_startParticle->m_position; // ELF 0817B210: reload after callbacks.
        const Vec3 sample={store(add(mul(wide(segment.x),wide(t)),wide(sampleStart.x))),
            store(add(mul(wide(segment.y),wide(t)),wide(sampleStart.y))),
            store(add(mul(wide(segment.z),wide(t)),wide(sampleStart.z)))};
        nextT=store(add(wide(t),wide(0.05f)));
#else
        const Vec3 sample = {
            start.x + segment.x * t,
            start.y + segment.y * t,
            start.z + segment.z * t
        };
#endif
        for (int direction = 0; direction < 9; ++direction)
        {
            if (objectManager->intersectLine(
                    hitObject, hitPoint, hitNormal, hitPart,
                    sample, kGrapplingHookDirections[direction], &predicator,
                    false, false, false, true, 0))
            {
#if DEDICATED && !defined(_MSC_VER)
                accumulatedNormal={store(add(-wide(hitNormal.x),wide(accumulatedNormal.x))),
                    store(add(-wide(hitNormal.y),wide(accumulatedNormal.y))),
                    store(add(-wide(hitNormal.z),wide(accumulatedNormal.z)))};
#else
                accumulatedNormal.x -= hitNormal.x;
                accumulatedNormal.y -= hitNormal.y;
                accumulatedNormal.z -= hitNormal.z;
#endif
                break;
            }
        }
    }

#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const Real x=wide(accumulatedNormal.x),y=wide(accumulatedNormal.y),z=wide(accumulatedNormal.z);
    if(add(add(mul(x,x),mul(y,y)),mul(z,z))==wide(0))
#else
    if (accumulatedNormal.x * accumulatedNormal.x +
        accumulatedNormal.y * accumulatedNormal.y +
        accumulatedNormal.z * accumulatedNormal.z == 0.0f)
#endif
    {
        accumulatedNormal.x = m_creationDirection.x;
        accumulatedNormal.y = m_creationDirection.y;
        accumulatedNormal.z = m_creationDirection.z;
    }
#if DEDICATED && !defined(_MSC_VER)
    return library_site_arithmetic::ropeYaw(library_site_arithmetic::ropeHorizontal(accumulatedNormal));
#else
    accumulatedNormal.y = 0.0f;
    normalizeRopeVector(accumulatedNormal);

    float horizontalX = accumulatedNormal.x;
    if (horizontalX < -1.0f)
        horizontalX = -1.0f;
    else if (horizontalX > 1.0f)
        horizontalX = 1.0f;

    const float angle = std::asin(horizontalX) * 57.295776f;
    if (accumulatedNormal.z < 0.0f)
        return 180.0f - angle;
    return angle;
#endif
}

// . Each tuning value is a function-local static initialized from the
// first rope template that reaches the function. That surprising cross-template cache is shipped
// behavior. Both impulse passes affect particles [0, m_dword170) and attenuate before applying.
void GrapplingHookRope::throwRope()
{
    static float firstForce = m_ropeTemplate->m_throwStrength;
    static float firstVerticalBias = m_ropeTemplate->m_upThrowBoost;
    static float firstAttenuation = m_ropeTemplate->m_degradeThrowStrength;

    Vec3 direction = m_creationDirection;
#if DEDICATED && !defined(_MSC_VER)
    using namespace rope_force_arithmetic;
    direction.y=throwY(direction.y,firstVerticalBias);
    Real impulse=mul(mul(wide(firstForce),wide(550)),wide(m_creationScalar));
#else
    direction.y += std::fabs(direction.y) * firstVerticalBias;
    float impulse = firstForce * 550.0f * m_creationScalar;
#endif
    for (std::vector<RopeParticle>::iterator it = m_particles.begin();
         it != m_particles.begin() + _dword170; ++it)
    {
#if DEDICATED && !defined(_MSC_VER)
        impulse=mul(impulse,wide(firstAttenuation));
        addImpulse(it->m_force,direction,impulse);
#else
        impulse *= firstAttenuation;
        it->m_force.x += direction.x * impulse;
        it->m_force.y += direction.y * impulse;
        it->m_force.z += direction.z * impulse;
#endif
    }

    static float secondForce = m_ropeTemplate->m_throwStrength2;
    static float secondVerticalBias = m_ropeTemplate->m_upThrowBoost2;
    static float secondAttenuation = m_ropeTemplate->m_degradeThrowStrength2;

    direction = m_creationDirection;
#if DEDICATED && !defined(_MSC_VER)
    direction.y=throwY(direction.y,secondVerticalBias);
    impulse=mul(mul(wide(550),wide(secondForce)),wide(m_creationScalar));
#else
    direction.y += std::fabs(direction.y) * secondVerticalBias;
    impulse = 550.0f * secondForce * m_creationScalar;
#endif
    for (std::vector<RopeParticle>::iterator it = m_particles.begin();
         it != m_particles.begin() + _dword170; ++it)
    {
#if DEDICATED && !defined(_MSC_VER)
        impulse=mul(impulse,wide(secondAttenuation));
        addImpulse(it->m_force,direction,impulse);
#else
        impulse *= secondAttenuation;
        it->m_force.x += direction.x * impulse;
        it->m_force.y += direction.y * impulse;
        it->m_force.z += direction.z * impulse;
#endif
    }
}

// . The last particle down through index four receives an attenuated
// impulse; index three is the exclusive stop. The first particle is then pinned with -0.4 on Y.
void GrapplingHookRope::dropRope()
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace rope_force_arithmetic;
    Real impulse=wide(m_ropeTemplate->m_dropStrength);
#else
    float impulse = m_ropeTemplate->m_dropStrength;
#endif
    static float verticalBias = m_ropeTemplate->m_upDropBoost;
    static float attenuation = m_ropeTemplate->m_degradeDropStrength;

#if DEDICATED && !defined(_MSC_VER)
    m_creationDirection.y=dropY(m_creationDirection.y,verticalBias);
#else
    m_creationDirection.y = m_creationDirection.y * 0.1f + verticalBias;
#endif
    for (std::vector<RopeParticle>::iterator it = m_particles.end() - 1;
         it != m_particles.begin() + 3; --it)
    {
#if DEDICATED && !defined(_MSC_VER)
        impulse=mul(impulse,wide(attenuation));
        addImpulse(it->m_force,m_creationDirection,impulse);
#else
        impulse *= attenuation;
        it->m_force.x += m_creationDirection.x * impulse;
        it->m_force.y += m_creationDirection.y * impulse;
        it->m_force.z += m_creationDirection.z * impulse;
#endif
    }

    m_particles.front().m_force.x = 0.0f;
    m_particles.front().m_force.y = -0.4f;
    m_particles.front().m_force.z = 0.0f;
    _byte20C = false;
}
// . This is a sparse wire-frame volume test: nine vertical rays from
// radius-offset origins, then nine radial rays at each of five height slices. The shared direction
// entries are used verbatim rather than normalized.
bool GrapplingHookRope::wireBoxCheckForCollision(
    const Vec3& position,
    const float& radius,
    const float& up)
{
    IObject* hitObject = 0;
    Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
    Vec3 hitNormal = { 0.0f, 0.0f, 0.0f };
    int hitPart; // intersectLine output; neither shipped port initializes it before the call.
    ObjectFlagPredicator predicator(0x100u);

    const Vec3 vertical = { 0.0f, up, 0.0f };
    for (int directionIndex = 0; directionIndex <= 8; ++directionIndex)
    {
        const Vec3& basis = kGrapplingHookDirections[directionIndex];
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 from=wire_box_arithmetic::origin(position,basis,radius);
#else
        const Vec3 from = {
            position.x + basis.x * radius,
            position.y + basis.y * radius,
            position.z + basis.z * radius
        };
#endif
        if (objectManager->intersectLine(
                hitObject, hitPoint, hitNormal, hitPart,
                from, vertical, &predicator,
                false, false, true, true, 0))
        {
            return true;
        }
    }

    for (int heightIndex = 0; heightIndex <= 4; ++heightIndex)
    {
        const Vec3 from = {
            position.x,
#if DEDICATED && !defined(_MSC_VER)
            wire_box_arithmetic::height(position.y,heightIndex,up),
#else
            position.y + static_cast<float>(heightIndex) * 0.25f * up,
#endif
            position.z
        };
        for (int directionIndex = 0; directionIndex <= 8; ++directionIndex)
        {
            const Vec3& basis = kGrapplingHookDirections[directionIndex];
            const Vec3 direction = {
                basis.x * radius,
                basis.y * radius,
                basis.z * radius
            };
            if (objectManager->intersectLine(
                    hitObject, hitPoint, hitNormal, hitPart,
                    from, direction, &predicator,
                    false, false, true, true, 0))
            {
                return true;
            }
        }
    }
    return false;
}

// . Retail accepts the first clear candidate. The first pass searches
// two upward shelves and requires an upward-facing floor; the fallback pass searches three shelves
// without that floor requirement. Both passes preserve the zero direction at table index zero,
// require unobstructed sight from both link endpoints, reject the sparse wire box, then exclude a
// Ladder within 0.6 metres in X/Z (the shipped Y subtraction is candidate.y-candidate.y).
Vec3 GrapplingHookRope::getDismountPosition(
    const Vec3& current,
    const Vec3& fallback,
    const RopeLink& link)
{
#if DEDICATED && !defined(_MSC_VER)
#include "RopeDismount.inl"
#else
    static const float radius = m_ropeTemplate->m_dismountCheckOffset;
    static const float up = m_ropeTemplate->m_minYNormal;

    Vec3 result = fallback;
    IObject* hitObject = 0;
    Vec3 hitPoint = { 0.0f, 0.0f, 0.0f };
    Vec3 hitNormal = { 0.0f, 0.0f, 0.0f };
    int hitPart; // intersectLine output; neither shipped port initializes it before the call.
    ObjectFlagPredicator predicator(0x100u);
    Vec3 shelf = current;

    for (int heightIndex = 0; heightIndex <= 1; ++heightIndex)
    {
        const Vec3 shelfStep = {
            0.0f, static_cast<float>(heightIndex) * 0.5f, 0.0f
        };
        if (objectManager->intersectLine(
                hitObject, hitPoint, hitNormal, hitPart,
                shelf, shelfStep, &predicator,
                false, false, true, true, 0))
        {
            break;
        }
        shelf.x += shelfStep.x;
        shelf.y += shelfStep.y;
        shelf.z += shelfStep.z;

        const Vec3 floorProbe = {
            0.0f, -static_cast<float>(heightIndex) - 1.0f, 0.0f
        };
        for (int radiusIndex = 0; radiusIndex <= 5; ++radiusIndex)
        {
#if !DEDICATED || defined(_MSC_VER)
            const float scale = radius * static_cast<float>(radiusIndex + 1);
#endif
            for (int directionIndex = 0; directionIndex <= 16; ++directionIndex)
            {
                const Vec3& basis = kGrapplingHookDirections[directionIndex];
#if DEDICATED && !defined(_MSC_VER)
                // ELF 0817BCC0..0817BD3E / 0817BEFC..0817BF76: basis * radius, then count.
                using namespace response_arithmetic;
                const Vector base=times(load(basis),wide(radius)); stored(base);
                const Vec3 direction=stored(times(base,add(wide(static_cast<float>(radiusIndex)),wide(1))));
#else
                const Vec3 direction = {
                    basis.x * scale,
                    basis.y * scale,
                    basis.z * scale
                };
#endif
                if (objectManager->intersectLine(
                        hitObject, hitPoint, hitNormal, hitPart,
                        shelf, direction, &predicator,
                        false, false, true, true, 0))
                {
                    continue;
                }

                Vec3 candidate = {
                    shelf.x + direction.x,
                    shelf.y + direction.y,
                    shelf.z + direction.z
                };
                if (!objectManager->intersectLine(
                        hitObject, hitPoint, hitNormal, hitPart,
                        candidate, floorProbe, &predicator,
                        false, false, true, true, 0) ||
#if DEDICATED && !defined(_MSC_VER)
                    !bf2x87::greater(bf2x87::wide(hitNormal.y),bf2x87::wide(up)))
#else
                    hitNormal.y <= up)
#endif
                {
                    continue;
                }

#if DEDICATED && !defined(_MSC_VER)
                // ELF 0817C01F..0817C0DD / 0817C516..0817C5D4: live candidate sums.
                const Vector liveCandidate=plus(load(shelf),load(direction));
                const Vec3 fromStart=stored(minus(liveCandidate,load(link.m_startParticle->m_position)));
                const Vec3 fromEnd=stored(minus(liveCandidate,load(link.m_endParticle->m_position)));
#else
                const Vec3 fromStart = {
                    candidate.x - link.m_startParticle->m_position.x,
                    candidate.y - link.m_startParticle->m_position.y,
                    candidate.z - link.m_startParticle->m_position.z
                };
                const Vec3 fromEnd = {
                    candidate.x - link.m_endParticle->m_position.x,
                    candidate.y - link.m_endParticle->m_position.y,
                    candidate.z - link.m_endParticle->m_position.z
                };
#endif
                if (objectManager->intersectLine(
                        hitObject, hitPoint, hitNormal, hitPart,
                        link.m_startParticle->m_position, fromStart, &predicator,
                        false, false, true, true, 0) ||
                    objectManager->intersectLine(
                        hitObject, hitPoint, hitNormal, hitPart,
                        link.m_endParticle->m_position, fromEnd, &predicator,
                        false, false, true, true, 0) ||
                    wireBoxCheckForCollision(candidate,
#if DEDICATED && !defined(_MSC_VER)
                        0.3f,1.5f) // ELF 08987A1C/08987A20, not the template search offsets.
#else
                        radius, up)
#endif
                    )
                {
                    continue;
                }

                std::vector<IObject*> objects;
                objectManager->getNoCollisionObjectsFromGrid(
                    candidate, 0.6f, objects, &predicator);
                bool besideLadder = false;
                for (std::vector<IObject*>::iterator objectIt = objects.begin();
                     objectIt != objects.end(); ++objectIt)
                {
                    if ((*objectIt)->getTemplate()->getClassID() != CID_LadderTemplate)
                        continue;
                    const Vec3& ladderPosition = (*objectIt)->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
                    // ELF 0817C388..0817C43D / 0817C865..0817C91A.
                    const Vector current=plus(load(shelf),load(direction));
                    const Vector delta{sub(current.x,wide(ladderPosition.x)),sub(current.y,current.y),sub(current.z,wide(ladderPosition.z))};
                    stored(delta);
                    if (greater(wide(0.6f),root(squaredXYZ(delta))))
#else
                    const float dx = candidate.x - ladderPosition.x;
                    const float dy = candidate.y - candidate.y;
                    const float dz = candidate.z - ladderPosition.z;
                    if (std::sqrt(dx * dx + dy * dy + dz * dz) < 0.6f)
#endif
                    {
                        besideLadder = true;
                        break;
                    }
                }
                if (!besideLadder)
                {
#if DEDICATED && !defined(_MSC_VER)
                    // ELF 0817C804..0817C84F retains Y through the final offset addition.
                    const Vector current=plus(load(shelf),load(direction));
                    result=stored(current); result.y=store(add(current.y,wide(_float208)));
#else
                    result = candidate;
                    result.y += _float208;
#endif
                    return result;
                }
            }
        }
    }

    shelf = current;
    for (int heightIndex = 0; heightIndex <= 2; ++heightIndex)
    {
        const Vec3 shelfStep = {
            0.0f, static_cast<float>(heightIndex) * 0.5f, 0.0f
        };
        if (objectManager->intersectLine(
                hitObject, hitPoint, hitNormal, hitPart,
                shelf, shelfStep, &predicator,
                false, false, true, true, 0))
        {
            break;
        }
        shelf.x += shelfStep.x;
        shelf.y += shelfStep.y;
        shelf.z += shelfStep.z;

        for (int radiusIndex = 0; radiusIndex <= 5; ++radiusIndex)
        {
#if !DEDICATED || defined(_MSC_VER)
            const float scale = radius * static_cast<float>(radiusIndex + 1);
#endif
            for (int directionIndex = 0; directionIndex <= 16; ++directionIndex)
            {
                const Vec3& basis = kGrapplingHookDirections[directionIndex];
#if DEDICATED && !defined(_MSC_VER)
                // ELF 0817BCC0..0817BD3E / 0817BEFC..0817BF76: basis * radius, then count.
                using namespace response_arithmetic;
                const Vector base=times(load(basis),wide(radius)); stored(base);
                const Vec3 direction=stored(times(base,add(wide(static_cast<float>(radiusIndex)),wide(1))));
#else
                const Vec3 direction = {
                    basis.x * scale,
                    basis.y * scale,
                    basis.z * scale
                };
#endif
                if (objectManager->intersectLine(
                        hitObject, hitPoint, hitNormal, hitPart,
                        shelf, direction, &predicator,
                        false, false, true, true, 0))
                {
                    continue;
                }

                Vec3 candidate = {
                    shelf.x + direction.x,
                    shelf.y + direction.y,
                    shelf.z + direction.z
                };
#if DEDICATED && !defined(_MSC_VER)
                // ELF 0817C01F..0817C0DD / 0817C516..0817C5D4: live candidate sums.
                const Vector liveCandidate=plus(load(shelf),load(direction));
                const Vec3 fromStart=stored(minus(liveCandidate,load(link.m_startParticle->m_position)));
                const Vec3 fromEnd=stored(minus(liveCandidate,load(link.m_endParticle->m_position)));
#else
                const Vec3 fromStart = {
                    candidate.x - link.m_startParticle->m_position.x,
                    candidate.y - link.m_startParticle->m_position.y,
                    candidate.z - link.m_startParticle->m_position.z
                };
                const Vec3 fromEnd = {
                    candidate.x - link.m_endParticle->m_position.x,
                    candidate.y - link.m_endParticle->m_position.y,
                    candidate.z - link.m_endParticle->m_position.z
                };
#endif
                if (objectManager->intersectLine(
                        hitObject, hitPoint, hitNormal, hitPart,
                        link.m_startParticle->m_position, fromStart, &predicator,
                        false, false, true, true, 0) ||
                    objectManager->intersectLine(
                        hitObject, hitPoint, hitNormal, hitPart,
                        link.m_endParticle->m_position, fromEnd, &predicator,
                        false, false, true, true, 0) ||
                    wireBoxCheckForCollision(candidate,
#if DEDICATED && !defined(_MSC_VER)
                        0.3f,1.5f) // ELF 08987A1C/08987A20, not the template search offsets.
#else
                        radius, up)
#endif
                    )
                {
                    continue;
                }

                std::vector<IObject*> objects;
                objectManager->getNoCollisionObjectsFromGrid(
                    candidate, 0.6f, objects, &predicator);
                bool besideLadder = false;
                for (std::vector<IObject*>::iterator objectIt = objects.begin();
                     objectIt != objects.end(); ++objectIt)
                {
                    if ((*objectIt)->getTemplate()->getClassID() != CID_LadderTemplate)
                        continue;
                    const Vec3& ladderPosition = (*objectIt)->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
                    // ELF 0817C388..0817C43D / 0817C865..0817C91A.
                    const Vector current=plus(load(shelf),load(direction));
                    const Vector delta{sub(current.x,wide(ladderPosition.x)),sub(current.y,current.y),sub(current.z,wide(ladderPosition.z))};
                    stored(delta);
                    if (greater(wide(0.6f),root(squaredXYZ(delta))))
#else
                    const float dx = candidate.x - ladderPosition.x;
                    const float dy = candidate.y - candidate.y;
                    const float dz = candidate.z - ladderPosition.z;
                    if (std::sqrt(dx * dx + dy * dy + dz * dz) < 0.6f)
#endif
                    {
                        besideLadder = true;
                        break;
                    }
                }
                if (!besideLadder)
                {
#if DEDICATED && !defined(_MSC_VER)
                    // ELF 0817C804..0817C84F retains Y through the final offset addition.
                    const Vector current=plus(load(shelf),load(direction));
                    result=stored(current); result.y=store(add(current.y,wide(_float208)));
#else
                    result = candidate;
                    result.y += _float208;
#endif
                    return result;
                }
            }
        }
    }
    return result;
#endif
}

} // namespace world
} // namespace hfe
} // namespace dice
