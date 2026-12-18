// Path:     [INFERRED] beside the attested DeviationComp.h.
// Contents: common deviation runtime, recovered from the BF2 1.50 Linux ELF and cross-read against
// the Win32 dedicated-server image.

#include "DeviationComp.h"
#include "../../../../Core/RandomSample.h"

#include <string>

#include "../GenericFireArm.h"
#include "../../ObjectLayoutAccess.h"
#include "../../IObject.h"
#include "../../IPlayer.h"
#include "../../../../Core/IBase.h"
#include "../../../../Core/Ids.h"
#include "../../../../Core/StringUtil.h"
#include "../../../IGame.h"
#include "../../../GameServer/ServerSettings.h"
#include "../../../../Physics/IPhysicsNode.h"

namespace dice {
namespace hfe {
namespace world {

namespace {

bool g_normalTableInitialized = false;
float g_normalTable[1024];

bool g_aimByLevel[3] = {false, false, false};       // [CHOSEN, not recovered] per team

} // anonymous namespace

void setBotsAimByLevel(int team, bool on)
{
    if (team >= 1 && team <= 2)
        g_aimByLevel[team] = on;
}

DeviationComp::DeviationComp(DeviationCompTemplate* objectTemplate)
    : m_deviation(0.0f)
    , m_fireDeviation(0.0f)
    , m_cachedDeviationX(0.0f)
    , m_cachedDeviationY(0.0f)
    , m_random()
    , m_template(objectTemplate)
{
    // WeaponComp has no emitted constructor. As in the other weapon-component bases, only the
    // reference count is initialized here; setObject/init publish the two object pointers later.
    m_refCount = 1;

    // Retail builds this process-wide normal table lazily from the first DeviationComp's own RNG.
    // There is deliberately no lock around the guard.
    if (!g_normalTableInitialized)
    {
        m_random.m_seed = 135150u;
        for (int i = 0; i != 1024; ++i)
        {
#if DEDICATED
            // ELF C2 0x0825C306..0x0825C310 / C1 0x0825C396: add +0 in ST(0).
            g_normalTable[i] = bf2x87::store(bf2x87::add(randomNormalExtended(m_random), bf2x87::wide(0.0f)));
#else
            g_normalTable[i] = m_random.getNormal();
#endif
        }
        g_normalTableInitialized = true;
    }
}

// BF2.exe 0x00623740; dedicated PE 0x005C2FA0; ELF D0 0x0825C410.
DeviationComp::~DeviationComp()
{
}

unsigned int DeviationComp::getInterfaceID() const { return IID_IWeaponDeviationComp; }
void DeviationComp::initComponent(WeaponInitEvent&) {}
bool DeviationComp::preUpdate() { return false; }
void DeviationComp::updateComponent(float, unsigned int) {}
bool DeviationComp::isSelectable() const { return true; }
void DeviationComp::fireStop(bool) {}
bool DeviationComp::requestFire(bool, bool) { return true; }

// Adds velocity-relative spread along the projectile's up/right axes, then grows the
// accumulated fire deviation. The normal-table index deliberately
// includes the current input index so prediction consumes the same samples as retail.
void DeviationComp::postFire(WeaponFireEvent& event)
{
    IObject* const projectile = event.projectile;
    if (!projectile)
        return;

    const Mat4 transform = projectile->getAbsoluteTransformation();

    // The shipped body performs this query and discards the answer before reaching the raw physics
    // node field. Keep the observable virtual call even though the typed result is not needed.
    (void)projectile->queryInterface(IID_IProjectileObject);

    IPhysicsNode* const node = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(projectile));
    if (!node)
        return;

    Vec3 speed = node->getPositionalSpeed();
    float deviation = event.dummyProjectile ? m_template->getSubProjectileDev() : m_deviation;

    std::string gameMode;
    if (game)
        gameMode = game->getCurrentMapGameMode();
    if (compareIgnoreCase(gameMode, std::string("gpm_coop")) == 0)
    {
        GenericFireArm* const weapon = firearm();
        if (weapon)
        {
            IPlayer* const player = weapon->getPlayer();
            // [CHOSEN, not recovered] the team test; off unless a level was chosen.
            const int team = player ? player->getTeam() : 0;
            if (player && player->getIsAIPlayer() && !(team >= 1 && team <= 2 && g_aimByLevel[team]))
#if DEDICATED && !defined(_MSC_VER)
                // ELF 0x0825C839..0x0825C852: no intermediate float store.
                deviation = bf2x87::store(bf2x87::div(bf2x87::sub(bf2x87::wide(100),
                    bf2x87::wide(serverSettings->getCoopBotDifficulty())),bf2x87::wide(10)));
#elif DEDICATED
                // Dedicated PE 0x005C2D55..0x005C2D66 uses a binary32 reciprocal.
                deviation = bf2x87::store(bf2x87::mul(bf2x87::sub(bf2x87::wide(100),
                    bf2x87::wide(serverSettings->getCoopBotDifficulty())),bf2x87::wide(0.1f)));
#else
                // Client PE 0x0062386D..0x0062387E likewise multiplies by 0.1f.
                deviation = (100.0f - serverSettings->getCoopBotDifficulty()) * 0.1f;
#endif
        }
    }

    if (deviation > 0.01f)
    {
        const int tableIndex =
            (event.projectileIndex + game->getCurrentInputIndex()) & 0x3FF;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0x0825C67D..0x0825C80F: Y spills before the dummy test;
        // X remains live through its cached addition. Both spill across velocity.
        auto x = bf2x87::mul(bf2x87::wide(deviation),bf2x87::wide(g_normalTable[tableIndex]));
        float y = bf2x87::store(bf2x87::mul(bf2x87::wide(deviation),
            bf2x87::wide(g_normalTable[(tableIndex+1)&0x3ff])));
        if (event.dummyProjectile)
        {
            m_cachedDeviationX = bf2x87::store(x);
            m_cachedDeviationY = y;
        }
        else
        {
            y = bf2x87::store(bf2x87::add(bf2x87::wide(y),bf2x87::wide(m_cachedDeviationY)));
            x = bf2x87::add(x,bf2x87::wide(m_cachedDeviationX));
        }
        const float deviationX = bf2x87::store(x);
        const auto scaleX = bf2x87::div(bf2x87::wide(firearm()->getVelocity()),bf2x87::wide(100));
        for (int lane = 0; lane < 3; ++lane)
            (&speed.x)[lane] = bf2x87::store(bf2x87::add(bf2x87::mul(
                bf2x87::mul(bf2x87::wide(transform.m[4+lane]),scaleX),bf2x87::wide(deviationX)),
                bf2x87::wide((&speed.x)[lane])));
        const auto scaleY = bf2x87::div(bf2x87::wide(firearm()->getVelocity()),bf2x87::wide(100));
        for (int lane = 0; lane < 3; ++lane)
            (&speed.x)[lane] = bf2x87::store(bf2x87::add(bf2x87::mul(
                bf2x87::mul(bf2x87::wide(transform.m[lane]),scaleY),bf2x87::wide(y)),
                bf2x87::wide((&speed.x)[lane])));
#elif DEDICATED
        // Dedicated PE 0x005C2D88..0x005C2E8A: X stays live through
        // the cache addition; Y spills first. Each spread application has
        // additional Y/Z product stores that are absent from the ELF.
        auto x=bf2x87::mul(bf2x87::wide(deviation),bf2x87::wide(g_normalTable[tableIndex]));
        float y=bf2x87::store(bf2x87::mul(bf2x87::wide(deviation),
                                        bf2x87::wide(g_normalTable[(tableIndex+1)&0x3ff])));
        if (event.dummyProjectile) {
            m_cachedDeviationX=bf2x87::store(x); m_cachedDeviationY=y;
        } else {
            x=bf2x87::add(x,bf2x87::wide(m_cachedDeviationX));
            y=bf2x87::store(bf2x87::add(bf2x87::wide(y),bf2x87::wide(m_cachedDeviationY)));
        }
        const float deviationX=bf2x87::store(x);
        const auto applySpread=[&](int axis,float amount) {
            const auto scale=bf2x87::mul(bf2x87::wide(firearm()->getVelocity()),bf2x87::wide(0.01f));
            const auto first=bf2x87::mul(bf2x87::wide(transform.m[axis]),scale);
            const float second=bf2x87::store(bf2x87::mul(bf2x87::wide(transform.m[axis+1]),scale));
            const float third=bf2x87::store(bf2x87::mul(bf2x87::wide(transform.m[axis+2]),scale));
            const auto dx=bf2x87::mul(first,bf2x87::wide(amount));
            const auto dy=bf2x87::mul(bf2x87::wide(second),bf2x87::wide(amount));
            const float dz=bf2x87::store(bf2x87::mul(bf2x87::wide(third),bf2x87::wide(amount)));
            speed.x=bf2x87::store(bf2x87::add(dx,bf2x87::wide(speed.x)));
            speed.y=bf2x87::store(bf2x87::add(dy,bf2x87::wide(speed.y)));
            speed.z=bf2x87::store(bf2x87::add(bf2x87::wide(dz),bf2x87::wide(speed.z)));
        };
        applySpread(4,deviationX);
        applySpread(0,y);
#else
        float deviationX = deviation * g_normalTable[tableIndex];
        float deviationY = deviation * g_normalTable[(tableIndex + 1) & 0x3FF];

        if (event.dummyProjectile)
        {
            m_cachedDeviationX = deviationX;
            m_cachedDeviationY = deviationY;
        }
        else
        {
            deviationX += m_cachedDeviationX;
            deviationY += m_cachedDeviationY;
        }

        // Spread is a percentage of weapon velocity. Retail queries velocity separately for
        // each axis and scales the transform before multiplying by the deviation sample.
        const float velocityScaleX = firearm()->getVelocity() * 0.01f;
        speed.x += (transform.m[4] * velocityScaleX) * deviationX;
        speed.y += (transform.m[5] * velocityScaleX) * deviationX;
        speed.z += (transform.m[6] * velocityScaleX) * deviationX;

        const float velocityScaleY = firearm()->getVelocity() * 0.01f;
        speed.x += (transform.m[0] * velocityScaleY) * deviationY;
        speed.y += (transform.m[1] * velocityScaleY) * deviationY;
        speed.z += (transform.m[2] * velocityScaleY) * deviationY;
#endif
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0825C619..0x0825C62B compares the live sum after its FSTS copy.
    const auto accumulated = bf2x87::add(bf2x87::wide(m_template->getFireDevAdd()),
                                         bf2x87::wide(m_fireDeviation));
    m_fireDeviation = bf2x87::store(accumulated);
    if (bf2x87::quietGreater(accumulated,bf2x87::wide(m_template->getFireDevMax())))
        m_fireDeviation = m_template->getFireDevMax();
#elif DEDICATED
    // Dedicated PE 0x005C2E90..0x005C2EA1 compares after FST, before narrowing the live sum.
    const auto accumulated=bf2x87::add(bf2x87::wide(m_template->getFireDevAdd()),
                                      bf2x87::wide(m_fireDeviation));
    m_fireDeviation=bf2x87::store(accumulated);
    if (bf2x87::greater(accumulated,bf2x87::wide(m_template->getFireDevMax())))
        m_fireDeviation=m_template->getFireDevMax();
#else
    m_fireDeviation += m_template->getFireDevAdd();
    if (m_fireDeviation > m_template->getFireDevMax())
        m_fireDeviation = m_template->getFireDevMax();
#endif

    node->setPositionalSpeed(speed);
}

void DeviationComp::fireComplete(unsigned int) {}
void DeviationComp::postSwitchFireRate(FireRate) {}
bool DeviationComp::requestReload(bool) { return true; }
void DeviationComp::reload(ReloadState) {}
void DeviationComp::postReload() {}
void DeviationComp::outOfAmmo(bool) {}
void DeviationComp::stoppedTracking() {}
void DeviationComp::postChangeTarget(IObject*) {}
void DeviationComp::projectileWasReset(IObject*) {}
void DeviationComp::enable() {}
void DeviationComp::disable() {}
void DeviationComp::stop() {}
bool DeviationComp::busy() { return false; }
void DeviationComp::exit() {}
void DeviationComp::destroy() {}
void DeviationComp::pickup() {}
void DeviationComp::reset() {}
void DeviationComp::updateDeviation(io::PlayerInput, bool, bool) {}
void DeviationComp::setZoom(int) {}
Vec3 DeviationComp::deviatePosition(Vec3&, int) { return Vec3::getZero(); }
void DeviationComp::setProjectileDeviationFixed(Vec3&, int) {}
float DeviationComp::getMinDeviation() const { return m_template->getMinDev(); }
float DeviationComp::getMaxDeviation() const { return 0.0f; }
float DeviationComp::getDeviation() const { return m_deviation; }

} // namespace world
} // namespace hfe
} // namespace dice
