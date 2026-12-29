// [CHOSEN, not recovered] See FireLamps.h.
#include "FireLamps.h"

#if !DEDICATED

#include "ShotLamps.h"
#include "../Functions/FunctionEngine.h"
#include "../Objects/Fx/EffectBundle.h"
#include "../Objects/Fx/EffectBundleTemplate.h"
#include "../../Core/Ids.h"
#include "../../Math/Mat4.h"
#include "../../RendMisc/LampViews.h"
#include "../../Scene/Object/ObjectManager.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace lamps {

namespace {

const std::size_t kMost = 32;                           // of one picture, the nearest ones
const float       kFar = 300.0f;                        // metres from the eye
const float       kLasts = 4.0f;                        // seconds: what is over sooner is a flash or a ball of fire
std::vector<world::EffectBundle*>     s_burning;
std::vector<LampFire>                 s_told;
std::unordered_map<const void*, bool> s_fire;           // templates

// By its name, as the original and its mods have them: e_dstate_land_fire, e_sAmb_wreckfire, e_dstate_aircraft_burning.
bool isFire(const world::EffectBundleTemplate& effect)
{
    const std::unordered_map<const void*, bool>::const_iterator known = s_fire.find(&effect);
    if (known != s_fire.end())
        return known->second;
    std::string name = effect.getName();
    for (char& c : name) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    const auto has = [&name](const char* word) { return name.find(word) != std::string::npos; };
    const bool fire = !has("muzz") && ((has("fire") && !has("firefl") && !has("fireball")) || has("burning") || has("flame"));
    return s_fire[&effect] = fire && !effect.nothingToSee() && !effectHasLamp(effect);
}

const world::EffectBundleTemplate* templateOf(const world::IObject* object)
{
    const world::IObjectTemplate* const its = object ? object->getTemplate() : 0;
    return its && its->getClassID() == world::CID_EffectBundleTemplate ? static_cast<const world::EffectBundleTemplate*>(its) : 0;
}

} // namespace

void fireStarts(world::EffectBundle& effect, float lives)
{
    if (lives > 0.0f && lives < kLasts)
        return;
    const world::EffectBundleTemplate* const its = templateOf(&effect);
    const world::EffectBundleTemplate* const over = templateOf(effect.getParent());
    if (!its || !isFire(*its) || (over && isFire(*over)))                              // a part of a fire is not another one
        return;
    if (std::find(s_burning.begin(), s_burning.end(), &effect) == s_burning.end())
        s_burning.push_back(&effect);
}

void fireEnds(const world::EffectBundle& effect)
{
    if (s_burning.empty())
        return;
    s_burning.erase(std::remove(s_burning.begin(), s_burning.end(), &effect), s_burning.end());
}

void fires(LampShotsAsk& ask)
{
    const float metres = static_cast<float>(functions::number(functions::LampsFires));
    s_told.clear();
    if (metres > 0.0f && !s_burning.empty() && world::objectManager)
    {
        Mat4  eye = Mat4::getIdentity();
        float reach = 0.0f;
        world::objectManager->getCameraInfo(&eye, &reach, 0);
        static std::vector<std::pair<float, LampFire> > near_;
        near_.clear();
        for (world::EffectBundle* const effect : s_burning)
        {
            const Vec3& at = effect->getAbsolutePosition();
            const float x = at.x - eye.m[12], y = at.y - eye.m[13], z = at.z - eye.m[14], away = x * x + y * y + z * z;
            if (!(away < kFar * kFar))
                continue;
            const LampFire fire = { effect, { at.x, at.y, at.z }, metres, world::getRootParent(effect) };
            near_.push_back(std::make_pair(away, fire));
        }
        std::sort(near_.begin(), near_.end(), [](const std::pair<float, LampFire>& a, const std::pair<float, LampFire>& b) { return a.first < b.first; });
        for (std::size_t i = 0; i < near_.size() && i < kMost; ++i) s_told.push_back(near_[i].second);
    }
    ask.fires = s_told.empty() ? 0 : &s_told[0];
    ask.burning = static_cast<int>(s_told.size());
}

void firesGone()
{
    s_told.clear();
    s_fire.clear();                     // the templates go; what still burns says itself when it ends
}

} // namespace lamps
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
