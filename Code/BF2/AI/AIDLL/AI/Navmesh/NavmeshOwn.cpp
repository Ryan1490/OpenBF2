// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshOwn.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "NavmeshBytes.h"
#include "NavmeshScene.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

const unsigned int kOwn = 0x314F4E42u;          // BNO1
const int kPiece = 8;                           // squares of the ground a side
const float kMoved = 0.05f, kRaised = 0.03f;    // metres
const std::size_t kMostObjects = 1 << 18, kMostText = 1 << 22;

unsigned int nameOf(const std::string& name)
{
    unsigned int hash = 2166136261u;
    for (std::size_t i = 0; i < name.size(); ++i)
        hash = (hash ^ static_cast<unsigned int>(std::tolower(static_cast<unsigned char>(name[i])))) * 16777619u;
    return hash;
}

bool isNear(const Vec3& a, const Vec3& b)
{
    return std::fabs(a.x - b.x) < kMoved && std::fabs(a.y - b.y) < kMoved && std::fabs(a.z - b.z) < kMoved;
}

unsigned char hundredths(float friction)
{
    return static_cast<unsigned char>(std::max(0.0f, std::min(255.0f, friction * 100.0f + 0.5f)));
}

float holdsOf(const NavmeshLevel& level, unsigned short material)
{
    return material < level.friction.size() ? level.friction[material] : 1.0f;
}

unsigned int shapeOf(const NavmeshLevel& level, const NavmeshShape& shape)
{
    std::vector<unsigned char> holds(shape.materials.size());
    for (std::size_t i = 0; i < holds.size(); ++i)
        holds[i] = hundredths(holdsOf(level, shape.materials[i]));
    unsigned long long hash = 0;
    if (!shape.points.empty())
        hash = navmeshHash(&shape.points[0], shape.points.size() * sizeof(shape.points[0]), hash);
    if (!shape.corners.empty())
        hash = navmeshHash(&shape.corners[0], shape.corners.size() * sizeof(shape.corners[0]), hash);
    if (!holds.empty())
        hash = navmeshHash(&holds[0], holds.size(), hash);
    return static_cast<unsigned int>(hash ^ (hash >> 32)) | 1;
}

// An object of the list that was, by its name and the square metre it stands on.
struct Place
{
    unsigned int name;
    int x, z;
    std::size_t rank;

    bool operator<(const Place& other) const
    {
        return name != other.name ? name < other.name : x != other.x ? x < other.x : z != other.z ? z < other.z : rank < other.rank;
    }
};

} // namespace

void NavmeshTraces::take(const NavmeshScene& scene)
{
    const NavmeshLevel& level = scene.level;
    std::vector<unsigned int> shapes(level.shapes.size());
    for (std::size_t i = 0; i < shapes.size(); ++i)
        shapes[i] = shapeOf(level, level.shapes[i]);
    m_objects.clear();
    for (std::size_t i = 0; i < level.solids.size(); ++i)
    {
        const NavmeshSolid& solid = level.solids[i];
        const float* const m = solid.place;
        Object one;
        one.name = nameOf(solid.name);
        one.shape = (solid.soldier >= 0 ? shapes[solid.soldier] * 31 : 0) + (solid.vehicle >= 0 ? shapes[solid.vehicle] : 0);
        one.at.x = m[12];
        one.at.y = m[13];
        one.at.z = m[14];
        one.turned.x = m[12] + m[0] * 5.0f + m[4] * 3.0f;
        one.turned.y = m[13] + m[1] * 5.0f + m[5] * 3.0f;
        one.turned.z = m[14] + m[2] * 5.0f + m[6] * 3.0f;
        one.box = scene.boxes()[i];
        m_objects.push_back(one);
    }
    const NavmeshGround& ground = level.ground;
    m_width = ground.width;
    m_depth = ground.depth;
    const float high = ground.heights.empty() ? 0.0f : *std::max_element(ground.heights.begin(), ground.heights.end());
    m_low = ground.heights.empty() ? 0.0f : *std::min_element(ground.heights.begin(), ground.heights.end());
    m_step = std::max(0.001f, (high - m_low) / 65000.0f);
    m_heights.resize(ground.heights.size());
    for (std::size_t i = 0; i < m_heights.size(); ++i)
        m_heights[i] = static_cast<unsigned short>((ground.heights[i] - m_low) / m_step + 0.5f);
    m_holds.resize(ground.materials.size());
    for (std::size_t i = 0; i < m_holds.size(); ++i)
        m_holds[i] = hundredths(holdsOf(level, ground.materials[i]));
    m_water.resize(ground.water.size());
    for (std::size_t i = 0; i < m_water.size(); ++i)
        m_water[i] = static_cast<short>(std::max(-600.0f, std::min(600.0f, ground.water[i])) * 50.0f);
}

bool NavmeshTraces::isGroundWhole() const
{
    const std::size_t squares = static_cast<std::size_t>(std::max(0, m_width - 1)) * std::max(0, m_depth - 1);
    return m_width > 1 && m_depth > 1 && m_width < 1 << 15 && m_depth < 1 << 15 && m_heights.size() == static_cast<std::size_t>(m_width) * m_depth
        && m_holds.size() == squares && (m_water.size() == 1 || m_water.size() == squares);
}

int NavmeshTraces::compare(const NavmeshScene& scene, std::vector<NavmeshBox>& changes) const
{
    NavmeshTraces now;
    now.take(scene);
    int count = 0;
    const auto metre = [](float value) { return static_cast<int>(std::floor(std::max(-1e6f, std::min(1e6f, value)))); };
    std::vector<Place> old(m_objects.size());               // of one name there may be thousands of trees
    for (std::size_t i = 0; i < old.size(); ++i)
    {
        const Place one = {m_objects[i].name, metre(m_objects[i].at.x), metre(m_objects[i].at.z), i};
        old[i] = one;
    }
    std::sort(old.begin(), old.end());
    std::vector<char> stays(old.size(), 0);
    for (std::size_t i = 0; i < now.m_objects.size(); ++i)
    {
        const Object& one = now.m_objects[i];
        bool known = false;
        for (int cell = 0; cell < 9 && !known; ++cell)
        {
            const Place there = {one.name, metre(one.at.x) + cell % 3 - 1, metre(one.at.z) + cell / 3 - 1, 0};
            for (std::size_t j = std::lower_bound(old.begin(), old.end(), there) - old.begin();
                 j < old.size() && !known && old[j].name == there.name && old[j].x == there.x && old[j].z == there.z; ++j)
            {
                const Object& before = m_objects[old[j].rank];
                known = !stays[j] && before.shape == one.shape && isNear(before.at, one.at) && isNear(before.turned, one.turned);
                stays[j] = stays[j] || known;
            }
        }
        if (!known)
        {
            changes.push_back(one.box);
            ++count;
        }
    }
    for (std::size_t i = 0; i < old.size(); ++i)
        if (!stays[i])
        {
            changes.push_back(m_objects[old[i].rank].box);
            ++count;
        }

    const NavmeshGround& ground = scene.level.ground;
    const bool same = isGroundWhole() && now.isGroundWhole() && m_width == now.m_width && m_depth == now.m_depth;
    const auto water = [](const std::vector<short>& levels, std::size_t square) { return static_cast<int>(levels[levels.size() == 1 ? 0 : square]); };
    for (int pieceZ = 0; pieceZ < ground.depth - 1; pieceZ += kPiece)
        for (int pieceX = 0; pieceX < ground.width - 1; pieceX += kPiece)
        {
            const int highX = std::min(pieceX + kPiece, ground.width - 1), highZ = std::min(pieceZ + kPiece, ground.depth - 1);
            bool alike = same;
            for (int z = pieceZ; z <= highZ && alike; ++z)
                for (int x = pieceX; x <= highX && alike; ++x)
                {
                    const std::size_t sample = static_cast<std::size_t>(z) * m_width + x, square = static_cast<std::size_t>(z) * (m_width - 1) + x;
                    alike = std::fabs(m_low + m_heights[sample] * m_step - ground.heights[sample]) < kRaised
                        && (x == highX || z == highZ || (m_holds[square] == now.m_holds[square]
                                                         && std::abs(water(m_water, square) - water(now.m_water, square)) < 3));
                }
            if (alike)
                continue;
            const NavmeshBox box = {{ground.originX + (pieceX - 1) * ground.step, -1e4f, ground.originZ + (pieceZ - 1) * ground.step},
                                    {ground.originX + (highX + 1) * ground.step, 1e4f, ground.originZ + (highZ + 1) * ground.step}};
            changes.push_back(box);
            ++count;
        }
    return count;
}

void writeOwn(const NavmeshOwn& own, std::vector<unsigned char>& out)
{
    out.clear();
    const NavmeshTraces& traces = own.traces;
    out.reserve(sizeOf(own.pieces) + own.shape.size() + own.edits.size() + traces.m_objects.size() * sizeof(NavmeshTraces::Object)
                + traces.m_heights.size() * 2 + traces.m_holds.size() + traces.m_water.size() * 2 + 128);
    put(out, kOwn);
    put(out, kNavmeshFormat);
    put(out, own.shape);
    put(out, own.edits);
    putAll(out, traces.m_objects);
    put(out, traces.m_width);
    put(out, traces.m_depth);
    put(out, traces.m_low);
    put(out, traces.m_step);
    putAll(out, traces.m_heights);
    putAll(out, traces.m_holds);
    putAll(out, traces.m_water);
    putPieces(out, own.pieces);
    put(out, navmeshHash(&out[0], out.size(), kOwn));
}

bool readOwn(const std::vector<unsigned char>& file, NavmeshOwn& own)
{
    own = NavmeshOwn();
    unsigned long long hash;
    if (file.size() < sizeof(hash) + 16)
        return false;
    std::memcpy(&hash, &file[file.size() - sizeof(hash)], sizeof(hash));
    NavmeshReader in(&file[0], file.size() - sizeof(hash));
    if (in.take<unsigned int>() != kOwn || in.take<unsigned int>() != kNavmeshFormat
        || navmeshHash(&file[0], file.size() - sizeof(hash), kOwn) != hash)
        return false;
    in.text(own.shape);
    in.text(own.edits);
    NavmeshTraces& traces = own.traces;
    in.all(traces.m_objects);
    traces.m_width = in.take<int>();
    traces.m_depth = in.take<int>();
    traces.m_low = in.take<float>();
    traces.m_step = in.take<float>();
    in.all(traces.m_heights);
    in.all(traces.m_holds);
    in.all(traces.m_water);
    if (traces.m_objects.size() > kMostObjects || own.shape.size() + own.edits.size() > kMostText || !takePieces(in, own.pieces)
        || own.pieces.size() != kNavmeshBodies)
        return false;
    for (unsigned int i = 0; i < kNavmeshBodies; ++i)
        if (own.pieces[i].body != i)
            return false;
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
