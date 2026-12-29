
// [FRONTIER] Sound debug overlays and remaining sound paths stop where their implementation is missing.
// [RETIRE-WHEN: bfsound-debug-draw] Complete and validate the corresponding BfSound operation.


#include "BfSound.h"
#include "SoundObjectTemplate.h"
#include "SoundClassifier.h"
#include "../Game/GameLogic/RadioMix.h"
#include "../Core/FrameClock.h"
#include "../Core/ConsoleObjectMacro.h"
#include "../Game/Utility/Vars.h"
#include "../Scene/Object/ObjectTemplateUtil.h"      // world::getActiveTemplate - the rows' gate
#if !DEDICATED
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>
#include "SoundEngine/BfSoundEngine.h"               // SoundStats - the block getStats() returns
#include "SoundEngine/Acoustics.h"
#include "../Core/ClassManager.h"
#include "../Core/Debug.h"
#include "../Core/EventManager.h"
#include "../Core/Ids.h"                             // CID_SoldierTemplate
#include "../Core/IProfilerClient.h"
#include "../Core/LoadStat.h"                        // NextLoadPart - CEUpdateLoadStats' payload
#include "../Core/SmartItf.h"                        // classManager
#include "../Core/StringUtil.h"                      // formatString
#include "../Core/System.h"
#include "../Game/Objects/ICameraObject.h"
#include "../GeomMisc/DebugCircleDrawer.h"              // drawSoundSources
#include "../GeomMisc/DebugLineDrawer.h"
#include "../GeomMisc/DebugTextWriter.h"
#include "../RendMisc/IRenderer.h"
#include "../RendMisc/IRenderView.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"
#include "../Game/Objects/ObjectLayoutAccess.h"    // LayoutAccess::physicsNode - the +0x44 cache
#include "../Game/Objects/IPlayer.h"
#include "../Game/Weather/WeatherSound.h"
#include "../IO/Console/Console.h"
#include "../IO/File/FileManager.h"
#include "../IO/Stream/IStream.h"
#include "../Physics/IPhysicsNode.h"
#include "../Game/Kits/CameraSound.h"
#include "../Game/Music/AmbienceEngine.h"
#include "../Game/Common/OpenBF2Channel.h"
#include "../Game/Functions/FunctionEngine.h"
#include "../Game/IGameLogic.h"
#include "SoundPolicy.h"
#include "../Physics/HeightmapCluster.h"
#include "../Scene/Object/WindManager.h"
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectPredicator.h"
#include "../Scene/Object/PlayerManager.h"
#include "../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#endif

namespace {
// ELF ia-32 0x083D6AA0 / AMD64 0x0074EE70: scalar-single return width is explicit on AMD64.
float toMB(unsigned int bytes)
{
    return static_cast<float>(bytes) * 0.00000095367431640625f;
}

// ELF 0x083D6AC0.
const char* qualityToString(dice::hfe::SoundQuality quality)
{
    if (quality == 0) return "High";
    if (quality == 1) return "Medium";
    if (quality == 2) return "Low";
    return "Unknown";
}
}

namespace dice {
namespace hfe {
#if !DEDICATED
namespace world { extern IBase* heightmapCluster; }
#endif

// Sound interfaces remain null until BfSoundModule::init.
IBfSound*     g_bfSound     = 0;
ISoundEngine* g_soundEngine = 0;

// ELF 0x083D6AF0: select the active SoundObjectTemplate before requesting its sound interface.
ISoundTemplate* getActiveSoundObjectTemplate()
{
    SoundObjectTemplate* value = static_cast<SoundObjectTemplate*>(world::getActiveTemplate(9986001u));
    return value ? value->impl() : 0;
}

// ELF 0x083D6B20: the facade is queried each time rather than reading g_soundEngine directly.
ISoundEngine* getSoundEngineAccess()
{
    return g_bfSound ? g_bfSound->engine() : 0;
}

// the only non-trivial BfSoundNull method - refcount decrement with
// delete-on-zero (the D0 path through the vtable).
int BfSoundNull::release()
{
    const int r = --m_refCount;
    if (r == 0)
        delete this;
    return r;
}


// Register in this order for both images; only the client facade reads these settings.
// [CHOSEN] Local variable names.

namespace {
float* s_listenerRadius            = Vars::getFloat("sound-listener-radius",          0.2f);
float* s_obstructionMax            = Vars::getFloat("sound-obstruction-max",          0.8f);
float* s_obstructionRadius         = Vars::getFloat("sound-obstruction-radius",       2.0f);
int*   s_obstructionOpt0           = Vars::getInt  ("sound-obstruction-opt0",         1);
int*   s_obstructionOpt1           = Vars::getInt  ("sound-obstruction-opt1",         1);
int*   s_obstructionDisable        = Vars::getInt  ("sound-obstruction-disable",      0);
int*   s_obstructionReuseFrames    = Vars::getInt  ("sound-obstruction-reuse-frames", 0);
int*   s_obstructionMaxReuseFrames = Vars::getInt  ("sound-obstruction-max-reuse-frames", 15);
int*   s_optLateLoading            = Vars::getInt  ("opt-late-loading",               0);
} // namespace

#if !DEDICATED

// File-local vector operations for listener and obstruction calculations.

namespace {

inline Vec3  vec3(float x, float y, float z) { Vec3 v; v.x = x; v.y = y; v.z = z; return v; }
inline float lengthSq(const Vec3& v)         { return v.x * v.x + v.y * v.y + v.z * v.z; }
inline float length(const Vec3& v)           { return sqrtf(lengthSq(v)); }
inline Vec3  operator+(const Vec3& a, const Vec3& b) { return vec3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline Vec3  operator-(const Vec3& a, const Vec3& b) { return vec3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline Vec3  operator*(const Vec3& a, float s)       { return vec3(a.x * s, a.y * s, a.z * s); }
inline Vec3  cross(const Vec3& a, const Vec3& b)     // out = a x b
{
    return vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
// normalise only when the length is not already 1 (to FLT_EPSILON); a degenerate
// vector is zeroed and the call answers -20001. The callers here discard the answer.
inline int normalise(Vec3& v)
{
    const float lenSq = lengthSq(v);
    if (fabsf(lenSq - 1.0f) >= 1.1920929e-7f)
    {
        if (fabsf(lenSq) < 1.1920929e-7f)
        {
            v = vec3(0.0f, 0.0f, 0.0f);
            return -20001;
        }
        const float s = 1.0f / sqrtf(lenSq);
        v.x *= s; v.y *= s; v.z *= s;
    }
    return 0;
}
// `v = value; if (value >= high) v = high; if (v < low) return low; return v;`
inline float clampf(float value, float low, float high)
{
    float v = value;
    if (value >= high)
        v = high;
    if (v < low)
        return low;
    return v;
}


// Filters obstruction rays: reject soldiers, objects without collision, and the listener's vehicle root.
class SoundObstructionPredicator : public world::ObjectPredicator     // [CHOSEN] name
{
public:
    explicit SoundObstructionPredicator(world::IObject* ignoreRoot, const world::IObject* source = 0)
        : m_ignoreRoot(ignoreRoot), m_source(source) {}
    // BF2.exe 0x007DF780
    virtual bool predicate(world::IObject* object)
    {
        if (object->getTemplate()->getClassID() == world::CID_SoldierTemplate
            || !(object->getFlags() & world::IObject::OFHasCollision))
            return false;
        const world::IObject* root = world::getRootParent(object);
        return root != m_ignoreRoot && (!m_source || root != m_source);
    }
    // BF2.exe 0x007DF7C0
    virtual unsigned int getFlags() const { return 256; }
    virtual bool performCulling(world::IObject*) { return true; }
    virtual bool predicateSurface(int) { return true; }
    world::IObject* m_ignoreRoot;                                       // +0x04
    const world::IObject* m_source; // [CHOSEN, not recovered] #16
};

// Estimates listener reverb from surrounding geometry using three obstruction rays.
// BF2.exe 0x007DEE40; each failed intersection returns zero before the next ray.
float computeListenerReverb(const Vec3& position)                       // [CHOSEN] name
{
    world::ObjectFlagPredicatorEx predicator(0x1000100u, 8u);
    world::IObject* hitObject = 0;
    Vec3 hitPoint  = vec3(0.0f, 0.0f, 0.0f);
    Vec3 hitNormal = vec3(0.0f, 0.0f, 0.0f);
    int  hitPart   = 0;
    const float* rayLength = Vars::getFloat("sound-raylength", 15.0f);

    Vec3 from = vec3(position.x + 0.4f, position.y, position.z + 0.3f);
    Vec3 dir  = vec3(0.0f, *rayLength, 0.0f);
    if (!world::objectManager->intersectLine(hitObject, hitPoint, hitNormal, hitPart, from, dir,
                                             &predicator, false, true, false, true, 0))
        return 0.0f;
    const float ceiling1 = hitPoint.y - position.y;

    from = vec3(position.x - 0.4f, position.y, position.z - 0.3f);
    if (!world::objectManager->intersectLine(hitObject, hitPoint, hitNormal, hitPart, from, dir,
                                             &predicator, false, true, false, true, 0))
        return 0.0f;
    const float ceiling = (hitPoint.y - position.y + ceiling1) * 0.5f;

    dir = vec3(0.0f, -*rayLength, 0.0f);
    if (!world::objectManager->intersectLine(hitObject, hitPoint, hitNormal, hitPart, position, dir,
                                             &predicator, false, true, false, true, 0))
        return 0.0f;
    const float height = position.y - hitPoint.y + ceiling;

    const float maxReverb = clampf(*Vars::getFloat("sound-maxreverb", 0.5f), 0.0f, 1.0f);
    const float steepness = clampf(*Vars::getFloat("sound-reverb-steepness", 0.98f), 0.0f, 1.0f);
    const float h         = clampf(height, 0.0f, *rayLength);
    return maxReverb * h / ((1.0f - steepness) * *rayLength + steepness * h);
}

// [CHOSEN, not recovered] #16. Only the game thread touches the scene. The
// zero-step listener placement path does not start a new measurement budget.
acoustics::Room s_room;
acoustics::PathHistory s_history;
acoustics::Budget s_budget;
unsigned s_view = 0, s_rays = 0, s_reuse = 0;
bool s_cover = false, s_havePosition = false;
Vec3 s_lastPosition;
std::uintptr_t s_lastOwner = 0;

// [CHOSEN, not recovered] #15, #16, #21. Only the effective value reaches
// the mixer. Keep the mod's request while waiting for the server.
void syncSoundMix(ISoundEngine* e, bool newLevel = false)
{
    auto& session = soundpolicy::session();
    const bool guest = gameLogic && !gameLogic->isServer();
    const bool welcome = guest && openbf2_channel::clientServerProtocolVersion() != 0;
    const bool declared = functions::has(functions::AudioMix);
    if (!session.update(declared, functions::on(functions::AudioMix), guest, welcome, newLevel))
        return;
    e->setProperty("sound-rework", session.active ? 1.0f : 0.0f);
    s_havePosition = s_cover = false;
    s_room = acoustics::Room();
    e->setProperty("facade-return", 0);
    e->setProperty("facade-axis", 0);
    e->setProperty("facade-diagonal", 0);
    if (std::getenv("BF2_AUDIO_TRACE"))
        std::fprintf(stderr, "[AUDIO] mix declared=%d request=%d guest=%d welcome=%d active=%d level=%d\n",
                     int(declared), session.request, int(guest), int(welcome), int(session.active), int(newLevel));
}

void updateAcousticSpace(ISoundEngine* e, const Vec3& p, world::IObject* ignore)
{
    s_budget.begin();
    s_rays = s_reuse = 0;
    const bool active = e->getProperty("sound-rework") >= 0.5f;
    const bool cover = active && e->getProperty("acoustic-cover") > 0.0f;
    if (cover != s_cover) ++s_view;
    s_cover = cover;
    // [CHOSEN, not recovered] #16. Refresh on the next regular budget,
    // never from a physics or replication callback.
    acoustics::Changes& changed = acoustics::changes();
    if (changed.pending)
    {
        s_history.invalidate(changed);
        if (changed.touches({p.x,p.y,p.z,p.x,p.y,p.z,s_view},24.0f))
            s_room = acoustics::Room();
        changed = acoustics::Changes();
    }
    const std::uintptr_t owner = reinterpret_cast<std::uintptr_t>(ignore);
    if (!s_havePosition || owner != s_lastOwner || lengthSq(p - s_lastPosition) > 36.0f)
    {
        s_room = acoustics::Room();
        ++s_view;
    }
    s_lastOwner = owner;
    s_lastPosition = p;
    s_havePosition = true;
    if (active && e->getProperty("room-response") > 0.0f && e->getEaxVersion() > 0
        && world::objectManager && s_budget.take())
    {
        static const float d[8] = { 1, 0.707107f, 0, -0.707107f, -1, -0.707107f, 0, 0.707107f };
        const float reach = 24.0f;
        Vec3 dir = vec3(reach*d[s_room.next], 0, reach*d[(s_room.next+6)%8]);
        SoundObstructionPredicator filter(ignore);
        world::IObject* object = 0;
        Vec3 point = p, normal = vec3(0,0,0);
        int part = 0;
        const bool hit = world::objectManager->intersectLine(object, point, normal, part, p, dir,
                                                             &filter, false, false, false, true, 0);
        s_room.observe(hit ? 1.0f - length(point-p)/reach : 0.0f);
        ++s_rays;
    }
    else
        s_room = acoustics::Room();
    const float limit = acoustics::unit(*Vars::getFloat("sound-maxreverb", 0.5f));
    e->setProperty("facade-return", s_room.level < limit ? s_room.level : limit);
    // [CHOSEN, not recovered] #16. A direction needs all four opposite pairs.
    if (active && e->getProperty("facade-direction") > 0.0f)
    {
        const bool ready = s_room.complete && limit > 0.0f;
        e->setProperty("facade-axis", ready ? s_room.axis(0) : 0.0f);
        e->setProperty("facade-diagonal", ready ? s_room.axis(1) : 0.0f);
    }
}

} // namespace


// BfSound - construction, init and teardown


// Initializes the listener to identity and clears the sound state.
// BF2.exe 0x007DDE90
BfSound::BfSound()
    : m_refCount(1),
      m_showStats(false),
      m_showSoundSources(false),
      m_muteCount(0),
      m_savedMasterVolume(0.0f),
      m_windSound(0),
      m_windFactor(0.0f),
      m_windParam(0.0f),
      m_windPlaying(false),
      m_windOn(false),
      m_forceUpdate(false),
      m_windLeaving(false)                                  // [CHOSEN, not recovered]
{
    m_tinnitus.state   = 0;
    m_tinnitus.attack  = 0.5f;
    m_tinnitus.hold    = 2.0f;
    m_tinnitus.release = 2.0f;
    m_tinnitus.volume  = 0.8f;
    m_listenerMatrix   = Mat4::getIdentity();
    m_listenerVelocity = vec3(0.0f, 0.0f, 0.0f);
    for (int g = 0; g < 8; ++g)
    {
        m_groups[g].volume  = 1.0f;
        m_groups[g].current = 1.0f;
        m_groups[g].target  = 1.0f;
    }
    for (int s = 0; s < 4; ++s)
        m_muteStates[s] = false;
}

// Detaches the engine's file/trace sinks, releases the game sounds (not the menu
// sounds - their vector is only emptied, as shipped), clears the id map, unregisters both event
// handlers, and lets the members go.
// BF2.exe 0x007E1550
BfSound::~BfSound()
{
    g_system->storeAndTurnOffFPUExceptions();
    if (g_soundEngine)
    {
        g_soundEngine->setSoundFileIO(0);
        g_soundEngine->setSoundTrace(0);
    }
    for (unsigned int i = 0; i < m_sounds.size(); ++i)
        if (m_sounds[i])
            m_sounds[i]->release();
    m_menuSounds.clear();                    // std::vector::_Tidy - no release on the entries
    m_soundIds.clear();
    eventManager->unregisterEventHandler(ECCore, this);
    eventManager->unregisterEventHandler(ECSound, this);
    g_system->restoreFPUExceptions();
}

// Registers the debug-draw event and the two handlers, then hands the engine
// this object's file and trace sinks, the profiler client, a zero listener reverb, the
// usage-refcount property and - under opt-late-loading - interactive mode.
// BF2.exe 0x007D7060.
void BfSound::init()
{
    g_system->storeAndTurnOffFPUExceptions();
    eventManager->registerEvent(ECSound, 6000, std::string("drawSoundDebugPrimitives"));
    if (!eventManager->registerEventHandler(ECCore, this, 0))
    {
        Debug(DebugTypeError, "Sound/BfSound.cpp", 311, "")
            << "Failed to register BfSound as event handler for ECCore.";
        g_system->restoreFPUExceptions();
        return;
    }
    if (!eventManager->registerEventHandler(ECSound, this, 0))
    {
        Debug(DebugTypeError, "Sound/BfSound.cpp", 317, "")
            << "Failed to register BfSound as event handler for ECSound.";
        g_system->restoreFPUExceptions();
        return;
    }
    engine()->setSoundFileIO(this);
    engine()->setSoundTrace(this);
    engine()->setProfilerClient(profilerClient);
    engine()->setListenerReverb(0.0f);
    soundpolicy::session() = soundpolicy::Session();
    syncSoundMix(engine());
    engine()->setProperty("soundfile-use-usagerefcount", 1.0f);
    if (*s_optLateLoading)
        engine()->setInteractiveMode(true);
    g_system->restoreFPUExceptions();
}

// The IBase quartet
void  BfSound::addRef()  { ++m_refCount; }
int   BfSound::getRef()  { return m_refCount; }
// BF2.exe 0x007DE980
int   BfSound::release()
{
    const int r = --m_refCount;
    if (r == 0)
        delete this;                                                    // the +0x10 D0 dispatch
    return r;
}
// answers itself for IID_IBase (1) and for 9985003 [UNRESOLVED name - the facade's own
// interface id, not in Core/Ids.h; no recovered caller].
void* BfSound::queryInterface(unsigned int iid) const
{
    if (iid == 1)
        return const_cast<BfSound*>(this);
    return iid == 9985003u ? const_cast<BfSound*>(this) : 0;
}


// The per-frame update


// [CHOSEN, not recovered] Sound rework: the last tick took the listener from the player's camera.
namespace
{
bool s_listenerIsCamera = false;
// Steps handed over by the simulation and not run yet: the update is left to the next rendered frame,
// which carries no simulation step, so the two do not pile up in one long frame.
int  s_heldSteps = 0;
bool s_heldThisFrame = false;
}

// Builds the listener from the local human player: the camera's transformation
// (getTransformation(0.0f)) and, in first-person view inside a vehicle, the vehicle root's physics
// speed as the listener velocity - which also marks the wind sound active and remembers that root
// (as a WeakPtr) for the obstruction rays to ignore. Everything is then handed to the four-argument
// update. The image reuses the `steps` stack slot for the wind flag (`mov byte ptr [ebp+8], 0/1`)
// and passes the whole dword; with steps below 256 - always, the catch-up clamp is far lower - the
// upper bytes are zero and the flag is the plain bool written here.
// BF2.exe 0x007DE9A0
void BfSound::update(int steps)
{
    g_system->storeAndTurnOffFPUExceptions();
    if (steps <= 0 && !m_forceUpdate)
    {
        g_system->restoreFPUExceptions();
        return;
    }
    syncSoundMix(engine());
    // [CHOSEN, not recovered] Held back once at most; a step that finds one waiting runs both.
    if (s_listenerIsCamera && !m_forceUpdate && !s_heldSteps
        && engine()->getProperty("sound-rework") > 0.0f && engine()->getProperty("spread-load") > 0.0f)
    {
        s_heldSteps     = steps;
        s_heldThisFrame = true;
        g_system->restoreFPUExceptions();
        return;
    }
    runUpdate(steps + s_heldSteps);
    g_system->restoreFPUExceptions();
}

// [CHOSEN, not recovered] The body of retail's update, split off for the held steps.
void BfSound::runUpdate(int steps)
{
    frameclock::Scope clock(frameclock::Sound);
    s_heldSteps = 0;
    refreshSoundRules();
    g_system->storeAndTurnOffFPUExceptions();
    Vec3 velocity = vec3(0.0f, 0.0f, 0.0f);
    Mat4 listener = Mat4::getIdentity();
    bool windActive = false;
    m_ignoreObject = WeakPtr<world::IObject>(); // #16. Leaving a vehicle or switching to third person.
    world::IPlayer* player = world::playerManager->getLocalHumanPlayer();
    if (player)
    {
        world::ICameraObject* camera = player->getCamera();
#if !DEDICATED
        const Mat4* const other = camerasound::ear();       // [CHOSEN, not recovered] docs/cameras.md
        if (other)
        {
            listener = *other;
            if (world::IObject* const hull = camerasound::aboard())
                m_ignoreObject = hull->getWeakPtr();
        }
        else
#else
        const Mat4* const other = 0;
#endif
        if (camera)
            listener = camera->getTransformation(0.0f);
        if (!other && player->hasFirstPersonView())
        {
            world::IObject* vehicle = player->getVehicle();
            if (vehicle)
            {
                world::IObject* root = world::getRootParent(vehicle);
                world::IPhysicsNode* node = static_cast<world::IPhysicsNode*>(   // the +0x44 cache
                    world::object_detail::LayoutAccess::physicsNode(root));
                if (node)
                {
                    velocity   = node->getPositionalSpeed();
                    windActive = true;
                }
                m_ignoreObject = world::getRootParent(vehicle)->getWeakPtr();
            }
        }
    }
    update(steps, listener, velocity, windActive);
    s_listenerIsCamera = player && player->getCamera();     // [CHOSEN, not recovered]
    g_system->restoreFPUExceptions();
}

// [CHOSEN, not recovered] Sound rework (docs/retail-fixes.md). Only after a tick that took the
// listener from the local player's camera, so demo playback keeps its own. The engine points at
// m_listenerMatrix since that tick; zero steps ask it for the placement alone.
void refreshSoundListener()
{
    if (!s_listenerIsCamera || !g_bfSound)
        return;
    static_cast<BfSound*>(g_bfSound)->refreshListener();
}

void BfSound::refreshListener()
{
    world::IPlayer* player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    world::ICameraObject* camera = player ? player->getCamera() : 0;
    if (!camera)
        return;
#if !DEDICATED
    camerasound::level(*engine());                          // [CHOSEN, not recovered] docs/cameras.md
#endif
    if (s_heldSteps && !s_heldThisFrame)
    {
        runUpdate(s_heldSteps);
        return;
    }
    s_heldThisFrame = false;
    frameclock::Scope clock(frameclock::Sound);
    g_system->storeAndTurnOffFPUExceptions();
#if !DEDICATED
    const Mat4* const other = camerasound::ear();           // [CHOSEN, not recovered] docs/cameras.md
    m_listenerMatrix = other ? *other : camera->getTransformation(0.0f);
#else
    m_listenerMatrix = camera->getTransformation(0.0f);
#endif
    engine()->update(0);
    g_system->restoreFPUExceptions();
}

// [CHOSEN, not recovered] #21. Game thread, once per audio update. The
// global wind already includes weather. No local wind search or extra ray.
namespace {
ambience::Exposure listenerAir(const Vec3& p, const Vec3& speed, const Mat4& basis,
                               float roof, float cabin)
{
    float above = 0;
    auto* ground = static_cast<world::IHeightmapCluster*>(world::heightmapCluster);
    if (ground && std::isfinite(p.x) && std::isfinite(p.z) &&
        ground->isInsideHeightmapCluster(p.x,p.z) && ground->getHeightmapInWorldCoords(p.x,p.z)) {
        const float terrain = ground->getHeightInWorldCoords(p.x,p.z);
        const float water = ground->getWaterLevelInWorldCoords(p.x,p.z);
        above = p.y - (water > terrain ? water : terrain);
    }
    ambience::Point wind = {};
    if (world::windManager) {
        const Vec3& v = static_cast<world::WindManager*>(world::windManager)->getGlobalWind();
        if (std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z))
            wind = {v.x,v.y,v.z};
    }
    return ambience::exposure({speed.x,speed.y,speed.z}, wind,
        {basis.m[8],basis.m[9],basis.m[10]}, above, roof, cabin);
}
}

// Wind, group fades, the listener state (reverb from the environment probe on the
// matrix's translation, position = translation column, orientation = the Z row as facing and the
// Y row as up, velocity), then the engine's update - with one step while a forced update is
// pending, which is cleared once effect group 0's fader has reached its target.
// BF2.exe 0x007DEAE0
namespace { void beginObstructionUpdate(); }                // [CHOSEN, not recovered]
// Nobody of this computer sits in anything: he is on foot, dead or not there.
static bool isOutOfSeat()
{
    world::IPlayer* const own = world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    world::IObject* const seat = own && own->getIsAlive() ? own->getVehicle() : 0;
    return !seat || seat->queryInterface(world::IID_ISoldier) != 0;
}

void BfSound::update(int steps, const Mat4& listener, const Vec3& velocity, bool windActive)
{
    s_listenerIsCamera = false;                             // [CHOSEN, not recovered]
    beginObstructionUpdate();                               // [CHOSEN, not recovered]
    g_system->storeAndTurnOffFPUExceptions();
    if (steps > 0 || m_forceUpdate)
    {
        ISoundEngine* e = engine();
        syncSoundMix(e);
        // [CHOSEN, not recovered] Retail fix "The inside of a vehicle ends with it" (docs/retail-fixes.md). Only getting out of a seat ends its ambience: who had died in one, and whose
        // vehicle admin.restartMap then took away, heard it on foot in the next round.
        if (e->getTrigger() && isOutOfSeat())
        {
            if (std::getenv("BF2_AUDIO_TRACE"))
                std::fprintf(stderr, "[AUDIO] nobody sits in anything: the inside of a vehicle ends\n");
            e->setTrigger(0);
            e->setProperty("listener-3d-obstruction", 0.0f);
            stopWind();
        }
        const bool local = e->getProperty("sound-rework") >= 0.5f &&
                           e->getProperty("local-ambience") > 0.0f && !e->getInteractiveMode();
        const Vec3* translation = reinterpret_cast<const Vec3*>(&listener.m[12]);
        const float roof = computeListenerReverb(*translation);
        if (local) {
            const auto air = listenerAir(*translation,velocity,listener,roof,
                                         e->getProperty("listener-3d-obstruction"));
            e->setProperty("listener-air",air.mapLevel);
            // Fade a stopped listener even when a mod has a nonzero first
            // envelope value. The seat still decides whether wind can play.
            const float previous = m_windSound ? m_windParam : 0.0f;
            updateWind(windActive && air.motionSpeed > 0.0f);
            if (m_windSound && m_windLeaving)
                m_windParam = previous;
            else if (m_windSound && m_windFactor >= 1.0f)
                m_windParam = clampf(air.motionSpeed / m_windFactor, 0.0f, 1.0f);
        } else {
            updateWind(windActive);
        }
        fadeWind(m_forceUpdate ? 1 : steps);
        updateGroups();
        m_listenerVelocity = velocity;
        m_listenerMatrix   = listener;
        translation = reinterpret_cast<const Vec3*>(&m_listenerMatrix.m[12]);
        e->setListenerReverb(roof);
        updateAcousticSpace(e, *translation, m_ignoreObject.get());
        engine()->setListenerPosition(translation);
        engine()->setListenerOrientation(reinterpret_cast<const Vec3*>(&m_listenerMatrix.m[8]),
                                         reinterpret_cast<const Vec3*>(&m_listenerMatrix.m[4]));
        engine()->setListenerVelocity(&m_listenerVelocity);
        engine()->update(m_forceUpdate ? 1 : steps);
        e->setProperty("stat-rays", static_cast<float>(s_rays));
        e->setProperty("stat-reuse", static_cast<float>(s_reuse));
        if (m_forceUpdate && fabsf(m_groups[0].target - m_groups[0].current) <= 1.1920929e-7f)
            m_forceUpdate = false;
    }
    g_system->restoreFPUExceptions();
}

// [CHOSEN, not recovered] Seconds the wind takes to fade out when it is turned off; 0 = retail's stop,
// which lets the loop play to its end.
namespace { float* s_windFade = Vars::getFloat("sound-wind-fade", 0.3f); }

// The wind parameter is the listener speed over the setup factor, clamped to
// 0..1 (the sound's volume and pitch evaluators read it). While the listener is in a vehicle the
// wind follows the on/off request; out of one it is stopped.
// BF2.exe 0x007DEC10
void BfSound::updateWind(bool active)
{
    if (!m_windSound)
        return;
    m_windParam = clampf(length(m_listenerVelocity) / m_windFactor, 0.0f, 1.0f);
    // [CHOSEN, not recovered] With sound-wind-fade, a stop fades the wind out (fadeWind) instead of
    // letting its loop run to the end, still following the speed; a start while it fades brings it
    // back up. Zero keeps retail's stop.
    const bool fade = *s_windFade > 0.0f;
    if (active)
    {
        if (m_windOn != m_windPlaying)
        {
            if (m_windOn)
            {
                if (m_windLeaving)
                    m_windLeaving = false;
                else
                {
                    m_windGain.m_scale = 1.0f;
                    m_windSound->play();
                }
            }
            else if (fade)
                m_windLeaving = true;
            else
                m_windSound->stop();
            m_windPlaying = m_windOn;
        }
    }
    else
    {
        if (m_windPlaying)
        {
            if (fade)
                m_windLeaving = true;
            else
                m_windSound->stop();
        }
        m_windPlaying = false;
    }
    if (m_windLeaving && !fade)
    {
        m_windLeaving = false;
        m_windGain.m_scale = 1.0f;
        m_windSound->stop();
    }
}

// [CHOSEN, not recovered] docs/retail-fixes.md, "The wind fades out when it is turned off". The
// sound updates run at 30 Hz; a fade that reaches zero stops the voice at once.
void BfSound::fadeWind(int steps)
{
    if (!m_windSound || steps <= 0)
        return;
    const float seconds = *s_windFade;
    const float step = seconds > 0.0f ? static_cast<float>(steps) / (30.0f * seconds) : 1.0f;
    if (m_windLeaving)
    {
        m_windGain.m_scale -= step;
        if (m_windGain.m_scale <= 0.0f)
        {
            m_windGain.m_scale = 0.0f;
            m_windLeaving = false;
            m_windSound->forceStop();
        }
    }
    else if (m_windGain.m_scale < 1.0f)
        m_windGain.m_scale = m_windGain.m_scale + step < 1.0f ? m_windGain.m_scale + step : 1.0f;
}

// The mute-state table sets four group targets: group 0 goes silent under states 1 or 2, to 1/8
// under state 3 (help voice playing), to 1/4 under state 0; group 2 (the help voice itself) goes
// silent under states 1 or 2 and to 1/4 under state 0, and state 3 leaves it alone; groups 1 and 3
// go silent under state 1 and to 1/4 under state 0. Every fader chases its target by 1/15 per
// update, and the engine gets volume x fader for all eight groups. States 0 and 3 are one-shot:
// cleared here.
// BF2.exe 0x007DECC0
void BfSound::updateGroups()
{
    const bool s0 = m_muteStates[0], s1 = m_muteStates[1], s2 = m_muteStates[2], s3 = m_muteStates[3];
    m_groups[0].target = (s2 || s1) ? 0.0f : s3 ? 0.125f : s0 ? 0.25f : 1.0f;
    m_groups[1].target = s1 ? 0.0f : s0 ? 0.25f : 1.0f;
    m_groups[2].target = (s2 || s1) ? 0.0f : s0 ? 0.25f : 1.0f;
    m_groups[3].target = s1 ? 0.0f : s0 ? 0.25f : 1.0f;
    for (int g = 0; g < 8; ++g)
    {
        VolumeGroup& group = m_groups[g];
        const float current = group.current;
        const float target  = group.target;
        if (current <= target)
        {
            if (current < target)
            {
                float next = current + 0.06666667f;
                if (target < next)
                    next = target;
                group.current = next;
            }
        }
        else
        {
            float next = current - 0.06666667f;
            if (target >= next)
                next = target;
            group.current = next;
        }
        engine()->setVolumeForGroup(g, group.volume * group.current);
    }
    m_muteStates[3] = false;
    m_muteStates[0] = false;
}


// Sounds


// User data 0 is the owning object (the obstruction filter reads it), 1 and 2
// are the obstruction evaluator's own caches; 3D sounds get this facade as their evaluator.
// BF2.exe 0x007DE130
ISound* BfSound::createSound(ISoundTemplate* t, world::IObject* object)
{
    g_system->storeAndTurnOffFPUExceptions();
    ISound* s = t->createSound();
    s->setUserData(0, object);
    s->setUserData(1, 0);
    s->setUserData(2, 0);
    if (t->getIs3dSound())
        s->setObstructionEvaluator(this);
    g_system->restoreFPUExceptions();
    return s;
}

// BF2.exe 0x007DE1B0
void BfSound::loadSoundFiles()
{
    g_system->storeAndTurnOffFPUExceptions();
    classifySounds();                               // [CHOSEN, not recovered] sound rework
    engine()->loadSoundFiles();
    g_system->restoreFPUExceptions();
}

// BF2.exe 0x007DE1E0
ISoundEngine* BfSound::engine() const { return g_soundEngine; }

// BF2.exe 0x007DE210
void BfSound::playSound(int id)
{
    ISound* s = getSound(id);
    if (s)
        s->play();
}
// BF2.exe 0x007DE230
void BfSound::stopSound(int id)
{
    ISound* s = getSound(id);
    if (s)
        s->stop();
}
// BF2.exe 0x007DE250
void BfSound::playSound(const std::string& name) { playSound(getSoundId(name)); }
// BF2.exe 0x007DE270
void BfSound::stopSound(const std::string& name) { stopSound(getSoundId(name)); }

// BF2.exe 0x007DF8A0
int BfSound::getSoundId(const std::string& name) const
{
    std::map<std::string, int>::const_iterator it = m_soundIds.find(name);
    if (it == m_soundIds.end())
        return -1;
    return it->second;
}

// -1 is "no sound"; ids from 0x1000000 index the menu vector. No bounds check, as shipped.
// BF2.exe 0x007DF7D0
ISound* BfSound::getSound(int id) const
{
    if (id == -1)
        return 0;
    if (id < 0x1000000)
        return m_sounds[id];
    return m_menuSounds[id - 0x1000000];
}
// BF2.exe 0x007DE1F0
ISound* BfSound::getSound(const std::string& name) const { return getSound(getSoundId(name)); }

// `Sound.addSound <name>` (GameSounds.con). creates the template "S_Game_<name>"
// of class Sound (createTemplate makes it the active template, so the ObjectTemplate.* lines that
// follow in the script configure it), asks its engine template for a Sound, and files it under the
// bare name - replacing (and releasing) an earlier sound of that name.
// BF2.exe 0x007DF980
void BfSound::addSound(const std::string& name)
{
    world::IObjectTemplate* t =
        world::objectTemplateManager->createTemplate(9986001u, std::string("S_Game_") + name);
    ISoundObjectTemplate* soundTemplate = static_cast<SoundObjectTemplate*>(t);
    ISound* sound = 0;
    if (soundTemplate->impl())
        sound = soundTemplate->impl()->createSound();
    std::map<std::string, int>::iterator it = m_soundIds.find(name);
    if (it == m_soundIds.end())
    {
        m_soundIds[name] = static_cast<int>(m_sounds.size());
        m_sounds.push_back(sound);
    }
    else
    {
        const int id = it->second;
        if (m_sounds[id])
            m_sounds[id]->release();
        m_sounds[id] = sound;
    }
}

// Creates a 2D menu sound in group 3, assigning ID 0x1000000 + index.
// Loop count is zero for looping sounds, otherwise one.
// BF2.exe 0x007DFE40
void BfSound::addMenuSound(const std::string& name, const std::string& file, float volume, bool loop)
{
    ISoundTemplate* t = engine()->createTemplate();
    if (!t)
        return;
    setTemplateFilenames(t, file);
    t->setVolume(volume);
    t->setIs3dSound(false);
    t->setLoopCount(loop ? 0u : 1u);
    t->setStopType(0);
    // [CHOSEN, not recovered] docs/music.md: whatever its file is called, it is of a menu and not of the battle, and is not turned down with that (throughCamera).
    t->setFlags(t->getFlags() | 1u | static_cast<unsigned int>(soundmix::Interface + 1) << soundmix::ClassShift);
    t->setIsUsed();
    t->setVolumeGroup(3);
    ISound* sound = t->createSound();
    t->release();
    std::map<std::string, int>::iterator it = m_soundIds.find(name);
    if (it == m_soundIds.end())
    {
        m_soundIds[name] = static_cast<int>(m_menuSounds.size()) + 0x1000000;
        m_menuSounds.push_back(sound);
    }
    else
    {
        const int index = it->second - 0x1000000;
        if (m_menuSounds[index])
            m_menuSounds[index]->release();
        m_menuSounds[index] = sound;
    }
}

// the quality is clamped to 0..2, the provider name kept, the engine's code returned.
// BF2.exe 0x007DE290
int BfSound::initialize(int quality, const std::string& provider, int voices)
{
    g_system->storeAndTurnOffFPUExceptions();
    int q = quality;
    if (quality < 0)
        q = 0;
    else if (quality > 2)
        q = 2;
    m_providerName = provider;
    const int result = engine()->initialize(static_cast<SoundQuality>(q), m_providerName.c_str(), voices);
    s_havePosition = false;
    g_system->restoreFPUExceptions();
    return result;
}

// BF2.exe 0x007DE300
int BfSound::qualityLevel() const { return engine()->getQualityLevel(); }

// On the LOW quality level only the first trigger is accepted (numTriggers is
// the engine's +0x6C); the template is marked used and its engine template becomes the trigger.
// BF2.exe 0x007DE310
void BfSound::addTrigger(const std::string& name)
{
    if (engine()->getQualityLevel() != 2 || engine()->numTriggers() <= 0)
    {
        world::IObjectTemplate* t = world::objectTemplateManager->getTemplate(name, 9986001u);
        if (t)
        {
            ISoundObjectTemplate* soundTemplate = static_cast<SoundObjectTemplate*>(t);
            soundTemplate->setIsUsed();
            engine()->addTrigger(soundTemplate->impl());
        }
    }
}

// BF2.exe 0x007DE380
void BfSound::removeTrigger(SoundObjectTemplate* t)
{
    engine()->removeTrigger(static_cast<ISoundObjectTemplate*>(t)->impl());
}

void* BfSound::getTriggerList() { return 0; }

// BF2.exe 0x007DE3B0
void BfSound::setProperty(const std::string& name, float value)
{
    if (name == "sound-rework") {
        soundpolicy::session().request = std::isfinite(value) && value >= 0.5f ? 1 : 0;
        syncSoundMix(engine());
        return;
    }
    if (setSoundRule(name, value))                  // [CHOSEN, not recovered] sound rework
        return;
    engine()->setProperty(name.c_str(), value);
}

// BF2.exe 0x007DE3E0
std::string BfSound::getProperty(const std::string& name) const
{
    const float value = engine()->getProperty(name.c_str());
    std::stringstream out;
    out << value;
    return out.str();
}

// BF2.exe 0x007DE450
void BfSound::setReverb(const std::string& name)
{
    engine()->setReverb(name.c_str());
}

// The comma list is split the way the template filenames are (the image inlines
// its own copy of the parser over a local scratch string), the engine gets the pieces, and the
// four envelope numbers are stored with the state reset to 0.
// BF2.exe 0x007DF8D0
void BfSound::tinnitusSetup(const std::string& names, float attack, float hold, float release,
                            float volume)
{
    g_system->storeAndTurnOffFPUExceptions();
    if (engine())
    {
        std::vector<const char*> pieces;
        std::string scratch;
        parseTemplateFilenames(&pieces, &scratch, names);
        engine()->setTinnitusSound(pieces.empty() ? 0 : &pieces[0], static_cast<int>(pieces.size()));
        m_tinnitus.attack  = attack;
        m_tinnitus.hold    = hold;
        m_tinnitus.state   = 0;
        m_tinnitus.release = release;
        m_tinnitus.volume  = volume;
    }
    g_system->restoreFPUExceptions();
}

void* BfSound::getTinnitusSetup() const { return const_cast<TinnitusSetup*>(&m_tinnitus); }

// BF2.exe 0x007DE490
void BfSound::startTinnitus()
{
    g_system->storeAndTurnOffFPUExceptions();
    if (engine())
        engine()->startTinnitus(m_tinnitus.attack, m_tinnitus.hold, m_tinnitus.release,
                                m_tinnitus.volume, 0);
    m_tinnitus.state = 1;
    g_system->restoreFPUExceptions();
}
// BF2.exe 0x007DE4E0
void BfSound::stopTinnitus()
{
    g_system->storeAndTurnOffFPUExceptions();
    if (engine())
        engine()->stopTinnitus(true);
    m_tinnitus.state = 2;
    g_system->restoreFPUExceptions();
}
// The man-down variant holds forever (hold -1) and passes 1 as the engine's mode.
// BF2.exe 0x007DE520
void BfSound::startManDown()
{
    g_system->storeAndTurnOffFPUExceptions();
    if (engine())
        engine()->startTinnitus(m_tinnitus.attack, -1.0f, m_tinnitus.release, m_tinnitus.volume, 1);
    m_tinnitus.state = 1;
    g_system->restoreFPUExceptions();
}
// BF2.exe 0x007DE570
void BfSound::stopManDown()
{
    g_system->storeAndTurnOffFPUExceptions();
    if (engine())
        engine()->stopTinnitus(false);
    m_tinnitus.state = 2;
    g_system->restoreFPUExceptions();
}

// The wind sound's volume and pitch both follow m_windParam through the engine's
// host-evaluator hook (evaluator 0, the float's address).
// BF2.exe 0x007DE5B0
void BfSound::windSetup(const std::string& name, float factor)
{
    if (factor < 1.0f)
        factor = 1.0f;
    world::IObjectTemplate* t = world::objectTemplateManager->getTemplate(name, 9986001u);
    if (!t)
        return;
    ISoundObjectTemplate* soundTemplate = static_cast<SoundObjectTemplate*>(t);
    soundTemplate->setIsUsed();
    if (m_windSound)
    {
        m_windSound->release();
        m_windSound = 0;
    }
    m_windSound = soundTemplate->impl()->createSound();
    m_windParam = 0.0f;
    // [CHOSEN, not recovered] The template's envelope through a fade (scale 1 = retail's volume).
    m_windGain.m_sound = m_windSound;
    m_windGain.m_scale = 1.0f;
    m_windLeaving      = false;
    m_windSound->setVolumeEvaluator(&m_windGain, &m_windParam);
    m_windSound->setPitchEvaluator(0, &m_windParam);
    m_windFactor  = factor;
    m_windOn      = false;
    m_windPlaying = false;
}

// BF2.exe 0x007DE670
void BfSound::startWind()                                               // not on Low
{
    if (engine()->getQualityLevel() != 2)
        m_windOn = true;
}
// BF2.exe 0x007DE690
void BfSound::stopWind() { m_windOn = false; }

// BF2.exe 0x007DF060
bool BfSound::isOutdoors(const Vec3& position)
{
    return computeListenerReverb(position) == 0.0f;
}

void BfSound::setShowStats(bool b)               { m_showStats = b; }
// BF2.exe 0x007DE6A0
bool BfSound::getShowStats() const               { return m_showStats; }
// BF2.exe 0x007DE6B0
void BfSound::setShowSoundSources(bool b)        { m_showSoundSources = b; }
// BF2.exe 0x007DE6C0
bool BfSound::getShowSoundSources() const        { return m_showSoundSources; }

// a counted mute: the first mute saves the master volume and zeroes it, the
// matching unmute restores it. The count is decremented even below zero, as shipped.
// BF2.exe 0x007DE7B0
void BfSound::mute()
{
    if (m_muteCount == 0)
    {
        m_savedMasterVolume = engine()->getMasterVolume();
        engine()->setMasterVolume(0.0f);
    }
    ++m_muteCount;
}
// BF2.exe 0x007DE7F0
void BfSound::unmute()
{
    if (m_muteCount-- == 1)
        engine()->setMasterVolume(m_savedMasterVolume);
}

// BF2.exe 0x007DE820
void BfSound::setVolumeForGroup(int group, float volume)
{
    if (group >= 0 && group < 8)
        m_groups[group].volume = clampf(volume, 0.0f, 1.0f);
}
// BF2.exe 0x007DE860
float BfSound::getVolumeForGroup(int group) const                       // unsigned test
{
    if (static_cast<unsigned int>(group) >= 8u)
        return 1.0f;
    return m_groups[group].volume;
}

// BF2.exe 0x007DE890
void BfSound::setMuteState(MuteState state, bool b)                     // no range check
{
    m_muteStates[state] = b;
}

// every template of class Sound in the manager's creation-order list, one per line.
// BF2.exe 0x007DF810
std::string BfSound::getAllSoundTemplates() const
{
    std::ostringstream out;
    std::list<world::IObjectTemplate*>* templates = world::objectTemplateManager->getGlobalTemplateList();
    for (std::list<world::IObjectTemplate*>::iterator it = templates->begin(); it != templates->end(); ++it)
    {
        if ((*it)->getClassID() == 9986001u)
            out << (*it)->getName() << '\n';
    }
    return out.str();
}

// `sound.tweakTemplate` (audiotweak.con): six multipliers onto a Sound template.
// BF2.exe 0x007DE8B0
void BfSound::tweakTemplate(const std::string& name, float volume, float pitch, float minDistance,
                            float halfVolumeDistance, float reverbLevel, float soundRadius)
{
    world::IObjectTemplate* t = world::objectTemplateManager->getTemplate(name, 9986001u);
    if (t)
        static_cast<SoundObjectTemplate*>(t)->tweak(volume, pitch, minDistance, halfVolumeDistance,
                                                    reverbLevel, soundRadius);
}

// an empty name unloads (the engine gets a null).
// BF2.exe 0x007DE8F0
bool BfSound::loadMusic(const std::string& name)
{
    if (name == "")
        return engine()->loadMusic(0);
    return engine()->loadMusic(name.c_str());
}

// BF2.exe 0x007DE960
void BfSound::setForceUpdate()           { m_forceUpdate = true; }
// BF2.exe 0x007DE970
bool BfSound::getForceUpdate() const     { return m_forceUpdate; }


// ISoundFileIO - the engine reads its files through io::fileManager, so sounds inside the mounted
// archives resolve like every other asset. Handles are io::IStream pointers.

// BF2.exe 0x007DE6D0
void* BfSound::open(const char* name)
{
    return io::fileManager->open(std::string(name), io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0);
}
// BF2.exe 0x007DE710
int BfSound::close(void* handle)
{
    return static_cast<io::IStream*>(handle)->release();
}
// origins 0/1/2 seek; anything else only reports the position. A null handle answers 0.
// The +0x30/+0x34 slots the body dispatches are the repositionable extension this tree keeps on
// io::INonlinearStream (every file-like stream implements it); the handle is one of those.
// BF2.exe 0x007DE720
int BfSound::seek(void* handle, int offset, int origin)
{
    io::INonlinearStream* stream = static_cast<io::INonlinearStream*>(static_cast<io::IStream*>(handle));
    if (!stream)
        return 0;
    if (origin == 0)
        stream->seek(io::SEEKORIGIN_BEGIN, offset);
    else if (origin == 1)
        stream->seek(io::SEEKORIGIN_CURRENT, offset);
    else if (origin == 2)
        stream->seek(io::SEEKORIGIN_END, offset);
    return stream->getPosition();
}
// BF2.exe 0x007DE790
int BfSound::read(void* handle, void* buffer, int bytes)
{
    return static_cast<int>(static_cast<io::IStream*>(handle)->read(buffer, bytes));
}


// IEventListener - ECSound 6000 (the debug overlays), ECCore 3 CEPostLoad (the sound scripts and
// the engine's file load) and ECCore 9 CECollectSystemInfo (the "- Sound -" rows).

// BF2.exe 0x007DFF60; the retail console-output argument is the shared string at 0x00A02FF0.
void BfSound::handleEvent(EventCategory category, unsigned int id, EventNode* /*node*/, void* data)
{
    if (category == ECSound)
    {
        if (id == 6000)
        {
            drawStats();
            drawSoundSources();
        }
        else
        {
            Debug(DebugTypeError, "Sound/BfSound.cpp", 993, "") << "Unknown ECSound event: " << id;
        }
        return;
    }
    if (category != ECCore)
        return;
    if (id == 3)                                    // CEPostLoad
    {
        s_heldSteps = 0;
        s_listenerIsCamera = s_heldThisFrame = false;
        syncSoundMix(engine(), true);
        loadGameSounds();
        // BF2.exe 0x007E037B: AudioTweak uses Console's shared output object at 0x00A02FF0.
        std::string& out = io::Console::ignoredString_;
        io::mainConsole->run(std::string("Common/Sound/AudioTweak.con"), std::string(), std::string(),
                             std::string(), std::string(), std::string(), std::string(),
                             std::string(), std::string(), out);
        int fileCount = 0;
        const char* const* const files =
            static_cast<const char* const*>(g_soundEngine->getSoundFiles(&fileCount));
        NextLoadPart part;
        part.steps  = fileCount;
        part.weight = 1.0f;
        part.name   = "Sounds";
        eventManager->postEvent(ECCore, 4, &part, 0.0f);   // CEUpdateLoadStats
        // [CHOSEN, not recovered] docs/loading.md. Retail's sound DLL answers no names.
        io::IFileReadAhead* const readAhead = files ? static_cast<io::IFileReadAhead*>(
            io::fileManager->queryInterface(io::IID_IFileReadAhead)) : 0;
        if (readAhead)
            readAhead->beginReadAhead(files, static_cast<unsigned int>(fileCount));
        classifySounds();                           // [CHOSEN, not recovered] sound rework
        g_soundEngine->loadSoundFiles();
        if (readAhead)
            readAhead->endReadAhead();
    }
    else if (id == 9)                               // CECollectSystemInfo
    {
        typedef std::vector<std::pair<std::string, std::string> > InfoRows;
        InfoRows& rows = *static_cast<InfoRows*>(data);
        rows.push_back(std::make_pair(std::string("- Sound -"), std::string("")));
        rows.push_back(std::make_pair(std::string("Initialized"),
                                      std::string(engine()->isInitialized() ? "Yes" : "No")));
        if (engine()->isInitialized())
        {
            const SoundStats* stats = static_cast<const SoundStats*>(engine()->getStats());
            rows.push_back(std::make_pair(std::string("Provider"), std::string(stats->providerInfo)));
            rows.push_back(std::make_pair(std::string("MaxVoices"), formatString("%d", stats->maxVoices)));
            rows.push_back(std::make_pair(std::string("Quality"),
                                          formatString("%d", engine()->getQualityLevel())));
        }
    }
}

// the CEPostLoad arm's first half: the loading-screen text, room for 64 game
// sounds, GameSounds.con then ModGameSounds.con (each `Sound.addSound` + its ObjectTemplate lines),
// and every sound's template marked used so the engine loads its files.
// BF2.exe 0x007E0480; both scripts use the same retail output string at 0x00A02FF0.
void BfSound::loadGameSounds()
{
    eventManager->postEvent(ECHud, 7, const_cast<char*>("Loading Sounds.."), 0.0f);
    m_sounds.reserve(64);
    // BF2.exe 0x007E0543/0x007E0673: both game-sound scripts share output at 0x00A02FF0.
    std::string& out = io::Console::ignoredString_;
    io::mainConsole->run(std::string("Common/Sound/GameSounds.con"), std::string(), std::string(),
                         std::string(), std::string(), std::string(), std::string(), std::string(),
                         std::string(), out);
    io::mainConsole->run(std::string("Common/Sound/ModGameSounds.con"), std::string(), std::string(),
                         std::string(), std::string(), std::string(), std::string(), std::string(),
                         std::string(), out);
    for (unsigned int i = 0; i < m_sounds.size(); ++i)
        if (m_sounds[i])
            m_sounds[i]->getTemplate()->setIsUsed();
}

// Draws sound statistics when enabled and the console is closed: the lines go to the
// "DebugTextWriterFixed" singleton's +0x2C (queueGroupColoured) twice, a black shadow at (1,1) and
// green at (0,0), as BF2.exe 0x7E08D0 does (0x7E0E0A..0x7E0E63). The singleton is used unchecked, as there.
void BfSound::drawStats()
{
    if (!m_showStats || !io::mainConsole || io::mainConsole->getConsoleActive())
        return;
    const SoundStats* stats = static_cast<const SoundStats*>(g_bfSound->engine()->getStats());
    std::vector<std::string> lines;
    lines.reserve(32);
    if (stats)
    {
        lines.push_back(formatString("Provider            : %s", stats->providerInfo));
        lines.push_back(formatString("Quality Level       : %s", qualityToString(static_cast<SoundQuality>(engine()->getQualityLevel()))));
        lines.push_back(formatString("Playing samples     : %u", stats->playing));
        lines.push_back(formatString("Active samples      : %u", stats->waiting));
        lines.push_back(formatString("Inactive samples    : %u", stats->delayed));
        lines.push_back(formatString("Allocated voices    : %u", stats->sources));
        lines.push_back(formatString("Max voices          : %u", stats->maxVoices));
        lines.push_back(formatString("#Static buffers     : %u", stats->alBuffers));
        lines.push_back(formatString("Static buf mem MB   : %f", stats->loadedSampleBytes * 0.00000095367432));
        lines.push_back(formatString("#Streaming buffers  : %u", stats->streamingBuffers));
        lines.push_back(formatString("Streaming sys mem MB: %f", stats->streamedBytes * 0.00000095367432));
        lines.push_back(formatString("Streaming buf mem MB: %f", stats->streamingBufferBytes * 0.00000095367432));
        lines.push_back(formatString("Total buffer mem MB : %f",
                                     (stats->streamingBufferBytes + stats->loadedSampleBytes) * 0.00000095367432));
        lines.push_back(formatString("Loaded samples      : %u", stats->loadedFiles));
        lines.push_back(formatString("#Sounds             : %u", stats->sounds));
        lines.push_back(formatString("#Samples            : %u", stats->samples));
        lines.push_back(formatString("Master volume       : %f", engine()->getMasterVolume()));
        lines.push_back(formatString("Effects volume      : %f", engine()->getVolumeForGroup(0)));
        lines.push_back(formatString("Music volume        : %f", engine()->getVolumeForGroup(1)));
        lines.push_back(formatString("Doppler effect      : %f", engine()->getDopplerEffect()));
        lines.push_back(formatString("Interactive Mode    : %s", engine()->getInteractiveMode() ? "Yes" : "No"));
        const Vec3* listener = engine()->getListenerPosition();
        lines.push_back(formatString("Listener position   : %f/%f/%f", listener->x, listener->y, listener->z));
        lines.push_back(formatString("Listener reverb     : %f", engine()->getListenerReverb()));
        // [CHOSEN, not recovered] Sound rework: what the voices went through since the start.
        lines.push_back(formatString("Voices peak/cut     : %.0f / %.0f", engine()->getProperty("stat-peak-voices"),
                                     engine()->getProperty("stat-cut")));
        lines.push_back(formatString("Resumed/late/limited: %.0f / %.0f / %.0f", engine()->getProperty("stat-resumed"),
                                     engine()->getProperty("stat-late"), engine()->getProperty("stat-limited")));
        lines.push_back(formatString("Duck dB / shock     : %.1f / %.2f", engine()->getProperty("stat-duck"),
                                     engine()->getProperty("stat-shock")));
        // [CHOSEN, not recovered] #16. All three values describe the active shock's source.
        lines.push_back(formatString("Shock m/peak/cover  : %.1f / %.3f / %.2f",
                                     engine()->getProperty("stat-shock-distance"),
                                     engine()->getProperty("stat-shock-peak"), engine()->getProperty("stat-cover")));
        lines.push_back(formatString("Facade return       : %.2f", engine()->getProperty("facade-return")));
        lines.push_back(formatString("Rays / extra / reuse: %.0f / %u / %.0f", engine()->getProperty("stat-rays"),
                                     s_budget.used, engine()->getProperty("stat-reuse")));
        // ("Update              : %f", 0.0) follows behind the [UNRESOLVED] global ds:0x9EB384.
    }
    else
    {
        lines.push_back(std::string("No stats available."));
    }
    geom::IDebugTextWriter* writer =
        static_cast<geom::IDebugTextWriter*>(classManager->getSingleton(std::string("DebugTextWriterFixed")));
    writer->queueGroupColoured(1, 1, 0xFF000000u, lines, 0, 0, 0);
    writer->queueGroupColoured(0, 0, 0xFF00FF00u, lines, 0, 0, 0);
}

namespace {

// BF2.exe 0x7E1490: a row vector times the matrix, all four inputs read before any output is
// stored (drawSoundSources passes the same vector for both).
void transformRow(float* v, const Mat4& m)
{
    const float x = v[0], y = v[1], z = v[2], w = v[3];
    v[0] = x * m.m[0] + w * m.m[12] + y * m.m[4] + z * m.m[8];
    v[1] = x * m.m[1] + w * m.m[13] + y * m.m[5] + z * m.m[9];
    v[2] = x * m.m[2] + w * m.m[14] + y * m.m[6] + z * m.m[10];
    v[3] = w * m.m[15] + y * m.m[7] + z * m.m[11] + x * m.m[3];
}

} // namespace

// BF2.exe 0x7E0E80. For each playing sample: its V/O/P values as text at the projected position
// when it is inside the clip volume (black at +2, white at +1), a blue cross 0.4 long through it,
// a blue circle at minDistance, a green one at maxDistance (twice minDistance when not positive),
// and a red velocity line when the velocity is longer than sqrt(0.1). The four singletons are
// looked up before the count is tested and used unchecked. The shipped BF2Audio.dll returns no
// samples, so retail never enters the loop. Text dispatch is RendDX9 table 0x1020CD10 +0x2C
// at BF2.exe 0x7E11E0/0x7E1201, the shared writer's queueGroupColoured.
void BfSound::drawSoundSources()
{
    if (!m_showSoundSources)
        return;
    int count = 0;
    const PlayingSampleInfo* sample = engine()->queryPlayingSamples(&count);
    geom::IDebugCircleDrawer* circleDrawer =
        static_cast<geom::IDebugCircleDrawer*>(classManager->getSingleton(std::string("DebugCircleDrawer")));
    geom::IDebugLineDrawer* lineDrawer =
        static_cast<geom::IDebugLineDrawer*>(classManager->getSingleton(std::string("DebugLineDrawer")));
    geom::IDebugTextWriter* textWriter =
        static_cast<geom::IDebugTextWriter*>(classManager->getSingleton(std::string("DebugTextWriter")));
    dx9rend::IRenderer* renderer =
        static_cast<dx9rend::IRenderer*>(classManager->getSingleton(std::string("Renderer")));
    for (int i = 0; i < count; ++i, ++sample)
    {
        const float x = sample->position.x;
        const float y = sample->position.y;
        const float z = sample->position.z;

        float clip[4] = { x, y, z, 1.0f };
        transformRow(clip, *renderer->getRenderView()->getInverseViewMatrixPtr());   // +0x48 -> +0x68
        transformRow(clip, *renderer->getRenderView()->getProjectionMatrixPtr());    // +0x48 -> +0x6C
        const float w = clip[3];
        if (clip[0] >= -w && clip[0] < w && clip[1] >= -w && clip[1] < w && clip[2] >= 0.0f && clip[2] < w)
        {
            const float* viewport = renderer->getRenderView()->getViewport();        // +0x14
            const float inverseW = 1.0f / w;
            const int sx = static_cast<int>((clip[0] * inverseW + 1.0f) * viewport[2] * 0.5f);
            const int sy = static_cast<int>((1.0f - clip[1] * inverseW) * viewport[3] * 0.5f);
            std::vector<std::string> lines;
            char text[400];
            std::sprintf(text, "O: %.2f", static_cast<double>(sample->obstruction));
            lines.push_back(std::string(text));
            std::sprintf(text, "V: %.2f", static_cast<double>(sample->volume));
            lines.push_back(std::string(text));
            std::sprintf(text, "P: %.2f", static_cast<double>(sample->pitch));
            lines.push_back(std::string(text));
            textWriter->queueGroupColoured(sx + 2, sy + 2, 0xFF000000u, lines, 0, 0, 0);
            textWriter->queueGroupColoured(sx + 1, sy + 1, 0xFFFFFFFFu, lines, 0, 0, 0);
        }

        lineDrawer->drawD3dxLine(x - 0.2f, y, z, x + 0.2f, y, z, 0xFF0000FFu, 1.0f);
        lineDrawer->drawD3dxLine(x, y - 0.2f, z, x, y + 0.2f, z, 0xFF0000FFu, 1.0f);
        lineDrawer->drawD3dxLine(x, y, z - 0.2f, x, y, z + 0.2f, 0xFF0000FFu, 1.0f);

        Vec3 up;
        up.x = 0.0f; up.y = 1.0f; up.z = 0.0f;
        circleDrawer->drawCircle(up, sample->position, sample->minDistance, 0xFF0000FFu, false, 0xFF);
        const float outer = sample->maxDistance > 0.0f ? sample->maxDistance
                                                       : sample->minDistance + sample->minDistance;
        circleDrawer->drawCircle(up, sample->position, outer, 0xFF00FF00u, false, 0xFF);

        const Vec3 v = sample->velocity;
        if (v.x * v.x + v.z * v.z + v.y * v.y > 0.1f)
            lineDrawer->drawD3dxLine(x, y, z, x + v.x, y + v.y, z + v.z, 0xFFFF0000u, 1.0f);
    }
}


// Returns obstruction in [0, 1] for a sound at the supplied position; one means fully obstructed.

// [CHOSEN, not recovered] docs/retail-fixes.md: Obstruction rays are shared. The flag marks an answer
// of zero as known, which the shipped packing cannot tell from none.
namespace {
const unsigned int kObstructionKnown = 0x80000000u;

// Two sounds of one object within a metre hear the same walls. One update long.
struct SharedObstruction
{
    const world::IObject* root;
    int                   x, y, z;
    float                 radius;
    bool operator==(const SharedObstruction& o) const
    {
        return root == o.root && x == o.x && y == o.y && z == o.z && radius == o.radius;
    }
    unsigned slot() const
    {
        return ((reinterpret_cast<std::uintptr_t>(root)>>4) ^ (x*73856093u)
                ^ (y*19349663u) ^ (z*83492791u)) & 511u;
    }
};
// [CHOSEN, not recovered] #16. Exact comparisons on hits. A collision costs
// a fresh query but never reuses a different owner's cover. No per-tick heap.
struct CachedAnswer {
    SharedObstruction place;
    float total;
    unsigned word, generation;
};
CachedAnswer s_sharedObstruction[512] = {};
unsigned s_generation = 1;
int s_obstructionRefreshes = 0;
const int kObstructionRefreshes = 24;       // renewals per update; first answers are never put off

// The shipped reuse count: more updates for a farther sound.
void keepObstruction(ISound* sound, float obstruction, float d)
{
    if (d >= 1000.0f)
        d = 1000.0f;
    const unsigned int frames = static_cast<unsigned int>(static_cast<int>(expf(d * 0.01f + 1.0f)));
    unsigned int reuse = frames + static_cast<unsigned int>(*s_obstructionReuseFrames);
    if (reuse > static_cast<unsigned int>(*s_obstructionMaxReuseFrames))
        reuse = static_cast<unsigned int>(*s_obstructionMaxReuseFrames);
    const unsigned int packed = kObstructionKnown | ((reuse & 0x7FFFu) << 16)
        | (static_cast<unsigned int>(static_cast<int>(obstruction * 65535.0f)) & 0xFFFFu);
    sound->setUserData(2, reinterpret_cast<void*>(static_cast<size_t>(packed)));
}

void beginObstructionUpdate()
{
    if (++s_generation == 0)
    {
        for (auto& answer : s_sharedObstruction) answer.generation = 0;
        s_generation = 1;
    }
    s_obstructionRefreshes = 0;
}
}

// BF2.exe 0x007DF090, ISoundTrace face at complete-object +0x10.
// Retail's unordered near-ray and normalization branches differ from these predicates.
float BfSound::evaluate(ISound* sound, const Math::Vec3* position)
{
    if (*s_obstructionDisable || !world::objectManager)
    {
        sound->setUserData(1, 0);
        sound->setUserData(2, 0);
        return 0.0f;
    }
    Vec3 from[3];
    Vec3 dir[3];
    for (int r = 0; r < 3; ++r)
    {
        from[r] = vec3(0.0f, 0.0f, 0.0f);
        dir[r]  = vec3(0.0f, 0.0f, 0.0f);
    }
    const Vec3* listener = engine()->getListenerPosition();
    dir[0] = *position - *listener;
    float radius = sound->getTemplate()->getRadius();
    if (radius <= 0.0f)
        radius = 0.05f;
    const float distance = sqrtf(lengthSq(dir[0])) - radius - *s_listenerRadius;
    if (distance <= 0.0f)
    {
        sound->setUserData(1, 0);
        sound->setUserData(2, 0);
        return 0.0f;
    }

    const unsigned word = static_cast<unsigned>(reinterpret_cast<size_t>(sound->getUserData(1)));
    const acoustics::Path path = {listener->x, listener->y, listener->z,
                                  position->x, position->y, position->z, s_view};
    const bool valid = s_cover ? s_history.matches(word, path, distance) : word <= 2;
    if (*s_obstructionOpt1)
    {
        const unsigned int cached = static_cast<unsigned int>(reinterpret_cast<size_t>(sound->getUserData(2)));
        const unsigned int left   = (cached & ~kObstructionKnown) >> 16;
        // Past the share of one update an old answer stands a little longer.
        const bool renewal = (!valid || !left) && (cached & kObstructionKnown) != 0;
        if (renewal && ++s_obstructionRefreshes > kObstructionRefreshes)
        {
            // A camera cut can invalidate every active voice at once. Stay
            // neutral until the next refresh rather than replay the old wall.
            if (!valid)
            {
                sound->setUserData(1, 0);
                sound->setUserData(2, reinterpret_cast<void*>(static_cast<size_t>(kObstructionKnown)));
                return 0.0f;
            }
            ++s_reuse;
            return static_cast<float>(cached & 0xFFFFu) * 1.5259022e-05f;
        }
        if (valid && left)
        {
            ++s_reuse;
            const unsigned int next = ((left - 1) << 16) | (cached & (kObstructionKnown | 0xFFFFu));
            sound->setUserData(2, reinterpret_cast<void*>(static_cast<size_t>(next)));
            return static_cast<float>(next & 0xFFFFu) * 1.5259022e-05f;    // 1 / 65535
        }
    }
    sound->setUserData(2, 0);
    frameclock::Scope clock(frameclock::SoundRays);
    world::IObject* const soundOwner = static_cast<world::IObject*>(sound->getUserData(0));
    const SharedObstruction place = { soundOwner ? world::getRootParent(soundOwner) : 0,
                                      static_cast<int>(floorf(position->x)), static_cast<int>(floorf(position->y)),
                                      static_cast<int>(floorf(position->z)), s_cover ? radius : 0.0f };
    const unsigned key = s_cover ? s_history.remember(path, radius + *s_listenerRadius + 2.0f) : 0;
    CachedAnswer& shared = s_sharedObstruction[place.slot()];
    if (*s_obstructionOpt1 && shared.generation == s_generation && place == shared.place)
    {
        const unsigned saved = s_cover ? acoustics::tag(key, acoustics::wall(shared.word,0), shared.word,
                                                       (shared.word & 0x80000000u)!=0) : shared.word;
        sound->setUserData(1, reinterpret_cast<void*>(static_cast<size_t>(saved)));
        ++s_reuse;
        keepObstruction(sound, shared.total, distance);
        return shared.total;
    }

    Vec3 n = dir[0];
    normalise(n);
    listener = engine()->getListenerPosition();
    from[0] = *listener + n * *s_listenerRadius;
    const float reach = radius + *s_listenerRadius;
    dir[0] = dir[0] - n * reach;
    Vec3 up = (fabsf(n.y) >= 0.99f) ? vec3(1.0f, 0.0f, 0.0f) : vec3(0.0f, 1.0f, 0.0f);
    const Vec3 right = cross(up, n);
    up = cross(n, right);
    listener = engine()->getListenerPosition();
    from[1] = *listener + right * *s_listenerRadius;
    dir[1]  = (*position + right * radius) - from[1];
    listener = engine()->getListenerPosition();
    from[2] = *listener + up * *s_listenerRadius;
    dir[2]  = (*position + up * radius) - from[2];

    world::IObject* hitObject = 0;
    Vec3 hitPoint[3];
    for (int r = 0; r < 3; ++r)
        hitPoint[r] = vec3(0.0f, 0.0f, 0.0f);
    Vec3 hitNormal = vec3(0.0f, 0.0f, 0.0f);
    int  hitPart   = 0;
    const bool near = distance <= 40.0f;
    const unsigned int rayCount = near ? 3u : 1u;
    const unsigned int start = *s_obstructionOpt0 && valid ? (word & 3u) % rayCount : 0;
    SoundObstructionPredicator predicator(m_ignoreObject.get(), s_cover ? place.root : 0);
    unsigned int i = start;
    const unsigned int end = start + rayCount;
    unsigned int clearRay = start, hits = 0, tested = 0;
    for (; i < end; ++i)
    {
        // After the first opening retail would stop. Only these extra rays
        // compete with the facade probe. Far sources always get one segment.
        if (tested > hits && (!s_cover || !s_budget.take())) break;
        const unsigned ray = i % rayCount;
        // The scene query performs a separate heightmap intersection. Charge it
        // to the same budget, even though it travels along the existing segment.
        const bool terrain = s_cover && !tested && world::heightmapCluster && s_budget.take();
        s_rays += terrain ? 2 : 1;
        ++tested;
        if (world::objectManager->intersectLine(hitObject, hitPoint[ray], hitNormal, hitPart,
                                                from[ray], dir[ray], &predicator,
                                                near, true, terrain, true, 0))
        {
            ++hits;
            if (terrain && !hitObject) break; // a ridge, not an aperture
        }
        else if (tested == hits+1)
            clearRay = ray;
    }

    float obstruction = 0.0f;
    if (s_cover)
        obstruction = acoustics::screen(hits, tested, *s_obstructionMax);
    const unsigned saved = s_cover ? acoustics::tag(key, obstruction, clearRay, hits>0 && hits<tested) : clearRay;
    sound->setUserData(1, reinterpret_cast<void*>(static_cast<size_t>(saved)));
    if (!s_cover && i == end && hits == rayCount)
    {
        world::IObject* owner = static_cast<world::IObject*>(sound->getUserData(0));
        if (!owner || world::getRootParent(owner) != world::getRootParent(hitObject))
        {
            const float blocked   = length(hitPoint[0] - from[0]);
            const float invRadius = 1.0f / *s_obstructionRadius;
            const float remaining = (distance - blocked) * invRadius;
            const float a1 = atan2f(blocked * invRadius, 1.0f);
            const float a2 = atan2f(remaining, 1.0f);
            obstruction = clampf((1.0f - (a1 + a2) * 0.31830987f) * *s_obstructionMax, 0.0f, 1.0f);
        }
    }
    // [CHOSEN, not recovered] docs/weather.md: nothing at all without snow, mist or sand.
    if (const float muffled = weather::sounds::muffled(distance))
        obstruction = 1.0f - (1.0f - obstruction) * (1.0f - muffled);
    if (const float dull = camerasound::dull())             // docs/cameras.md: the microphone of a camera
        obstruction = 1.0f - (1.0f - obstruction) * (1.0f - dull);
    if (*s_obstructionOpt1)
    {
        shared = CachedAnswer{place, obstruction, saved, s_generation};
        keepObstruction(sound, obstruction, distance);
    }
    return obstruction;
}
#endif // !DEDICATED


// Console bindings for game-side sound settings and diagnostics.

namespace {

const char* const kBfSoundConsoleTag = "sound.bfsound";     // [CHOSEN] list tag

// with ECX = 9986001: objectTemplateManager->getActiveObjectTemplate(), then
// getTemplate(active, cid) - null unless the active template is a Sound.
inline SoundObjectTemplate* activeSoundTemplate()
{
    return static_cast<SoundObjectTemplate*>(world::getActiveTemplate(9986001u));
}
inline ISoundObjectTemplate* soundTemplate() { return activeSoundTemplate(); }
inline ISoundTemplate*       soundImpl()     { return getActiveSoundObjectTemplate(); }

} // namespace

BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 17)
// [CHOSEN, not recovered] #15. Read text to let old mods omit fields and tolerate malformed
// optional values. Only the client classifier consumes these settings, once per template.
BF2_CONSOLE_PROPERTY_FN_VALUE(soundCategory, std::string, activeSoundTemplate() != 0,
    activeSoundTemplate()->m_profile.getCategory(), activeSoundTemplate()->m_profile.setCategory, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(soundRole, std::string, activeSoundTemplate() != 0,
    activeSoundTemplate()->m_profile.getRole(), activeSoundTemplate()->m_profile.setRole, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(soundGainScale, std::string, activeSoundTemplate() != 0,
    activeSoundTemplate()->m_profile.getGain(), activeSoundTemplate()->m_profile.setGain, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(soundRangeScale, std::string, activeSoundTemplate() != 0,
    activeSoundTemplate()->m_profile.getRange(), activeSoundTemplate()->m_profile.setRange, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(soundBass, std::string, activeSoundTemplate() != 0,
    activeSoundTemplate()->m_profile.getBass(), activeSoundTemplate()->m_profile.setBass, kBfSoundConsoleTag)
// Sound-object template properties.
// ELF 0x083DD510/0x083DDBC0/0x083DE270, client 0x007D7580/0x007D7780/0x007D79B0,
// dedicated PE 0x006FD050/0x006FD270/0x006FD490 own input before selecting Sound.
BF2_CONSOLE_PROPERTY_FN_VALUE(soundFilename, std::string, soundTemplate() != 0,
                        soundTemplate()->getFilename(), soundTemplate()->setFilename, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(volumeEnvelope, std::string, soundTemplate() != 0,
                        soundTemplate()->getVolumeEnvelope(), soundTemplate()->setVolumeEnvelope, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(pitchEnvelope, std::string, soundTemplate() != 0,
                        soundTemplate()->getPitchEnvelope(), soundTemplate()->setPitchEnvelope, kBfSoundConsoleTag)
// Delta formatters: PE 0x007D7BF0 (integer 1), 0x007D7F40 (0.5),
// 0x007D9E90 (float 1), 0x007D8B00 (0.01); shared ELF 0x083DEA80..0x083E7E20.
BF2_CONSOLE_PROPERTY_FN_RANGED_T(loopCount, int, soundTemplate() != 0,
                        soundTemplate()->getLoopCount(), soundTemplate()->setLoopCount, 0, 100000, 1, kBfSoundConsoleTag)
// ELF 0x083DF520/0x083DFFE0/0x083E0AA0/0x083E1560/0x083E2020:
// ordered comparisons clamp finite outliers and leave NaN unchanged.
// Client hooks 0x007D7EF0/0x007D8250/0x007DA580/0x007D87F0;
// dedicated hooks 0x006FDA00/0x006FDD70/0x006FF0A0/0x006FE250.
BF2_CONSOLE_PROPERTY_FN_RANGED_ORDERED_T(minDistance, float, soundTemplate() != 0,
                        soundTemplate()->getMinDistance(), soundTemplate()->setMinDistance, 0.01f, 30000.0f, 0.5f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_ORDERED_T(halfVolumeDistance, float, soundTemplate() != 0,
                        soundTemplate()->getHalfVolumeDistance(), soundTemplate()->setHalfVolumeDistance, 0.0f, 30000.0f, 1.0f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_ORDERED_T(volume, float, soundTemplate() != 0,
                        soundTemplate()->getVolume(), soundTemplate()->setVolume, 0.0f, 1.0f, 0.01f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_ORDERED_T(pitch, float, soundTemplate() != 0,
                        soundTemplate()->getPitch(), soundTemplate()->setPitch, 0.2f, 5.0f, 0.01f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_ORDERED_T(reverbLevel, float, soundTemplate() != 0,
                        soundTemplate()->getReverbLevel(), soundTemplate()->setReverbLevel, 0.0f, 1.0f, 0.01f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN(soundRadius, float, soundTemplate() != 0,
                        soundTemplate()->getSoundRadius(), soundTemplate()->setSoundRadius, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN(lowSamples, int, soundTemplate() != 0,
                        soundTemplate()->getLowSamples(), soundTemplate()->setLowSamples, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN(mediumSamples, int, soundTemplate() != 0,
                        soundTemplate()->getMediumSamples(), soundTemplate()->setMediumSamples, kBfSoundConsoleTag)
// Engine-template properties.
BF2_CONSOLE_PROPERTY_FN(is3dSound, bool, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getIs3dSound(), soundImpl()->setIs3dSound, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN(stopType, int, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getStopType(), soundImpl()->setStopType, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_T(pan, float, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getPan(), soundImpl()->setPan, 0.0f, 1.0f, 0.01f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN(position, Vec3, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getPosition(), soundImpl()->setPosition, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN(coneDirection, Vec3, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getDirection(), soundImpl()->setDirection, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_T(coneInnerAngle, float, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getConeInnerAngle(), soundImpl()->setConeInnerAngle, 0.0f, 360.0f, 1.0f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_T(coneOuterAngle, float, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getConeOuterAngle(), soundImpl()->setConeOuterAngle, 0.0f, 360.0f, 1.0f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_T(coneOuterVolume, float, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getConeOuterVolume(), soundImpl()->setConeOuterVolume, 0.0f, 1.0f, 0.01f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_T(globalEffectLevel, float, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getGlobalEffectLevel(), soundImpl()->setGlobalEffectLevel, 0.0f, 1.0f, 0.01f, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN(volumeGroup, int, soundTemplate() != 0 && soundImpl() != 0,
                        soundImpl()->getVolumeGroup(), soundImpl()->setVolumeGroup, kBfSoundConsoleTag)

// ELF 0x083E8CA0..0x083F10D0 and dedicated PE from 0x007003C0 retain these
// registrations even with the null sound facade; client PE starts at 0x007DAA80.
namespace {

inline bool facadeActive() { return g_bfSound != 0; }
inline bool engineActive() { return getSoundEngineAccess() != 0; }

void consoleRemoveAllTriggers()                              { getSoundEngineAccess()->removeAllTriggers(); }
void consoleAddSound(const std::string& name)                { g_bfSound->addSound(name); }
void consolePlaySound(const std::string& name)               { g_bfSound->playSound(name); }
void consoleStopSound(const std::string& name)               { g_bfSound->stopSound(name); }
void consoleAddTrigger(const std::string& name)              { g_bfSound->addTrigger(name); }
void consoleSetReverb(const std::string& name)               { g_bfSound->setReverb(name); }
void consoleSetProperty(const std::string& name, float v)    { g_bfSound->setProperty(name, v); }
void consoleWindSetup(const std::string& name, float factor) { g_bfSound->windSetup(name, factor); }
void consoleSetVolumeForGroup(int group, float volume)       { g_bfSound->setVolumeForGroup(group, volume); }
std::string consoleGetAllSoundTemplates()                    { return g_bfSound->getAllSoundTemplates(); }
void consoleTinnitusSetup(const std::string& names, float attack, float hold, float release, float volume)
{
    g_bfSound->tinnitusSetup(names, attack, hold, release, volume);
}

// The longhand rows: the generated constructor's stores (name, type, arity, return type, argument
// types, conversion flags, list registration) and an executor that runs the call and clears
// m_hasReturnValue. Same base and hook set as the macro-generated classes.
class SoundConsoleBinding : public ConsoleObjectBaseImpl
{
protected:
    SoundConsoleBinding(const char* function, int minArgs, int maxArgs, const char* returnType)
    {
        m_objectName     = consoleDefaultName();
        m_access         = consoleDefaultAccess();
        m_category       = consoleDefaultCategory();
        m_functionName   = function;
        m_type           = 0;
        m_minNoArgs      = minArgs;
        m_maxNoArgs      = maxArgs;
        m_returnType     = returnType;
        m_hasReturnValue = false;
        m_isDynamic      = false;
    }
    void arguments(const char* a0, const char* a1 = 0, const char* a2 = 0, const char* a3 = 0,
                   const char* a4 = 0, const char* a5 = 0, const char* a6 = 0)
    {
        const char* types[7] = { a0, a1, a2, a3, a4, a5, a6 };
        int n = 0;
        for (; n < 7 && types[n]; ++n)
        {
            m_argTypes[n] = types[n];
            m_argNeedsConversion[n] = (std::string(types[n]) == "std::string") ? 0 : -1;
        }
        consoleBindingList(kBfSoundConsoleTag).push_back(this);
    }
public:
    virtual bool isObjectActive() const { return facadeActive(); }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};

// Initializes sound with quality, provider, and voice count; discards the status code.
class SoundInitializeBinding : public SoundConsoleBinding
{
public:
    SoundInitializeBinding() : SoundConsoleBinding("initialize", 3, 3, "SoundInitResult")
    { arguments("int", "std::string", "int"); }
    virtual void executeObjectMethod()
    {
        if (m_argCount != 3) return;
        const int quality = BF2_CC_ARG(int, 0);
        const std::string provider = BF2_CC_ARG(std::string, 1);
        const int voices = BF2_CC_ARG(int, 2);
        m_hasReturnValue = false;
        g_bfSound->initialize(quality, provider, voices);
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(int, 1)
        BF2_CC_CONVERT(std::string, 2)
        BF2_CC_CONVERT(int, 3)
    }
};

// Adds a menu sound; omitted volume and loop default to 1.0 and false.
class SoundAddMenuSoundBinding : public SoundConsoleBinding
{
public:
    SoundAddMenuSoundBinding() : SoundConsoleBinding("addMenuSound", 2, 4, "void")
    { arguments("std::string", "std::string", "float", "bool"); }
    virtual void executeObjectMethod()
    {
        if (m_argCount < 2 || m_argCount > 4) return;
        const std::string name = BF2_CC_ARG(std::string, 0);
        const std::string filename = BF2_CC_ARG(std::string, 1);
        const float volume = m_argCount >= 3 ? BF2_CC_ARG(float, 2) : 1.0f;
        const bool loop = m_argCount == 4 ? BF2_CC_ARG(bool, 3) : false;
        m_hasReturnValue = false;
        g_bfSound->addMenuSound(name, filename, volume, loop);
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(std::string, 2)
        BF2_CC_CONVERT(float, 3)
        BF2_CC_CONVERT(bool, 4)
    }
};

// Queries a property and discards the returned string.
class SoundGetPropertyBinding : public SoundConsoleBinding
{
public:
    SoundGetPropertyBinding() : SoundConsoleBinding("getProperty", 1, 1, "std::string")
    { arguments("std::string"); }
    virtual void executeObjectMethod()
    {
        if (m_argCount != 1) return;
        const std::string name = BF2_CC_ARG(std::string, 0);
        m_hasReturnValue = false;
        g_bfSound->getProperty(name);
    }
    virtual void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(std::string, 1) }
};

// Applies six named template multipliers.
class SoundTweakTemplateBinding : public SoundConsoleBinding
{
public:
    SoundTweakTemplateBinding() : SoundConsoleBinding("tweakTemplate", 7, 7, "void")
    { arguments("std::string", "float", "float", "float", "float", "float", "float"); }
    virtual void executeObjectMethod()
    {
        if (m_argCount != 7) return;
        const std::string name = BF2_CC_ARG(std::string, 0);
        const float volume = BF2_CC_ARG(float, 1);
        const float pitch = BF2_CC_ARG(float, 2);
        const float minDistance = BF2_CC_ARG(float, 3);
        const float halfVolumeDistance = BF2_CC_ARG(float, 4);
        const float reverbLevel = BF2_CC_ARG(float, 5);
        const float soundRadius = BF2_CC_ARG(float, 6);
        m_hasReturnValue = false;
        g_bfSound->tweakTemplate(name, volume, pitch, minDistance, halfVolumeDistance, reverbLevel, soundRadius);
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(float, 2)
        BF2_CC_CONVERT(float, 3)
        BF2_CC_CONVERT(float, 4)
        BF2_CC_CONVERT(float, 5)
        BF2_CC_CONVERT(float, 6)
        BF2_CC_CONVERT(float, 7)
    }
};

// Loads music and discards the Boolean result.
class SoundLoadMusicBinding : public SoundConsoleBinding
{
public:
    SoundLoadMusicBinding() : SoundConsoleBinding("loadMusic", 1, 1, "bool") { arguments("std::string"); }
    virtual void executeObjectMethod()
    {
        if (m_argCount != 1) return;
        const std::string filename = BF2_CC_ARG(std::string, 0);
        m_hasReturnValue = false;
        g_bfSound->loadMusic(filename);
    }
    virtual void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(std::string, 1) }
};

// Starts music and discards the Boolean result.
class SoundPlayMusicBinding : public SoundConsoleBinding
{
public:
    SoundPlayMusicBinding() : SoundConsoleBinding("playMusic", 0, 0, "bool")
    { consoleBindingList(kBfSoundConsoleTag).push_back(this); }
    virtual bool isObjectActive() const { return engineActive(); }
    virtual void executeObjectMethod()
    {
        if (m_argCount != 0) return;
        m_hasReturnValue = false;
        getSoundEngineAccess()->playMusic();
    }
    virtual void setArgFromString(int, const std::string&) {}
};

// Stops music with a fade duration and discards the Boolean result.
class SoundStopMusicBinding : public SoundConsoleBinding
{
public:
    SoundStopMusicBinding() : SoundConsoleBinding("stopMusic", 1, 1, "bool") { arguments("float"); }
    virtual bool isObjectActive() const { return engineActive(); }
    virtual void executeObjectMethod()
    {
        if (m_argCount != 1) return;
        const float fade = BF2_CC_ARG(float, 0);
        m_hasReturnValue = false;
        getSoundEngineAccess()->stopMusic(fade);
    }
    virtual void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(float, 1) }
};

// Queries group volume and discards the returned value.
class SoundGetVolumeForGroupBinding : public SoundConsoleBinding
{
public:
    SoundGetVolumeForGroupBinding() : SoundConsoleBinding("getVolumeForGroup", 1, 1, "float")
    { arguments("int"); }
    virtual void executeObjectMethod()
    {
        if (m_argCount != 1) return;
        m_hasReturnValue = false;
        g_bfSound->getVolumeForGroup(BF2_CC_ARG(int, 0));
    }
    virtual void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(int, 1) }
};

}
// Register engine properties before facade properties.
BF2_CONSOLE_OBJECT("Sound", 2, 17)
BF2_CONSOLE_PROPERTY_FN_VALUE(masterVolume, float, engineActive(),
                        getSoundEngineAccess()->getMasterVolume(), getSoundEngineAccess()->setMasterVolume, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(listenerReverb, float, engineActive(),
                        getSoundEngineAccess()->getListenerReverb(), getSoundEngineAccess()->setListenerReverb, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(dopplerEffect, float, engineActive(),
                        getSoundEngineAccess()->getDopplerEffect(), getSoundEngineAccess()->setDopplerEffect, kBfSoundConsoleTag)
BF2_CONSOLE_METHOD_0_ACTIVE(removeAllTriggers, consoleRemoveAllTriggers, engineActive(), kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(interactiveMode, bool, engineActive(),
                        getSoundEngineAccess()->getInteractiveMode(), getSoundEngineAccess()->setInteractiveMode, kBfSoundConsoleTag)
namespace { SoundInitializeBinding s_soundInitializeBinding; }
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(addSound, consoleAddSound, facadeActive(), std::string, kBfSoundConsoleTag)
namespace { SoundAddMenuSoundBinding s_soundAddMenuSoundBinding; }
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(playSound, consolePlaySound, facadeActive(), std::string, kBfSoundConsoleTag)
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(stopSound, consoleStopSound, facadeActive(), std::string, kBfSoundConsoleTag)
BF2_CONSOLE_METHOD_5_VALUE_ACTIVE(tinnitusSetup, consoleTinnitusSetup, facadeActive(), std::string, float, float, float, float, kBfSoundConsoleTag)
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(windSetup, consoleWindSetup, facadeActive(), std::string, float, kBfSoundConsoleTag)
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(addTrigger, consoleAddTrigger, facadeActive(), std::string, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(showStats, bool, facadeActive(),
                        g_bfSound->getShowStats(), g_bfSound->setShowStats, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(showSoundSources, bool, facadeActive(),
                        g_bfSound->getShowSoundSources(), g_bfSound->setShowSoundSources, kBfSoundConsoleTag)
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(setProperty, consoleSetProperty, facadeActive(), std::string, float, kBfSoundConsoleTag)
namespace { SoundGetPropertyBinding s_soundGetPropertyBinding; }
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setReverb, consoleSetReverb, facadeActive(), std::string, kBfSoundConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(getAllSoundTemplates, consoleGetAllSoundTemplates, std::string, facadeActive(), kBfSoundConsoleTag)
namespace { SoundTweakTemplateBinding s_soundTweakTemplateBinding; }
namespace { SoundLoadMusicBinding s_soundLoadMusicBinding; }
namespace { SoundPlayMusicBinding s_soundPlayMusicBinding; }
namespace { SoundStopMusicBinding s_soundStopMusicBinding; }
BF2_CONSOLE_METHOD_2_ACTIVE(setVolumeForGroup, consoleSetVolumeForGroup, facadeActive(), int, float, kBfSoundConsoleTag)
namespace { SoundGetVolumeForGroupBinding s_soundGetVolumeForGroupBinding; }
#if !DEDICATED
// [CHOSEN, not recovered] Ryan1490/OpenBF2#15. Local percentages beneath the voice mix.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.spottedVolume", int, true, radio_mix::levels().spotted.percent,
                             radio_mix::setVolume, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.spottedRepeat", int, true, radio_mix::levels().repeat.percent,
                             radio_mix::setRepeat, kBfSoundConsoleTag)
// [CHOSEN, not recovered] docs/cameras.md: how loud the camera of a mate is.
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.cameraVolume", int, true, camerasound::volume(), camerasound::setVolume, kBfSoundConsoleTag)
// [CHOSEN, not recovered] docs/kits.md: how much of the battle is heard while he is dead and chooses where he comes in.
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.waitVolume", int, true, camerasound::waitVolume(), camerasound::setWaitVolume, kBfSoundConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.deployVolume", int, true, ambience::volume(), ambience::setVolume, kBfSoundConsoleTag)
#endif
ConsoleObjectList& bfSoundConsoleObjects() { return consoleBindingList(kBfSoundConsoleTag); }

} // namespace hfe
} // namespace dice

// ELF 0x083D94C4: final defaults of this original TU.
BF2_CONSOLE_OBJECT("Sound", 2, 17)
