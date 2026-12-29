// [CHOSEN, not recovered] See EffectVeils.h.
#include "EffectVeils.h"

#include "EffectEngine.h"
#include "EffectStore.h"

#include "../Common/OpenBF2Channel.h"
#include "../Functions/FunctionEngine.h"
#include "../Functions/ModLog.h"
#include "../IGameLogic.h"
#include "../Objects/Fx/EffectBundleTemplate.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/Projectiles/SmokeClouds.h"
#include "../Weather/WeatherEngine.h"
#include "../Weather/WeatherGround.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Math/Mat4.h"
#include "../../Physics/MaterialManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>

namespace dice {
namespace hfe {
namespace world { extern IBase* materialManager; }
namespace effects {

namespace {

std::unordered_map<const void*, Cards>& table()
{
    static std::unordered_map<const void*, Cards>* const all = new std::unordered_map<const void*, Cards>;     // templates outlive statics
    return *all;
}
unsigned s_said = 1;                            // another one: some line was said since

std::map<std::string, float>& covers()
{
    static std::map<std::string, float>* const all = new std::map<std::string, float>;
    return *all;
}
// "objects/effects/textures/smoke/a.dds" and "Smoke\\A" are the same: the last two names, without an ending.
std::string pictureOf(std::string name)
{
    for (char& c : name) c = c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    if (name.size() > 4 && name[name.size() - 4] == '.') name.resize(name.size() - 4);
    const std::string::size_type last = name.rfind('/'), before = last == std::string::npos || !last ? std::string::npos : name.rfind('/', last - 1);
    return before == std::string::npos ? name : name.substr(before + 1);
}

// What an effect hides: out of the ground, and out of a wall.
struct Known { unsigned said, lines; std::shared_ptr<const Veil> veil[2]; };
std::map<std::string, Known>& known()
{
    static std::map<std::string, Known>* const all = new std::map<std::string, Known>;
    return *all;
}

struct Active
{
    std::shared_ptr<const Veil> veil;
    double                      began;
    Vec3                        at, wind;
    float                       axes[3][3];     // of the effect, in the world; the second one is the way it points
};
std::vector<Active>& active()
{
    static std::vector<Active>* const all = new std::vector<Active>;
    return *all;
}
const std::size_t kMost = 96;                   // of them at a time; the oldest goes
std::set<unsigned>& wrecks()
{
    static std::set<unsigned>* const all = new std::set<unsigned>;
    return *all;
}

void put(const float v[3], const Mat4& by, float times, bool way, float out[3])
{
    for (int k = 0; k < 3; ++k) out[k] = times * (by.m[k] * v[0] + by.m[4 + k] * v[1] + by.m[8 + k] * v[2]) + (way ? 0.0f : by.m[12 + k]);
}

// The sources of an effect that cover something, with our own lines, those of the effects in it as well.
void collect(const world::EffectBundleTemplate& effect, const Mat4& placed, float scale, int deep, std::vector<Cards>& out)
{
    for (int i = 0; i < effect.getNoTemplates(); ++i)
    {
        world::IObjectTemplate* const part = world::objectTemplateManager->getTemplate(effect.getTemplate(i));
        if (!part)
            continue;
        Mat4 own;
        own.mult(effect.partFrame(i), placed);
        const unsigned kind = part->getClassID();
        if (kind == world::CID_EffectBundleTemplate && deep < 3)
        {
            const float larger = scaleOf(part->getName());
            collect(*static_cast<const world::EffectBundleTemplate*>(part), own, scale * larger, deep + 1, out);
            continue;
        }
        const std::unordered_map<const void*, Cards>::const_iterator its = table().find(part);
        if ((kind != world::CID_SpriteParticleSystemTemplate && kind != world::CID_NonScreenAlignedParticleSystemTemplate) || its == table().end() || !(its->second.solid > 0.0f))
            continue;
        Cards cards = its->second;
        const std::map<std::string, float>::const_iterator picture = covers().empty() ? covers().end() : covers().find(pictureOf(cards.picture));
        if (picture != covers().end()) cards.solid = picture->second;
        if (const EffectLines* const lines = linesOf(part->getName()))
        {
            for (cards.bursts = 0; cards.bursts < lines->bursts; ++cards.bursts)
            {
                cards.burst[cards.bursts].at = lines->burst[cards.bursts].at;
                cards.burst[cards.bursts].many = static_cast<float>(lines->burst[cards.bursts].many) * lines->count;
            }
            cards.frequency *= lines->count;
            cards.sizePoints = lines->sizePoints;
            cards.coverPoints = lines->opacityPoints;
            std::copy(lines->sizeCurve, lines->sizeCurve + EffectLines::kPoints, cards.sizeCurve);
            std::copy(lines->opacityCurve, lines->opacityCurve + EffectLines::kPoints, cards.coverCurve);
            if (lines->haze > 0.0f || lines->decor) continue;           // nothing is seen of it, or not by everybody
        }
        const float none[3] = { 0.0f, 0.0f, 0.0f };
        float       ahead[3];
        put(none, own, 1.0f, false, cards.from);
        for (float& metres : cards.from) metres *= scale;
        put(cards.ahead, own, 1.0f, true, ahead);
        std::copy(ahead, ahead + 3, cards.ahead);
        for (int k = 0; k < 3; ++k) { cards.wide[k] *= scale; cards.least[k] *= scale; cards.most[k] *= scale; }
        // fx.scale: they fly faster and live longer by its root.
        const float root = std::sqrt(scale);
        cards.size *= scale; cards.moreSize *= scale; cards.speed *= root; cards.lessSpeed *= root; cards.life *= root; cards.moreLife *= root;
        cards.brake /= (std::max)(scale, 0.02f);
        out.push_back(cards);
    }
}

// `fresh`: it was worked out only now.
std::shared_ptr<const Veil> knownVeil(const world::IObjectTemplate& effect, bool level, bool& fresh)
{
    Known& it = known()[effect.getName()];
    if (it.said != s_said || it.lines != habitsVersion())
    {
        it.said = s_said;
        it.lines = habitsVersion();
        it.veil[0].reset();
        it.veil[1].reset();
    }
    std::shared_ptr<const Veil>& veil = it.veil[level ? 1 : 0];
    fresh = !veil;
    if (veil)
        return veil;
    const Hides* const said = hidesOf(effect.getName());
    if (said && said->how == Hides::Never)
        veil = std::make_shared<Veil>();
    else if (said && said->how == Hides::Ball)
        veil = std::make_shared<Veil>(veilOf(said->metres, said->thick, said->thins));
    else
    {
        const world::EffectBundleTemplate& bundle = static_cast<const world::EffectBundleTemplate&>(effect);
        std::vector<Cards>                 all;
        collect(bundle, Mat4::getIdentity(), scaleOf(effect.getName()), 0, all);
        if (said)
            for (Cards& cards : all) cards.solid *= said->times;
        veil = std::make_shared<Veil>(veilOf(all, (std::max)(bundle.lasts(), 0.0f), level));
    }
    return veil;
}

// Whether a wall stands between the two; a vehicle is none, dust hangs all about it.
bool parted(const Vec3& from, const Vec3& to)
{
    Vec3            point = { 0.0f, 0.0f, 0.0f };
    world::IObject* hit = 0;
    if (!world::checkIfRayHitAnyObjectOrGround(from, to, 0, hit, false, false, true, &point))
        return false;
    world::IObject* const root = hit ? world::getRootParent(hit) : 0;
    return !root || !root->getTemplate() || root->getTemplate()->getClassID() != world::CID_PlayerControlObjectTemplate;
}

// On somebody else's server only when that one has it as well: names go for everybody or for nobody.
bool veils()
{
    if (!functions::on(functions::EffectsHide))
        return false;
#if DEDICATED
    return true;
#else
    return (gameLogic && gameLogic->isServer()) || (openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_VEILS) != 0;
#endif
}
bool dusts() { return anyDust() && world::smoke::fillsRooms(); }

// The dust of an effect, or else of the first one in it that has some. `scale`: how many times as large that is.
const Dust* dustIn(const world::IObjectTemplate& effect, float& scale, int deep)
{
    scale *= scaleOf(effect.getName());
    if (const Dust* const own = dustOf(effect.getName()))
        return own;
    const world::EffectBundleTemplate& bundle = static_cast<const world::EffectBundleTemplate&>(effect);
    for (int i = 0; deep < 3 && i < bundle.getNoTemplates(); ++i)
    {
        const world::IObjectTemplate* const part = world::objectTemplateManager->getTemplate(bundle.getTemplate(i));
        float                               its = scale;
        if (const Dust* const dust = part && part->getClassID() == world::CID_EffectBundleTemplate ? dustIn(*part, its, deep + 1) : 0)
        {
            scale = its;
            return dust;
        }
    }
    return 0;
}

// fx.cloud: smoke of its own kind, that fills the place it is in. False: there is none here.
bool throwUp(const world::IObjectTemplate& effect, const Vec3& at, const Vec3& way)
{
    float             scale = 1.0f;
    const Dust* const dust = dusts() ? dustIn(effect, scale, 0) : 0;
    if (!dust)
        return false;
    const float            longer = std::sqrt(scale);       // as fx.scale does it with the sprites
    world::smoke::Settings its;
    its.radius = 1.0f;
    its.startDelay = 0.0f;
    its.growTime = dust->grows * longer;
    its.duration = (dust->grows + dust->thick) * longer;
    its.fadeTime = dust->thins * longer;
    its.fromImpact = true;
    its.dust = true;
    its.volume = (std::min)(dust->cubic * scale * scale * scale, 1500.0f);
    its.clear = 2.2f;
    its.heat = dust->heat;
    std::copy(dust->colour, dust->colour + 3, its.colour);
    its.ground = dust->ground;
    its.holeBlast = 1.5f;
    its.holeShot = 0.0f;
    return world::smoke::dust(Vec3{ at.x + 0.3f * way.x, at.y + 0.3f * way.y, at.z + 0.3f * way.z }, its);
}

// openbf2.smoke.log 1: what an effect hides, once it is known.
void tell(const world::IObjectTemplate& effect, const Veil& veil, const Vec3& at)
{
    float deepest = 0.0f, radius = 0.0f, when = 0.0f, hides = 0.0f;
    for (float t = 0.0f; t < veil.lasts(); t += veil.each)
    {
        float depth = 0.0f, wide = 0.0f;
        for (std::size_t part = 0; part < veil.parts.size(); ++part)
        {
            const Puff puff = veil.puff(part, t);
            depth += puff.depth;
            wide = (std::max)(wide, puff.radius);
        }
        if (depth > world::smoke::depthOf(10.0f)) hides += veil.each;
        if (depth > deepest) { deepest = depth; radius = wide; when = t; }
    }
    char text[256];
    std::snprintf(text, sizeof(text), "Dust of %s at %.1f/%.1f/%.1f: %u sources, %.1f s, hides for %.1f s, deepest %.1f after %.1f s, %.1f m",
        effect.getName().c_str(), at.x, at.y, at.z, static_cast<unsigned>(veil.parts.size()), veil.lasts(), hides, deepest, when, radius);
    modlog::note(text);
}

void begin(const world::IObjectTemplate* effect, const Vec3& at, const Vec3& up)
{
    bool meshes = false, unseen = false;
    if (effect)
        if (const world::IObjectTemplate* const other = insteadOf(*effect, meshes, unseen)) effect = other;
    if (!effect || effect->getClassID() != world::CID_EffectBundleTemplate)
        return;
    const float length = std::sqrt(up.x * up.x + up.y * up.y + up.z * up.z);
    const Vec3  way = length > 0.01f ? Vec3{ up.x / length, up.y / length, up.z / length } : Vec3{ 0.0f, 1.0f, 0.0f };
    const bool  level = std::fabs(way.y) < 0.7f;
    // Dust hides as smoke does; what its particles hide does not come on top of it, unless a line says so.
    const bool  dusty = throwUp(*effect, at, way);
    if (!veils() || (dusty && !hidesOf(effect->getName())))
        return;
    Active      one;
    bool fresh = false;
    one.veil = knownVeil(*effect, level, fresh);
    if (fresh && world::smoke::logs()) tell(*effect, *one.veil, at);        // guns against aircraft burst ten times a second
    if (one.veil->none())
        return;
    one.began = WorldPref::getWorldTime();
    one.at = at;
    one.wind = weather::windNow();
    // Out of the ground: straight up, whichever way that slopes. Out of a wall: z is up, so that it falls along -z.
    const Vec3 y = level ? way : Vec3{ 0.0f, way.y < 0.0f ? -1.0f : 1.0f, 0.0f };
    Vec3       z = level ? Vec3{ -way.x * way.y, 1.0f - way.y * way.y, -way.z * way.y } : Vec3{ 0.0f, 0.0f, 1.0f };
    const float high = std::sqrt(z.x * z.x + z.y * z.y + z.z * z.z);
    z.x /= high; z.y /= high; z.z /= high;
    const Vec3 x = { y.y * z.z - y.z * z.y, y.z * z.x - y.x * z.z, y.x * z.y - y.y * z.x };
    const Vec3 all[3] = { x, y, z };
    for (int k = 0; k < 3; ++k) { one.axes[k][0] = all[k].x; one.axes[k][1] = all[k].y; one.axes[k][2] = all[k].z; }
    std::vector<Active>& now = active();
    if (now.size() >= kMost) now.erase(now.begin());
    now.push_back(one);
}

} // namespace

Cards& cardsOf(const void* made)
{
    ++s_said;
    return table()[made];
}

void cardsGone(const void* made)
{
    ++s_said;
    table().erase(made);
}

void cover(const std::string& picture, float depth)
{
    ++s_said;
    covers()[pictureOf(picture)] = depth;
}

bool throwsUp() { return veils() || dusts(); }

void explodes(const Explodes& one)
{
    if (!throwsUp() || !world::objectTemplateManager)
        return;
    world::IObjectTemplate* ground = 0;
    if (one.onGround && world::materialManager)
        ground = static_cast<world::IObjectTemplate*>(static_cast<world::MaterialManager*>(world::materialManager)->getEffectTemplate(static_cast<unsigned>(one.material),
            static_cast<unsigned>(weather::groundAs(weather::Seen, static_cast<unsigned>(one.material), one.ground, 0, one.groundAt, one.groundUp.y)), 0));
    if (one.own && ground)
        if (const std::string* const both = insteadOfBoth(one.own->getName(), ground->getName()))
            if (const world::IObjectTemplate* const made = world::objectTemplateManager->getTemplate(*both))
            {
                begin(made, one.groundAt, one.groundUp);
                return;
            }
    begin(one.own, one.at, one.up);
    begin(ground, one.groundAt, one.groundUp);
}

bool blowsUp(unsigned object, bool gone)
{
    if (gone)
        return wrecks().insert(object).second;
    if (!wrecks().empty()) wrecks().erase(object);
    return false;
}

bool anyVeil() { return !active().empty(); }

void addVeils(world::smoke::Depth& depth, const Vec3& from, const Vec3& to)
{
    std::vector<Active>& all = active();
    const double         now = WorldPref::getWorldTime();
    const float          a[3] = { from.x, from.y, from.z }, b[3] = { to.x, to.y, to.z };
    for (std::size_t i = 0; i < all.size();)
    {
        const Active& one = all[i];
        const float   seconds = static_cast<float>(now - one.began);
        if (seconds < 0.0f || seconds >= one.veil->lasts())             // the time of the world begins again with each level
        {
            all.erase(all.begin() + i);
            continue;
        }
        float sum = 0.0f, much = 0.0f, middle[3] = { 0.0f, 0.0f, 0.0f };
        for (std::size_t part = 0; part < one.veil->parts.size(); ++part)
        {
            const Puff puff = one.veil->puff(part, seconds);
            if (!(puff.depth > 0.0f))
                continue;
            const float at[3] = { one.at.x + puff.at[0] * one.axes[0][0] + puff.at[1] * one.axes[1][0] + puff.at[2] * one.axes[2][0] + puff.blown * one.wind.x,
                                  one.at.y + puff.at[0] * one.axes[0][1] + puff.at[1] * one.axes[1][1] + puff.at[2] * one.axes[2][1],
                                  one.at.z + puff.at[0] * one.axes[0][2] + puff.at[1] * one.axes[1][2] + puff.at[2] * one.axes[2][2] + puff.blown * one.wind.z };
            const float its = depthAlong(a, b, at, puff.radius, puff.depth);
            sum += its;
            for (int k = 0; k < 3; ++k) middle[k] += its * at[k];
            much += its;
        }
        if (sum > 0.1f)
        {
            // It is a ball, and dust does not go through walls: where one of them stands between it and the way, it hides nothing there.
            for (float& metres : middle) metres /= much;
            const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, length = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            const float share = length > 0.0f ? (std::min)((std::max)(((middle[0] - a[0]) * d[0] + (middle[1] - a[1]) * d[1] + (middle[2] - a[2]) * d[2]) / length, 0.0f), 1.0f) : 0.0f;
            const Vec3  source = { one.at.x + one.axes[1][0], one.at.y + one.axes[1][1], one.at.z + one.axes[1][2] }, there = { a[0] + d[0] * share, a[1] + d[1] * share, a[2] + d[2] * share };
            if (!parted(source, there))
                depth.add(sum, world::smoke::depthOf(10.0f), world::smoke::depthOf(40.0f));
        }
        ++i;
    }
}

void veilsGone()
{
    active().clear();
    wrecks().clear();
}

} // namespace effects
} // namespace hfe
} // namespace dice
