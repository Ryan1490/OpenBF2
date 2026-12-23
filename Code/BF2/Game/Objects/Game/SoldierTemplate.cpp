// Recovered SoldierTemplate bodies whose shipped source placement is attested independently from
// Soldier.cpp. The ELF's function grouping places this setter before the translation unit's own
// static-initialization tail; both source-tree manifests name Game/Objects/Game/SoldierTemplate.cpp.

#include "SoldierTemplate.h"
#if defined(BF2_ANIM_SHOULDERS) && BF2_ANIM_SHOULDERS
#include "FirstPersonShoulders.h"
#endif

#include "../../../Animation/BoneAnimation/Skeleton.h"
#include "../../../Sound/SoldierSound.h"
#include "../../../Core/ContentError.h"
#include "../../../Core/Ids.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

namespace dice {
namespace hfe {
namespace world {

// ELF .bss 0x08AADA00/01/04; BF2.exe 0x009F4A04/05/08.
bool SoldierTemplate::m_drawSkeleton;
bool SoldierTemplate::m_drawCollision;
int SoldierTemplate::m_debugCharacterMode;

// ELF D1 0x81B8A00 (D0 0x81B8B10) / dedicated PE 0x592670 (deleting wrapper
// ). Both call releaseAnimation first, then destroy soundFilter, geometry3P,
// geometry1P, another string, and BundleTemplate. The existing typed C++ members
// supply their own teardown after this body, including the string at ELF +0x204 / PE +0x2B4.
SoldierTemplate::~SoldierTemplate()
{
#if defined(BF2_ANIM_SHOULDERS) && BF2_ANIM_SHOULDERS
    // [CHOSEN, not recovered] #19. Do not retain a profile across map loads.
    shoulders::profiles().set(this,-1);
#endif
    releaseAnimation();
}

// Full paired primary-slot bodies: the count is this leaf's m_refCount3, rather
// than BundleTemplate::m_refCount2. addRef's materialized register result is discarded
// by the existing void IBase slot. getRef/release return the signed count.
void SoldierTemplate::addRef()
{
    ++m_refCount3;
}

int SoldierTemplate::getRef()
{
    return m_refCount3;
}

int SoldierTemplate::release()
{
    const int remaining = --m_refCount3;
    if (remaining == 0)
        delete this;
    return remaining;
}

// [INFERRED] Helper name for the complete block in Soldier's constructor:
// ELF 0x81A67A3..0x81A67F9 (C1 0x81A6D13..0x81A6D69),
// BF2.exe 0x5AC728..0x5AC745; dedicated PE 0x553838..0x553855.
void SoldierTemplate::resolveTemplateCache() const
{
    if (!m_unresolved208)
        m_unresolved208 = objectTemplateManager->getTemplate(m_unresolved204);
}

// BF2.exe 0x5F4830 / ELF 0x081B8C20: the manager calls this after assigning the template name.
void SoldierTemplate::templateInitialize()
{
    SoldierSound::initTemplates(this);
}

// BF2.exe 0x005F4730 / ELF 0x081B8FF0: retain all BundleTemplate faces and add
// the adjusted soldier-template face. Neither lookup increments the reference count.
void* SoldierTemplate::queryInterface(unsigned int iid) const
{
    if (iid == IID_ISoldierTemplate)
        return static_cast<ISoldierTemplate*>(const_cast<SoldierTemplate*>(this));
    return BundleTemplate::queryInterface(iid);
}

// BF2.exe 0x005F4970 / ELF 0x081B90C0: copy all three components without validation.
void SoldierTemplate::setNameTagOffset(Vec3 value)
{
    m_nameTagOffset = value;
}

// BF2.exe 0x005F49A0 / ELF 0x081B9110.
void SoldierTemplate::setRidingWithOffset(Vec3 value)
{
    m_ridingWithOffset = value;
}

// BF2.exe 0x005F4870 / ELF 0x081B8C60. Retail refuses this save without calling
// the base or touching the stream; its emitted DebugTypeError terminates.
bool SoldierTemplate::makeScript(io::IStream*)
{
    // BF2.exe 0x005F4870: Debug(DebugTypeError, ..., 74, "")
    // << "SoldierTemplate doesn't have makeScript implemented. Save failed...".
    // [CHOSEN, not recovered] Retail fix "Content errors are logged without ending the game".
    reportContentError("Game/Objects/Game/SoldierTemplate.cpp", 74,
        "SoldierTemplate doesn't have makeScript implemented. Save failed...", getName());
    return false;
}

// , 23 B. The null guard and the exclusive use of the third-person
// skeleton are identical on both ports; authoring before skeleton3P is therefore silently ignored.
// BF2.exe 0x005F48F0.
void SoldierTemplate::setSkeletonCollisionBone(const std::string& name, int material,
                                                const Vec3& offset, float radius, float length)
{
    if (m_skeleton3P)
        m_skeleton3P->setSkeletonCollisionBone(name, material, offset, radius, length);
}

} // namespace world
} // namespace hfe
} // namespace dice
