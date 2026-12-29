// Path: [INFERRED] header for the attested Game/Objects/Fx/EffectBundle.cpp.
// BF2.exe constructor 0x6424B0 (0x1B0 bytes); ELF 0x81F9000 (0x190).
// STL/base layout differs between ports. Native members preserve ownership and ordering.
#ifndef GAME_OBJECTS_FX_EFFECTBUNDLE_H
#define GAME_OBJECTS_FX_EFFECTBUNDLE_H
#include "../Base/Bundle.h"
#include "../../../Sound/ISoundNode.h"
#include "IEffectController.h"
#include <vector>

namespace dice { namespace hfe {
class ISound;
struct Plane3;
namespace geom { class IParticleSystemInstance; }
namespace world {
class EffectBundleTemplate;
#if !DEDICATED
// [CHOSEN, not recovered] docs/retail-fixes.md, "The flash comes after its shot". As long as there is one of these, whatever effect starts goes with a shot.
struct WithShot
{
    WithShot() { ++now(); }
    ~WithShot() { --now(); }
    static int& now() { static int count = 0; return count; }
};
#endif
extern bool g_effectsDisabled; // ; enableParticles is its inverse.

class EffectBundle : public Bundle, public ISoundNode, public IEffectController
{
    friend struct EffectBundleConsoleAccess; // effectTweak's direct sound-intensity write
    friend class WheelEffectBundle; // ELF 82159CE / PE 5FC6AA: direct speed/has-speed stores.
#if !DEDICATED
    friend class AirDraftEffectBundle; // BF2.exe 0x645B24..0x645B46: direct speed/has-speed stores.
#endif
    friend class Emitter;           // PE 648603: handleUpdate reads the parent's m_fovOverride (+1AC).
public:
    explicit EffectBundle(const EffectBundleTemplate* objectTemplate);
    virtual ~EffectBundle();
    virtual void init();
    virtual void disableCachedObject();
    virtual void enableCachedObject();
    virtual void handleUpdate(float deltaTime, unsigned int flags);
    virtual void handleMessage(TemplateMessage message, IPlayer* player, bool recursive);
    // ELF 0x081FD610 is weak: stores the flag at +0x184.
    virtual void overRideTimeToLive(bool enabled) { m_overrideTimeToLive = enabled; }
    virtual void togglePause();
    virtual const Mat4& getTransform();
    virtual const Math::Vec3* getVelocity();
    virtual void addNumEmittersPlaying();
    virtual void decNumEmittersPlaying();
    // ELF 0x081FD630 is weak: returns the primary object pointer.
    virtual IObject* getObject() const { return const_cast<EffectBundle*>(this); }

    void addParticleSystemInstance(geom::IParticleSystemInstance*, unsigned char viewMask);
    void removeParticleSystemInstance(geom::IParticleSystemInstance*);
    void removeInstances();
#if !DEDICATED
    // [CHOSEN, not recovered] docs/effects.md: it was made in the place of that one. It has the sounds of it, when it has none of its own, and whatever in it is nothing to look at: a fire
    // still burns who stands in it. `meshes`: the parts of it that are models, too.
    void standFor(const EffectBundleTemplate* old, bool meshes);
    void lives(float seconds);
    void keepOfOld();
    void scaleLamps(float scale);                   // [CHOSEN, not recovered] docs/effects.md, fx.scale
    bool bounces() const;                           // [CHOSEN, not recovered] something in it has collisionEnable
    void hide() { m_unseen = true; }                // [CHOSEN, not recovered] before init: its sounds and what it does alone, another effect shows what there is to see
    void dropSeen();
    void holdBack() { m_held = true; }              // [CHOSEN, not recovered] EffectMoments.cpp: only the messages 64 and 65 begin and end it
#endif
    void startEffects();
    void stopEffects();
    bool getIsFirstPerson(bool* fovOverride);
    void updateFirstPerson(bool forceThirdPerson);
    void updateEffectProperties();
    void setSpeedForAllEffects();
    void setAlphaIntensityForAllEffects(float value);
    void setEmitScaleFactorForAllEffects(float value);
    void setEmitSpeedScaleFactorForAllEffects(float value);
    void setEmitDirectionScaleFactorForAllEffects(const Vec3& value);
    void setAgeScaleFactorForAllEffects(float value);
    void setStartAgeForAllEffects(float value);
    void setCollisionPlane(const Plane3& value);
    void setPlayerForGasCloudType(IPlayer* player, int material, int gasCloudType);
    // ELF 0x081FB9E0 returns the template's material vector address.
    // [INFERRED] const reference rather than pointer; no caller distinguishes the forms.
    const std::vector<unsigned int>& getWorkOnMaterials();

protected:
    // Own fields, PE +0x15C / ELF +0x144 onward.
    bool m_startOnNextUpdate;
    bool m_keepUpdating;
    bool m_effectsPlaying;
    int m_numEmittersPlaying;
    float m_timeToLive;
    ISound* m_startSound;
    bool m_paused;
    std::vector<geom::IParticleSystemInstance*> m_instances;
    std::vector<unsigned char> m_viewMasks;
    Vec3 m_speed;
    bool m_hasSpeed;
    float m_maxAcceleration;
    bool m_overrideTimeToLive;
    float m_soundIntensity;
    bool m_fovOverride;
    bool m_firstPerson;
#if !DEDICATED
    const EffectBundleTemplate* m_old = 0;          // [CHOSEN, not recovered] standFor
    bool m_oldMeshes = false;
    bool m_planeGiven = false;                      // [CHOSEN, not recovered] by the game: that of what was struck, or of a wheel
    bool m_held = false;
    bool m_unseen = false;                          // [CHOSEN, not recovered] hide
#endif
};
} } }
#endif
