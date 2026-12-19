// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshSettings.h"

#include <algorithm>
#include <cctype>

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

NavmeshSettings::NavmeshSettings()
{
#define NAVMESH_FIELD(name, standard, least, most, shapes) name = standard;
    NAVMESH_SETTINGS(NAVMESH_FIELD)
#undef NAVMESH_FIELD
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
}

} // namespace ai
} // namespace hfe
} // namespace dice
