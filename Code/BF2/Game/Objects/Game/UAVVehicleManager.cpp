#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../../Platform/NumericPolicyCheck.h"
#endif

// Per-team UAV management.

#include "UAVVehicleManager.h"
#include "LibrarySiteArithmetic.h"
#include "UAVVehicleMath.h"

#include "CommanderToolsManager.h"
#include "UAVVehicle.h"
#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../RemoteControlledObjectTemplate.h"
#include "../../Common/GameEvent.h"
#include "../../IGame.h"
#include "../../IGameLogic.h"
#include "../../Main/Game.h"
#include "../../../Core/EventManager.h"
#include "../../../Core/Ids.h"
#include "../../../Core/IBase.h"
#include "../../../IO/Network/INetworkable.h"
#include "../../../Physics/HeightmapCluster.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <cmath>
#include <string>

namespace dice {
namespace hfe {
namespace world {

extern IBase* heightmapCluster;                    // ds:0x8ABAF24, Core/Globals.cpp

namespace {

int networkableIdOrMinusOne(IObject* object)
{
    int id = -1;
    io::INetworkable* const networkable = object->getNetworkable();
    if (networkable)
        id = networkable->m_networkableId;
    return id;
}

} // anonymous namespace

UAVVehicleManager::UAVVehicleManager()
{
    m_uavVehicles[0] = 0;
    m_uavVehicles[1] = 0;
    m_uavActive[0] = false;
    m_uavActive[1] = false;

    if (!uavVehicleManager)
    {
        eventManager->registerEventHandler(ECGameLogic, this, 0);
        uavVehicleManager = this;
    }
}

UAVVehicleManager::~UAVVehicleManager()
{
    if (m_uavVehicles[0])
        delete m_uavVehicles[0];
    if (m_uavVehicles[1])
        delete m_uavVehicles[1];
    m_uavActive[0] = false;
    m_uavActive[1] = false;

    if (uavVehicleManager == this)
    {
        eventManager->unregisterEventHandler(ECGameLogic, this);
        uavVehicleManager = 0;
    }
}

void UAVVehicleManager::init()
{
    // Retail does not clear either pointer after deleting it. A later create overwrites the slot;
    // retaining the dangling value in the interim is observable and therefore preserved.
    if (m_uavVehicles[0])
        delete m_uavVehicles[0];
    if (m_uavVehicles[1])
        delete m_uavVehicles[1];
    m_uavActive[0] = false;
    m_uavActive[1] = false;
}

void UAVVehicleManager::reset()
{
    if (gameLogic)
    {
        // Both calls exist in retail even though init/removeAll have the same body.
        removeAll();
        init();
    }
}

void UAVVehicleManager::removeAll()
{
    // Byte-identical behavior to init in the ELF, including the retained pointer values.
    if (m_uavVehicles[0])
        delete m_uavVehicles[0];
    if (m_uavVehicles[1])
        delete m_uavVehicles[1];
    m_uavActive[0] = false;
    m_uavActive[1] = false;
}

void UAVVehicleManager::removeUAVVehicle(int team)
{
    UAVVehicle* const vehicle = m_uavVehicles[team - 1];
    int payload[2];
    payload[0] = networkableIdOrMinusOne(vehicle);
    payload[1] = team;

    game->sendGameEventToAll(
        new PostRemoteEvent(ECGameLogic, 20u, false, payload, 8u, 0.0f));
#if !DEDICATED
    // BF2.exe 0x5C61E0..0x5C61FB: remove the local marker/reset reload before destruction.
    if (!isDedicated())
        eventManager->postEvent(ECGameLogic, 20u, payload, 0.0f);
#endif
    objectManager->destroyObject(vehicle);
    m_uavVehicles[team - 1] = 0;
    m_uavActive[team - 1] = false;
}

void UAVVehicleManager::handleEvent(EventCategory category, unsigned int id,
                                    EventNode*, void* userData)
{
    if (category == ECGameLogic && id == 17u)
    {
        CommanderToolNotification* const notification =
            static_cast<CommanderToolNotification*>(userData);
        // [CHOSEN, not recovered] docs/command-assets.md. CommanderToolsManager has it made with its launch, whoever asked; and one of ours may be up already.
        if (notification->id >= 1 && notification->id <= 2 && !m_uavActive[notification->id - 1])
            createUAVVehicle(notification->position, notification->id);
    }
}

void UAVVehicleManager::update(float deltaTime)
{
    if (m_uavActive[0] == true)
        m_uavVehicles[0]->update(deltaTime);
    if (m_uavActive[1] == true)
        m_uavVehicles[1]->update(deltaTime);
}

void UAVVehicleManager::createUAVVehicle(Vec3& position, int team, const std::string& model)
{
    RemoteControlledObjectTemplate* const controlTemplate =
        static_cast<RemoteControlledObjectTemplate*>(
            objectTemplateManager->getTemplate(std::string("UAVControlObject")));
    if (!controlTemplate)
        return;

    IObjectTemplate* const vehicleTemplate =
        objectTemplateManager->getTemplate(model.empty() ? controlTemplate->uavVehicleTemplate : model);
    // [CHOSEN, not recovered] A mod may have no such craft: retail makes an object of nothing.
    if (!vehicleTemplate || vehicleTemplate->getClassID() != CID_UAVVehicleTemplate)
        return;
    Vec3 rotation;
    rotation.x = 0.0f;
    rotation.y = 0.0f;
    rotation.z = 0.0f;

    m_uavVehicles[team - 1] = static_cast<UAVVehicle*>(
        game->createObjectOnAllClients(vehicleTemplate, position, rotation, true, 0, 0));
    if (!m_uavVehicles[team - 1])                           // [CHOSEN, not recovered] likewise
        return;
    initUAVVehicle(team);

    int payload[2];
    payload[0] = networkableIdOrMinusOne(m_uavVehicles[team - 1]);
    payload[1] = team;
    game->sendGameEventToAll(
        new PostRemoteEvent(ECGameLogic, 19u, false, payload, 8u, 0.0f));
#if !DEDICATED
    // BF2.exe 0x5C632C..0x5C6347: register the UAV locally after the remote broadcast.
    if (!isDedicated())
        eventManager->postEvent(ECGameLogic, 19u, payload, 0.0f);
#endif
}

void UAVVehicleManager::initUAVVehicle(int team)
{
    UAVVehicle* const vehicle = m_uavVehicles[team - 1];
    vehicle->m_team = team;
    m_uavActive[team - 1] = true;

    RemoteControlledObjectTemplate* const controlTemplate =
        static_cast<RemoteControlledObjectTemplate*>(
            objectTemplateManager->getTemplate(std::string("UAVControlObject")));
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const float speed=store(wide(controlTemplate->uavVehicleSpeed)); // ELF 081CD4AB
    const float requestedRadius=store(wide(controlTemplate->uavVehicleRadius)); // ELF 081CD4B4
    const float requestedResolution=store(wide(controlTemplate->uavVehicleSampleResolution)); // ELF 081CD4C2
    const float radius=library_site_arithmetic::quietLessEqual(wide(requestedRadius),wide(0))?0.1f:requestedRadius;
    const float sampleResolution=library_site_arithmetic::quietLessEqual(wide(requestedResolution),wide(0))?1.0f:requestedResolution;
#else
    const float speed = controlTemplate->uavVehicleSpeed;
    const float radius = controlTemplate->uavVehicleRadius > 0.0f
        ? controlTemplate->uavVehicleRadius : 0.1f;
    const float sampleResolution = controlTemplate->uavVehicleSampleResolution > 0.0f
        ? controlTemplate->uavVehicleSampleResolution : 1.0f;
#endif

#if DEDICATED && !defined(_MSC_VER)
    // ELF 081CD4E7 / 081CD545 / 081CD6CB reload the managed vehicle
    // after callbacks; the object assigned its team at entry can be replaced.
    const auto activeVehicle=[&](){return m_uavVehicles[team-1];};
    Vec3 position=activeVehicle()->getAbsolutePosition();
    const float bankArgument=library_site_arithmetic::uavArgument(speed,radius);
#else
    Vec3 position = vehicle->getAbsolutePosition();
    float bankArgument = -1.0f;
    const float ratio = speed / (radius * 30.0f);
    if (ratio >= -1.0f)
    {
        bankArgument = ratio;
        if (ratio > 1.0f)
            bankArgument = 1.0f;
    }
#endif
#if DEDICATED && !defined(_MSC_VER)
    const float turnRate=uavmath::turnRateELF(bankArgument);
    activeVehicle()->m_turnRate=turnRate;
#elif !DEDICATED || defined(_WIN32)
    vehicle->m_turnRate = uavmath::turnRatePE(bankArgument);
#else
    vehicle->m_turnRate = uavmath::turnRateELF(bankArgument);
#endif

#if DEDICATED && !defined(_MSC_VER)
    float sampleRadius;
    const Real liveRadius=library_site_arithmetic::uavRadius(radius,sampleRadius);
    const float sampleRadiusSquared=store(mul(liveRadius,liveRadius));
#else
    const float sampleRadius = radius + 5.0f;
    const float sampleRadiusSquared = sampleRadius * sampleRadius;
#endif
#if DEDICATED && !defined(_MSC_VER)
    const auto cluster=[](){return static_cast<IHeightmapCluster*>(heightmapCluster);};
    float maximumHeight=store(cluster()->getHeightInWorldCoords(position)); // 081CD57E
    maximumHeight=library_site_arithmetic::uavHeight(maximumHeight,wide(cluster()->getWaterLevelInWorldCoords(position)));
#else
    IHeightmapCluster* const cluster = static_cast<IHeightmapCluster*>(heightmapCluster);
    float maximumHeight = cluster->getHeightInWorldCoords(position);
    const float waterHeight = cluster->getWaterLevelInWorldCoords(position);
    if (waterHeight > maximumHeight)
        maximumHeight = waterHeight;
#endif

    // The shipped sampler is intentionally not a circle equation: X uses sqrt(r^2 + index), while
    // Z advances index/resolution*r. The four sign passes are (+,+), (-,+), (+,-), (-,-).
    int xSign = 1;
    int zSign = 1;
    for (int pass = 0; pass <= 3; ++pass)
    {
        for (int sampleIndex = 0;
             sampleResolution > static_cast<float>(sampleIndex);
             ++sampleIndex)
        {
            Vec3 sample;
#if DEDICATED && !defined(_MSC_VER)
            sample=library_site_arithmetic::uavSample(position,sampleRadius,sampleRadiusSquared,
                sampleResolution,static_cast<float>(sampleIndex),static_cast<float>(xSign),static_cast<float>(zSign));
#else
            sample.x = static_cast<float>(
                std::sqrt(sampleRadiusSquared + static_cast<float>(sampleIndex)))
                * static_cast<float>(xSign) + position.x;
            sample.y = position.y;
            sample.z = static_cast<float>(sampleIndex) / sampleResolution * sampleRadius
                * static_cast<float>(zSign) + position.z;
#endif
#if DEDICATED && !defined(_MSC_VER)
            maximumHeight=library_site_arithmetic::uavHeight(maximumHeight,cluster()->getHeightInWorldCoords(sample));
#else
            const float terrainHeight = cluster->getHeightInWorldCoords(sample);
            if (terrainHeight > maximumHeight)
                maximumHeight = terrainHeight;
#endif
        }
        zSign |= xSign;
        xSign = -xSign;
    }

#if DEDICATED && !defined(_MSC_VER)
    position.y=store(add(wide(maximumHeight),wide(controlTemplate->uavVehicleFlightHeight)));
    const Real extra=gameLogic->getExtraUAVVehicleFlightHeight();
    position.y=store(add(extra,wide(position.y)));
    position.x=store(add(sub(wide(sampleRadius),wide(5)),wide(position.x)));
#else
    position.y = maximumHeight + controlTemplate->uavVehicleFlightHeight
        + gameLogic->getExtraUAVVehicleFlightHeight();
    position.x += sampleRadius - 5.0f;
#endif
#if DEDICATED && !defined(_MSC_VER)
    activeVehicle()->setAbsolutePosition(position);
#else
    vehicle->setAbsolutePosition(position);
#endif
}

} // namespace world
} // namespace hfe
} // namespace dice
