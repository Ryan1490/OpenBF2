// [CHOSEN, not recovered] docs/navmesh.md.

#include "NavmeshScene.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dice {
namespace hfe {
namespace ai {

namespace {

const float kCell = 32.0f;

bool isInside(const std::vector<Vec2>& corners, float x, float z)
{
    bool inside = false;
    for (std::size_t i = 0, j = corners.size() - 1; i < corners.size(); j = i++)
        if ((corners[i].y > z) != (corners[j].y > z)
            && x < (corners[j].x - corners[i].x) * (z - corners[i].y) / (corners[j].y - corners[i].y) + corners[i].x)
            inside = !inside;
    return inside;
}

bool meets(const Vec2& a, const Vec2& b, float lowX, float lowZ, float highX, float highZ)
{
    float from = 0.0f, to = 1.0f;
    const float start[2] = {a.x, a.y}, by[2] = {b.x - a.x, b.y - a.y}, low[2] = {lowX, lowZ}, high[2] = {highX, highZ};
    for (int axis = 0; axis < 2; ++axis)
    {
        if (std::fabs(by[axis]) < 1e-6f)
        {
            if (start[axis] < low[axis] || start[axis] > high[axis])
                return false;
            continue;
        }
        float in = (low[axis] - start[axis]) / by[axis], out = (high[axis] - start[axis]) / by[axis];
        if (in > out)
            std::swap(in, out);
        from = std::max(from, in);
        to = std::min(to, out);
    }
    return from <= to;
}

template <class T>
void put(std::vector<unsigned char>& out, const T* values, std::size_t count)
{
    const unsigned int size = static_cast<unsigned int>(count);
    const unsigned char* const head = reinterpret_cast<const unsigned char*>(&size);
    out.insert(out.end(), head, head + sizeof(size));
    if (count)
    {
        const unsigned char* const bytes = reinterpret_cast<const unsigned char*>(values);
        out.insert(out.end(), bytes, bytes + count * sizeof(T));
    }
}

template <class T>
void put(std::vector<unsigned char>& out, const std::vector<T>& values)
{
    put(out, values.empty() ? static_cast<const T*>(0) : &values[0], values.size());
}

} // namespace

int NavmeshAdditions::inside(float x, float z) const
{
    bool any = false, within = false;
    for (std::size_t i = 0; i < limits.size(); ++i)
        if (!limits[i].excludes)
        {
            any = true;
            within = within || isInside(limits[i].corners, x, z);
        }
    for (std::size_t i = 0; within && i < limits.size(); ++i)
        if (limits[i].excludes && isInside(limits[i].corners, x, z))
            within = false;
    return any ? within : -1;
}

bool NavmeshAdditions::crosses(float lowX, float lowZ, float highX, float highZ) const
{
    for (std::size_t i = 0; i < limits.size(); ++i)
    {
        const std::vector<Vec2>& corners = limits[i].corners;
        for (std::size_t j = 0, k = corners.size() - 1; j < corners.size(); k = j++)
            if (meets(corners[k], corners[j], lowX, lowZ, highX, highZ))
                return true;
    }
    return false;
}

bool NavmeshAdditions::isShut(float x, float y, float z) const
{
    for (std::size_t i = 0; i < closures.size(); ++i)
    {
        const NavmeshClosure& one = closures[i];
        const float dx = x - one.at.x, dz = z - one.at.z;
        if (dx * dx + dz * dz <= one.radius * one.radius && std::fabs(y - one.at.y) < one.radius + 3.0f)
            return true;
    }
    return false;
}

NavmeshBox boxOf(const NavmeshShape& shape, const NavmeshSolid& solid)
{
    NavmeshBox box = {{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
    const float* const m = solid.place;
    for (std::size_t i = 0; i < shape.points.size(); ++i)
    {
        const Vec3& p = shape.points[i];
        const Vec3 at = {p.x * m[0] + p.y * m[4] + p.z * m[8] + m[12], p.x * m[1] + p.y * m[5] + p.z * m[9] + m[13],
                         p.x * m[2] + p.y * m[6] + p.z * m[10] + m[14]};
        box.low.x = std::min(box.low.x, at.x);
        box.low.y = std::min(box.low.y, at.y);
        box.low.z = std::min(box.low.z, at.z);
        box.high.x = std::max(box.high.x, at.x);
        box.high.y = std::max(box.high.y, at.y);
        box.high.z = std::max(box.high.z, at.z);
    }
    return box;
}

int NavmeshScene::cellOf(float value, float origin, int count) const
{
    return std::max(0, std::min(count - 1, static_cast<int>(std::floor((value - origin) / kCell))));
}

void NavmeshScene::index()
{
    m_across = std::max(1, static_cast<int>(std::ceil((highX() - level.ground.originX) / kCell)));
    m_along = std::max(1, static_cast<int>(std::ceil((highZ() - level.ground.originZ) / kCell)));
    m_cells.assign(static_cast<std::size_t>(m_across) * m_along, std::vector<unsigned int>());
    m_boxes.clear();
    for (unsigned int i = 0; i < level.solids.size(); ++i)
    {
        const NavmeshSolid& solid = level.solids[i];
        NavmeshBox box = boxOf(level.shapes[solid.soldier >= 0 ? solid.soldier : solid.vehicle], solid);
        if (solid.soldier >= 0 && solid.vehicle >= 0 && solid.vehicle != solid.soldier)
        {
            const NavmeshBox other = boxOf(level.shapes[solid.vehicle], solid);
            box.low.x = std::min(box.low.x, other.low.x);
            box.low.y = std::min(box.low.y, other.low.y);
            box.low.z = std::min(box.low.z, other.low.z);
            box.high.x = std::max(box.high.x, other.high.x);
            box.high.y = std::max(box.high.y, other.high.y);
            box.high.z = std::max(box.high.z, other.high.z);
        }
        m_boxes.push_back(box);
        if (box.high.x < level.ground.originX || box.high.z < level.ground.originZ || box.low.x > highX() || box.low.z > highZ())
            continue;
        const int lastX = cellOf(box.high.x, level.ground.originX, m_across), lastZ = cellOf(box.high.z, level.ground.originZ, m_along);
        for (int z = cellOf(box.low.z, level.ground.originZ, m_along); z <= lastZ; ++z)
            for (int x = cellOf(box.low.x, level.ground.originX, m_across); x <= lastX; ++x)
                m_cells[static_cast<std::size_t>(z) * m_across + x].push_back(i);
    }
    // As Ladder::recalcBounds does: from its top down, 0.6 m in front of it, and no deeper than 1.2 m under water.
    for (std::size_t i = 0; i < level.ladders.size(); ++i)
    {
        NavmeshLadder& one = level.ladders[i];
        one.foot.y = std::max(one.foot.y, waterAt(one.foot.x, one.foot.z) - 1.2f);
        one.foot.y = floorUnder(one.foot.x - one.facing.x * 0.6f, one.foot.z - one.facing.z * 0.6f, one.top.y, one.foot.y);
    }
}

float NavmeshScene::floorUnder(float x, float z, float from, float to) const
{
    std::vector<unsigned int> near;
    solidsIn(x, z, x, z, near);
    float floor = to;
    const float ground = groundAt(x, z);
    if (ground > floor && ground < from)
        floor = ground;
    for (std::size_t i = 0; i < near.size(); ++i)
    {
        const NavmeshSolid& solid = level.solids[near[i]];
        if (solid.soldier < 0 || m_boxes[near[i]].high.y <= floor || m_boxes[near[i]].low.y >= from)
            continue;
        const NavmeshShape& shape = level.shapes[solid.soldier];
        const float* const m = solid.place;
        for (std::size_t j = 0; j < shape.materials.size(); ++j)
        {
            Vec3 p[3];
            for (int k = 0; k < 3; ++k)
            {
                const Vec3& own = shape.points[shape.corners[j * 3 + k]];
                p[k].x = own.x * m[0] + own.y * m[4] + own.z * m[8] + m[12] - x;
                p[k].y = own.x * m[1] + own.y * m[5] + own.z * m[9] + m[13];
                p[k].z = own.x * m[2] + own.y * m[6] + own.z * m[10] + m[14] - z;
            }
            // Seen from above a face that looks up turns one way, and the point is on the same side of its three edges.
            const float a = p[1].x * p[2].z - p[2].x * p[1].z, b = p[2].x * p[0].z - p[0].x * p[2].z, c = p[0].x * p[1].z - p[1].x * p[0].z;
            const float all = a + b + c;
            if (a < 0.0f || b < 0.0f || c < 0.0f || all < 1e-9f)
                continue;
            const float y = (a * p[0].y + b * p[1].y + c * p[2].y) / all;
            if (y > floor && y < from)
                floor = y;
        }
    }
    return floor;
}

void NavmeshScene::solidsIn(float lowX, float lowZ, float highX, float highZ, std::vector<unsigned int>& out) const
{
    out.clear();
    const int lastX = cellOf(highX, level.ground.originX, m_across), lastZ = cellOf(highZ, level.ground.originZ, m_along);
    for (int z = cellOf(lowZ, level.ground.originZ, m_along); z <= lastZ; ++z)
        for (int x = cellOf(lowX, level.ground.originX, m_across); x <= lastX; ++x)
        {
            const std::vector<unsigned int>& cell = m_cells[static_cast<std::size_t>(z) * m_across + x];
            for (std::size_t i = 0; i < cell.size(); ++i)
            {
                const NavmeshBox& box = m_boxes[cell[i]];
                if (box.low.x <= highX && box.high.x >= lowX && box.low.z <= highZ && box.high.z >= lowZ)
                    out.push_back(cell[i]);
            }
        }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
}

float NavmeshScene::groundAt(float x, float z) const
{
    const NavmeshGround& ground = level.ground;
    const float gx = std::max(0.0f, std::min(ground.width - 1.001f, (x - ground.originX) / ground.step));
    const float gz = std::max(0.0f, std::min(ground.depth - 1.001f, (z - ground.originZ) / ground.step));
    const int ix = static_cast<int>(gx), iz = static_cast<int>(gz);
    const float fx = gx - ix, fz = gz - iz;
    const float* const row = &ground.heights[static_cast<std::size_t>(iz) * ground.width + ix];
    const float a = row[0], b = row[1], c = row[ground.width], d = row[ground.width + 1];
    return fx + fz < 1.0f ? a + (b - a) * fx + (c - a) * fz : d + (c - d) * (1.0f - fx) + (b - d) * (1.0f - fz);
}

float NavmeshScene::waterAt(float x, float z) const
{
    const NavmeshGround& ground = level.ground;
    if (ground.water.size() <= 1)
        return ground.water.empty() ? -1e9f : ground.water[0];
    const int ix = std::max(0, std::min(ground.width - 2, static_cast<int>((x - ground.originX) / ground.step)));
    const int iz = std::max(0, std::min(ground.depth - 2, static_cast<int>((z - ground.originZ) / ground.step)));
    return ground.water[static_cast<std::size_t>(iz) * (ground.width - 1) + ix];
}

void NavmeshScene::pack(std::vector<unsigned char>& out) const
{
    out.clear();
    const NavmeshGround& ground = level.ground;
    const int size[2] = {ground.width, ground.depth};
    const float place[3] = {ground.step, ground.originX, ground.originZ};
    put(out, size, 2);
    put(out, place, 3);
    put(out, ground.heights);
    put(out, ground.materials);
    put(out, ground.water);
    put(out, level.friction);
    const unsigned int shapes = static_cast<unsigned int>(level.shapes.size());
    put(out, &shapes, 1);
    for (std::size_t i = 0; i < level.shapes.size(); ++i)
    {
        put(out, level.shapes[i].points);
        put(out, level.shapes[i].corners);
        put(out, level.shapes[i].materials);
    }
    const unsigned int solids = static_cast<unsigned int>(level.solids.size());
    put(out, &solids, 1);
    for (std::size_t i = 0; i < level.solids.size(); ++i)
    {
        const NavmeshSolid& solid = level.solids[i];
        const int parts[2] = {solid.soldier, solid.vehicle};
        put(out, parts, 2);
        put(out, solid.place, 16);
        put(out, solid.name.data(), solid.name.size());
    }
    put(out, level.ladders);
}

} // namespace ai
} // namespace hfe
} // namespace dice
