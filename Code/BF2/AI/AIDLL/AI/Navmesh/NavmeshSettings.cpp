// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshSettings.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "NavmeshEdits.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

bool isSame(const std::string& a, const char* b)
{
    std::size_t i = 0;
    for (; i < a.size() && b[i]; ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return i == a.size() && !b[i];
}

} // namespace

NavmeshSettings::NavmeshSettings() : layers(kAllBodies)
{
#define NAVMESH_FIELD(name, standard, least, most, shapes) name = standard;
    NAVMESH_SETTINGS(NAVMESH_FIELD)
#undef NAVMESH_FIELD
}

bool NavmeshSettings::set(const std::string& name, const std::string& value)
{
    if (isSame(name, "layers"))
    {
        const unsigned char bodies = navmeshBodies(value);
        layers = bodies ? static_cast<unsigned char>(bodies | 1 << BodySoldier) : layers;
        return bodies != 0;
    }
    if (!isSame(name, "folder"))
        return set(name, static_cast<float>(std::atof(value.c_str())));
    folder = value;
    return true;
}

bool NavmeshSettings::set(const std::string& name, float value)
{
#define NAVMESH_FIELD(field, standard, least, most, shapes) \
    if (isSame(name, #field))                               \
    {                                                       \
        field = std::max(least, std::min(most, value));     \
        return true;                                        \
    }
    NAVMESH_SETTINGS(NAVMESH_FIELD)
#undef NAVMESH_FIELD
    return false;
}

void NavmeshSettings::pack(std::vector<unsigned char>& out) const
{
    std::vector<float> values;
#define NAVMESH_FIELD(name, standard, least, most, shapes) \
    if (shapes)                                            \
        values.push_back(name);
    NAVMESH_SETTINGS(NAVMESH_FIELD)
#undef NAVMESH_FIELD
    const unsigned char* const bytes = reinterpret_cast<const unsigned char*>(&values[0]);
    out.insert(out.end(), bytes, bytes + values.size() * sizeof(float));
    if (layers != kAllBodies)                           // else the files kept from before go on counting
        out.push_back(layers);
}

float navmeshSlope(float radians)
{
    return radians > 0.0f && radians < 1.5f ? std::floor(std::tan(radians) * 1000.0f + 0.5f) / 1000.0f : 0.0f;
}

std::string NavmeshSettings::shape() const
{
    std::string out;
    char line[96];
#define NAVMESH_FIELD(name, standard, least, most, shapes)            \
    if (shapes)                                                       \
    {                                                                 \
        std::sprintf(line, "%s %.9g\n", #name, static_cast<double>(name)); \
        out += line;                                                  \
    }
    NAVMESH_SETTINGS(NAVMESH_FIELD)
#undef NAVMESH_FIELD
    if (layers != kAllBodies)
        out += "Layers " + navmeshBodiesName(layers) + "\n";
    return out;
}

std::string NavmeshSettings::unlike(const NavmeshSettings& those, bool all) const
{
    std::string out;
    char text[96];
#define NAVMESH_FIELD(name, standard, least, most, shapes)                              \
    if ((all || shapes) && std::fabs(name - those.name) > 1e-5f)                        \
    {                                                                                   \
        std::sprintf(text, "%s%s %g", out.empty() ? "" : ", ", #name, static_cast<double>(name)); \
        out += text;                                                                    \
    }
    NAVMESH_SETTINGS(NAVMESH_FIELD)
#undef NAVMESH_FIELD
    if (layers != those.layers)
        out += (out.empty() ? "Layers " : ", Layers ") + navmeshBodiesName(layers);
    if (all && folder != those.folder)
        out += (out.empty() ? "Folder " : ", Folder ") + folder;
    return out;
}

int navmeshBodyFor(int body, unsigned char layers)
{
    while (body >= BodyJeep && body < BodyTank && !((layers >> body) & 1))
        ++body;
    return body >= 0 && body < kNavmeshBodies && ((layers >> body) & 1) ? body : -1;
}

void NavmeshSettings::read(const std::string& shape)
{
    layers = kAllBodies;
    for (std::size_t from = 0; from < shape.size();)
    {
        const std::size_t to = std::min(shape.find('\n', from), shape.size()), gap = shape.find(' ', from);
        const std::string name = gap < to ? shape.substr(from, gap - from) : std::string();
        bool shapes = false;
#define NAVMESH_FIELD(field, standard, least, most, isOne) shapes = shapes || (isOne && isSame(name, #field));
        NAVMESH_SETTINGS(NAVMESH_FIELD)
#undef NAVMESH_FIELD
        if (shapes)
            set(name, static_cast<float>(std::atof(shape.substr(gap + 1, to - gap - 1).c_str())));
        else if (isSame(name, "layers"))
            set(name, shape.substr(gap + 1, to - gap - 1));
        from = to + 1;
    }
}

} // namespace ai
} // namespace hfe
} // namespace dice
