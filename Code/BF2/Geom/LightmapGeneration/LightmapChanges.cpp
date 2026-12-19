// [CHOSEN, not recovered] See LightmapChanges.h.

// The editor, its RendDX9 flavour and the stand-alone check are its only images.
#if (defined(BF2_IMAGE_EDITOR) && BF2_IMAGE_EDITOR) || defined(BF2_LIGHTMAP_CHECK)

#include "LightmapChanges.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace dice {
namespace hfe {
namespace geom {

namespace {

const char  kFirstLine[] = "OpenBF2 lightmap scene 1";
const float kMargin      = 0.5f;                // the trace's offsets and texels, in metres

// The next line of `text` from `at`, without its end.
bool nextLine(const std::string& text, size_t& at, std::string& line)
{
    if (at >= text.size())
        return false;
    const size_t end = text.find('\n', at);
    if (end == std::string::npos)
        return false;                           // cut short
    line.assign(text, at, end - at);
    if (!line.empty() && line[line.size() - 1] == '\r')
        line.resize(line.size() - 1);
    at = end + 1;
    return true;
}

} // anonymous namespace

LightmapBox lightmapPlacedBox(const LightmapBox& box, const float* transform)
{
    LightmapBox placed;
    for (int i = 0; i < 3; ++i)
    {
        placed.low[i] = placed.high[i] = transform[12 + i];
        for (int k = 0; k < 3; ++k)
        {
            const float a = box.low[k] * transform[4 * k + i], b = box.high[k] * transform[4 * k + i];
            placed.low[i] += std::min(a, b);
            placed.high[i] += std::max(a, b);
        }
    }
    return placed;
}

std::string writeLightmapScene(const LightmapScene& scene)
{
    std::string text = std::string(kFirstLine) + "\n" + scene.setup + "\n" + std::to_string(scene.objects.size()) + "\n";
    for (size_t i = 0; i < scene.objects.size(); ++i)
    {
        const LightmapBox& box = scene.objects[i].box;
        char line[160];
        std::snprintf(line, sizeof(line), "%.3f %.3f %.3f %.3f %.3f %.3f ", static_cast<double>(box.low[0]),
                      static_cast<double>(box.low[1]), static_cast<double>(box.low[2]), static_cast<double>(box.high[0]),
                      static_cast<double>(box.high[1]), static_cast<double>(box.high[2]));
        text += line + scene.objects[i].key + "\n";
    }
    return text;
}

bool readLightmapScene(const std::string& text, LightmapScene& scene)
{
    scene = LightmapScene();
    size_t at = 0;
    std::string line;
    if (!nextLine(text, at, line) || line != kFirstLine || !nextLine(text, at, scene.setup) || !nextLine(text, at, line))
        return false;
    const unsigned long count = std::strtoul(line.c_str(), 0, 10);
    for (unsigned long i = 0; i < count; ++i)
    {
        LightmapSceneObject object;
        int read = 0;
        float* const low = object.box.low;
        float* const high = object.box.high;
        if (!nextLine(text, at, line)
            || std::sscanf(line.c_str(), "%f %f %f %f %f %f %n", &low[0], &low[1], &low[2], &high[0], &high[1], &high[2],
                           &read) != 6 || !read)
            return false;
        object.key = line.substr(static_cast<size_t>(read));
        scene.objects.push_back(object);
    }
    return true;
}

void lightmapSceneChanges(const LightmapScene& before, const LightmapScene& after, std::vector<size_t>& gone,
                          std::vector<size_t>& added)
{
    std::multimap<std::string, size_t> old;
    for (size_t i = 0; i < before.objects.size(); ++i)
        old.insert(std::make_pair(before.objects[i].key, i));
    for (size_t i = 0; i < after.objects.size(); ++i)
    {
        const std::multimap<std::string, size_t>::iterator same = old.find(after.objects[i].key);
        if (same == old.end())
            added.push_back(i);
        else
            old.erase(same);
    }
    for (std::multimap<std::string, size_t>::const_iterator it = old.begin(); it != old.end(); ++it)
        gone.push_back(it->second);
}

LightmapsGone::LightmapsGone(const LightmapScene& before, const LightmapScene& after)
{
    for (size_t i = 0; i < before.objects.size(); ++i)
        m_names.insert(before.objects[i].key.substr(0, before.objects[i].key.find(' ')));
    for (size_t i = 0; i < after.objects.size(); ++i)
        m_names.erase(after.objects[i].key.substr(0, after.objects[i].key.find(' ')));
}

bool LightmapsGone::has(const std::string& file) const
{
    std::string name = file;
    for (size_t i = 0; i < name.size(); ++i)
        name[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    if (name.size() < 4 || name.compare(name.size() - 4, 4, ".dds") != 0)
        return false;
    name.resize(name.size() - 4);
    size_t at = name.size();
    for (int i = 0; i < 4 && at != std::string::npos; ++i)
        at = at ? name.rfind('=', at - 1) : std::string::npos;
    if (at == std::string::npos)
        return false;
    return m_names.count(name.erase(at, name.find('=', at + 1) - at)) != 0;
}

bool lightmapBoxReached(const LightmapBox& target, const LightmapBox& changed, const LightmapReach& reach)
{
    if (lightmapBoxesMeet(target, changed, reach.sky + kMargin))
        return true;
    for (size_t s = 0; s < reach.suns.size(); ++s)
    {
        // The changed box slides away from the light and grows with the light's cone: is there a distance t at which it
        // meets the target? Each axis bounds t from both sides.
        const LightmapReach::Sun& sun = reach.suns[s];
        const float grow = std::tan(0.5f * 0.017453292f * sun.fovDegrees) * 1.5f;
        float from = 0.0f, to = sun.distance;
        for (int i = 0; i < 3 && from <= to; ++i)
        {
            // target.low <= changed.high + kMargin + t * (grow - d), and the other way round
            const float gaps[2] = { target.low[i] - changed.high[i] - kMargin, changed.low[i] - target.high[i] - kMargin };
            const float rates[2] = { grow - sun.direction[i], grow + sun.direction[i] };
            for (int k = 0; k < 2; ++k)
            {
                if (std::fabs(rates[k]) < 1.0e-6f)
                {
                    if (gaps[k] > 0.0f)
                        to = -1.0f;
                }
                else if (rates[k] > 0.0f)
                    from = std::max(from, gaps[k] / rates[k]);
                else
                    to = std::min(to, gaps[k] / rates[k]);
            }
        }
        if (from <= to)
            return true;
    }
    return false;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_EDITOR || BF2_LIGHTMAP_CHECK
