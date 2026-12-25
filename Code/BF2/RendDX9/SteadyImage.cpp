// [CHOSEN, not recovered] See SteadyImage.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/ThunkAbi.h"
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/Frontier.h"
#include "RendDX9Base.h"
#include "SteadyImage.h"
#include "Texture.h"
#include "TextureMips.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <future>
#include <memory>
#include <unordered_map>
#include <vector>

#undef min
#undef max

namespace dice {
namespace hfe {
namespace dx9rend {

extern void* g_rendererBase;                    // RendDX9Init.cpp
double rendererPostTime();                      // BF2Render.cpp
extern IBase* g_Renderer;                       // BF2Render.cpp
float& rendererTailFloat(unsigned int offset);  // BF2Render.cpp, by the retail offset

namespace steady {

Settings& settings()
{
    static Settings value = { false, false, 0.0f, 1.0f, false };        // as the original draws it, until the player or his mod wants it
    return value;
}

namespace {

float g_qualityDistance = 1.0f;

void updateDetailDistance()
{
    if (g_Renderer)
        rendererTailFloat(0x84C) = g_qualityDistance * settings().detailDistance;
}

} // anonymous namespace

void setQualityDetailDistance(float factor)
{
    g_qualityDistance = factor;
    updateDetailDistance();
}

void setDetailDistance(float factor)
{
    settings().detailDistance = !(factor >= 0.25f) ? 0.25f : factor > 4.0f ? 4.0f : factor;
    updateDetailDistance();
}

// ---- textures ------------------------------------------------------------------------------------------

namespace {

struct PendingLevels
{
    EngineTexture*                          texture;
    std::shared_ptr<std::vector<MipLevel> > levels;
    std::future<void>                       ready;
};

std::vector<PendingLevels> g_pending;

} // anonymous namespace

unsigned int wantedMipLevels(int mipClass, unsigned int format, unsigned int width, unsigned int height,
                             unsigned int smallest)
{
    // The ground's near and far detail, plants, static, bundled and skinned meshes. Not the interface (1), the
    // lightmaps (7, 13) or the ground's charts, where a texel stands for a place.
    const bool surface = mipClass == 3 || mipClass == 5 || (mipClass >= 8 && mipClass <= 12);
    if (!settings().textureMips || !surface || !canMakeMipLevels(format, width, height))
        return 1;
    return mipLevelCount(width, height, std::max(4u, smallest));
}

void startMipLevels(EngineTexture* texture, unsigned int format, unsigned int width, unsigned int height,
                    unsigned int count, const void* data, unsigned int size)
{
    const std::shared_ptr<std::vector<unsigned char> > source =
        std::make_shared<std::vector<unsigned char> >(static_cast<const unsigned char*>(data),
                                                      static_cast<const unsigned char*>(data) + size);
    PendingLevels pending;
    pending.texture = texture;
    pending.levels = std::make_shared<std::vector<MipLevel> >();
    const std::shared_ptr<std::vector<MipLevel> > levels = pending.levels;
    pending.ready = std::async(std::launch::async, [=]() {
        makeMipLevels(format, width, height, count, source->data(), *levels);
    });
    textureAddRef(texture);
    g_pending.push_back(std::move(pending));
}

void finishMipLevels()
{
    if (g_pending.empty())
        return;
    unsigned int count = 0;
    for (size_t i = 0; i < g_pending.size(); ++i)
    {
        PendingLevels& pending = g_pending[i];
        pending.ready.get();
        for (size_t level = 0; pending.texture->baseTexture && level < pending.levels->size(); ++level)
        {
            const MipLevel& from = (*pending.levels)[level];
            TextureLockRecord* const lock = textureLock(pending.texture, static_cast<unsigned int>(level) + 1, 0x7FFFFFFF);
            if (!lock)
                break;
            if (lock->pBits)
                std::memcpy(lock->pBits, from.data(), from.size());
            textureUnlock(pending.texture, lock);
        }
        ++count;
        textureReleaseRef(pending.texture);
    }
    g_pending.clear();
    ::renddx9abi::logf("SteadyImage: made the smaller levels of %u textures", count);
}

// ---- cut-out textures ----------------------------------------------------------------------------------

namespace {

bool g_softening = false;

} // anonymous namespace

void beginWorldPass(bool canSoften)
{
    g_softening = canSoften && settings().softCutouts;
}

void endWorldPass()
{
    g_softening = false;
}

bool softens(const std::string& effectName)
{
    if (!g_softening || effectName.size() < 3)
        return false;
    std::string name(effectName);
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name.compare(0, 3, "stm") == 0 && name.find("alphatest") != std::string::npos;
}

// ---- levels of detail ------------------------------------------------------------------------------------

namespace {

struct Fade
{
    int    geometry;
    int    leaving;
    int    entering;
    double start;
};

std::unordered_map<const void*, Fade> g_fades;
unsigned int g_samples = 0xFFFFFFFFu;

// The samples of a pixel of the target the scene is drawn into, or 0 when they cannot be drawn one by one.
unsigned int samplesPerPixel()
{
    const RendDX9Base* const base = static_cast<const RendDX9Base*>(g_rendererBase);
    if (!base || base->disableMultisample || base->multiSamples.empty())
        return 0;
    const unsigned int type = static_cast<unsigned int>(base->multiSamples[0].type);
    return type >= 2 && type <= 16 ? type : 0;
}

// The first `count` samples in an order that spreads them over the pixel.
unsigned int spreadSamples(unsigned int count, unsigned int total)
{
    unsigned int mask = 0, taken = 0;
    for (unsigned int i = 0; i < 16 && taken < count; ++i)
    {
        const unsigned int sample = (i & 1u) << 3 | (i & 2u) << 1 | (i & 4u) >> 1 | (i & 8u) >> 3;
        if (sample < total)
        {
            mask |= 1u << sample;
            ++taken;
        }
    }
    return mask;
}

} // anonymous namespace

void detailChanged(const void* mesh, int geometry, int leaving, int entering)
{
    const double length = settings().detailFade;
    if (!(length > 0.0) || !samplesPerPixel())
        return;
    const double now = rendererPostTime();
    Fade fade = { geometry, leaving, entering, now };
    const std::unordered_map<const void*, Fade>::iterator known = g_fades.find(mesh);
    if (known != g_fades.end())
    {
        // Turned back halfway: go on from the share it has reached.
        const Fade& old = known->second;
        const double done = std::min(1.0, (now - old.start) / length);
        if (old.geometry == geometry && old.leaving == entering && old.entering == leaving)
            fade.start = now - (1.0 - done) * length;
        known->second = fade;
        return;
    }
    if (g_fades.size() > 256)
        for (std::unordered_map<const void*, Fade>::iterator it = g_fades.begin(); it != g_fades.end();)
            it = now - it->second.start > length ? g_fades.erase(it) : std::next(it);
    g_fades[mesh] = fade;
}

int detailQueueing(const void* mesh, int geometry, int lod)
{
    g_samples = 0xFFFFFFFFu;
    if (g_fades.empty() || !(settings().detailFade > 0.0f))         // 0 for a second view, too: what fades in the player's own goes on there
        return -1;
    const std::unordered_map<const void*, Fade>::iterator known = g_fades.find(mesh);
    if (known == g_fades.end())
        return -1;
    const Fade fade = known->second;
    const unsigned int total = samplesPerPixel();
    const double length = settings().detailFade;
    const double done = length > 0.0 ? (rendererPostTime() - fade.start) / length : 1.0;
    if (!total || !(done < 1.0) || fade.geometry != geometry || (lod != fade.entering && lod != fade.leaving))
    {
        g_fades.erase(known);
        return -1;
    }
    const unsigned int entering = spreadSamples(static_cast<unsigned int>(std::max(0.0, done) * total + 0.5), total);
    const unsigned int all = total >= 32 ? 0xFFFFFFFFu : (1u << total) - 1u;
    if (lod == fade.entering)
    {
        g_samples = entering;
        return fade.leaving;
    }
    g_samples = all & ~entering;
    return -1;
}

bool detailFading(const void* mesh)
{
    return g_fades.find(mesh) != g_fades.end();
}

void detailQueued()
{
    g_samples = 0xFFFFFFFFu;
}

unsigned int queuedSamples()
{
    return g_samples;
}

} // namespace steady
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
