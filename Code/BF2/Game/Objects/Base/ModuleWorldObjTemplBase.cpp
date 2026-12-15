// ObjectTemplate console bindings for base template families. Module registration lives in Core/ModuleRegistry.cpp.
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/ConsoleVectorCopy.h"
#include "../../../Core/Types.h"                         // U32 console metadata
#include "../../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplate
#include "Wreck.h"
#include "SimpleObjectTemplate.h"
#include "BundleTemplate.h"                               // addTemplate
#include "../RotationalBundleTemplate.h"                  // the RB console block
#include "../CameraTemplate.h"                            // worldFOV / insideFOV
#include "../OverheadCameraTemplate.h"                    // commander-camera template fields
#include "../FreeCameraTemplate.h"
#include "../WindAffectorTemplate.h"                      // undotted wind* component block
#include "../CompTemplateInterfaces.h"                    // IIkTemplateComponent
#include "../TemplateLeaves.h"                            // EntryPointTemplate - entryRadius
#include "../Visual/LightSourceTemplate.h"                // the LightSource block
#include "../../../IO/Input/Input.h"                      // io::PlayerInputMap + its stream pair
#include "../../../Physics/PhysicsType.h"                 // symbolic Point/Mesh vocabulary
#include "../../../Core/Ids.h"                            // CID_SimpleObjectTemplate
#include <string>
#include <cstdio>

namespace dice {
namespace hfe {
namespace world {

// [CHOSEN, not recovered] Console metadata aliases. The generated executors here move three dwords
// for these colours, so the three-float alias reproduces the reported metadata shape; the Math type
// of the same name holds four floats (Math/Vec3.h). The material flags are the metadata's "uint".
typedef Math::Vec3 Vec3ColorFloatIntensity;
typedef unsigned int uint;

// BF2.exe 0x54FC10/0x54FF4E: the console vocabulary names individual bits, not combinations.
enum PhysicsGripFlags : unsigned int
{
    PGFNoGrip = 1, PGFContactGrip = 2, PGFRollGrip = 4, PGFEngineGrip = 8,
    PGFRollGripWhenOccupied = 16, PGFDummyGrip = 32, PGFStaticFriction = 64,
    PGFEngineDummyGrip = 128
};

// BF2.exe 0x0054FC10.
std::ostream& operator<<(std::ostream& stream, PhysicsGripFlags value)
{
    switch (value)
    {
    case PGFContactGrip: return stream << "PGFContactGrip";
    case PGFRollGrip: return stream << "PGFRollGrip";
    case PGFEngineGrip: return stream << "PGFEngineGrip";
    case PGFRollGripWhenOccupied: return stream << "PGFRollGripWhenOccupied";
    case PGFDummyGrip: return stream << "PGFDummyGrip";
    case PGFStaticFriction: return stream << "PGFStaticFriction";
    case PGFEngineDummyGrip: return stream << "PGFEngineDummyGrip";
    default: return stream << "PGFNoGrip";
    }
}

std::istream& operator>>(std::istream& stream, PhysicsGripFlags& value)
{
    std::string token;
    stream >> token;
    std::string numericName;
    if (token.size() <= 3)
    {
        int numeric = -1;
        if (std::sscanf(token.c_str(), "%d", &numeric) == 1)
        {
            std::ostringstream text;
            text << static_cast<PhysicsGripFlags>(numeric);
            numericName = text.str();
        }
    }
    static const char* const names[] = {"PGFNoGrip", "PGFContactGrip", "PGFRollGrip", "PGFEngineGrip",
        "PGFRollGripWhenOccupied", "PGFDummyGrip", "PGFStaticFriction", "PGFEngineDummyGrip"};
    value = PGFNoGrip;
    for (unsigned int i = 0; i < 8; ++i)
        if (token == names[i] || token == std::string("c_") + names[i] || numericName == names[i])
        { value = static_cast<PhysicsGripFlags>(1u << i); break; }
    return stream;
}

// Zero-layout friend bridge for direct-field/template-cursor executors. Keeping this access here
// avoids inventing public gameplay setters/getters or exposing BundleTemplate's shipped static
// member cursor.
struct BaseTemplateConsoleAccess
{
    static SimpleObjectTemplate* simpleObject()
    {
        return static_cast<SimpleObjectTemplate*>(getActiveTemplate(CID_SimpleObjectTemplate));
    }
    static float getDrag() { return simpleObject()->m_drag; }
    static void setDrag(float value) { simpleObject()->m_drag = value; }
    // [CHOSEN, not recovered] Ryan1490/OpenBF2#3. Missing fields inherit intact values.
    static Math::Vec3 getInertiaModifierForWreck() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p && p->inertia.x>0 ? p->inertia : getInertiaModifier();
    }
    static void setInertiaModifierForWreck(Math::Vec3 v) {
        if (wreck::positive(v.x) && wreck::positive(v.y) && wreck::positive(v.z)) wreck::registry<Math::Vec3>().models[simpleObject()].inertia=v;
    }
    static float getMassForWreck() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p && p->mass>=0 ? p->mass : getMass();
    }
    static void setMassForWreck(float v) {
        if (wreck::positive(v)) wreck::registry<Math::Vec3>().models[simpleObject()].mass=v;
    }
    static float getLinearDampingForWreck() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p && p->linearDamping>=0 ? p->linearDamping : 0.99f;
    }
    static void setLinearDampingForWreck(float v) {
        if (wreck::validDamping(v)) wreck::registry<Math::Vec3>().models[simpleObject()].linearDamping=v;
    }
    static float getAngularDampingForWreck() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p && p->angularDamping>=0 ? p->angularDamping : 0.99f;
    }
    static void setAngularDampingForWreck(float v) {
        if (wreck::validDamping(v)) wreck::registry<Math::Vec3>().models[simpleObject()].angularDamping=v;
    }
    static float getDragForWreck() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p && p->drag>=0 ? p->drag : getDrag();
    }
    static void setDragForWreck(float v) {
        if (wreck::nonnegative(v)) wreck::registry<Math::Vec3>().models[simpleObject()].drag=v;
    }
    static float getGravityModifierForWreck() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p && p->gravity>=0 ? p->gravity : getGravityModifier();
    }
    static void setGravityModifierForWreck(float v) {
        if (wreck::nonnegative(v)) wreck::registry<Math::Vec3>().models[simpleObject()].gravity=v;
    }
    static bool getPreserveWreckVelocity() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p ? p->preserve : false;
    }
    static void setPreserveWreckVelocity(bool v) {
        wreck::registry<Math::Vec3>().models[simpleObject()].preserve=v;
    }
    static float getWreckVelocityScale() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p ? p->linear : 1.f;
    }
    static void setWreckVelocityScale(float v) {
        if (wreck::nonnegative(v)) wreck::registry<Math::Vec3>().models[simpleObject()].linear=v;
    }
    static float getWreckAngularVelocityScale() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p ? p->angular : 1.f;
    }
    static void setWreckAngularVelocityScale(float v) {
        if (wreck::nonnegative(v)) wreck::registry<Math::Vec3>().models[simpleObject()].angular=v;
    }
    static bool getWreckInheritEffectVelocity() {
        const auto* p=wreck::registry<Math::Vec3>().find(simpleObject());
        return p ? p->inherit : false;
    }
    static void setWreckInheritEffectVelocity(bool v) {
        wreck::registry<Math::Vec3>().models[simpleObject()].inherit=v;
    }
    static float getMass() { return simpleObject()->m_mass; }
    static void setMass(float value) { simpleObject()->m_mass = value; }
    static float getGravityModifier() { return simpleObject()->m_gravityModifier; }
    static void setGravityModifier(float value) { simpleObject()->m_gravityModifier = value; }
    // The four Vec3 members of the same physics block - see the bindings below.
    static Math::Vec3 getDragOffset()
    {
#if !DEDICATED
        return copyConsoleVector(simpleObject()->m_dragOffset);
#else
        return simpleObject()->m_dragOffset;
#endif
    }
    static void setDragOffset(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        simpleObject()->setDragOffset(copied);
#else
        simpleObject()->m_dragOffset = value;
#endif
    }
    static Math::Vec3 getDragModifier()
    {
#if !DEDICATED
        return copyConsoleVector(simpleObject()->m_dragModifier);
#else
        return simpleObject()->m_dragModifier;
#endif
    }
    static void setDragModifier(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        simpleObject()->setDragModifier(copied);
#else
        simpleObject()->m_dragModifier = value;
#endif
    }
    static Math::Vec3 getCenterOfMassOffset()
    {
#if !DEDICATED
        return copyConsoleVector(simpleObject()->m_centerOfMassOffset);
#else
        return simpleObject()->m_centerOfMassOffset;
#endif
    }
    static void setCenterOfMassOffset(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        simpleObject()->setCenterOfMassOffset(copied);
#else
        simpleObject()->m_centerOfMassOffset = value;
#endif
    }
    static Math::Vec3 getInertiaModifier()
    {
#if !DEDICATED
        return copyConsoleVector(simpleObject()->m_inertiaModifier);
#else
        return simpleObject()->m_inertiaModifier;
#endif
    }
    static void setInertiaModifier(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        simpleObject()->setInertiaModifier(copied);
#else
        simpleObject()->m_inertiaModifier = value;
#endif
    }
    static PhysicsGripFlags getGrip() { return static_cast<PhysicsGripFlags>(simpleObject()->m_grip); }
    static void setGrip(PhysicsGripFlags value) { simpleObject()->m_grip = value; }
    static U32 getCollisionGroups() { return simpleObject()->m_collisionGroups; }
    static void setCollisionGroups(U32 value) { simpleObject()->m_collisionGroups = value; }
    static void setPcoId(int value)
    {
        static_cast<CameraTemplate*>(getActiveTemplate(CID_CameraTemplate))->m_pcoId = value;
    }
    static Vec3 getPosition()
    {
#if DEDICATED
        BundleTemplate* const bundle = static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate));
        return bundle->getPosition(BundleTemplate::mActiveMemberId);
#else
        // BF2.exe 0x0055531F reads the cursor before selecting the receiver; ELF does the reverse.
        const int index = BundleTemplate::mActiveMemberId;
        return static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate))->getPosition(index);
#endif
    }
    static Vec3 getPosition(int index)
    {
        return static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate))->getPosition(index);
    }
    static Vec3 getRotation()
    {
#if DEDICATED
        BundleTemplate* const bundle = static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate));
        return bundle->getRotation(BundleTemplate::mActiveMemberId);
#else
        // BF2.exe 0x0055545B has the same client ordering as getPosition.
        const int index = BundleTemplate::mActiveMemberId;
        return static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate))->getRotation(index);
#endif
    }
    static Vec3 getRotation(int index)
    {
        return static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate))->getRotation(index);
    }

    // Typed access to console-bound collision and physics fields.
    static Math::Vec3 getCenterOfCollisionOffset()
    {
#if !DEDICATED
        return copyConsoleVector(simpleObject()->m_centerOfCollisionOffset);
#else
        return simpleObject()->m_centerOfCollisionOffset;
#endif
    }
    static void setCenterOfCollisionOffset(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        simpleObject()->setCenterOfCollisionOffset(copied);
#else
        simpleObject()->m_centerOfCollisionOffset = value;
#endif
    }
    static float getFloaterMod() { return simpleObject()->m_floaterMod; }                 // +136
    static void setFloaterMod(float value) { simpleObject()->m_floaterMod = value; }
    static int getOtherCollisionLod() { return simpleObject()->m_otherCollisionLod; }     // +168
    static void setOtherCollisionLod(int value) { simpleObject()->m_otherCollisionLod = value; }
    static int getPhysicsFrequency() { return simpleObject()->m_physicsFrequency; }       // +188
    static void setPhysicsFrequency(int value) { simpleObject()->m_physicsFrequency = value; }
    static float getHandleCollisionSpeed() { return simpleObject()->m_handleCollisionSpeed; }  // +320
    static void setHandleCollisionSpeed(float value) { simpleObject()->m_handleCollisionSpeed = value; }
    static bool getIsPortalPassing() { return simpleObject()->m_isPortalPassing != 0; }   // +200
    static void setIsPortalPassing(bool value)
        { simpleObject()->m_isPortalPassing = static_cast<unsigned char>(value ? 1 : 0); }
    static Math::Vec3 getPortalPassingPosition()
    {
#if !DEDICATED
        return copyConsoleVector(simpleObject()->m_portalPassingPosition);
#else
        return simpleObject()->m_portalPassingPosition;
#endif
    }
    static void setPortalPassingPosition(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        simpleObject()->setPortalPassingPosition(copied);
#else
        simpleObject()->m_portalPassingPosition = value;
#endif
    }
    // ConsoleClass991 `aiTemplate`: the executor copy-constructs its argument and
    // `assign`s it straight into +296 (ELF +0x128 / PE +0x18C); the get arm copies the field back.
    static std::string getAiTemplate() { return simpleObject()->m_aiTemplate; }   // +296
    static void setAiTemplate(const std::string& value) { simpleObject()->m_aiTemplate = value; }

    // The animated-UV block (offsets ELF / PE). Every executor stores the parsed value straight
    // into the field; the PE Vec2 setters of Size, Max and RotationScale go through a small
    // non-inlined helper that copies the two floats (PE 0x553857, 0x5539CB, 0x553F95), which
    // the ELF executors inline.
    static bool getAnimatedUVTranslation() { return simpleObject()->m_animatedUVTranslation; }       // 228 / 0x118
    static void setAnimatedUVTranslation(bool value) { simpleObject()->m_animatedUVTranslation = value; }
    static const Math::Vec2& getAnimatedUVTranslationSpeed()                                        // 232 / 0x11C
        { return simpleObject()->m_animatedUVTranslationSpeed; }
    static void setAnimatedUVTranslationSpeed(const Math::Vec2& value)
        { simpleObject()->m_animatedUVTranslationSpeed = value; }
    static const Math::Vec2& getAnimatedUVTranslationSize()                                         // 248 / 0x12C
        { return simpleObject()->m_animatedUVTranslationSize; }
    static void setAnimatedUVTranslationSize(const Math::Vec2& value)
        { simpleObject()->m_animatedUVTranslationSize = value; }
    static const Math::Vec2& getAnimatedUVTranslationMax()                                          // 240 / 0x124
        { return simpleObject()->m_animatedUVTranslationMax; }
    static void setAnimatedUVTranslationMax(const Math::Vec2& value)
    {
#if !DEDICATED
        simpleObject()->setAnimatedUVTranslationMax(value);
#else
        simpleObject()->m_animatedUVTranslationMax = value;
#endif
    }
    static int getAnimatedUVTranslationIndex() { return simpleObject()->m_animatedUVTranslationIndex; }  // 256 / 0x134
    static void setAnimatedUVTranslationIndex(int value) { simpleObject()->m_animatedUVTranslationIndex = value; }
    static bool getAnimatedUVTranslationReverse()                                                   // 260 / 0x138
        { return simpleObject()->m_animatedUVTranslationReverse; }
    static void setAnimatedUVTranslationReverse(bool value)
        { simpleObject()->m_animatedUVTranslationReverse = value; }
    // The one int-typed flag: GET zero-extends the byte, SET stores `value != 0`.
    static int getAnimatedUVRotation() { return simpleObject()->m_animatedUVRotation ? 1 : 0; }   // 261 / 0x139
    static void setAnimatedUVRotation(int value) { simpleObject()->m_animatedUVRotation = value != 0; }
    static int getAnimatedUVRotationIndex() { return simpleObject()->m_animatedUVRotationIndex; }    // 272 / 0x144
    static void setAnimatedUVRotationIndex(int value) { simpleObject()->m_animatedUVRotationIndex = value; }
    static Math::Vec2 getAnimatedUVRotationScale()
    {
#if !DEDICATED
        return copyConsoleVector(simpleObject()->m_animatedUVRotationScale);
#else
        return simpleObject()->m_animatedUVRotationScale;
#endif
    }
    static void setAnimatedUVRotationScale(const Math::Vec2& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        simpleObject()->setAnimatedUVRotationScale(copied);
#else
        simpleObject()->m_animatedUVRotationScale = value;
#endif
    }
    static float getAnimatedUVRotationRadius() { return simpleObject()->m_animatedUVRotationRadius; }  // 276 / 0x148
    static void setAnimatedUVRotationRadius(float value) { simpleObject()->m_animatedUVRotationRadius = value; }
    static bool getAnimatedUVRotationReverse() { return simpleObject()->m_animatedUVRotationReverse; } // 280 / 0x14C
    static void setAnimatedUVRotationReverse(bool value) { simpleObject()->m_animatedUVRotationReverse = value; }
    static bool getRotateAsAnimatedUV() { return simpleObject()->m_rotateAsAnimatedUV; }               // 281 / 0x14D
    static void setRotateAsAnimatedUV(bool value) { simpleObject()->m_rotateAsAnimatedUV = value; }
    static const std::string& getRotateAsAnimatedUVObject()                                         // 284 / 0x150
        { return simpleObject()->m_rotateAsAnimatedUVObject; }
    static void setRotateAsAnimatedUVObject(const std::string& value)
        { simpleObject()->m_rotateAsAnimatedUVObject = value; }
    static bool getRotateAsAnimatedUVReverse() { return simpleObject()->m_rotateAsAnimatedUVReverse; } // 288 / 0x16C
    static void setRotateAsAnimatedUVReverse(bool value) { simpleObject()->m_rotateAsAnimatedUVReverse = value; }

    // Console setters update individual physics bits. Physics-type changes recompute the selected type; sleeping does not.
    static bool getIsSleeping() { return (simpleObject()->m_physicsFlags & 0x01) != 0; }
    static void setIsSleeping(bool value)
    {
        SimpleObjectTemplate* t = simpleObject();
        t->m_physicsFlags = static_cast<unsigned char>((t->m_physicsFlags & 0xFE) | (value ? 0x01 : 0));
    }
    static void setPhysicsBit(unsigned char mask, bool value)
    {
        SimpleObjectTemplate* t = simpleObject();
        t->m_physicsFlags = static_cast<unsigned char>((t->m_physicsFlags & ~mask) | (value ? mask : 0));
        t->checkPhysicsTypes();
    }

    static CameraTemplate* camera()
    {
        return static_cast<CameraTemplate*>(getActiveTemplate(CID_CameraTemplate));
    }
    static int getCameraId() { return camera()->m_cameraId; }
    static void setCameraId(int value) { camera()->m_cameraId = value; }

    // Camera console bindings access these fields directly.
    static bool getCamCVMInside() { return camera()->m_CVMInside; }                // +544
    static void setCamCVMInside(bool value) { camera()->m_CVMInside = value; }
    static bool getCamCVMChase() { return camera()->m_CVMChase; }                  // +545
    static void setCamCVMChase(bool value) { camera()->m_CVMChase = value; }
    static bool getCamCVMFlyBy() { return camera()->m_CVMFlyBy; }                  // +546
    static void setCamCVMFlyBy(bool value) { camera()->m_CVMFlyBy = value; }
    static bool getCamCVMTrace() { return camera()->m_CVMTrace; }                  // +547
    static void setCamCVMTrace(bool value) { camera()->m_CVMTrace = value; }
    static bool getCamCVMExternTrace() { return camera()->m_CVMExternTrace; }      // +548
    static void setCamCVMExternTrace(bool value) { camera()->m_CVMExternTrace = value; }
    static bool getCamCVMFrontChase() { return camera()->m_CVMFrontChase; }        // +549
    static void setCamCVMFrontChase(bool value) { camera()->m_CVMFrontChase = value; }
    static bool getCamCVMNose() { return camera()->m_CVMNose; }                    // +550
    static void setCamCVMNose(bool value) { camera()->m_CVMNose = value; }
    static Math::Vec3 getCamNosePos()
    {
#if !DEDICATED
        return copyConsoleVector(camera()->m_nosePos);
#else
        return camera()->m_nosePos;
#endif
    }
    static void setCamNosePos(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleValueVector(value);
        camera()->setNosePos(copied);
#else
        camera()->m_nosePos = value;
#endif
    }
    static float getCamChaseDistance() { return camera()->m_chaseDistance; }       // +572
    static void setCamChaseDistance(float value) { camera()->m_chaseDistance = value; }
    static float getCamChaseAngle() { return camera()->m_chaseAngle; }             // +576
    static void setCamChaseAngle(float value) { camera()->m_chaseAngle = value; }
#if !DEDICATED
    static Math::Vec3 getCamChaseOffset() { return camera()->getChaseOffsetValue(); }
#else
    static const Math::Vec3& getCamChaseOffset() { return camera()->m_chaseOffset; }
#endif
    static void setCamChaseOffset(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleValueVector(value);
        camera()->setChaseOffset(copied);
#else
        camera()->m_chaseOffset = value;
#endif
    }
    static float getCamCameraSwayRodLength() { return camera()->m_cameraSwayRodLength; } // +592
    static void setCamCameraSwayRodLength(float value) { camera()->m_cameraSwayRodLength = value; }
    static float getCamCameraSwaySensitivity() { return camera()->m_cameraSwaySensitivity; } // +596
    static void setCamCameraSwaySensitivity(float value) { camera()->m_cameraSwaySensitivity = value; }
    // ELF 0x08695A60/0x08695ED0/0x08696340/0x086967B0; BF2.exe
    // 0x00558E57/0x00558F80/0x005590A9/0x005591D2; dedicated PE
    // 0x004ED700/0x004ED8C0/0x004EDA80/0x004EDC40: console angles are degrees,
    // stored angles are radians. Both conversions use the image's binary32 factors.
    static float getCamCameraSwayDofMax() { return camera()->m_cameraSwayDofMax * 57.2957763671875f; }
    static void setCamCameraSwayDofMax(float value)
    {
        auto* receiver = camera(); // ELF 0x08695ED0 selects before multiplying.
        receiver->m_cameraSwayDofMax = value * 0.01745329238474369f;
    }
    static float getCamCameraSwayDofMin() { return camera()->m_cameraSwayDofMin * 57.2957763671875f; }
    static void setCamCameraSwayDofMin(float value)
    {
        auto* receiver = camera(); // ELF 0x08695A60 selects before multiplying.
        receiver->m_cameraSwayDofMin = value * 0.01745329238474369f;
    }
    static float getCamCameraSwayRightMax() { return camera()->m_cameraSwayRightMax * 57.2957763671875f; }
    static void setCamCameraSwayRightMax(float value)
    {
        auto* receiver = camera(); // ELF 0x086967B0 selects before multiplying.
        receiver->m_cameraSwayRightMax = value * 0.01745329238474369f;
    }
    static float getCamCameraSwayRightMin() { return camera()->m_cameraSwayRightMin * 57.2957763671875f; }
    static void setCamCameraSwayRightMin(float value)
    {
        auto* receiver = camera(); // ELF 0x08696340 selects before multiplying.
        receiver->m_cameraSwayRightMin = value * 0.01745329238474369f;
    }
    static float getCamCameraSwaySpringStrength() { return camera()->m_cameraSwaySpringStrength; } // +616
    static void setCamCameraSwaySpringStrength(float value) { camera()->m_cameraSwaySpringStrength = value; }
    static float getCamCameraSwaySpringDamping() { return camera()->m_cameraSwaySpringDamping; } // +620
    static void setCamCameraSwaySpringDamping(float value) { camera()->m_cameraSwaySpringDamping = value; }
    static float getCamCameraShakeSensitivity() { return camera()->m_cameraShakeSensitivity; } // +704
    static void setCamCameraShakeSensitivity(float value) { camera()->m_cameraShakeSensitivity = value; }
    static float getCamCameraShakeStartSpeed() { return camera()->m_cameraShakeStartSpeed; } // +708
    static void setCamCameraShakeStartSpeed(float value) { camera()->m_cameraShakeStartSpeed = value; }
    static float getCamCameraShakeMaxSpeed() { return camera()->m_cameraShakeMaxSpeed; } // +712
    static void setCamCameraShakeMaxSpeed(float value) { camera()->m_cameraShakeMaxSpeed = value; }
    static float getCamBounceLength() { return camera()->m_bounceLength; }         // +716
    static void setCamBounceLength(float value) { camera()->m_bounceLength = value; }
    static float getCamBounceSensitivity() { return camera()->m_bounceSensitivity; } // +720
    static void setCamBounceSensitivity(float value) { camera()->m_bounceSensitivity = value; }
    static float getCamBounceStrength() { return camera()->m_bounceStrength; }     // +724
    static void setCamBounceStrength(float value) { camera()->m_bounceStrength = value; }
    static float getCamBounceDamping() { return camera()->m_bounceDamping; }       // +728
    static void setCamBounceDamping(float value) { camera()->m_bounceDamping = value; }
    static bool getCamAllowInsideDynamicLights() { return camera()->m_allowInsideDynamicLights; } // +740
    static void setCamAllowInsideDynamicLights(bool value) { camera()->m_allowInsideDynamicLights = value; }
    static bool getCamAllowInsideStaticSun() { return camera()->m_allowInsideStaticSun; } // +741
    static void setCamAllowInsideStaticSun(bool value) { camera()->m_allowInsideStaticSun = value; }
    static Math::Vec3 getCamInsideStaticSunDirection()
    {
#if !DEDICATED
        return copyConsoleVector(camera()->m_insideStaticSunDirection);
#else
        return camera()->m_insideStaticSunDirection;
#endif
    }
    static void setCamInsideStaticSunDirection(const Math::Vec3& value) {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        camera()->setInsideStaticSunDirection(copied);
#else
        camera()->m_insideStaticSunDirection = value;
#endif
    }
    static float getCamInsideDamageFrequency() { return camera()->m_insideDamageFrequency; } // +780
    static void setCamInsideDamageFrequency(float value) { camera()->m_insideDamageFrequency = value; }
    static float getCamInsideDamageThreshold() { return camera()->m_insideDamageThreshold; } // +784
    static void setCamInsideDamageThreshold(float value) { camera()->m_insideDamageThreshold = value; }
    // The three inside-cockpit colours. Bound as Vec3 on the evidence recorded in CameraTemplate.h:
    // their executors move three dwords and all 131 shipped statements carry three tokens, so
    // retail's `Vec3ColorFloatIntensity` metadata string is the mis-attribution that header argues.
    static const Math::Vec3& getCamInsideStaticSunColor()                         // +756
        { return camera()->m_insideStaticSunColor; }
    static void setCamInsideStaticSunColor(const Math::Vec3& value)
    {
#if !DEDICATED
        camera()->setInsideStaticSunColor(value);
#else
        camera()->m_insideStaticSunColor = value;
#endif
    }
    static Math::Vec3 getCamInsideStaticSunDamageColor()
    {
#if !DEDICATED
        return copyConsoleVector(camera()->m_insideStaticSunDamageColor);
#else
        return camera()->m_insideStaticSunDamageColor;
#endif
    }
    static void setCamInsideStaticSunDamageColor(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        camera()->setInsideStaticSunDamageColor(copied);
#else
        camera()->m_insideStaticSunDamageColor = value;
#endif
    }
    static Math::Vec3 getCamInsideStaticSunAmbientColor()
    {
#if !DEDICATED
        return copyConsoleVector(camera()->m_insideStaticSunAmbientColor);
#else
        return camera()->m_insideStaticSunAmbientColor;
#endif
    }
    static void setCamInsideStaticSunAmbientColor(const Math::Vec3& value)
    {
#if !DEDICATED
        const auto copied = copyConsoleVector(value);
        camera()->setInsideStaticSunAmbientColor(copied);
#else
        camera()->m_insideStaticSunAmbientColor = value;
#endif
    }
    // ConsoleClass315 / 316 (see the binding block): raw int stores, -1 = defer to the PCO.
    static int getCamCockpitLod() { return camera()->m_cockpitLod; }               // +800
    static void setCamCockpitLod(int value) { camera()->m_cockpitLod = value; }
    static int getCamCockpitSubGeom() { return camera()->m_cockpitSubGeom; }       // +804
    static void setCamCockpitSubGeom(int value) { camera()->m_cockpitSubGeom = value; }
    // setHasTarget - CameraTemplate::setHasTarget (0x81DF4C0) is a plain store to +536; the
    // accessor is declared on the class because retail calls it by name.
    static void setCamHasTarget(bool value) { camera()->setHasTarget(value); }


    static FreeCameraTemplate* freeCamera()
    {
        return static_cast<FreeCameraTemplate*>(getActiveTemplate(CID_FreeCameraTemplate));
    }
    static float getFreeWorldFov() { return freeCamera()->m_defaultFoV; }
    static void setFreeWorldFov(float value) { freeCamera()->m_defaultFoV = value; }
    static float getFreeInsideFov() { return freeCamera()->m_activeFoV; }
    static void setFreeInsideFov(float value) { freeCamera()->m_activeFoV = value; }

    static OverheadCameraTemplate* overheadCamera()
    {
        return static_cast<OverheadCameraTemplate*>(
            getActiveTemplate(CID_OverheadCameraTemplate));
    }
    static float getFOV() { return overheadCamera()->m_activeFOV; }
    static void setFOV(float value) { overheadCamera()->m_activeFOV = value; }
    static float getSpeed() { return overheadCamera()->m_speed; }
    static void setSpeed(float value) { overheadCamera()->m_speed = value; }
    static float getHeight() { return overheadCamera()->m_height; }
    static void setHeight(float value) { overheadCamera()->m_height = value; }

    static BundleTemplate* bundle()
    {
        return static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate));
    }
    static int activeMemberId() { return BundleTemplate::mActiveMemberId; }
    static void setPosition(const Math::Vec3& value, int index)
    {
        bundle()->setPosition(value, index);
    }
    static void setPosition(const Math::Vec3& value)
    {
        // ELF 0x08686900 selects before reading the default member. Both PEs read it first
        // (client 0x00555018, dedicated 0x004E7980).
#if !DEDICATED || defined(_WIN32)
        const int index = BundleTemplate::mActiveMemberId;
        bundle()->setPosition(value, index);
#else
        BundleTemplate* receiver = bundle();
        receiver->setPosition(value, BundleTemplate::mActiveMemberId);
#endif
    }
    // Console access to protected destruction and missile flags.
    static void setExplodePartAtDestroy(bool value) { bundle()->m_explodePartAtDestroy = value; }
    static bool getKillHeatSeekingMissile() { return bundle()->m_killHeatSeekingMissile; }
    static void setKillHeatSeekingMissile(bool value) { bundle()->m_killHeatSeekingMissile = value; }

    static void setRotation(const Math::Vec3& value, int index)
    {
        bundle()->setRotation(value, index);
    }
    static void setRotation(const Math::Vec3& value)
    {
        // Same default-selection split: ELF 0x08686EA0, client 0x005551C1,
        // dedicated PE 0x004E7C00.
#if !DEDICATED || defined(_WIN32)
        const int index = BundleTemplate::mActiveMemberId;
        bundle()->setRotation(value, index);
#else
        BundleTemplate* receiver = bundle();
        receiver->setRotation(value, BundleTemplate::mActiveMemberId);
#endif
    }
};

namespace {

// Stands in for the original's file-scope list (ELF 0x8AF17A4).
const char* const kObjTemplBaseConsoleTag = "world.objTemplBase";

// Every binding in this TU narrows the manager's cursor the same way (ConsoleClass96's
// isObjectActive, 0x8675BB0): the active template, but only if it IS-A SimpleObjectTemplate -
// which a BundleTemplate answers through queryImplementation's base chain.
SimpleObjectTemplate* activeSimple()
{
    return static_cast<SimpleObjectTemplate*>(getActiveTemplate(CID_SimpleObjectTemplate));
}

CameraTemplate* activeCamera()
{
    return static_cast<CameraTemplate*>(getActiveTemplate(CID_CameraTemplate));
}

WindAffectorTemplate* activeWindAffector()
{
    return static_cast<WindAffectorTemplate*>(
        getActiveTemplateComponent(IID_IWindAffectorTemplate));
}

// Accepts physics types 0..4; unsigned comparison also rejects negative values.
void objTemplPhysicsTypeSet(PhysicsType v)
{
    if (static_cast<unsigned int>(v) <= static_cast<unsigned int>(PhysicsType_Platform))
        activeSimple()->m_physicsType = static_cast<int>(v);
}

// hasCollisionPhysics SET (ConsoleClass119 exec 0x867A330): bit 2 of the physics-flags byte
// (+0xAC), read-modify-write exactly as shipped: (4 * (v & 1)) | (flags & 0xFB).
void objTemplHasCollisionPhysicsSet(bool v)
{
    unsigned char& flags = activeSimple()->m_physicsFlags;
    flags = static_cast<unsigned char>((v ? 4 : 0) | (flags & 0xFB));
}

// collisionMesh SET (ConsoleClass105 exec 0x8677A50): the virtual setCollisionMesh (+0x98).
void objTemplCollisionMeshSet(const std::string& v)
{
    activeSimple()->setCollisionMesh(v);
}

} // namespace

// General ObjectTemplate defaults use category 0. Some later general rows retain category-1 metadata.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)


// Deletes the named component from the active SimpleObjectTemplate.
namespace {
void objTemplDeleteComponent(const std::string& name)
{
    static_cast<SimpleObjectTemplate*>(getActiveTemplate(CID_SimpleObjectTemplate))->deleteComponent(name);
}
} // namespace


// WindAffectorTemplate - ELF defaults object 0x08AF8228 and static-init 0x8668655..0x8667E33;
// PE generated constructors 0x4F0E10..0x4F1AA0 independently give the same order. This is the
// component family's unusual undotted ObjectTemplate block. Both blow-time spellings are shipped
// bindings over the same field: `widnBlowTime` is a compatibility typo, while makeScript emits
// only the corrected spelling.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 24) // fullAccess, COCWindAffector


// The camera sub-table - SetConsoleClassDefaults("ObjectTemplate", 2, 8) at ELF 0x866BFDB.
// Both are ordinary read/write float properties whose generated executors access the fields
// directly: ConsoleClass303 worldFOV at 0x8699380 (+732) and ConsoleClass304 insideFOV at
// (+736). PE independently has the same bindings at 0x4EEDC0 (+908) and 0x4EEF80
// (+912); the different offsets are the shipped MSVC/Itanium base-layout difference.
// Stock Soldiers/Common/SoldierCamera.tweak sets both to 1.1. Without these registrations those
// lines soft-skip and Soldier::getMouseSpeedMod cannot apply the intended zoomFOV/cameraFOV ratio.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 8)


// Physics defaults at ELF 0x08671A9A precede these bindings in execution order;
// the initializer later descends to the animation defaults at 0x086701BE.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 1)


// One-argument physics methods set their bit and recompute physics type; they have no getter form.
namespace {
void objTemplHasPointPhysicsSet(bool value)           { BaseTemplateConsoleAccess::setPhysicsBit(0x08, value); }
void objTemplHasRotationalPointPhysicsSet(bool value) { BaseTemplateConsoleAccess::setPhysicsBit(0x10, value); }
void objTemplHasResponsePhysicsSet(bool value)        { BaseTemplateConsoleAccess::setPhysicsBit(0x20, value); }
} // namespace


// grip - PE ConsoleClass constructor 0x4E4C00 / executor 0x4E4CF0, metadata type
// PhysicsGripFlags, direct dword at PE +0xE8; the ELF field/writeout pair independently places it
// at +0xB8. This is not cosmetic: ResponsePhysics::addFriction selects the driven-wheel arm when
// bit 8 is present. Stock tanks author grip 8 on their drive wheels and grip 128 on passive road
// wheels; without this property every wheel kept the constructor default 2 and no track force was
// ever produced.
// BF2.exe 0x553318/0x553339 publishes numeric range 0..7, despite the bit-valued vocabulary.
// Its range checker is empty (0x586B53), and its delta text is PGFNoGrip (0x5533F5).
namespace {
class ConsoleGrip : public ConsoleObjectBaseImpl
{
public:
    ConsoleGrip()
    {
        m_objectName = consoleDefaultName(); m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory(); m_functionName = "grip";
        m_type = 1; m_minNoArgs = 0; m_maxNoArgs = 1; m_returnType = "PhysicsGripFlags";
        m_hasReturnValue = false; m_isDynamic = true;
        m_argTypes[0] = "PhysicsGripFlags"; m_argNeedsConversion[0] = -1;
        consoleBindingList(kObjTemplBaseConsoleTag).push_back(this);
    }
    bool isObjectActive() const { return getActiveTemplate(CID_SimpleObjectTemplate) != 0; }
    void executeObjectMethod()
    {
        if (m_argCount == 0) { m_hasReturnValue = true; m_returnValue = BaseTemplateConsoleAccess::getGrip(); }
        else if (m_argCount == 1) { m_hasReturnValue = false; BaseTemplateConsoleAccess::setGrip(BF2_CC_ARG(PhysicsGripFlags, 0)); }
    }
    void setArgFromString(int index, const std::string& value)
    {
        if (index != 1) return;
        static PhysicsGripFlags argument;
        std::istringstream stream(value);
        // BF2.exe 0x553438 extracts in place, including the reader's fallback on empty input.
        stream >> argument;
        m_args[0] = reinterpret_cast<std::string*>(&argument);
    }
    BF2_CC_RETURN_AS_STRING
    bool objectHasRange() const { return true; }
    std::pair<const void*, const void*> getObjectRange() const
    { m_min = 0; m_max = 7; return std::make_pair(&m_min, &m_max); }
    std::pair<std::string, std::string> getObjectRangeAsString() const
    { m_min = 0; m_max = 7; return std::make_pair(std::string("0"), std::string("7")); }
    std::string getObjectDeltaAsString() const { return "PGFNoGrip"; }
    void checkObjectRange(bool) {}
private:
    PhysicsGripFlags m_returnValue;
    mutable unsigned int m_min, m_max;
};
}


// ELF defaults 0x086701BE.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 23)


// ELF defaults 0x08671A9A.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 1)

// ELF defaults 0x08672FF5.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)

// ELF defaults 0x0866EFB4.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 14)


// Three that need no bridge - the class already carries the accessors the executors call:
// ConsoleClass112  anchorOffset            Vec3    virtual +0xAC set / +0xA8 get
// ConsoleClass114  relativePositionOffset  Vec3    virtual +0x104 set / +0x108 get (by value)
// ConsoleClass124  treeCollisionDiameter   float   NON-virtual pair, 0x81F2BE0 / 0x81F2C00, and
// the setter clamps negatives to 0
// ELF defaults 0x08672FF5.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)

// ELF ConsoleClass113, executor 0x086794A0: inherited virtual slots +0xB4/+0xB8.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)

BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)

// ELF defaults 0x08671A9A.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 1)


// General defaults at ELF 0x08672FF5 precede the physics block in execution order.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)


// Collision and geometry part properties select child mesh parts.
// ParticleTemplate registers separate bindings for the same names in the FX module.
namespace {
void objTemplCollisionPartSet(int v) { activeSimple()->setCollisionPart(v); }
void objTemplGeometryPartSet(int v)  { activeSimple()->setGeometryPart(v); }
} // namespace


// ConsoleClass166 is an accessor property in both ports, not a raw store: ELF 0x86844C0 dispatches
// setMaterial/getMaterial at primary slots +0xC4/+0xC8; PE 0x4E6A70 uses +0xC0/+0xC4.
// ELF defaults 0x0866F10D.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 2)


// objectTemplate.anchor - ConsoleClass111 (ctor site 0x8671FA3, exec 0x8678A80): a Vec3 property -
// setAnchor (+0xA4) / getAnchor (+0xA0). The slash-separated text form ("x/y/z") is the console's
// Vec3 convention, recovered from this binding's own generated pair and packaged as the stream
// operators in Math/Vec3.{h,cpp}. The shipped PE registers the metadata type as "Vec3" (the ELF
// uses "Math::Vec3"); the dedicated-server dump follows the PE. The 12-byte return member and the
// '/'-joined GET reply come free from the property family once those operators exist.
// ELF defaults 0x08672FF5.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)


// objectTemplate.mapMaterial - ConsoleClass107 (ctor site 0x86721D8, exec 0x86780B0): argc
// exactly 3, target = the template's own mapMaterial(unsigned, const std::string&, unsigned)
// (+0x100). The ELF/PE metadata spells the two numeric argTypes "uint"; the local alias above
// registers exactly that string.
namespace {
void objTemplMapMaterialSet(unsigned int index, const std::string& material, unsigned int flags)
{
    activeSimple()->mapMaterial(index, material, flags);
}
} // namespace


// ELF defaults 0x08671A9A.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 1)

namespace {
void objTemplBundleAddTemplate(const std::string& templateName)
{
    static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate))->addTemplate(templateName);
}
} // namespace
// ELF defaults 0x0866EFB4.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 14)


// BF2.exe 0x554A6E/0x554AEF/0x554B3C; dedicated PE 0x4E7090/0x4E7180/0x4E71E0.
// The omitted index reads the shared child selection.
namespace {
class ConsoleClassBundleGetTemplate : public ConsoleObjectBaseImpl
{
public:
    ConsoleClassBundleGetTemplate()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "getTemplate";
        m_type = 0;
        m_minNoArgs = 0;
        m_maxNoArgs = 1;
        m_returnType = "std::string";
        m_hasReturnValue = false;
        m_isDynamic = true;
        m_argTypes[0] = "int";
        m_argNeedsConversion[0] = -1;
        consoleBindingList(kObjTemplBaseConsoleTag).push_back(this);
    }
    bool isObjectActive() const { return getActiveTemplate(CID_BundleTemplate) != 0; }
    void executeObjectMethod()
    {
        if (m_argCount == 0 || m_argCount == 1)
        {
            const int suppliedIndex = m_argCount == 1 ? BF2_CC_ARG(int, 0) : 0;
            m_hasReturnValue = true;
            BundleTemplate* bundle = static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate));
            m_returnValue = bundle->getTemplate(m_argCount == 0 ? BaseTemplateConsoleAccess::activeMemberId() : suppliedIndex);
        }
    }
    void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(int, 1) }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    std::string m_returnValue;
};
}

// Bundle member-list and destruction settings.
namespace {
void objTemplBundleClearTemplateList()
{
    static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate))->clearTemplateList();
}
std::string objTemplBundleListTemplates()
{
    return static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate))->listTemplates();
}
void objTemplBundleRemoveTemplate(int index)
{
    static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate))->removeTemplate(index);
}
void objTemplBundleSetActiveTemplate(int index)
{
    static_cast<BundleTemplate*>(getActiveTemplate(CID_BundleTemplate))->setActiveTemplate(index);
}
} // namespace


// Entry-point reach in ordinary world units. Content may use the console set-prefix spelling.
// ELF defaults 0x0866BFDB.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 8)


// Creates a named component on the active SimpleObjectTemplate; requires one string argument.
namespace {
void objTemplCreateComponent(const std::string& name)
{
    static_cast<SimpleObjectTemplate*>(getActiveTemplate(CID_SimpleObjectTemplate))->createComponent(name);
}
} // namespace
// ELF defaults 0x08672FF5.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)


// Rotational settings also determine whether network properties may be shared between vehicle members.
// PlayerInputMap arguments use the input-map stream parser.
namespace {
RotationalBundleTemplate* activeRotBundle()
{
    return static_cast<RotationalBundleTemplate*>(getActiveTemplate(CID_RotationalBundleTemplate));
}
#if !DEDICATED
template<void (RotationalBundleTemplate::*Setter)(const Vec3&)>
void setRotationalVector(const Vec3& value)
{
    const Vec3 copied = copyConsoleVector(value);
    (activeRotBundle()->*Setter)(copied);
}
template<void (RotationalBundleTemplate::*Setter)(const Vec2&)>
void setRotationalPair(const Vec2& value)
{
    const Vec2 copied = copyConsoleVector(value);
    (activeRotBundle()->*Setter)(copied);
}
#endif
} // namespace

// ConsoleClass225 - the pivot the whole bundle rotates about, +404, raw store. ;
// the field was already in the public island and carried the console name in its comment.
// ELF defaults 0x0866DDAE.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 7)


// LightSource console bindings: category COCLight (18), 35 rows in shipped order.
// Class-gated executors re-read the active template; geometry accesses the raw string field.
// Preserve scale's reversed get/set slots and getConeAngle1 returning coneAngle2.
// Range/angle setters report fatal errors above their caps (100 / 180); empty arguments are gets.
// castsDynamicShadow: the objectManager row of the same name (Scene/Object/ObjectManagerConsole.cpp)
// registers earlier and is active for every template, so console lookup never reaches this row; it
// is kept because the shipped images register it. Registration order matters.

namespace {
LightSourceTemplate* activeLightSource()
{
    return static_cast<LightSourceTemplate*>(getActiveTemplate(CID_LightSourceTemplate));
}
} // namespace

BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 18)


// IK: PE 4F5CF0..4F6740 append to this module's list (863F18), with the six
// executors 4F5E70/4F6080/4F6290/4F64A0/4F66B0/4F68E0. The component cursor
// narrows to IID 50381 (4F6840). Soldier animation consumes this template directly.
namespace {
IIkTemplateComponent* activeIk()
{
    return static_cast<IIkTemplateComponent*>(getActiveTemplateComponent(IID_IIkTemplateComponent));
}
}
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)


// ELF Base TU ConsoleClass207; BF2.exe 0x555786, dedicated PE 0x4E84C0.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 14)


// Handed to the console registry by GameLogicObjTemplBaseModule::init, the way the original
// registers 0x8AF17A4.
ConsoleObjectList& objTemplBaseConsoleObjects()
{
    return consoleBindingList(kObjTemplBaseConsoleTag);
}

} // namespace world
} // namespace hfe
} // namespace dice

// ELF 0x086653A6: final defaults of this original TU.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)

// Registration order follows the original ELF list instances.
namespace dice { namespace hfe { namespace world {
BF2_CONSOLE_OBJECT("objectTemplate", 2, 0)
// Reads or sets the active template's cull-radius scale.
BF2_CONSOLE_PROPERTY(cullRadiusScale, float, getActiveTemplate(CID_ObjectTemplate), setCullRadiusScale, getCullRadiusScale, kObjTemplBaseConsoleTag)
// Network descriptor, mobile-physics and child-template bindings, selected by the active template class.
BF2_CONSOLE_PROPERTY(networkableInfo, std::string, activeSimple(), setNetworkableInfo, getNetworkableInfo, kObjTemplBaseConsoleTag)
// ELF 0x086755A0; BF2.exe 0x0055064C; dedicated PE 0x004E0A60.
// The PE constructors 0x005505DB/0x004E0970 explicitly publish a file-static command.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(createComponent, objTemplCreateComponent, getActiveTemplate(CID_SimpleObjectTemplate) != 0, std::string, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(deleteComponent, objTemplDeleteComponent, getActiveTemplate(CID_SimpleObjectTemplate) != 0, std::string, kObjTemplBaseConsoleTag)
// objectTemplate.geometry - ConsoleClass96 (ctor site 0x8672AB5, exec 0x8675E70): the clean
// member-pair property - setGeometry (+0xF0) / getGeometry (+0xF4) on the concrete template.
BF2_CONSOLE_PROPERTY(geometry, std::string, activeSimple(), setGeometry, getGeometry, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(geometryPart, int, getActiveTemplate(CID_SimpleObjectTemplate) != 0, activeSimple()->m_geometryPart, objTemplGeometryPartSet, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(collisionPart, int, getActiveTemplate(CID_SimpleObjectTemplate) != 0, activeSimple()->m_collisionPart, objTemplCollisionPartSet, kObjTemplBaseConsoleTag)
// Reads or sets the AI-template name used by object and weapon lookup in bot games.
// ELF 0x08676D00, client 0x00550C48 and dedicated PE 0x004E1370 copy SET input before
// selection and return an owned string from GET.
BF2_CONSOLE_PROPERTY_FN_VALUE(aiTemplate, std::string, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAiTemplate(),
                        BaseTemplateConsoleAccess::setAiTemplate, kObjTemplBaseConsoleTag)
// BF2.exe 0x550DCB: base getter returns empty; assignment dispatches the virtual setter.
BF2_CONSOLE_PROPERTY(destroyableWindowsTemplate, std::string, BaseTemplateConsoleAccess::simpleObject(),
                     setDestroyableWindowsTemplate, getDestroyableWindowsTemplate, kObjTemplBaseConsoleTag)
// Alternate console spelling for collisionMesh (the same void one-argument method shape).
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setCollisionMesh, objTemplCollisionMeshSet, getActiveTemplate(CID_SimpleObjectTemplate) != 0, std::string, kObjTemplBaseConsoleTag)
// objectTemplate.collisionMesh - ConsoleClass105 (ctor site 0x86723C9). A void one-argument method
// in the shipped PE (metadata argc 1..1, return void); a bare read does nothing and answers nothing.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(collisionMesh, objTemplCollisionMeshSet, getActiveTemplate(CID_SimpleObjectTemplate) != 0, std::string, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_3(mapMaterial, objTemplMapMaterialSet, getActiveTemplate(CID_SimpleObjectTemplate) != 0, uint, std::string, uint, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(handleCollisionSpeed, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getHandleCollisionSpeed(),
                        BaseTemplateConsoleAccess::setHandleCollisionSpeed, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(anchor, Vec3, activeSimple(), setAnchor, getAnchor, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(anchorOffset, Vec3, activeSimple(), setAnchorOffset, getAnchorOffset, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(isOvergrowth, bool, activeSimple(), setIsOvergrowth, getIsOvergrowth, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(relativePositionOffset, Vec3, activeSimple(), setRelativePositionOffset, getRelativePositionOffset, kObjTemplBaseConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 1)
BF2_CONSOLE_PROPERTY(hasMobilePhysics, bool, activeSimple(), setHasMobilePhysics, getHasMobilePhysics, kObjTemplBaseConsoleTag)
// objectTemplate.hasCollisionPhysics - ConsoleClass119 (ctor site 0x8671983). GET is the mask
// test ((flags & 4) != 0), bool into the +0xA2 return member.
BF2_CONSOLE_PROPERTY_FN(hasCollisionPhysics, bool,
                        getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        (activeSimple()->m_physicsFlags & 4) != 0,
                        objTemplHasCollisionPhysicsSet, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(hasPointPhysics, objTemplHasPointPhysicsSet,
                            getActiveTemplate(CID_SimpleObjectTemplate) != 0, bool, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(hasRotationalPointPhysics, objTemplHasRotationalPointPhysicsSet,
                            getActiveTemplate(CID_SimpleObjectTemplate) != 0, bool, kObjTemplBaseConsoleTag)
// collisionGroups is the same direct-field family: ConsoleClass122 stores a U32 at ELF +0xC0
// (0x867AE30) / PE +0xF0 (0x4E2EF0). GenericProjectile's constructor supplies bit 3 itself, but
// publishing the authored value is required for the rest of the SimpleObject hierarchy too.
BF2_CONSOLE_PROPERTY_FN(collisionGroups, U32,
                        getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getCollisionGroups(),
                        BaseTemplateConsoleAccess::setCollisionGroups, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(hasResponsePhysics, objTemplHasResponsePhysicsSet,
                            getActiveTemplate(CID_SimpleObjectTemplate) != 0, bool, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(treeCollisionDiameter, float, activeSimple(), setTreeCollisionDiameter, getTreeCollisionDiameter, kObjTemplBaseConsoleTag)
// objectTemplate.physicsType - ConsoleClass127 of this TU (ctor site 0x8671293). GET reads the
// field raw through the recovered enum vocabulary; the range guard lives on the SET side only.
BF2_CONSOLE_PROPERTY_FN_RANGED(physicsType, PhysicsType,
    getActiveTemplate(CID_SimpleObjectTemplate) != 0, static_cast<PhysicsType>(activeSimple()->m_physicsType), objTemplPhysicsTypeSet, 0, 4, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(physicsFrequency, int, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getPhysicsFrequency(),
                        BaseTemplateConsoleAccess::setPhysicsFrequency, kObjTemplBaseConsoleTag)
// The common mobile-physics scalars are direct-field properties on SimpleObjectTemplate. The
// generated executors agree in both shipped ports: drag writes ELF +0x40 / PE +0x70
// (0x867C5B0 / 0x4E37B0), mass writes ELF +0x5C / PE +0x8C (0x867D4F0 / 0x4E3DB0), and
// gravityModifier writes ELF +0x84 / PE +0xB4 (0x867E9A0 / 0x4E4660). These are consumed by
// buildMobilePhysicsNode; dropping them left every authored projectile at drag 0, mass 1 and full
// gravity. The friend bridge preserves the raw-store behavior without inventing gameplay accessors.
BF2_CONSOLE_PROPERTY_FN(drag, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getDrag(),
                        BaseTemplateConsoleAccess::setDrag, kObjTemplBaseConsoleTag)
// Vector drag, mass-center and inertia properties for SimpleObjectTemplate.
// FloatingBundleTemplate's scalar dragModifier is a separate binding selected by the active class.
BF2_CONSOLE_PROPERTY_FN(dragOffset, Vec3, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getDragOffset(),
                        BaseTemplateConsoleAccess::setDragOffset, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dragModifier, Vec3, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getDragModifier(),
                        BaseTemplateConsoleAccess::setDragModifier, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(mass, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getMass(),
                        BaseTemplateConsoleAccess::setMass, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(centerOfMassOffset, Vec3,
                        getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getCenterOfMassOffset(),
                        BaseTemplateConsoleAccess::setCenterOfMassOffset, kObjTemplBaseConsoleTag)
// Collision, simulation frequency and portal-passing properties.
BF2_CONSOLE_PROPERTY_FN(centerOfCollisionOffset, Vec3,
                        getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getCenterOfCollisionOffset(),
                        BaseTemplateConsoleAccess::setCenterOfCollisionOffset, kObjTemplBaseConsoleTag)
// [CHOSEN, not recovered] Ryan1490/OpenBF2#3
BF2_CONSOLE_PROPERTY_FN(inertiaModifierForWreck, Vec3, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getInertiaModifierForWreck(),
                        BaseTemplateConsoleAccess::setInertiaModifierForWreck, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(massForWreck, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getMassForWreck(),
                        BaseTemplateConsoleAccess::setMassForWreck, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(linearDampingForWreck, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getLinearDampingForWreck(),
                        BaseTemplateConsoleAccess::setLinearDampingForWreck, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(angularDampingForWreck, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAngularDampingForWreck(),
                        BaseTemplateConsoleAccess::setAngularDampingForWreck, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(dragForWreck, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getDragForWreck(),
                        BaseTemplateConsoleAccess::setDragForWreck, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(gravityModifierForWreck, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getGravityModifierForWreck(),
                        BaseTemplateConsoleAccess::setGravityModifierForWreck, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(preserveWreckVelocity, bool, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getPreserveWreckVelocity(),
                        BaseTemplateConsoleAccess::setPreserveWreckVelocity, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(wreckVelocityScale, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getWreckVelocityScale(),
                        BaseTemplateConsoleAccess::setWreckVelocityScale, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(wreckAngularVelocityScale, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getWreckAngularVelocityScale(),
                        BaseTemplateConsoleAccess::setWreckAngularVelocityScale, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(wreckInheritEffectVelocity, bool, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getWreckInheritEffectVelocity(),
                        BaseTemplateConsoleAccess::setWreckInheritEffectVelocity, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(inertiaModifier, Vec3,
                        getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getInertiaModifier(),
                        BaseTemplateConsoleAccess::setInertiaModifier, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(gravityModifier, float,
                        getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getGravityModifier(),
                        BaseTemplateConsoleAccess::setGravityModifier, kObjTemplBaseConsoleTag)
// objectTemplate.isSleeping - ConsoleClass139, bit 0 of the same byte, and the one bit whose
// binding is a property (get arm returns `flags & 1`). It does NOT call checkPhysicsTypes.
BF2_CONSOLE_PROPERTY_FN(isSleeping, bool,
                        getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getIsSleeping(),
                        BaseTemplateConsoleAccess::setIsSleeping, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(floaterMod, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getFloaterMod(),
                        BaseTemplateConsoleAccess::setFloaterMod, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(otherCollisionLod, int, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getOtherCollisionLod(),
                        BaseTemplateConsoleAccess::setOtherCollisionLod, kObjTemplBaseConsoleTag)
namespace { ConsoleGrip s_consoleGrip; }
BF2_CONSOLE_OBJECT("objectTemplate", 2, 23)
// The animated-UV properties, in shipped registration order, all under the animation category's
// defaults ("ObjectTemplate", 2, 23 - the BF2.exe TU initializer constructs them at 0x84E96C..
// 0x84EA8F right after that SetConsoleClassDefaults call). PE constructors 0x553485, 0x553599,
// 0x5536FA, 0x55386E, 0x5539E2, 0x553AF6, 0x553C0A, 0x553D24, 0x553E38, 0x553FAC, 0x5540C9,
// 0x5541DD, 0x5542F1, 0x55445E; executors 0x553543, 0x553684, 0x5537E5, 0x553959, 0x553AA0,
// 0x553BB4, 0x553CC8, 0x553DE2, 0x553F23, 0x55406A, 0x554187, 0x55429B, 0x55436E, 0x55451C. The
// ELF executors are ModuleWorldObjTemplBase.cpp ConsoleClass147..157, 159, 160 and 161
// (0x8680310..0x8684030). Content authors these on vehicle parts (tank road wheels and tracks):
// without them SimpleObject never allocates its AnimatedUV, the geometry keeps identity UV
// matrices, and the BundledMesh _hasuvanimation_ shader samples the wrong texture region.
BF2_CONSOLE_PROPERTY_FN(animatedUVTranslation, bool, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVTranslation(),
                        BaseTemplateConsoleAccess::setAnimatedUVTranslation, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVTranslationSpeed, Vec2, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVTranslationSpeed(),
                        BaseTemplateConsoleAccess::setAnimatedUVTranslationSpeed, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVTranslationSize, Vec2, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVTranslationSize(),
                        BaseTemplateConsoleAccess::setAnimatedUVTranslationSize, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVTranslationMax, Vec2, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVTranslationMax(),
                        BaseTemplateConsoleAccess::setAnimatedUVTranslationMax, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVTranslationIndex, int, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVTranslationIndex(),
                        BaseTemplateConsoleAccess::setAnimatedUVTranslationIndex, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVTranslationReverse, bool, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVTranslationReverse(),
                        BaseTemplateConsoleAccess::setAnimatedUVTranslationReverse, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVRotation, int, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVRotation(),
                        BaseTemplateConsoleAccess::setAnimatedUVRotation, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVRotationIndex, int, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVRotationIndex(),
                        BaseTemplateConsoleAccess::setAnimatedUVRotationIndex, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVRotationScale, Vec2, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVRotationScale(),
                        BaseTemplateConsoleAccess::setAnimatedUVRotationScale, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVRotationRadius, float, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVRotationRadius(),
                        BaseTemplateConsoleAccess::setAnimatedUVRotationRadius, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(animatedUVRotationReverse, bool, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getAnimatedUVRotationReverse(),
                        BaseTemplateConsoleAccess::setAnimatedUVRotationReverse, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(rotateAsAnimatedUV, bool, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getRotateAsAnimatedUV(),
                        BaseTemplateConsoleAccess::setRotateAsAnimatedUV, kObjTemplBaseConsoleTag)
// ELF 0x08683B80, client 0x0055436E and dedicated PE 0x004E6650 copy input before selection.
BF2_CONSOLE_PROPERTY_FN_VALUE(rotateAsAnimatedUVObject, std::string, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getRotateAsAnimatedUVObject(),
                        BaseTemplateConsoleAccess::setRotateAsAnimatedUVObject, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(rotateAsAnimatedUVReverse, bool, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getRotateAsAnimatedUVReverse(),
                        BaseTemplateConsoleAccess::setRotateAsAnimatedUVReverse, kObjTemplBaseConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 2)
BF2_CONSOLE_PROPERTY(material, int, activeSimple(), setMaterial, getMaterial, kObjTemplBaseConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 14)
BF2_CONSOLE_PROPERTY_FN(isPortalPassing, bool, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getIsPortalPassing(),
                        BaseTemplateConsoleAccess::setIsPortalPassing, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(portalPassingPosition, Vec3, getActiveTemplate(CID_SimpleObjectTemplate) != 0,
                        BaseTemplateConsoleAccess::getPortalPassingPosition(),
                        BaseTemplateConsoleAccess::setPortalPassingPosition, kObjTemplBaseConsoleTag)
// ELF Base TU ConsoleClass184, distinct from Vehicle TU ConsoleClass181.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(listTemplates, objTemplBundleListTemplates, std::string,
                                getActiveTemplate(CID_BundleTemplate) != 0, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(clearTemplateList, objTemplBundleClearTemplateList,
                                   getActiveTemplate(CID_BundleTemplate) != 0, kObjTemplBaseConsoleTag)
namespace { ConsoleClassBundleGetTemplate s_consoleBundleGetTemplate; }
// ELF 0x08685D30; BF2.exe 0x00554C4F; dedicated PE 0x004E7380.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(addTemplate, objTemplBundleAddTemplate, getActiveTemplate(CID_BundleTemplate) != 0, std::string, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(removeTemplate, objTemplBundleRemoveTemplate,
                                   getActiveTemplate(CID_BundleTemplate) != 0, int, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setActiveTemplate, objTemplBundleSetActiveTemplate,
                                   getActiveTemplate(CID_BundleTemplate) != 0, int, kObjTemplBaseConsoleTag)
// objectTemplate.setPosition / setRotation - ConsoleClass193/194, generated executors
// / 0x8686EA0. Both accept one Math::Vec3 plus an optional child index, and the one-arg
// arm uses BundleTemplate::mActiveMemberId selected by addTemplate. Their generated objects store
// minArgs=1, maxArgs=2, void return and m_isDynamic=false (+0xA1), hence the STATIC_ACTIVE family.
// These calls author each child's relation-to-parent transform. Without them every addTemplate
// child remains at the identity transform: vehicle Springs/wheels are created at the hull origin,
// while turret barrels, cameras and entry points likewise lose their authored placement/rotation.
BF2_CONSOLE_METHOD_1_2_STATIC_ACTIVE(setPosition, BaseTemplateConsoleAccess::setPosition, getActiveTemplate(CID_BundleTemplate) != 0, Math::Vec3, int, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_1_2_STATIC_ACTIVE(setRotation, BaseTemplateConsoleAccess::setRotation, getActiveTemplate(CID_BundleTemplate) != 0, Math::Vec3, int, kObjTemplBaseConsoleTag)
// ELF ConsoleClass195/196, executors 0x08687390/0x08687880: omitted index uses the shared cursor.
BF2_CONSOLE_METHOD_0_1_RET_ACTIVE(getPosition, BaseTemplateConsoleAccess::getPosition, Math::Vec3,
    getActiveTemplate(CID_BundleTemplate) != 0, int, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_0_1_RET_ACTIVE(getRotation, BaseTemplateConsoleAccess::getRotation, Math::Vec3,
    getActiveTemplate(CID_BundleTemplate) != 0, int, kObjTemplBaseConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setExplodePartAtDestroy, BaseTemplateConsoleAccess::setExplodePartAtDestroy,
                                   getActiveTemplate(CID_BundleTemplate) != 0, bool, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(killHeatSeekingMissile, bool, getActiveTemplate(CID_BundleTemplate) != 0,
                        BaseTemplateConsoleAccess::getKillHeatSeekingMissile(),
                        BaseTemplateConsoleAccess::setKillHeatSeekingMissile, kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(respawnDelay, float, static_cast<DynamicBundleTemplate*>(getActiveTemplate(CID_DynamicBundleTemplate)),
                  respawnDelay, kObjTemplBaseConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 7)
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(minRotation, Math::Vec3, activeRotBundle() != 0,
    copyConsoleVector(activeRotBundle()->m_minRotation), setRotationalVector<&RotationalBundleTemplate::setMinRotation>, kObjTemplBaseConsoleTag)
#else
BF2_CONSOLE_FIELD(minRotation,    Math::Vec3,         activeRotBundle(), m_minRotation,    kObjTemplBaseConsoleTag)
#endif
BF2_CONSOLE_FIELD(maxRotation,    Math::Vec3,         activeRotBundle(), m_maxRotation,    kObjTemplBaseConsoleTag)
// [CHOSEN, not recovered] AIX build: BF2142's ignoreParentRotation (see RotationalBundleTemplate.h).
BF2_CONSOLE_FIELD(ignoreParentRotation, Math::Vec3,   activeRotBundle(), m_ignoreParentRotation, kObjTemplBaseConsoleTag)
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(PivotPosition, Math::Vec3, activeRotBundle() != 0,
    copyConsoleVector(activeRotBundle()->m_pivotPosition), setRotationalVector<&RotationalBundleTemplate::setPivotPosition>, kObjTemplBaseConsoleTag)
#else
BF2_CONSOLE_FIELD(PivotPosition,  Math::Vec3,         activeRotBundle(), m_pivotPosition,  kObjTemplBaseConsoleTag)
#endif
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(maxSpeed, Math::Vec3, activeRotBundle() != 0,
    copyConsoleVector(activeRotBundle()->m_maxSpeed), setRotationalVector<&RotationalBundleTemplate::setMaxSpeed>, kObjTemplBaseConsoleTag)
#else
BF2_CONSOLE_FIELD(maxSpeed,       Math::Vec3,         activeRotBundle(), m_maxSpeed,       kObjTemplBaseConsoleTag)
#endif
// Rotation speed, stabilization and reset properties. Preserve the console spelling continousRotationSpeed.
// lesserYawAtSpeed ignores values that are not positive.
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(maxResetSpeed, Math::Vec3, activeRotBundle() != 0,
    copyConsoleVector(activeRotBundle()->m_maxResetSpeed), setRotationalVector<&RotationalBundleTemplate::setMaxResetSpeed>, kObjTemplBaseConsoleTag)
#else
BF2_CONSOLE_FIELD(maxResetSpeed,               Math::Vec3, activeRotBundle(), m_maxResetSpeed,               kObjTemplBaseConsoleTag)
#endif
BF2_CONSOLE_FIELD(acceleration,   Math::Vec3,         activeRotBundle(), m_acceleration,   kObjTemplBaseConsoleTag)
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(deAcceleration, Math::Vec3, activeRotBundle() != 0,
    copyConsoleVector(activeRotBundle()->m_deAcceleration), setRotationalVector<&RotationalBundleTemplate::setDeAcceleration>, kObjTemplBaseConsoleTag)
#else
BF2_CONSOLE_FIELD(deAcceleration,              Math::Vec3, activeRotBundle(), m_deAcceleration,              kObjTemplBaseConsoleTag)
#endif
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(continousRotationSpeed, Math::Vec3, activeRotBundle() != 0,
    copyConsoleVector(activeRotBundle()->m_continousRotationSpeed), setRotationalVector<&RotationalBundleTemplate::setContinousRotationSpeed>, kObjTemplBaseConsoleTag)
#else
BF2_CONSOLE_FIELD(continousRotationSpeed,      Math::Vec3, activeRotBundle(), m_continousRotationSpeed,      kObjTemplBaseConsoleTag)
#endif
BF2_CONSOLE_FIELD_RANGED(inputToYaw, io::PlayerInputMap,
    activeRotBundle(), m_inputToYaw, 0, 64, kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD_RANGED(inputToPitch, io::PlayerInputMap,
    activeRotBundle(), m_inputToPitch, 0, 64, kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD_RANGED(inputToRoll, io::PlayerInputMap,
    activeRotBundle(), m_inputToRoll, 0, 64, kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(automaticReset, bool,               activeRotBundle(), m_automaticReset, kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(snapToZeroOnNoInput,         bool,       activeRotBundle(), m_snapToZeroOnNoInput,         kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(useDeAcceleration,           bool,       activeRotBundle(), m_useDeAcceleration,           kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(rememberExcessInput,      bool,       activeRotBundle(), setRememberExcessInput, getRememberExcessInput, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(lesserYawAtSpeed,         float,      activeRotBundle(), setLesserYawAtSpeed,    getLesserYawAtSpeed,    kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(automaticYawStabilization,   bool,       activeRotBundle(), m_automaticYawStabilization,   kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(automaticPitchStabilization, bool,       activeRotBundle(), m_automaticPitchStabilization, kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(startAutoRotateOnEnter,      bool,       activeRotBundle(), m_startAutoRotateOnEnter,      kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(debugAutoRotate,             bool,       activeRotBundle(), m_debugAutoRotate,             kObjTemplBaseConsoleTag)
// Rotational-bundle regulation ranges. Player-control templates have separate bindings with the same names.
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(regulateYaw, Vec2, activeRotBundle() != 0,
    copyConsoleVector(activeRotBundle()->m_regulateYaw), setRotationalPair<&RotationalBundleTemplate::setRegulateYaw>, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regulatePitch, Vec2, activeRotBundle() != 0,
    copyConsoleVector(activeRotBundle()->m_regulatePitch), setRotationalPair<&RotationalBundleTemplate::setRegulatePitch>, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(regulateRoll, Vec2, activeRotBundle() != 0,
    copyConsoleVector(activeRotBundle()->m_regulateRoll), setRotationalPair<&RotationalBundleTemplate::setRegulateRoll>, kObjTemplBaseConsoleTag)
#else
BF2_CONSOLE_FIELD(regulateYaw,                 Vec2,      activeRotBundle(), m_regulateYaw,                 kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(regulatePitch,               Vec2,      activeRotBundle(), m_regulatePitch,               kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(regulateRoll,                Vec2,      activeRotBundle(), m_regulateRoll,                kObjTemplBaseConsoleTag)
#endif
BF2_CONSOLE_FIELD(restoreRotationOnExit,       bool,       activeRotBundle(), m_restoreRotationOnExit,       kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(capMaxSpeed,                 bool,       activeRotBundle(), m_capMaxSpeed,                 kObjTemplBaseConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 8)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setHasTarget, BaseTemplateConsoleAccess::setCamHasTarget,
                                   activeCamera() != 0, bool, kObjTemplBaseConsoleTag)
// ELF ConsoleClass267, executor 0x08690D00: CameraTemplate +0x214, no validation.
BF2_CONSOLE_PROPERTY_FN(pcoId, int, activeCamera() != 0,
    activeCamera()->getDefaultPcoId(), BaseTemplateConsoleAccess::setPcoId, kObjTemplBaseConsoleTag)
// ConsoleClass268: ELF 0x8691180 reads/writes CameraTemplate +0x21C; PE 0x4EBA50
// uses +0x2CC. Both expose an unrestricted int, zero/one argument, gated on CID_CameraTemplate
// (ELF 0x8690F00 / PE 0x4EB690). Stock Su-34 missiles switch to camera 11 and forbid firing
// outside it; dropping cameraId leaves that camera unnumbered and makes the switch miss.
BF2_CONSOLE_PROPERTY_FN(cameraId, int, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCameraId(),
                        BaseTemplateConsoleAccess::setCameraId, kObjTemplBaseConsoleTag)
// Camera view, sway, shake and interior-lighting properties.
BF2_CONSOLE_PROPERTY_FN(CVMInside, bool, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCVMInside(),
                        BaseTemplateConsoleAccess::setCamCVMInside, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(CVMNose, bool, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCVMNose(),
                        BaseTemplateConsoleAccess::setCamCVMNose, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(CVMChase, bool, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCVMChase(),
                        BaseTemplateConsoleAccess::setCamCVMChase, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(CVMFrontChase, bool, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCVMFrontChase(),
                        BaseTemplateConsoleAccess::setCamCVMFrontChase, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(CVMFlyBy, bool, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCVMFlyBy(),
                        BaseTemplateConsoleAccess::setCamCVMFlyBy, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(CVMTrace, bool, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCVMTrace(),
                        BaseTemplateConsoleAccess::setCamCVMTrace, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(CVMExternTrace, bool, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCVMExternTrace(),
                        BaseTemplateConsoleAccess::setCamCVMExternTrace, kObjTemplBaseConsoleTag)
// Camera properties use typed accessors for their protected fields.
BF2_CONSOLE_PROPERTY(toggleMouseLook, bool,  activeCamera(), setToggleMouseLook, getToggleMouseLook, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(nosePos, Vec3, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamNosePos(),
                        BaseTemplateConsoleAccess::setCamNosePos, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(followStiffness, float, activeCamera(), setFollowStiffness, getFollowStiffness, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(chaseDistance, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamChaseDistance(),
                        BaseTemplateConsoleAccess::setCamChaseDistance, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(chaseAngle, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamChaseAngle(),
                        BaseTemplateConsoleAccess::setCamChaseAngle, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(chaseOffset, Vec3, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamChaseOffset(),
                        BaseTemplateConsoleAccess::setCamChaseOffset, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraSwayRodLength, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraSwayRodLength(),
                        BaseTemplateConsoleAccess::setCamCameraSwayRodLength, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraSwaySensitivity, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraSwaySensitivity(),
                        BaseTemplateConsoleAccess::setCamCameraSwaySensitivity, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraSwayDofMin, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraSwayDofMin(),
                        BaseTemplateConsoleAccess::setCamCameraSwayDofMin, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraSwayDofMax, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraSwayDofMax(),
                        BaseTemplateConsoleAccess::setCamCameraSwayDofMax, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraSwayRightMin, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraSwayRightMin(),
                        BaseTemplateConsoleAccess::setCamCameraSwayRightMin, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraSwayRightMax, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraSwayRightMax(),
                        BaseTemplateConsoleAccess::setCamCameraSwayRightMax, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraSwaySpringStrength, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraSwaySpringStrength(),
                        BaseTemplateConsoleAccess::setCamCameraSwaySpringStrength, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraSwaySpringDamping, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraSwaySpringDamping(),
                        BaseTemplateConsoleAccess::setCamCameraSwaySpringDamping, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraShakeSensitivity, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraShakeSensitivity(),
                        BaseTemplateConsoleAccess::setCamCameraShakeSensitivity, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraShakeStartSpeed, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraShakeStartSpeed(),
                        BaseTemplateConsoleAccess::setCamCameraShakeStartSpeed, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cameraShakeMaxSpeed, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCameraShakeMaxSpeed(),
                        BaseTemplateConsoleAccess::setCamCameraShakeMaxSpeed, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(bounceLength, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamBounceLength(),
                        BaseTemplateConsoleAccess::setCamBounceLength, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(bounceSensitivity, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamBounceSensitivity(),
                        BaseTemplateConsoleAccess::setCamBounceSensitivity, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(bounceStrength, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamBounceStrength(),
                        BaseTemplateConsoleAccess::setCamBounceStrength, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(bounceDamping, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamBounceDamping(),
                        BaseTemplateConsoleAccess::setCamBounceDamping, kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(worldFOV,  float, activeCamera(), m_worldFOV,  kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(insideFOV, float, activeCamera(), m_insideFOV, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(allowInsideDynamicLights, bool, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamAllowInsideDynamicLights(),
                        BaseTemplateConsoleAccess::setCamAllowInsideDynamicLights, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(allowInsideStaticSun, bool, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamAllowInsideStaticSun(),
                        BaseTemplateConsoleAccess::setCamAllowInsideStaticSun, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(insideStaticSunDirection, Vec3, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamInsideStaticSunDirection(),
                        BaseTemplateConsoleAccess::setCamInsideStaticSunDirection, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(insideStaticSunColor, Vec3ColorFloatIntensity, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamInsideStaticSunColor(),
                        BaseTemplateConsoleAccess::setCamInsideStaticSunColor, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(insideStaticSunDamageColor, Vec3ColorFloatIntensity, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamInsideStaticSunDamageColor(),
                        BaseTemplateConsoleAccess::setCamInsideStaticSunDamageColor, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(insideDamageFrequency, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamInsideDamageFrequency(),
                        BaseTemplateConsoleAccess::setCamInsideDamageFrequency, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(insideDamageThreshold, float, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamInsideDamageThreshold(),
                        BaseTemplateConsoleAccess::setCamInsideDamageThreshold, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(insideStaticSunAmbientColor, Vec3ColorFloatIntensity, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamInsideStaticSunAmbientColor(),
                        BaseTemplateConsoleAccess::setCamInsideStaticSunAmbientColor, kObjTemplBaseConsoleTag)
// Camera cockpit LOD and sub-geometry override vehicle settings; -1 defers to the vehicle.
// [INFERRED] Placement within the camera category.
BF2_CONSOLE_PROPERTY_FN(cockpitLod, int, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCockpitLod(),
                        BaseTemplateConsoleAccess::setCamCockpitLod, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(cockpitSubGeom, int, activeCamera() != 0,
                        BaseTemplateConsoleAccess::getCamCockpitSubGeom(),
                        BaseTemplateConsoleAccess::setCamCockpitSubGeom, kObjTemplBaseConsoleTag)
// ELF ConsoleClass320/321, executors 0x0869CCE0/0x0869D140: FreeCameraTemplate
// fields +0x180/+0x184, separate from CameraTemplate's worldFOV/insideFOV registrations.
BF2_CONSOLE_PROPERTY_FN(worldFOV, float, BaseTemplateConsoleAccess::freeCamera() != 0,
                        BaseTemplateConsoleAccess::getFreeWorldFov(),
                        BaseTemplateConsoleAccess::setFreeWorldFov, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(insideFOV, float, BaseTemplateConsoleAccess::freeCamera() != 0,
                        BaseTemplateConsoleAccess::getFreeInsideFov(),
                        BaseTemplateConsoleAccess::setFreeInsideFov, kObjTemplBaseConsoleTag)
// OverheadCameraTemplate - PE generated executors 0x4F0840 / 0x4F0A00 / 0x4F0BC0, with active
// gates from the corresponding 0x4F07C0 block. The first spelling is deliberately `fOV`.
BF2_CONSOLE_PROPERTY_FN(fOV, float, getActiveTemplate(CID_OverheadCameraTemplate) != 0,
                        BaseTemplateConsoleAccess::getFOV(),
                        BaseTemplateConsoleAccess::setFOV, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(speed, float, getActiveTemplate(CID_OverheadCameraTemplate) != 0,
                        BaseTemplateConsoleAccess::getSpeed(),
                        BaseTemplateConsoleAccess::setSpeed, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY_FN(height, float, getActiveTemplate(CID_OverheadCameraTemplate) != 0,
                        BaseTemplateConsoleAccess::getHeight(),
                        BaseTemplateConsoleAccess::setHeight, kObjTemplBaseConsoleTag)
BF2_CONSOLE_FIELD(entryRadius, float, static_cast<EntryPointTemplate*>(getActiveTemplate(CID_EntryPointTemplate)),
                  m_entryRadius, kObjTemplBaseConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 24)
BF2_CONSOLE_PROPERTY(windType,          std::string, activeWindAffector(), setWindType,          getWindType,          kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(windIsDynamic,     bool,        activeWindAffector(), setWindIsDynamic,     getWindIsDynamic,     kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(windBlowTime,      float,       activeWindAffector(), setWindBlowTime,      getWindBlowTime,      kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(widnBlowTime,      float,       activeWindAffector(), setWindBlowTime,      getWindBlowTime,      kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(windDirection,     Vec3,        activeWindAffector(), setWindDirection,     getWindDirection,     kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(windFalloff,       float,       activeWindAffector(), setWindFalloff,       getWindFalloff,       kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(windRadialFalloff, float,       activeWindAffector(), setWindRadialFalloff, getWindRadialFalloff, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(windSpeed,         float,       activeWindAffector(), setWindSpeed,         getWindSpeed,         kObjTemplBaseConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 18)
// ELF 0x086A0D60, client 0x0055BC40, dedicated 0x004F1D50: copy before selection.
BF2_CONSOLE_PROPERTY_FN_VALUE(geometry, std::string, activeLightSource() != 0,
    activeLightSource()->m_geometry,
    ([](const std::string& value) { activeLightSource()->m_geometry = value; }), kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(lightType,                std::string,             activeLightSource(), setLightType,                getLightType,                kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(affectingType,            int,                     activeLightSource(), setAffectingType,            getAffectingType,            kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(isDynamic,                bool,                    activeLightSource(), setIsDynamic,                getIsDynamic,                kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(castsStaticShadow,        bool,                    activeLightSource(), setCastsStaticShadow,        getCastsStaticShadow,        kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(castsDynamicShadow,       bool,                    activeLightSource(), setCastsDynamicShadow,       getCastsDynamicShadow,       kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(selfLights,               bool,                    activeLightSource(), setSelfLights,               getSelfLights,               kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(selfShadows,              bool,                    activeLightSource(), setSelfShadows,              getSelfShadows,              kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(supportsPerVertex,        bool,                    activeLightSource(), setSupportsPerVertex,        getSupportsPerVertex,        kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(supportsPerPixel,         bool,                    activeLightSource(), setSupportsPerPixel,         getSupportsPerPixel,         kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(supportsGlow,             bool,                    activeLightSource(), setSupportsGlow,             getSupportsGlow,             kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(supportsEmitter,          bool,                    activeLightSource(), setSupportsEmitter,          getSupportsEmitter,          kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(affectLightmappedObjects, bool,                    activeLightSource(), setAffectLightmappedObjects, getAffectLightmappedObjects, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(attenuationRange1,        float,                   activeLightSource(), setAttenuationRange1,        getAttenuationRange1,        kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(attenuationRange2,        float,                   activeLightSource(), setAttenuationRange2,        getAttenuationRange2,        kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(color,                    Vec3ColorFloatIntensity, activeLightSource(), setColor,                    getColor,                    kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(speccolor,                Vec3ColorFloatIntensity, activeLightSource(), setSpecColor,                getSpecColor,                kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(HDRIntensity,             float,                   activeLightSource(), setHDRIntensity,             getHDRIntensity,             kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(coneAngle1,               float,                   activeLightSource(), setConeAngle1,               getConeAngle1,               kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(coneAngle2,               float,                   activeLightSource(), setConeAngle2,               getConeAngle2,               kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(direction,                Vec3,                    activeLightSource(), setDirection,                getDirection,                kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(projectorTexture,         std::string,             activeLightSource(), setProjectorTexture,         getProjectorTexture,         kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(projectorFov,             float,                   activeLightSource(), setProjectorFov,             getProjectorFov,             kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(projectorAspect,          float,                   activeLightSource(), setProjectorAspect,          getProjectorAspect,          kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(projectorNear,            float,                   activeLightSource(), setProjectorNear,            getProjectorNear,            kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(projectorFar,             float,                   activeLightSource(), setProjectorFar,             getProjectorFar,             kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(projectorApplyMask,       bool,                    activeLightSource(), setProjectorApplyMask,       getProjectorApplyMask,       kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(enabled,                  bool,                    activeLightSource(), setEnabled,                  getEnabled,                  kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(fov,                      float,                   activeLightSource(), setFov,                      getFov,                      kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(intensity,                float,                   activeLightSource(), setIntensity,                getIntensity,                kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(shadowIntensity,          float,                   activeLightSource(), setShadowIntensity,          getShadowIntensity,          kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(softness,                 float,                   activeLightSource(), setSoftness,                 getSoftness,                 kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(objectShadows,            bool,                    activeLightSource(), setObjectShadows,            getObjectShadows,            kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(flicker,                  float,                   activeLightSource(), setFlicker,                  getFlicker,                  kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(scale,                    Vec3,                    activeLightSource(), setScale,                    getScale,                    kObjTemplBaseConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 0)
BF2_CONSOLE_PROPERTY(ik.positionLeft, Vec3, activeIk(), setPositionLeft, getPositionLeft, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(ik.rotationLeft, Vec3, activeIk(), setRotationLeft, getRotationLeft, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(ik.poleVectorLeft, Vec3, activeIk(), setPoleVectorLeft, getPoleVectorLeft, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(ik.positionRight, Vec3, activeIk(), setPositionRight, getPositionRight, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(ik.rotationRight, Vec3, activeIk(), setRotationRight, getRotationRight, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(ik.poleVectorRight, Vec3, activeIk(), setPoleVectorRight, getPoleVectorRight, kObjTemplBaseConsoleTag)
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)
} } } // namespace dice::hfe::world
