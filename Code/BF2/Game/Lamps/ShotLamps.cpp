// [CHOSEN, not recovered] See ShotLamps.h.
#include "ShotLamps.h"

#if !DEDICATED

#include "../Functions/FunctionEngine.h"
#include "../Objects/Fx/EffectBundleTemplate.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../../Core/Ids.h"
#include "../../Math/Mat4.h"
#include "../../RendMisc/LampViews.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace dice {
namespace hfe {
namespace lamps {

namespace {

const std::size_t kMost = 64;                           // between two questions
const float       kFar = 250.0f;                        // metres from the eye
std::vector<LampShot> s_new, s_told;
bool                  s_asked = false;                  // there is a renderer that wants them
std::unordered_map<const void*, bool> s_burns;          // weapon templates: it has a flame at the muzzle, and that one has no lamp

bool hasLamp(const world::EffectBundleTemplate& effect, int deep)
{
    for (int i = 0; i < effect.getNoTemplates(); ++i)
        if (world::IObjectTemplate* const part = world::objectTemplateManager->getTemplate(effect.getTemplate(i)))
            if (part->getClassID() == world::CID_LightSourceTemplate
                || (deep < 3 && part->getClassID() == world::CID_EffectBundleTemplate && hasLamp(*static_cast<const world::EffectBundleTemplate*>(part), deep + 1)))
                return true;
    return false;
}

// The original and its mods name such an effect e_muzz_..., and that of a weapon without a flame ...silenced.
bool burns(world::IObject& weapon)
{
    const std::unordered_map<const void*, bool>::const_iterator known = s_burns.find(weapon.getTemplate());
    if (known != s_burns.end())
        return known->second;
    bool flame = false, lamp = false;
    for (world::IObject* child = weapon.getChild(); child; child = child->getSibling())
    {
        const world::IObjectTemplate* const its = child->getTemplate();
        if (!its || its->getClassID() != world::CID_EffectBundleTemplate)
            continue;
        std::string name = its->getName();
        for (char& c : name) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        if (name.find("muzz") == std::string::npos)
            continue;
        flame = flame || (name.find("silenc") == std::string::npos && name.find("suppress") == std::string::npos);
        lamp = lamp || hasLamp(*static_cast<const world::EffectBundleTemplate*>(its), 0);
    }
    return s_burns[weapon.getTemplate()] = flame && !lamp;
}

} // namespace

bool effectHasLamp(const world::EffectBundleTemplate& effect) { return world::objectTemplateManager && hasLamp(effect, 0); }

void fired(world::IObject& weapon, const Mat4& from)
{
    const float metres = static_cast<float>(functions::number(functions::LampsShots));
    if (!(metres > 0.0f) || !s_asked || s_new.size() >= kMost || !world::objectManager || !world::objectTemplateManager)
        return;
    Mat4  eye = Mat4::getIdentity();
    float reach = 0.0f;
    world::objectManager->getCameraInfo(&eye, &reach, 0);
    const float x = from.m[12] - eye.m[12], y = from.m[13] - eye.m[13], z = from.m[14] - eye.m[14];
    if (x * x + y * y + z * z > kFar * kFar || !burns(weapon))
        return;
    // A soldier's shot begins at his eye, and the flame is at the end of the barrel.
    LampShot shot = {};
    shot.weapon = &weapon;
    for (int k = 0; k < 3; ++k) shot.place[k] = from.m[12 + k] + 0.8f * from.m[8 + k];
    shot.metres = metres;
    shot.carrier = world::getRootParent(&weapon);
    s_new.push_back(shot);
}

void shots(LampShotsAsk& ask)
{
    s_asked = true;
    s_told.swap(s_new);
    s_new.clear();
    ask.shots = s_told.empty() ? 0 : &s_told[0];
    ask.many = static_cast<int>(s_told.size());
}

void shotsGone()
{
    s_new.clear();
    s_told.clear();
    s_burns.clear();
    s_asked = false;
}

} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
